#include "core/base/ResourceBudget.h"

#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <vector>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX // windows.h's min/max macros would break std::min and std::clamp below
#endif
#include <windows.h>
#include <malloc.h> // _heapmin
#elif defined(Q_OS_MACOS)
#include <cerrno>
#include <malloc/malloc.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#elif defined(Q_OS_UNIX)
#include <cerrno>
#include <sys/resource.h>
#include <unistd.h>
#if defined(__GLIBC__)
#include <malloc.h> // malloc_trim
#endif
#endif

#include <atomic>
#include <chrono>

namespace drift::resources {

namespace {

constexpr qint64 kMiB = 1ll << 20;
constexpr qint64 kGiB = 1ll << 30;
// The machine the old fixed sizes were tuned on: 16 GB, Automatic.
constexpr double kReferencePoolBytes = 16.0 * kGiB * 0.12;

QMutex g_mutex;
Budget g_budget;
Hardware g_hardware;
Preference g_preference = Preference::Auto;
QString g_gpuName;
qint64 g_gpuMemory = 0;
// Function-local: caches in other files register at static-initialisation time.
QMutex &trimMutex()
{
    static QMutex mutex;
    return mutex;
}
struct Handler
{
    int id = 0;
    std::function<void()> run;
};
std::vector<Handler> &trimHandlers()
{
    static std::vector<Handler> handlers;
    return handlers;
}
std::vector<Handler> &reliefHandlers()
{
    static std::vector<Handler> handlers;
    return handlers;
}
int nextHandlerId()
{
    static int id = 0;
    return ++id; // under trimMutex
}
std::atomic<int> g_pressure{0};

int addHandler(std::vector<Handler> &list, std::function<void()> handler)
{
    QMutexLocker lock(&trimMutex());
    const int id = nextHandlerId();
    list.push_back({id, std::move(handler)});
    return id;
}
void removeHandler(std::vector<Handler> &list, int id)
{
    QMutexLocker lock(&trimMutex());
    list.erase(std::remove_if(list.begin(), list.end(), [id](const Handler &h) { return h.id == id; }), list.end());
}
int runHandlers(const std::vector<Handler> &list)
{
    std::vector<Handler> copy;
    {
        QMutexLocker lock(&trimMutex());
        copy = list;
    }
    for (const Handler &handler : copy)
        handler.run();
    return int(copy.size());
}

qint64 scaled(qint64 base, double scale, qint64 floorBytes, qint64 ceilingBytes)
{
    return std::clamp<qint64>(qint64(double(base) * scale), floorBytes, ceilingBytes);
}

} // namespace

Preference parsePreference(const QString &value)
{
    if (value == QLatin1String("conservative"))
        return Preference::Conservative;
    if (value == QLatin1String("maximum"))
        return Preference::Maximum;
    return Preference::Auto;
}

QString preferenceName(Preference preference)
{
    switch (preference) {
    case Preference::Conservative: return QStringLiteral("conservative");
    case Preference::Maximum: return QStringLiteral("maximum");
    case Preference::Auto: break;
    }
    return QStringLiteral("auto");
}

Budget budgetFor(const Hardware &hardware, Preference preference)
{
    Budget b;
    const double share = preference == Preference::Conservative ? 0.06
                         : preference == Preference::Maximum   ? 0.25
                                                               : 0.12;
    double scale = 1.0;
    if (hardware.totalRamBytes > 0) {
        b.poolBytes = qint64(double(hardware.totalRamBytes) * share);
        scale = double(hardware.totalRamBytes) * share / kReferencePoolBytes; // unrounded: 16 GB is exactly 1
    } else {
        b.poolBytes = qint64(kReferencePoolBytes);
    }
    scale = std::clamp(scale, 0.25, 16.0);
    if (hardware.lowSpec)
        scale = std::min(scale, 0.25);
    b.scale = scale;
    b.tier = scale < 0.5 ? 0 : scale < 1.5 ? 1 : scale < 4.0 ? 2 : 3;

    b.cardFrameCacheBytes = scaled(128 * kMiB, scale, 24 * kMiB, 4 * kGiB);
    b.lottieFrameCacheBytes = scaled(48 * kMiB, scale, 12 * kMiB, 1 * kGiB);
    b.titleCardCacheBytes = scaled(24 * kMiB, scale, 8 * kMiB, 512 * kMiB);
    b.titleFrameCacheBytes = scaled(32 * kMiB, scale, 8 * kMiB, 1 * kGiB);
    // Textures live in video memory: never more than an eighth of the card's.
    qint64 textureCeiling = 2 * kGiB;
    if (hardware.gpuMemoryBytes > 0)
        textureCeiling = std::max<qint64>(24 * kMiB, hardware.gpuMemoryBytes / 8);
    b.timelineTextureBytes = scaled(64 * kMiB, scale, 24 * kMiB, textureCeiling);
    b.clipThumbnailBytes = scaled(48 * kMiB, scale, 16 * kMiB, 2 * kGiB);
    b.onlineThumbnailBytes = scaled(48 * kMiB, scale, 12 * kMiB, 1 * kGiB);
    b.stillImageEntries = std::clamp(int(std::lround(32 * scale)), 8, 512);
    // Dafin: the count alone let 32 photos at 4K hold ~1 GB (8 of them ~265 MB on a 4 GB PC).
    b.stillImageBytes = scaled(384 * kMiB, scale, 128 * kMiB, 4 * kGiB);
    // Undo steps share what they did not change, so depth is cheap; still, less on small machines.
    b.undoLimit = int(std::lround(200 * std::clamp(scale, 0.5, 5.0)));
    b.keptAssetTabs = hardware.lowSpec ? 1 : scale < 0.75 ? 2 : scale < 3.0 ? 3 : 5;
    b.decoderIdleReleaseMs = scale < 0.5 ? 5'000 : scale < 2.0 ? 10'000 : 30'000;
    return b;
}

qint64 totalRamBytes()
{
    const QByteArray simulated = qgetenv(kSimulateRamEnv);
    if (!simulated.isEmpty()) {
        const double gb = simulated.toDouble();
        if (gb > 0)
            return qint64(gb * double(kGiB));
    }
#if defined(Q_OS_WIN)
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status))
        return qint64(status.ullTotalPhys);
#elif defined(Q_OS_MACOS)
    int64_t bytes = 0;
    size_t size = sizeof(bytes);
    if (sysctlbyname("hw.memsize", &bytes, &size, nullptr, 0) == 0)
        return bytes;
#elif defined(Q_OS_UNIX)
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long pageSize = sysconf(_SC_PAGE_SIZE);
    if (pages > 0 && pageSize > 0)
        return qint64(pages) * pageSize;
#endif
    return 0;
}

qint64 availableRamBytes()
{
    // Tests and support: DAFIN_SIMULATE_FREE_MB pretends this much memory is free.
    const QByteArray simulated = qgetenv("DAFIN_SIMULATE_FREE_MB");
    if (!simulated.isEmpty())
        return simulated.toLongLong() * kMiB;
    const QString simulatedFile = qEnvironmentVariable("DAFIN_SIMULATE_FREE_FILE");
    if (!simulatedFile.isEmpty()) {
        QFile file(simulatedFile);
        bool ok = false;
        const qint64 mb = file.open(QIODevice::ReadOnly) ? file.readAll().trimmed().toLongLong(&ok) : 0;
        if (ok)
            return mb * kMiB;
    }
#if defined(Q_OS_WIN)
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status))
        return qint64(status.ullAvailPhys);
#elif defined(Q_OS_LINUX) || defined(Q_OS_ANDROID)
    QFile meminfo(QStringLiteral("/proc/meminfo"));
    if (meminfo.open(QIODevice::ReadOnly)) {
        const QByteArray text = meminfo.readAll();
        const int at = text.indexOf("MemAvailable:");
        if (at >= 0) {
            const int end = text.indexOf('\n', at);
            const QByteArray kb = text.mid(at + 13, end - at - 13).trimmed().split(' ').value(0);
            bool ok = false;
            const qint64 value = kb.toLongLong(&ok);
            if (ok)
                return value * 1024;
        }
    }
#endif
    return -1;
}

const Budget &current()
{
    return g_budget; // written only by configure(), on the GUI thread, before and between uses
}

const Hardware &hardware()
{
    return g_hardware;
}

Preference preference()
{
    return g_preference;
}

void noteGpu(const QString &name, qint64 memoryBytes)
{
    QMutexLocker lock(&g_mutex);
    g_gpuName = name;
    g_gpuMemory = memoryBytes;
}

QString gpuNameNoted()
{
    QMutexLocker lock(&g_mutex);
    return g_gpuName;
}

qint64 gpuMemoryNoted()
{
    QMutexLocker lock(&g_mutex);
    return g_gpuMemory;
}

void configure(Hardware hardware, Preference preference)
{
    hardware.totalRamBytes = totalRamBytes();
    hardware.ramSimulated = !qEnvironmentVariableIsEmpty(kSimulateRamEnv);
    hardware.logicalCores = std::max(1, QThread::idealThreadCount());
    if (hardware.gpuName.isEmpty())
        hardware.gpuName = gpuNameNoted();
    if (hardware.gpuMemoryBytes <= 0)
        hardware.gpuMemoryBytes = gpuMemoryNoted();
    g_hardware = hardware;
    g_preference = preference;
    g_budget = budgetFor(hardware, preference);
}

QString describe()
{
    const Hardware &hw = g_hardware;
    const Budget &b = g_budget;
    QString gpu = hw.gpuName.isEmpty() ? QStringLiteral("graphics card unknown") : hw.gpuName;
    if (hw.gpuMemoryBytes > 0)
        gpu += QStringLiteral(" (%1 GB)").arg(double(hw.gpuMemoryBytes) / double(kGiB), 0, 'f', 1);
    return QStringLiteral("%1 GB RAM%2, %3 threads, %4%9 - memory use %5, scale %6, caches ~%7 MB, undo %8 steps")
        .arg(double(hw.totalRamBytes) / double(kGiB), 0, 'f', 1)
        .arg(hw.ramSimulated ? QStringLiteral(" (simulated)") : QString())
        .arg(hw.logicalCores)
        .arg(gpu, preferenceName(g_preference))
        .arg(b.scale, 0, 'f', 2)
        .arg((b.cardFrameCacheBytes + b.lottieFrameCacheBytes + b.titleCardCacheBytes + b.titleFrameCacheBytes
              + b.timelineTextureBytes + b.clipThumbnailBytes + b.onlineThumbnailBytes) / kMiB)
        .arg(b.undoLimit)
        .arg(onBattery() ? QStringLiteral(", on battery") : QString());
}

int addTrimHandler(std::function<void()> handler)
{
    return addHandler(trimHandlers(), std::move(handler));
}

void removeTrimHandler(int id)
{
    removeHandler(trimHandlers(), id);
}

int trimAll()
{
    const int count = runHandlers(trimHandlers());
    releaseFreedMemory(true);
    return count;
}

int addReliefHandler(std::function<void()> handler)
{
    return addHandler(reliefHandlers(), std::move(handler));
}

void removeReliefHandler(int id)
{
    removeHandler(reliefHandlers(), id);
}

int relieveAll()
{
    return runHandlers(reliefHandlers());
}

Pressure pressureFor(qint64 availableBytes, qint64 totalBytes)
{
    if (underPressure(availableBytes, totalBytes))
        return Pressure::Low;
    if (availableBytes >= 0 && totalBytes > 0 && underPressure(availableBytes / 2, totalBytes))
        return Pressure::Tight;
    return Pressure::Normal;
}

void notePressure(Pressure p)
{
    g_pressure.store(int(p), std::memory_order_relaxed);
}

Pressure pressure()
{
    return Pressure(g_pressure.load(std::memory_order_relaxed));
}

qint64 cacheBytes(qint64 budgetBytes)
{
    switch (pressure()) {
    case Pressure::Low:
        return budgetBytes / 4;
    case Pressure::Tight:
        return budgetBytes / 2;
    case Pressure::Normal:
        break;
    }
    return budgetBytes;
}

qint64 availableCommitBytes()
{
#if defined(Q_OS_WIN)
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status))
        return qint64(status.ullAvailPageFile); // the commit limit left, despite the name
#endif
    return -1;
}

bool systemReportsLowMemory()
{
#if defined(Q_OS_WIN)
    static HANDLE notification = CreateMemoryResourceNotification(LowMemoryResourceNotification);
    BOOL low = FALSE;
    return notification && QueryMemoryResourceNotification(notification, &low) && low;
#else
    return false;
#endif
}

bool releaseFreedMemory(bool force)
{
    // At most every 20 s unless forced: a trim walks the allocator's free lists, and the callers
    // (an autosave finishing, a decoder sweep) can come close together.
    static std::atomic<qint64> last{0};
    const qint64 now = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::now().time_since_epoch())
                           .count();
    qint64 previous = last.load(std::memory_order_relaxed);
    if (!force && previous != 0 && now - previous < 20'000)
        return false;
    if (!last.compare_exchange_strong(previous, now))
        return false; // another thread is releasing right now
#if defined(Q_OS_WIN)
    // The CRT heap is the process heap: coalesce its free blocks and decommit the large ones.
    HeapCompact(GetProcessHeap(), 0);
    _heapmin();
    return true;
#elif defined(Q_OS_MACOS)
    malloc_zone_pressure_relief(nullptr, 0);
    return true;
#elif defined(__GLIBC__)
    // glibc keeps freed blocks in per-thread arenas and returns only the top of the main one by
    // itself; decoder threads and autosave workers leave hundreds of megabytes there.
    malloc_trim(0);
    return true;
#else
    return false;
#endif
}

bool onBattery()
{
    if (!qEnvironmentVariableIsEmpty("DAFIN_SIMULATE_BATTERY"))
        return qEnvironmentVariableIntValue("DAFIN_SIMULATE_BATTERY") != 0;
#if defined(Q_OS_WIN)
    SYSTEM_POWER_STATUS status;
    if (GetSystemPowerStatus(&status))
        return status.ACLineStatus == 0; // 0 offline, 1 online, 255 unknown
#elif defined(Q_OS_LINUX)
    // A battery present and no mains supply online.
    const QDir supplies(QStringLiteral("/sys/class/power_supply"));
    bool battery = false;
    bool mainsOnline = false;
    for (const QString &name : supplies.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile type(supplies.filePath(name + QStringLiteral("/type")));
        if (!type.open(QIODevice::ReadOnly))
            continue;
        const QByteArray kind = type.readAll().trimmed();
        if (kind == "Battery") {
            battery = true;
        } else if (kind == "Mains") {
            QFile online(supplies.filePath(name + QStringLiteral("/online")));
            if (online.open(QIODevice::ReadOnly) && online.readAll().trimmed() == "1")
                mainsOnline = true;
        }
    }
    return battery && !mainsOnline;
#endif
    return false;
}

int readAheadMsForPower(int currentMs, int defaultMs, bool battery)
{
    const int batteryMs = defaultMs / 2;
    if (battery && currentMs == defaultMs)
        return batteryMs;
    if (!battery && currentMs == batteryMs)
        return defaultMs;
    return currentMs; // the user's own value, or already right
}

bool underPressure(qint64 availableBytes, qint64 totalBytes)
{
    if (availableBytes < 0 || totalBytes <= 0)
        return false;
    return availableBytes < std::max<qint64>(400 * kMiB, totalBytes / 16);
}

Pressure checkPressure(PressureWatch &watch)
{
    const qint64 available = availableRamBytes();
    const qint64 total = totalRamBytes();
    // Other programs can take memory in the middle of a session: tight halves every cache, low
    // quarters them and trims. On Windows, Windows' own low-memory signal and the commit space
    // left (allocations fail when it runs out, whatever RAM is free) count too.
    Pressure level = pressureFor(available, total);
    const qint64 commit = availableCommitBytes();
    if (systemReportsLowMemory() || (commit >= 0 && commit < 512 * kMiB))
        level = Pressure::Low;
    else if (level == Pressure::Normal && commit >= 0 && commit < kGiB)
        level = Pressure::Tight;
    if (level != pressure())
        qWarning("Memory pressure: %s (%lld MB free)",
                 level == Pressure::Low     ? "low"
                 : level == Pressure::Tight ? "tight"
                                            : "normal",
                 available / kMiB);
    notePressure(level);

    const qint64 now = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::now().time_since_epoch())
                           .count();
    const qint64 sinceTrim = watch.lastTrimMs < 0 ? -1 : now - watch.lastTrimMs;
    if (level != Pressure::Low) {
        // A while without pressure after a trim: what was cut back may grow again.
        if (!watch.relieved && level == Pressure::Normal && sinceTrim >= watch.reliefAfterMs) {
            watch.relieved = true;
            relieveAll();
        }
        return level;
    }
    if (sinceTrim >= 0 && sinceTrim < watch.trimEveryMs)
        return level;
    watch.lastTrimMs = now;
    watch.relieved = false;
    const int trimmed = trimAll();
    qWarning("Memory is low (%lld MB free): %d caches emptied", available / kMiB, trimmed);
    return level;
}

bool lowerProcessPriority()
{
#if defined(Q_OS_WIN)
    const DWORD current = GetPriorityClass(GetCurrentProcess());
    if (current == IDLE_PRIORITY_CLASS || current == BELOW_NORMAL_PRIORITY_CLASS)
        return false;
    return SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS) != 0;
#elif defined(Q_OS_LINUX)
    // Linux keeps a nice value per thread, and a new thread starts with its creator's: every
    // thread that exists now is lowered, and all later ones follow.
    constexpr int kNice = 10;
    bool changed = false;
    const QDir tasks(QStringLiteral("/proc/self/task"));
    for (const QString &name : tasks.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false;
        const int tid = name.toInt(&ok);
        if (!ok)
            continue;
        errno = 0;
        const int now = getpriority(PRIO_PROCESS, id_t(tid));
        if (errno != 0 || now >= kNice)
            continue;
        changed = setpriority(PRIO_PROCESS, id_t(tid), kNice) == 0 || changed;
    }
    return changed;
#elif defined(Q_OS_UNIX)
    constexpr int kNice = 10;
    errno = 0;
    const int now = getpriority(PRIO_PROCESS, 0);
    if (errno != 0 || now >= kNice)
        return false;
    return setpriority(PRIO_PROCESS, 0, kNice) == 0;
#else
    return false;
#endif
}

} // namespace drift::resources
