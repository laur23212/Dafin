#include "engine/gpu/device/GpuPreference.h"

#include "engine/gpu/device/GpuOffload.h"

#include <QSettings>

#include <mutex>

#if defined(Q_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <appmodel.h>
#include <dxgi.h>

#include <string>
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include "core/base/LowSpec.h"

#include <QDir>
#include <QFile>
#include <QLibrary>
#endif

namespace drift::gpu {
namespace {

QString settingsKey()
{
    return QStringLiteral("graphics/preferredGpu");
}

#if defined(Q_OS_WIN)
// Where Settings → System → Display → Graphics keeps its per-application choices: one REG_SZ per
// executable path. Hybrid-graphics drivers consult it for OpenGL as well as Direct3D; the
// NvOptimusEnablement / AmdPowerXpressRequestHighPerformance exports in app/main.cpp cover the ones
// that do not.
constexpr const wchar_t *kUserGpuPreferences = L"Software\\Microsoft\\DirectX\\UserGpuPreferences";

std::wstring executablePath()
{
    std::wstring path(MAX_PATH, L'\0');
    for (int attempt = 0; attempt < 6; ++attempt) {
        const DWORD n = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
        if (n == 0)
            return {};
        if (n < path.size()) {
            path.resize(n);
            return path;
        }
        path.resize(path.size() * 2);
    }
    return {};
}

void writeRegistryPreference(Preference preference)
{
    const std::wstring exe = executablePath();
    if (exe.empty())
        return;
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kUserGpuPreferences, 0, nullptr, 0, KEY_SET_VALUE,
                        nullptr, &key, nullptr)
        != ERROR_SUCCESS) {
        qWarning("GpuPreference: cannot open HKCU\\%ls", kUserGpuPreferences);
        return;
    }
    if (preference == Preference::Auto) {
        RegDeleteValueW(key, exe.c_str());
    } else {
        const std::wstring data = preference == Preference::PowerSaving ? L"GpuPreference=1;"
                                                                        : L"GpuPreference=2;";
        RegSetValueExW(key, exe.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE *>(data.c_str()),
                       DWORD((data.size() + 1) * sizeof(wchar_t)));
    }
    RegCloseKey(key);
}
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
// What prime-run sets: GLX picks NVIDIA's library, that library renders on its own card, and
// Vulkan (Qt Quick, when chosen in Settings) lists only that card.
constexpr struct { const char *name; const char *value; } kOffloadVariables[] = {
    {"__NV_PRIME_RENDER_OFFLOAD", "1"},
    {"__GLX_VENDOR_LIBRARY_NAME", "nvidia"},
    {"__VK_LAYER_NV_optimus", "NVIDIA_only"},
};
// Marks the variables above as Dafin's, for the copy that inherits them.
constexpr const char *kOffloadMarker = "DAFIN_GPU_OFFLOAD";
bool g_offloadActive = false;

QByteArray readSysfs(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray();
}

// The machine's side of OffloadFacts, read once.
const OffloadFacts &hardwareFacts()
{
    static const OffloadFacts facts = [] {
        OffloadFacts f;
        // Absent with nouveau, and when prime-select has turned the card off.
        if (!QFile::exists(QStringLiteral("/proc/driver/nvidia/version")))
            return f;
        const QDir drm(QStringLiteral("/sys/class/drm"));
        for (const QString &card : drm.entryList({QStringLiteral("card*")}, QDir::Dirs)) {
            if (card.contains(QLatin1Char('-'))) // card0-eDP-1: a connector, not a card
                continue;
            const QString device = drm.filePath(card) + QStringLiteral("/device/");
            const QByteArray vendor = readSysfs(device + QStringLiteral("vendor"));
            if (vendor == "0x10de")
                f.nvidiaIsPrimary |= readSysfs(device + QStringLiteral("boot_vga")) == "1";
            else if (vendor == "0x1002" || vendor == "0x8086")
                f.otherGpu = true;
        }
        // A sandbox may lack NVIDIA's OpenGL library; naming it would then leave no OpenGL at all.
        if (f.otherGpu && !f.nvidiaIsPrimary) {
            QLibrary glx(QStringLiteral("GLX_nvidia"), 0);
            f.nvidiaDriver = glx.load();
            glx.unload();
        }
        return f;
    }();
    return facts;
}
#endif

} // namespace

QList<Adapter> hardwareAdapters()
{
    static QList<Adapter> adapters;
    static std::once_flag once;
    std::call_once(once, [] {
#if defined(Q_OS_WIN)
        IDXGIFactory1 *factory = nullptr;
        if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&factory)))
            || !factory)
            return;
        IDXGIAdapter1 *adapter = nullptr;
        for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_ADAPTER_DESC1 desc{};
            if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                Adapter out;
                // The raw index, not the position in this list: FFmpeg enumerates the same
                // factory order including any software adapter, and takes the number as is.
                out.index = int(i);
                out.name = QString::fromWCharArray(desc.Description).trimmed();
                out.vendorId = quint16(desc.VendorId);
                out.deviceId = quint16(desc.DeviceId);
                adapters.append(out);
            }
            adapter->Release();
        }
        factory->Release();
#endif
    });
    return adapters;
}

int adapterIndexForVendorId(quint16 vendorId)
{
    if (vendorId == 0)
        return -1;
    for (const Adapter &adapter : hardwareAdapters()) {
        if (adapter.vendorId == vendorId || (vendorId == 0x1002 && adapter.vendorId == 0x1022))
            return adapter.index;
    }
    return -1;
}

int adapterIndexForGlVendor(const QString &glVendor)
{
    return adapterIndexForVendorId(vendorIdForGlVendor(glVendor));
}

QString preferenceId(Preference preference)
{
    switch (preference) {
    case Preference::PowerSaving:
        return QStringLiteral("integrated");
    case Preference::HighPerformance:
        return QStringLiteral("discrete");
    case Preference::Auto:
        break;
    }
    return QStringLiteral("auto");
}

Preference preferenceFromId(const QString &id)
{
    if (id == QLatin1String("integrated"))
        return Preference::PowerSaving;
    if (id == QLatin1String("discrete"))
        return Preference::HighPerformance;
    return Preference::Auto;
}

Preference storedPreference()
{
    return preferenceFromId(QSettings().value(settingsKey()).toString());
}

bool multipleAdapters()
{
#if defined(Q_OS_WIN)
    return hardwareAdapters().size() >= 2;
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    return hybridWithNvidia(hardwareFacts());
#else
    return false;
#endif
}

bool packagedApp()
{
#if defined(Q_OS_WIN)
    UINT32 length = 0;
    return GetCurrentPackageFullName(&length, nullptr) != APPMODEL_ERROR_NO_PACKAGE;
#else
    return false;
#endif
}

bool preferenceSupported()
{
    return multipleAdapters() && !packagedApp();
}

void storePreference(Preference preference)
{
    QSettings().setValue(settingsKey(), preferenceId(preference));
#if defined(Q_OS_WIN)
    writeRegistryPreference(preference);
#endif
}

Preference applyStoredPreference()
{
    const Preference preference = storedPreference();
#if defined(Q_OS_WIN)
    // Auto is never written back: that would delete a choice the user made in Windows Settings
    // for this executable on every launch.
    if (preference != Preference::Auto)
        writeRegistryPreference(preference);
#endif
    return preference;
}

void dropInheritedRenderOffload()
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    if (qEnvironmentVariableIsEmpty(kOffloadMarker))
        return;
    for (const auto &variable : kOffloadVariables)
        qunsetenv(variable.name);
    qunsetenv(kOffloadMarker);
#endif
}

void applyRenderOffload(bool safeMode)
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    OffloadFacts facts = hardwareFacts();
    facts.powerSaving = storedPreference() == Preference::PowerSaving;
    facts.chosenByLauncher = !qEnvironmentVariableIsEmpty("DRI_PRIME");
    for (const auto &variable : kOffloadVariables)
        facts.chosenByLauncher |= !qEnvironmentVariableIsEmpty(variable.name);
    facts.softwareGl = !qEnvironmentVariableIsEmpty(drift::lowspec::kSoftwareGlEnv);
    facts.safeMode = safeMode;
    facts.disabled = !qEnvironmentVariableIsEmpty("DAFIN_NO_GPU_OFFLOAD");
    if (!shouldOffload(facts))
        return;
    for (const auto &variable : kOffloadVariables)
        qputenv(variable.name, variable.value);
    qputenv(kOffloadMarker, "1");
    g_offloadActive = true;
#else
    Q_UNUSED(safeMode);
#endif
}

bool renderOffloadActive()
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    return g_offloadActive;
#else
    return false;
#endif
}

} // namespace drift::gpu
