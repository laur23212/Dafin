#pragma once

// Dafin: one memory budget for the whole app, sized from the hardware it runs on.
//
// Cache sizes, undo depth and how much stays loaded used to be fixed numbers, the same on a
// 4 GB office PC (where they could run the machine out of memory) and on a 128 GB workstation
// (where most of the memory sat unused). They are now derived here from total RAM, the
// graphics card's memory and the user's "Memory use" choice in Settings › Performance. A scale
// of 1.0 gives the sizes Dafin always had, tuned on a 16 GB laptop; 4 GB gets about a quarter,
// 128 GB about eight times as much. Low-spec mode caps the scale at the smallest step.
//
// Separately, a monitor in the app watches free system memory and asks every registered cache
// to trim itself when it runs low (another app, a huge project), before the system swaps or
// kills Dafin.

#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <functional>

namespace drift::resources {

inline constexpr const char *kSettingKey = "performance/memoryUse"; // auto | conservative | maximum
// Tests and support: pretend the machine has this many GB of RAM ("4", "128").
inline constexpr const char *kSimulateRamEnv = "DAFIN_SIMULATE_RAM_GB";

enum class Preference { Auto, Conservative, Maximum };
Preference parsePreference(const QString &value);
QString preferenceName(Preference preference);

struct Hardware
{
    qint64 totalRamBytes = 0;   // 0 = unknown
    int logicalCores = 1;
    QString gpuName;            // the card that draws, as the driver names it
    qint64 gpuMemoryBytes = 0;  // its dedicated memory, 0 = unknown
    bool lowSpec = false;       // low-spec (compatibility) mode is on for this run
    bool ramSimulated = false;
};

struct Budget
{
    double scale = 1.0;   // 1 = the sizes Dafin always had
    int tier = 1;         // 0 small, 1 standard, 2 large, 3 workstation (for the Settings readout)
    qint64 poolBytes = 0; // the share of RAM the caches below add up to, roughly

    qint64 cardFrameCacheBytes = 128ll << 20;    // animated asset card previews
    qint64 lottieFrameCacheBytes = 48ll << 20;   // Lottie card frames
    qint64 titleCardCacheBytes = 24ll << 20;     // title style cards
    qint64 titleFrameCacheBytes = 32ll << 20;    // a hovered title's animation frames
    qint64 timelineTextureBytes = 64ll << 20;    // timeline filmstrip textures
    qint64 clipThumbnailBytes = 48ll << 20;      // timeline clip thumbnails
    qint64 onlineThumbnailBytes = 48ll << 20;    // online library thumbnails
    int stillImageEntries = 32;                  // decoded stills kept by the compositor
    qint64 stillImageBytes = 384ll << 20;        // Dafin: and their bytes (a 4K photo is ~33 MB)
    int undoLimit = 200;
    int keptAssetTabs = 3;                       // assets panel tabs kept built while hidden
    int decoderIdleReleaseMs = 10'000;           // idle decoders are closed after this
};

// Pure: the budget for a machine and a choice. Tested on its own.
Budget budgetFor(const Hardware &hardware, Preference preference);

qint64 totalRamBytes();
qint64 availableRamBytes(); // -1 where the platform does not say. Tests and support:
// DAFIN_SIMULATE_FREE_MB pretends this much is free; DAFIN_SIMULATE_FREE_FILE names a file whose
// number (MB) is read on every call, to change it while running.

// The budget in force. Before configure() runs it is the scale-1 budget.
const Budget &current();
const Hardware &hardware();
Preference preference();
// Probes RAM and cores, keeps `gpuName`/`gpuMemoryBytes`/`lowSpec` as given, and computes the
// budget. Called once at startup and again when the Settings choice changes.
void configure(Hardware hardware, Preference preference);
// Recorded by the startup OpenGL probe, read by configure().
void noteGpu(const QString &name, qint64 memoryBytes);
QString gpuNameNoted();
qint64 gpuMemoryNoted();
// One line for the log and Settings: "16 GB RAM, 16 threads, NVIDIA GeForce RTX 3070 (8 GB) - scale 1.0".
QString describe();

// Power. A laptop on battery slows its processor and graphics card down (and may move work to the
// built-in graphics), so playback prepares fewer frames ahead there. False where the platform
// does not say, or on a desktop. DAFIN_SIMULATE_BATTERY=1 pretends to be on battery.
bool onBattery();
// The read-ahead the playback engine should use for the power state, given the one in force and
// its default; a value the user set themselves is left alone. Pure, for tests.
int readAheadMsForPower(int currentMs, int defaultMs, bool onBattery);

// Memory pressure. Caches register a trim (called on the GUI thread; it must lock what it
// touches); the monitor calls trimAll() when underPressure() says free memory is low.
// Dafin: the returned id removes the handler again (an object that registered `this`).
int addTrimHandler(std::function<void()> handler);
void removeTrimHandler(int id);
int trimAll(); // returns how many handlers ran, then releases freed memory

// Dafin: memory pressure while running. The budget above is sized once from the machine; when
// other programs take memory in the middle of a session, the monitor (main.cpp) records how tight
// it is and caches size themselves by cacheBytes(): half their budget when memory is tight, a
// quarter when it is low (and then trimAll() runs as well). Once memory has been fine for a while
// after a trim, relieveAll() tells what was cut back (the undo depth) that it may grow again.
enum class Pressure { Normal = 0, Tight = 1, Low = 2 };
Pressure pressureFor(qint64 availableBytes, qint64 totalBytes);
void notePressure(Pressure pressure); // the monitor, any thread
Pressure pressure();
qint64 cacheBytes(qint64 budgetBytes); // `budgetBytes` scaled for pressure()
int addReliefHandler(std::function<void()> handler);
void removeReliefHandler(int id);
int relieveAll();
// Windows: commit space left (what allocations draw on; at 0 they fail even with RAM free), and
// whether Windows itself reports low memory. -1 / false elsewhere.
qint64 availableCommitBytes();
bool systemReportsLowMemory();
// Dafin: hands memory the allocator holds but no longer uses back to the system (glibc keeps
// freed blocks in per-thread arenas; Windows' heap keeps committed free blocks). Called when
// something large was just let go (an autosave written, idle decoders released, a memory
// pressure trim). Any thread; at most every 20 s unless `force`. False if nothing ran.
bool releaseFreedMemory(bool force = false);
bool underPressure(qint64 availableBytes, qint64 totalBytes);

// Dafin: one look at memory, for the monitors (the editor's in main.cpp, the export worker's).
// Works out the pressure (free RAM; on Windows also its low-memory signal and the commit space
// left: under 512 MB is low, under 1 GB tight), records it with notePressure(), runs trimAll() when
// it is low (at most every `trimEveryMs`) and relieveAll() once it has been normal for
// `reliefAfterMs` after a trim. Logs each change of level.
struct PressureWatch
{
    qint64 trimEveryMs = 30'000;
    qint64 reliefAfterMs = 60'000;
    // State between calls.
    qint64 lastTrimMs = -1; // on the steady clock; -1 = never
    bool relieved = true;
};
Pressure checkPressure(PressureWatch &watch);

// Dafin: lets other programs go first. Puts the whole process below normal CPU priority (Windows:
// BELOW_NORMAL_PRIORITY_CLASS; Linux: every thread, and so every thread started after, at nice
// 10; macOS: nice 10). With nothing else wanting the CPU the process still gets all of it; when a
// game or another heavy program starts, that program wins and this one slows down. For the export
// worker. Never raises a priority. False if nothing could be changed.
bool lowerProcessPriority();

} // namespace drift::resources
