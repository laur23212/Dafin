#include "engine/gpu/device/CardMemory.h"

#include <QByteArray>
#include <QList>
#include <QtGlobal>

#include <atomic>
#include <chrono>
#include <mutex>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_4.h>
#endif

namespace drift::gpu {

namespace {

// Twice the editor monitor's interval: that one normally takes the readings.
constexpr long long kStaleMs = 8000;

std::mutex g_mutex; // g_rule and the readers below
CardMemoryRule g_rule;
std::atomic<bool> g_short{false};
std::atomic<long long> g_sampledMs{-1};

long long steadyMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

#if defined(Q_OS_WIN)
// nvml.dll comes with the NVIDIA driver. Loaded by hand, as nvcuda.dll is: machines without the
// card do not have it. Only these three entry points, so no header is needed.
struct NvmlMemory
{
    unsigned long long total;
    unsigned long long free;
    unsigned long long used;
};

class NvidiaCard
{
public:
    NvidiaCard()
    {
        const HMODULE lib = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!lib)
            return;
        const auto init = reinterpret_cast<int (*)()>(GetProcAddress(lib, "nvmlInit_v2"));
        const auto byIndex = reinterpret_cast<int (*)(unsigned int, void **)>(
            GetProcAddress(lib, "nvmlDeviceGetHandleByIndex_v2"));
        const auto memory = reinterpret_cast<int (*)(void *, NvmlMemory *)>(
            GetProcAddress(lib, "nvmlDeviceGetMemoryInfo"));
        if (!init || !byIndex || !memory || init() != 0)
            return;
        // With two NVIDIA cards the figures are the first one's, on both sides.
        if (byIndex(0, &m_device) != 0 || !openAdapter())
            return;
        m_memory = memory;
    }

    bool read(CardMemory &out)
    {
        if (!m_memory)
            return false;
        NvmlMemory card{};
        DXGI_QUERY_VIDEO_MEMORY_INFO own{};
        if (m_memory(m_device, &card) != 0
            || FAILED(m_adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &own)))
            return false;
        out.totalBytes = static_cast<long long>(card.total);
        out.usedBytes = static_cast<long long>(card.used);
        out.ownBytes = static_cast<long long>(own.CurrentUsage);
        return true;
    }

private:
    bool openAdapter()
    {
        IDXGIFactory1 *factory = nullptr;
        if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&factory)))
            || !factory)
            return false;
        IDXGIAdapter1 *adapter = nullptr;
        for (UINT i = 0; !m_adapter && factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND;
             ++i) {
            DXGI_ADAPTER_DESC1 desc{};
            if (SUCCEEDED(adapter->GetDesc1(&desc)) && desc.VendorId == 0x10DE)
                adapter->QueryInterface(__uuidof(IDXGIAdapter3),
                                        reinterpret_cast<void **>(&m_adapter));
            adapter->Release();
        }
        factory->Release();
        return m_adapter != nullptr;
    }

    // Kept for the life of the process, with nvml.dll.
    void *m_device = nullptr;
    IDXGIAdapter3 *m_adapter = nullptr;
    int (*m_memory)(void *, NvmlMemory *) = nullptr;
};
#endif

CardMemory readCard()
{
    CardMemory memory;
    const QByteArray simulated = qgetenv("DAFIN_SIMULATE_CARD_MB");
    if (!simulated.isEmpty()) {
        const QList<QByteArray> parts = simulated.split(',');
        if (parts.size() == 3) {
            memory.totalBytes = parts.at(0).trimmed().toLongLong() << 20;
            memory.usedBytes = parts.at(1).trimmed().toLongLong() << 20;
            memory.ownBytes = parts.at(2).trimmed().toLongLong() << 20;
        }
        return memory;
    }
#if defined(Q_OS_WIN)
    static NvidiaCard card;
    card.read(memory);
#endif
    return memory;
}

} // namespace

bool sampleCardMemory()
{
    const std::lock_guard<std::mutex> lock(g_mutex);
    const CardMemory memory = readCard();
    const long long now = steadyMs();
    const bool changed = updateCardMemoryRule(g_rule, memory, now);
    g_short.store(g_rule.isShort, std::memory_order_relaxed);
    g_sampledMs.store(now, std::memory_order_relaxed);
    if (changed)
        qWarning("Graphics memory: %s (%lld of %lld MB used, %lld MB by Dafin)",
                 g_rule.isShort ? "other programs fill the card, decoding the preview on the processor"
                                : "room again, hardware decoding allowed",
                 memory.usedBytes >> 20, memory.totalBytes >> 20, memory.ownBytes >> 20);
    return changed;
}

bool cardMemoryShort()
{
    const long long sampled = g_sampledMs.load(std::memory_order_relaxed);
    if (sampled < 0 || steadyMs() - sampled > kStaleMs)
        sampleCardMemory();
    return g_short.load(std::memory_order_relaxed);
}

} // namespace drift::gpu
