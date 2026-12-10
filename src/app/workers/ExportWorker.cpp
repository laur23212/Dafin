#include "app/workers/ExportWorker.h"
#include "engine/gpu/GlRuntime.h"
#include "app/workers/WorkerChannel.h"

#include "core/base/LowSpec.h"
#include "core/base/ResourceBudget.h"
#include "core/project/Project.h"
#include "engine/compositor/FrameCompositor.h"
#include "engine/decode/readers/ClipReaderPool.h"
#include "engine/encode/export/Exporter.h"
#include "engine/encode/export/SegmentedExport.h"
#include "engine/encode/proxies/ReverseProxyCache.h"
#include "engine/packages/assets/EmojiCatalog.h"
#include "engine/packages/assets/FontCatalog.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSettings>

#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

#if defined(__GLIBC__)
#include <malloc.h> // mallopt
#endif

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace drift::worker {

namespace {

// Dafin: the editor's memory watch, for this process. Its main thread is inside the export the
// whole time (no event loop runs), so the watch is a thread of its own: every 4 s it records how
// tight memory is, so the decoders' caches shrink (resources::cacheBytes), and when it is low it
// empties what can be emptied from any thread.
class MemoryWatch
{
public:
    MemoryWatch()
    {
        m_trimIds.append(drift::resources::addTrimHandler([] { FrameCompositor::clearStillImageCache(); }));
        m_trimIds.append(drift::resources::addTrimHandler([] { drift::gl::runtime().trimForMemoryPressure(); }));
        m_trimIds.append(drift::resources::addTrimHandler([] {
            // Dafin: the decoders of clips the export has passed close too; the ones it is reading
            // stay (ClipReaderPool::releaseInactive).
            ClipReaderPool::instance().releaseInactive();
            ClipReaderPool::instance().trimCaches();
        }));
        m_thread = std::thread([this] {
            drift::resources::PressureWatch watch;
            std::unique_lock lock(m_mutex);
            while (!m_stop) {
                lock.unlock();
                drift::resources::checkPressure(watch);
                lock.lock();
                m_wake.wait_for(lock, std::chrono::seconds(4), [this] { return m_stop; });
            }
        });
    }
    ~MemoryWatch()
    {
        {
            std::lock_guard lock(m_mutex);
            m_stop = true;
        }
        m_wake.notify_all();
        m_thread.join();
        for (int id : std::as_const(m_trimIds))
            drift::resources::removeTrimHandler(id);
    }

private:
    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_stop = false;
    std::thread m_thread;
    QList<int> m_trimIds;
};

} // namespace

int runExportWorker(int argc, char *argv[])
{
#if defined(__GLIBC__)
    // Dafin: glibc gives threads their own memory arenas (up to 8 per core) and keeps each one at
    // its high-water mark. Every source file an export reaches opens a decoder with its own
    // threads, so the worker grew with the number of different files (measured: +450 MB over a
    // 280 s export of six 1080p files, flat with one file). Four arenas keep it flat at no measured
    // cost in speed. Before any thread starts; MALLOC_ARENA_MAX set by hand still wins.
    if (qEnvironmentVariableIsEmpty("MALLOC_ARENA_MAX"))
        mallopt(M_ARENA_MAX, 4);
#endif
#ifdef Q_OS_WIN
    // A crash here must end the process, not wait on Windows' "stopped working" box: the editor
    // is watching and reports it.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
    QString jobPath;
    for (int i = 1; i + 1 < argc; ++i) {
        if (qstrcmp(argv[i], "--export-worker") == 0)
            jobPath = QString::fromLocal8Bit(argv[i + 1]);
    }

    // Same names as the editor, so settings, the add-on registry and caches are the same folders.
    QCoreApplication::setApplicationName(QStringLiteral("Dafin"));
    QCoreApplication::setOrganizationName(QStringLiteral("Dafin"));
    // QApplication as in HeadlessApp: the compositor needs a GL context on an offscreen surface,
    // and no window is ever opened.
    QApplication app(argc, argv);

    // Dafin: other programs go first. Below normal priority the export still gets the whole CPU
    // when nothing else wants it; when a game or another heavy program starts, that program wins
    // and the export slows down instead of making it stutter. DAFIN_EXPORT_NORMAL_PRIORITY=1 keeps
    // the normal priority (benchmarks).
    if (qEnvironmentVariableIntValue("DAFIN_EXPORT_NORMAL_PRIORITY") == 0
        && drift::resources::lowerProcessPriority())
        qInfo("Export worker: running below normal priority");

    // The editor's memory budget, sized to this machine, so the decoders' caches are the same
    // size here, and shrink the same way when other programs take memory.
    {
        drift::resources::Hardware hardware;
        hardware.lowSpec = drift::lowspec::active();
        drift::resources::configure(hardware, drift::resources::parsePreference(
                                                  QSettings().value(QLatin1String(drift::resources::kSettingKey)).toString()));
    }
    MemoryWatch memoryWatch;

    WorkerChannel channel;
    if (jobPath.isEmpty()) {
        channel.error(QStringLiteral("No export job was given"));
        return 2;
    }

    QFile file(jobPath);
    if (!file.open(QIODevice::ReadOnly)) {
        channel.error(QStringLiteral("Could not read the export job: %1").arg(file.errorString()));
        return 2;
    }
    const QJsonObject job = QJsonDocument::fromJson(file.readAll()).object();
    file.close();

    QString error;
    const drift::Project project =
        drift::Project::fromJson(job.value(QStringLiteral("project")).toObject(), &error);
    if (!error.isEmpty()) {
        channel.error(QStringLiteral("Could not read the project for export: %1").arg(error));
        return 2;
    }
    const ExportSettings settings =
        Exporter::settingsFromMap(job.value(QStringLiteral("settings")).toObject().toVariantMap());
    const QString outputPath = job.value(QStringLiteral("output")).toString();
    if (outputPath.isEmpty()) {
        channel.error(QStringLiteral("The export job has no output file"));
        return 2;
    }

    // What the editor loads at startup that rendering reads: text and caption faces, emoji, and
    // the reverse-clip proxies already built. Nothing is swept here; that is the editor's job.
    reloadFontCatalog();
    reloadUserFonts();
    reloadEmojiCatalog();
    drift::ReverseProxyCache::instance().load();

    bool working = false;
    bool finishing = false;
    const auto onProgress = [&](double fraction) {
        if (!working) {
            working = true;
            channel.setPhase(WorkerChannel::Phase::Working);
        }
        // The muxer closing the file reports no progress; that is not a hang.
        if (!finishing && fraction >= 0.999) {
            finishing = true;
            channel.setPhase(WorkerChannel::Phase::Finishing);
        }
        channel.progress(fraction);
        return !channel.cancelled();
    };

    // Dafin: a long export renders in resumable segments (SegmentedExport.h). The editor rewrites
    // the job with "resume" before the watchdog restarts a worker that crashed or hung, so the
    // restart continues after the last finished segment.
    bool ok = false;
    const QJsonObject segmented = job.value(QStringLiteral("segmented")).toObject();
    if (!segmented.isEmpty()) {
        SegmentedExport::Options options;
        options.settingsMap = job.value(QStringLiteral("settings")).toObject().toVariantMap();
        options.outputUrl = segmented.value(QStringLiteral("outputUrl")).toString();
        options.jobsRoot = segmented.value(QStringLiteral("jobsRoot")).toString();
        options.resume = segmented.value(QStringLiteral("resume")).toBool();
        options.startOverIfUnresumable = segmented.value(QStringLiteral("startOverIfUnresumable")).toBool();
        options.segmentSeconds = segmented.value(QStringLiteral("segmentSeconds")).toDouble(options.segmentSeconds);
        options.minDurationSeconds =
            segmented.value(QStringLiteral("minDurationSeconds")).toDouble(options.minDurationSeconds);
        ok = SegmentedExport::run(project, settings, outputPath, options, &error, onProgress);
    } else {
        ok = Exporter::run(project, settings, outputPath, &error, onProgress);
    }
    if (channel.cancelled())
        return 1; // the editor asked for it and already knows
    if (!ok) {
        channel.error(error.isEmpty() ? QStringLiteral("Export failed") : error);
        return 1;
    }
    channel.done();
    std::fflush(stdout);
    return 0;
}

} // namespace drift::worker
