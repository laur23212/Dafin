#include "app/editor/ProjectFileController.h"
#include "app/editor/ProjectSafety.h"
#include "core/base/CacheRetention.h"
#include "core/base/CacheRoot.h"
#include "core/base/ResourceBudget.h"
#include <optional>
#include <QLocale>
#include "app/editor/ProjectScanner.h"
#include "app/online/library/SessionFiles.h"
#include "engine/encode/export/SegmentedExport.h"
#include "app/bin/MediaBinController.h"
#include "app/editor/PreferencesController.h"
#include "app/editor/sessions/MaskingController.h"

#include "app/editor/AppController.h"

#include "app/bin/AssetLibrary.h"
#include "app/platform/RunningInstances.h"
#include "core/project/sources/GltfPackage.h"
#include "core/interchange/EdlReader.h"
#include "core/project/media/ImageSequence.h"
#include "core/interchange/KdenliveReader.h"
#include "core/interchange/premiere/MogrtReader.h"
#include "core/interchange/OtioReader.h"
#include "core/interchange/premiere/PrprojReader.h"
#include "core/interchange/ResolveReader.h"
#include "core/interchange/ImportPipeline.h"
#include "core/interchange/ImportedTimelineProject.h"
#include "core/interchange/filmora/FilmoraProjectParser.h"
#include "core/interchange/premiere/PremiereProjectParser.h"
#include "engine/decode/probe/MediaProbe.h"
#include "engine/addons/AddonRegistry.h"
#include "engine/platform/AndroidUri.h"
#include "engine/encode/writers/AudioFileWriter.h"
#include "engine/packages/effects/EffectCatalog.h"
#include "engine/encode/export/Exporter.h"
#include "engine/project/ProjectDependencies.h"
#include "engine/project/ZipProject.h"
#include "engine/face/tracking/FaceTrack.h"
#include "engine/encode/writers/MatteWriter.h"
#include "engine/encode/MediaEditor.h"
#include "engine/compositor/FrameCompositor.h"
#include "engine/packages/transitions/TransitionCatalog.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QCryptographicHash>
#include <QDir>
#include <QImage>
#include <QImageReader>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QJsonObject>
#include <QJsonValue>
#include <QPointer>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <utility>
#include <QUuid>
#include <QtConcurrent>

#include <algorithm>
#include <functional>

// Shared with export and asset replace, which stay in AppController.cpp.
QString writeTargetPath(const QUrl &url, const QString &suffix = {});
QString readTargetPath(const QUrl &url);
bool writeTargetIsDisposable(const QUrl &url);
bool commitWriteTarget(const QString &staged, const QUrl &url,
                       const std::function<bool(qint64, qint64)> &progress, QString *error);
void discardWriteTarget(const QString &staged, const QUrl &url, bool deleteDestination = false);
QString projectLocation(const QUrl &url);
QString projectNameForUrl(const QUrl &url);
bool projectLocationExists(const QString &path);
#ifdef Q_OS_ANDROID
QString materializeContentUrl(const QUrl &url);
#endif

namespace {
// Dafin: the last two projects that used the cache (core/base/CacheRetention.h).
const QString kCacheHistoryKey = QStringLiteral("storage/recentCacheUse");


// Dafin: a project file is a .drift bundle or a ZIP project (engine/project/ZipProject.h); both
// give the same manifest.
std::optional<drift::bundle::BundleInfo> readProjectManifest(const QString &path, QString *error)
{
    if (drift::zipproject::isZipFile(path))
        return drift::zipproject::readManifest(path, error);
    return drift::bundle::readManifest(path, error);
}

// Whether a project bundle on disk still reads: its header and manifest are intact.
bool isOpenableProject(const QString &path)
{
    QString error;
    return readProjectManifest(path, &error).has_value();
}

} // namespace

namespace {
// The controller whose references guard the session downloads folder. Several can exist (tests,
// a reopened copy); the newest one answers, and only its own destruction removes the check.
ProjectFileController *g_keepCheckOwner = nullptr;

void installSessionKeepCheck(ProjectFileController *owner, ProjectFileController *leaving = nullptr)
{
    namespace session = dafin::assets::session;
    if (!owner) {
        if (leaving && g_keepCheckOwner == leaving) {
            g_keepCheckOwner = nullptr;
            session::setKeepCheck({});
        }
        return;
    }
    g_keepCheckOwner = owner;
    QPointer<ProjectFileController> guard(owner);
    session::setKeepCheck([guard](const QStringList &candidates) {
        session::KeepDecision out;
        if (!guard) {
            out.reason = QStringLiteral("the project is already closed");
            return out;
        }
        const drift::refs::KeepDecision decided =
            drift::refs::decideKeep(candidates, guard->downloadReferences(candidates, session::isClosing()));
        out.complete = decided.complete;
        out.reason = decided.reason;
        out.keep = decided.keep;
        out.why = decided.why;
        return out;
    });
    // Folders left by earlier runs were skipped by the startup sweep while no check existed.
    if (!QStandardPaths::isTestModeEnabled())
        QTimer::singleShot(0, owner, [] { session::sweepStale(); });
}
} // namespace

ProjectFileController::ProjectFileController(AppController *app, QObject *parent)
    : QObject(parent)
    , m_app(app)
{
    // Dafin: the start screen's project finder. Recents are read by it too (length, and a
    // picture for those Dafin has no thumbnail of), so a new reading refreshes them.
    m_scanner = new ProjectScanner(this);
    const auto syncRecentsToScanner = [this] {
        m_scanner->setExtraFiles(QSettings().value(QStringLiteral("recentProjects")).toStringList());
    };
    syncRecentsToScanner();
    connect(this, &ProjectFileController::recentProjectsChanged, this, syncRecentsToScanner);
    connect(m_scanner, &ProjectScanner::infoChanged, this, &ProjectFileController::recentProjectsChanged);

    // Periodically snapshot unsaved work to a recovery file so a crash doesn't
    // lose progress. A confirmed close (Save or Don't Save) clears dirty first,
    // so aboutToQuit only writes this when quit was interrupted (SIGTERM, kill).
    // The file is also removed when the user saves, loads another project,
    // starts fresh, or discards recovery.
    m_autosaveTimer = new QTimer(this);
    connect(m_autosaveTimer, &QTimer::timeout, this, [this] {
        if (!m_dirty)
            return;
        // Dafin: not while the picture is playing, scrubbed or an export is rendering — the
        // snapshot's GUI-thread part (session state, undo history) is small but is a frame lost
        // for nothing. The next tick takes it.
        if (m_app->m_playing || m_app->m_scrubbing || m_app->m_exportInProgress)
            return;
        // Dafin: nothing edited since the snapshot on disk was taken.
        if (m_recoveryCurrent && m_recoveryDirtyRevision == m_dirtyRevision)
            return;
        writeRecoveryFile();
    });
    m_autosaveTimer->start(kAutosaveIntervalMs);
    // Dafin: once the crash snapshot has been answered, open the document the shell launched us with.
    connect(this, &ProjectFileController::recoveryChanged, this, [this] {
        if (m_recoveryAvailable || !m_startupProjectAfterRecovery.isValid())
            return;
        const QUrl url = std::exchange(m_startupProjectAfterRecovery, QUrl());
        // After the restore / new-session load has finished its own bookkeeping.
        QTimer::singleShot(0, this, [this, url] { emit m_app->externalProjectOpenRequested(url); });
    });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        // Remember the open project so opt-in reopen can load a clean .drift next launch.
        if (!m_isolatedSession)
            QSettings().setValue(QStringLiteral("lastSessionPath"), m_currentProjectPath);
        // A save already writing is let finish; one still waiting its turn is dropped.
        m_queuedSaves.clear();
        m_saveWrite.waitForFinished();
        if (m_dirty) {
            writeRecoveryFile(true);
        } else {
            m_recoveryWrite.waitForFinished();
            // Dafin: a clean exit leaves no recovery file behind — unless one is still waiting for
            // the user's Restore / Discard answer, which quitting does not give.
            if (!m_recoveryAvailable)
                deleteRecoveryFile();
        }
        // Dafin: temporary files the last two projects did not use are deleted on the way out.
        retireDocumentCache();
        sweepRetiredCache();
    });

    // Dafin: the downloads folder is only cleaned of files no project still uses (SessionFiles).
    installSessionKeepCheck(this);
}

ProjectFileController::~ProjectFileController()
{
    installSessionKeepCheck(nullptr, this);
    // A Filmora import still reading: stop it and wait, so its queued hand-back never lands on a
    // deleted object.
    if (m_importCancel)
        m_importCancel->cancel();
    m_importFuture.waitForFinished();
    m_queuedSaves.clear();
    m_saveWrite.waitForFinished();
}

void ProjectFileController::setAutosaveIntervalSeconds(int seconds)
{
    if (seconds <= 0) {
        m_autosaveTimer->stop();
        return;
    }
    m_autosaveTimer->start(seconds * 1000);
}

namespace {
// The recovery file as JSON text: zstd since the history moved into it, plain JSON before. Empty
// on any failure.
QByteArray readRecoveryJson(const QString &path, QString *error = nullptr)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QByteArray data = file.readAll();
    if (!drift::bundle::isCompressedText(data))
        return data;
    QString localError;
    QByteArray json;
    if (!drift::bundle::decompressText(data, &json, error ? error : &localError))
        return {};
    return json;
}

// Every string in a project document, without deserializing it. Used to work out what the
// recovery snapshot still points at: collecting all strings rather than the path-shaped ones
// deliberately errs wide, because every entry here only spares a file from being swept.
void collectJsonStrings(const QJsonValue &value, QSet<QString> *out)
{
    if (value.isString()) {
        out->insert(value.toString());
    } else if (value.isArray()) {
        const QJsonArray array = value.toArray();
        for (const QJsonValue &item : array)
            collectJsonStrings(item, out);
    } else if (value.isObject()) {
        const QJsonObject object = value.toObject();
        for (auto it = object.constBegin(); it != object.constEnd(); ++it)
            collectJsonStrings(it.value(), out);
    }
}

// Dafin: the recovery snapshot's sidecar (<recovery>.meta): its __recovery block, its id and every
// string in it, written with it. Start-up needs only these, and used to decompress and parse the
// whole snapshot for them, twice (detectRecoveryFile, sweepExtractionDirs): with a big project
// and its undo history that was hundreds of MB and seconds before the window showed. Valid only
// while its recorded size matches the snapshot's; otherwise callers read the snapshot itself.
QString recoverySidecarPath(const QString &recoveryPath)
{
    return recoveryPath + QStringLiteral(".meta");
}

QJsonObject recoverySidecarFor(const QJsonObject &root, qint64 packedSize, const QSet<QString> &strings)
{
    QJsonArray list;
    for (const QString &string : std::as_const(strings))
        list.append(string);
    return QJsonObject{{QStringLiteral("size"), double(packedSize)},
                       {QStringLiteral("meta"), root.value(QStringLiteral("__recovery"))},
                       {QStringLiteral("id"), root.value(QStringLiteral("id"))},
                       {QStringLiteral("strings"), list}};
}

std::optional<QJsonObject> readRecoverySidecar(const QString &recoveryPath)
{
    QFile file(recoverySidecarPath(recoveryPath));
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QJsonObject sidecar = QJsonDocument::fromJson(file.readAll()).object();
    if (sidecar.isEmpty() || qint64(sidecar.value(QStringLiteral("size")).toDouble(-1)) != QFileInfo(recoveryPath).size())
        return std::nullopt;
    return sidecar;
}

// Every string in the recovery snapshot, from the sidecar when it is current.
void collectRecoveryStrings(const QString &recoveryPath, QSet<QString> *out, QString *id = nullptr)
{
    if (const std::optional<QJsonObject> sidecar = readRecoverySidecar(recoveryPath)) {
        for (const QJsonValue &string : sidecar->value(QStringLiteral("strings")).toArray())
            out->insert(string.toString());
        if (id)
            *id = sidecar->value(QStringLiteral("id")).toString();
        return;
    }
    const QJsonObject recovery = QJsonDocument::fromJson(readRecoveryJson(recoveryPath)).object();
    collectJsonStrings(recovery, out);
    if (id)
        *id = recovery.value(QStringLiteral("id")).toString();
}
} // namespace

// Every packaged project ever opened leaves its media unpacked under <AppData>/projects/<id>. Drop
// the ones no project in the recents list can still be pointing at, old stabilized renders nothing
// points at, and on Android the derived artifacts nothing points at either.
void ProjectFileController::sweepExtractionDirs()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        return;

    // Liveness below comes from this process's recents and the one recovery file, which say
    // nothing about another Drift running beside it: an unsaved session there, or an isolated
    // one an agent launched (it writes neither), has media under projects/ that only it knows
    // about. With anyone else running, nothing that might be theirs is reclaimed.
    //
    // The startup lock is held from registering until the last deletion below: a peer
    // starting meanwhile waits at it in its own constructor — for as long as it takes, since
    // carrying on early is exactly the overlap this prevents — before it registers or opens
    // anything. So it cannot be extracting media into projects/ while this sweep removes
    // dirs, and once through it sees this instance and holds back its own sweep.
    const auto startupLock = drift::instances::lockStartup();
    drift::instances::registerThisInstance();
    const bool othersRunning = !startupLock || drift::instances::otherInstanceRunning();

    QSet<QString> live;
    QSet<QString> liveFiles; // files outside any bundle that a known project still points at
    bool unreadableRecent = false;

    // A project's own id is not the only directory it depends on: a Save As copy gets a fresh id
    // but inherits the original's freeze frames, captures and media edits, which stay where they
    // were written. Liveness therefore follows the references as well, or the first sweep after
    // the original left the recents list would take the copy's media with it.
    const QString projectsRoot = QDir::cleanPath(QDir(base).filePath(QStringLiteral("projects")));
    const auto keepOwnerOf = [&](const QString &path) {
        if (path.isEmpty())
            return;
        const QString clean = QDir::cleanPath(path);
        if (!clean.startsWith(projectsRoot + QLatin1Char('/')))
            return;
        const QString rest = clean.mid(projectsRoot.size() + 1);
        const int slash = rest.indexOf(QLatin1Char('/'));
        live.insert(slash < 0 ? rest : rest.left(slash));
    };

    for (const QVariant &entry : recentProjects()) {
        const QString path = entry.toMap().value(QStringLiteral("path")).toString();
        QString error;
        const auto info = readProjectManifest(path, &error);
        if (!info) {
            unreadableRecent = true;
            continue;
        }
        live.insert(info->projectId);
        for (const drift::bundle::MediaEntry &media : info->media) {
            // Only referencing entries name a path on this machine; an embedded one records where
            // the file was on whatever machine packed it, and keepOwnerOf simply will not match.
            if (!media.embedded)
                keepOwnerOf(media.originalPath);
        }
        for (const drift::bundle::MediaEntry &media : info->media)
            liveFiles.insert(media.originalPath);
    }

    // The recovery snapshot is the only record of a session that was never saved, and it is a
    // project document like any other: its id names an extraction dir that appears in no manifest
    // — freeze frames are written straight into it — and its paths name derived artifacts nothing
    // else refers to.
    QString recoveryId;
    collectRecoveryStrings(recoveryFilePath(), &liveFiles, &recoveryId);
    for (const drift::MediaAsset &asset : m_app->m_project.assets())
        liveFiles.insert(asset.path);
    liveFiles.unite(m_app->historyMediaPaths());
#ifdef Q_OS_ANDROID
    // recoveryId: read with the strings above
    if (!recoveryId.isEmpty())
        live.insert(recoveryId);
    live.insert(m_app->m_project.id());
#endif

    // A recent project whose manifest can't be read right now (a Flatpak document-portal path
    // after a reboot, say) may still reference media under projects, so nothing is reclaimed
    // until every recent can be read.
    QDir root(QDir(base).filePath(QStringLiteral("projects")));
    if (root.exists() && !unreadableRecent && !othersRunning) {
        const QFileInfoList dirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &dir : dirs) {
            if (!live.contains(dir.fileName()))
                QDir(dir.absoluteFilePath()).removeRecursively();
        }
    }

    // Stabilized renders used to be written here, one per run, and a re-run or an undo stranded
    // the old one — gigabytes each at the old bitrate. New renders are project media, so the only
    // renders left are those of older projects, which the same embed-on-save reasoning as the
    // derived artifacts below makes safe to reclaim. The motion analyses beside them are a cache
    // keyed by source range; one unused for a week is dropped.
    if (const QString stabilizationDir = drift::stabilizationCacheDir(); !stabilizationDir.isEmpty()) {
        const QDateTime staleBefore = QDateTime::currentDateTime().addDays(-7);
        const QFileInfoList files = QDir(stabilizationDir).entryInfoList(QDir::Files);
        for (const QFileInfo &file : files) {
            const bool analysis = file.fileName().endsWith(QLatin1String(".trf"));
            if (analysis ? file.lastModified() < staleBefore
                         : !othersRunning && !liveFiles.contains(file.absoluteFilePath()))
                QFile::remove(file.absoluteFilePath());
        }
    }
    // Dafin: what a crash kept the last run from deleting on the way out.
    if (!othersRunning) {
        drift::retention::sweepCache(drift::cacheRoot(),
                                     QSettings().value(kCacheHistoryKey).toStringList(), liveFiles);
    }

    // Left by the live vid.stab preview path and by the /tmp staging the filtergraph parser once
    // forced; nothing reads either any more.
    QDir(QDir(base).filePath(QStringLiteral("stabilization_temp"))).removeRecursively();
    for (const QFileInfo &file : QDir::temp().entryInfoList({QStringLiteral("drift-stab-*")},
                                                            QDir::Files | QDir::System))
        QFile::remove(file.absoluteFilePath());

#ifdef Q_OS_ANDROID
    // Mattes, face tracks and denoised audio are written under uuid names with no owner recorded
    // anywhere, so an undo or an abandoned project strands them for good. They are always
    // *embedded* when a project is saved (bundle::collectMedia), which is what makes reclaiming
    // them safe: the copy here is the last one for exactly two kinds of project — an unsaved
    // session, which the recovery snapshot above accounts for, and one saved but not yet reopened,
    // whose manifest still names this path. For anything else, opening the bundle re-extracts it.
    const QString derivedDirs[] = {drift::matteCacheDir(), drift::faceTrackCacheDir(),
                                   drift::denoiseCacheDir()};
    for (const QString &dirPath : derivedDirs) {
        if (dirPath.isEmpty() || othersRunning)
            continue;
        const QFileInfoList files = QDir(dirPath).entryInfoList(QDir::Files);
        for (const QFileInfo &file : files) {
            if (!liveFiles.contains(file.absoluteFilePath()))
                QFile::remove(file.absoluteFilePath());
        }
    }

    // <AppData>/imports is deliberately NOT swept. It holds the app's only copy of every SAF
    // document ever imported and a saved project points straight at those bytes, so a wrong sweep
    // there would be data loss rather than a re-derivable cache miss.
#endif
}
void ProjectFileController::documentReplaced()
{
    ++m_documentSerial;
    retireDocumentCache();
}

// Dafin: notes that the document being left (or closed) used its cache files, and remembers it as
// one of the last two projects. See core/base/CacheRetention.h.
void ProjectFileController::retireDocumentCache()
{
    if (!m_isolatedSession && !m_app->m_project.assets().isEmpty()) {
        const QString root = QDir::cleanPath(drift::cacheRoot()) + QLatin1Char('/');
        for (const drift::bundle::MediaEntry &media : drift::bundle::collectMedia(m_app->m_project, false)) {
            if (QDir::cleanPath(media.originalPath).startsWith(root))
                drift::retention::markUsed(media.originalPath);
        }
        QSettings settings;
        settings.setValue(kCacheHistoryKey,
                          drift::retention::addToHistory(settings.value(kCacheHistoryKey).toStringList(),
                                                         m_app->m_project.id(),
                                                         drift::retention::stintStartMs().load()));
    }
    drift::retention::startStint();
}

void ProjectFileController::sweepRetiredCache()
{
    if (m_isolatedSession || drift::instances::otherInstanceRunning())
        return;
    // Unsaved work kept for Restore still needs what it names.
    QSet<QString> keep;
    collectRecoveryStrings(recoveryFilePath(), &keep);
    drift::retention::sweepCache(drift::cacheRoot(), QSettings().value(kCacheHistoryKey).toStringList(), keep);
}

// Brush strokes write a new matte PNG each time, and undo keeps the earlier ones reachable, so the
// cache only grows during a session. A matte written this session that neither the document, an
// undo state, a saved project's manifest nor the recovery snapshot names is unreachable. Only this session's mattes are
// candidates: older projects that dropped off the recent list may still name earlier files.
void ProjectFileController::sweepBrushMattes()
{
    QSet<QString> &written = m_app->m_masking->sessionBrushMattes();
    if (written.isEmpty() || drift::instances::otherInstanceRunning())
        return;

    QSet<QString> live;
    for (const drift::bundle::MediaEntry &media : drift::bundle::collectMedia(m_app->m_project, false))
        live.insert(QFileInfo(media.originalPath).absoluteFilePath());
    for (const drift::MediaAsset &asset : m_app->m_project.assets())
        live.insert(QFileInfo(asset.path).absoluteFilePath());
    for (const QString &path : m_app->historyMediaPaths())
        live.insert(QFileInfo(path).absoluteFilePath());

    for (const QVariant &entry : recentProjects()) {
        QString error;
        const auto info = readProjectManifest(entry.toMap().value(QStringLiteral("path")).toString(), &error);
        if (!info)
            return;
        for (const drift::bundle::MediaEntry &media : info->media)
            live.insert(QFileInfo(media.originalPath).absoluteFilePath());
    }

    QSet<QString> recoveryStrings;
    collectRecoveryStrings(recoveryFilePath(), &recoveryStrings);
    for (const QString &string : std::as_const(recoveryStrings))
        live.insert(QFileInfo(string).absoluteFilePath());

    for (auto it = written.begin(); it != written.end();) {
        if (live.contains(*it)) {
            ++it;
            continue;
        }
        QFile::remove(*it);
        it = written.erase(it);
    }
}

QString ProjectFileController::projectName() const
{
    return m_app->m_project.name();
}
void ProjectFileController::setProjectName(const QString &name)
{
    if (m_app->m_project.name() == name)
        return;

    m_app->m_project.setName(name);
    setDirty(true);
    emit projectNameChanged();
    emit projectMetadataChanged();
}

QVariantMap ProjectFileController::projectMetadata() const
{
    return QVariantMap{
        {QStringLiteral("title"), m_app->m_project.name()},
        {QStringLiteral("author"), m_app->m_project.author()},
        {QStringLiteral("description"), m_app->m_project.description()},
        {QStringLiteral("createdAt"), m_app->m_project.createdAt().toLocalTime()},
        {QStringLiteral("modifiedAt"), m_app->m_project.modifiedAt().toLocalTime()},
    };
}

void ProjectFileController::setProjectMetadata(const QString &title, const QString &author,
                                       const QString &description)
{
    const bool nameChanged = m_app->m_project.name() != title;
    if (!nameChanged && m_app->m_project.author() == author && m_app->m_project.description() == description)
        return;

    if (nameChanged)
        m_app->m_project.setName(title);
    m_app->m_project.setAuthor(author);
    m_app->m_project.setDescription(description);

    // The next project starts from whoever the user is now, so they only type it once.
    QSettings().setValue(QStringLiteral("authorName"), author);

    setDirty(true);
    if (nameChanged)
        emit projectNameChanged();
    emit projectMetadataChanged();
}
void ProjectFileController::reportMissingCatalogEntries()
{
    QSet<QString> missingEffects;
    QSet<QString> missingTransitions;

    for (const drift::Track &track : m_app->m_project.tracks()) {
        for (const drift::Clip &clip : track.clips) {
            for (const drift::Effect &effect : clip.effects) {
                if (!effect.catalogId.isEmpty() && !effectDefForId(effect.catalogId))
                    missingEffects.insert(effect.catalogId);
            }
        }
        for (const drift::Transition &transition : track.transitions) {
            if (!transition.kindId.isEmpty() && !transitionDefForId(transition.kindId))
                missingTransitions.insert(transition.kindId);
        }
    }

    const int total = missingEffects.size() + missingTransitions.size();
    if (total == 0)
        return;

    QStringList names = QStringList(missingEffects.begin(), missingEffects.end())
                        + QStringList(missingTransitions.begin(), missingTransitions.end());
    names.sort();
    const QString sample = names.mid(0, 3).join(QStringLiteral(", "));

    m_app->setLastMessage(total == 1
                       ? tr("This project uses \"%1\", which isn’t installed — it "
                            "won’t show. Open Extras to install it.").arg(sample)
                       : tr("This project uses %1 effects or transitions that aren’t "
                            "installed (%2%3) — they won’t show. Open Extras to install them.")
                             .arg(total)
                             .arg(sample, names.size() > 3 ? tr(", …") : QString()));
}
int ProjectFileController::projectWidth() const
{
    return m_app->m_project.width();
}

int ProjectFileController::projectHeight() const
{
    return m_app->m_project.height();
}

int ProjectFileController::projectFps() const
{
    return m_app->m_project.fps();
}

void ProjectFileController::setProjectResolution(int width, int height)
{
    setProjectSetup(width, height, m_app->m_project.fps());
}

void ProjectFileController::setProjectFps(int fps)
{
    setProjectSetup(m_app->m_project.width(), m_app->m_project.height(), fps);
}

void ProjectFileController::setProjectSetup(int width, int height, int fps)
{
    width = qBound(16, width, 7680);
    height = qBound(16, height, 4320);
    fps = qBound(1, fps, 240);
    if (m_app->m_project.width() == width && m_app->m_project.height() == height && m_app->m_project.fps() == fps)
        return;

    // Answering the first-run layout chooser is not an edit — it is the project taking its initial
    // shape. Pushing an undo command here is what used to leave a brand-new project dirty with one
    // entry on a freshly cleared stack. ProjectSetupDialog runs after the first clip was added, so
    // the stack is non-empty by then and it still gets its undo step.
    const bool pristine =
        m_app->m_undoStack.count() == 0 && !m_dirty && m_currentProjectPath.isEmpty();

    const drift::Project before = m_app->m_project;
    if (m_app->m_project.width() != width || m_app->m_project.height() != height)
        drift::rebaseClipLayout(m_app->m_project, m_app->m_project.width(), m_app->m_project.height(), width, height, 0.0, 0.0);
    m_app->m_project.setResolution(width, height);
    const bool fpsChanged = m_app->m_project.fps() != fps;
    m_app->m_project.setFps(fps);
    if (!pristine)
        m_app->pushProjectEdit(before, fpsChanged && width == before.width() && height == before.height()
                                    ? tr("Change frame rate")
                                    : tr("Project setup"));
    m_app->finishEdit(tr("Project setup updated"));
    if (fpsChanged && m_app->m_playback.isPlaying())
        m_app->m_playback.syncDisplayCadence();
}

QVariantMap ProjectFileController::background() const
{
    const drift::Background &bg = m_app->m_project.background();
    QVariantMap map;
    map.insert(QStringLiteral("kind"), drift::backgroundKindToString(bg.kind));
    map.insert(QStringLiteral("color"), bg.color.name(QColor::HexArgb));
    map.insert(QStringLiteral("blurStrength"), bg.blurStrength);
    return map;
}

void ProjectFileController::setBackground(const QVariantMap &background)
{
    drift::Background bg = m_app->m_project.background();
    if (background.contains(QStringLiteral("kind"))) {
        bg.kind = drift::backgroundKindFromString(background.value(QStringLiteral("kind")).toString());
    }
    if (background.contains(QStringLiteral("color"))) {
        const QColor color(background.value(QStringLiteral("color")).toString());
        if (color.isValid())
            bg.color = color;
    }
    if (background.contains(QStringLiteral("blurStrength")))
        bg.blurStrength = qBound(0.0, background.value(QStringLiteral("blurStrength")).toDouble(), 200.0);

    const drift::Background &current = m_app->m_project.background();
    if (current.kind == bg.kind && current.color == bg.color
        && qFuzzyCompare(current.blurStrength + 1.0, bg.blurStrength + 1.0))
        return;

    const drift::Project before = m_app->m_project;
    m_app->m_project.setBackground(bg);
    m_app->pushProjectEdit(before, tr("Change background"));
    m_app->finishEdit(tr("Background updated"));
    emit backgroundChanged();
    m_app->emitPreviewFrame();
}
ProjectFileController::SaveCapture ProjectFileController::captureSave(bool embedSource) const
{
    SaveCapture capture;
    drift::bundle::WriteRequest &request = capture.request;
    request.projectId = m_app->m_project.id();
    request.title = m_app->m_project.name();
    request.author = m_app->m_project.author();
    request.description = m_app->m_project.description();
    request.createdAt = m_app->m_project.createdAt();
    request.modifiedAt = m_app->m_project.modifiedAt();
    request.addons = drift::bundle::collectAddons(m_app->m_project);
    request.media = drift::bundle::collectMedia(m_app->m_project, embedSource);

    // The live project keeps changing under the user's hands, so the worker gets a copy that
    // shares nothing with it. History states never change after they are pushed, so sharing
    // them is safe and costs nothing.
    capture.project = std::make_shared<const drift::Project>(m_app->m_project.detachedCopy());
    capture.session = m_app->sessionJson();
    capture.history = drift::captureHistory(m_app->m_undoStack);
    capture.embedSource = embedSource;
    capture.dirtyRevision = m_dirtyRevision;
    capture.projectId = m_app->m_project.id();
    // Without this a plain Save of a project that arrived as a package would drop its media back
    // to references into the extraction dir, which the startup sweep is free to delete.
    if (!embedSource) {
        capture.embeddedSources = m_embeddedSources;
        for (drift::bundle::MediaEntry &entry : request.media) {
            if (m_embeddedSources.contains(entry.originalPath)
                || m_embeddedSources.contains(entry.resourceOf))
                entry.embedded = true;
            // Online asset downloads live in a temp folder that is deleted when Dafin closes, so
            // the ones this project uses travel inside the .drift file instead.
            if (dafin::assets::session::isSessionFile(entry.originalPath)
                || dafin::assets::session::isSessionFile(entry.resourceOf))
                entry.embedded = true;
        }
    }
    return capture;
}

drift::bundle::WriteRequest ProjectFileController::completeRequest(const SaveCapture &capture)
{
    drift::bundle::WriteRequest request = capture.request;
    QJsonObject root = capture.project->toJson();
    for (auto it = capture.session.constBegin(); it != capture.session.constEnd(); ++it)
        root.insert(it.key(), it.value());

    // Dafin: the history is not put in the document: bundle::write streams it into the file one
    // undo state at a time (writeHistory), so a save no longer holds every state as JSON at once
    // (4.6 GB at 900 clips and 200 steps). The ZIP writer builds it whole (historyObject).
    const QList<drift::HistoryStatePtr> states = drift::historyStates(capture.history);
    if (!capture.history.steps.isEmpty()) {
        const drift::HistoryCapture history = capture.history;
        request.writeHistory = [history](const std::function<bool(QByteArrayView)> &write) {
            return AppController::writeHistoryJson(history, write);
        };
        request.historyObject = [history] { return AppController::historyJson(history); };
    }
    dafin::project::stampVersion(root);
    request.document = root;

    // Derived media (mattes, stabilized renders) that only an older undo state points at still
    // has to travel with the project, or undoing back to it on another machine finds nothing.
    QSet<QString> listed;
    for (const drift::bundle::MediaEntry &entry : std::as_const(request.media))
        listed.insert(entry.resourceOf + QLatin1Char('\n') + entry.originalPath);
    for (const drift::HistoryStatePtr &state : std::as_const(states)) {
        for (drift::bundle::MediaEntry &entry :
             drift::bundle::collectMedia(state->project(), capture.embedSource)) {
            const QString key = entry.resourceOf + QLatin1Char('\n') + entry.originalPath;
            if (listed.contains(key))
                continue;
            listed.insert(key);
            // Dafin: a download that only an older undo state still uses is as temporary as a
            // current one, so it travels too.
            if (!capture.embedSource
                && (capture.embeddedSources.contains(entry.originalPath)
                    || capture.embeddedSources.contains(entry.resourceOf)
                    || dafin::assets::session::isSessionFile(entry.originalPath)
                    || dafin::assets::session::isSessionFile(entry.resourceOf)))
                entry.embedded = true;
            request.media.append(entry);
        }
    }
    return request;
}

void ProjectFileController::rememberEmbeddedSources(const QList<drift::bundle::MediaEntry> &media)
{
    m_embeddedSources.clear();
    for (const drift::bundle::MediaEntry &entry : media) {
        if (entry.embedded)
            m_embeddedSources.insert(entry.originalPath);
    }
}

void ProjectFileController::saveProject(const QUrl &url)
{
    writeProjectBundle(url, std::nullopt);
}

void ProjectFileController::saveProjectAs(const QUrl &url)
{
    ProjectIdentity copy;
    // A new id, because the extraction directory and the per-project derived-media directory are
    // both named by it: leaving the two documents sharing one would have an edit to the duplicate
    // write freeze frames and media edits into the original's folder, and a packaged copy unpack
    // over the original's media. sweepExtractionDirs follows references rather than ids, so the
    // derived files the duplicate inherits at the old id survive the original leaving recents.
    copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    // The header shows the project title, not the file name. Carrying the original's title into a
    // copy made specifically to be a different version is how you end up editing the wrong one.
    copy.name = projectNameForUrl(url);
    if (copy.name.isEmpty())
        copy.name = m_app->m_project.name();
    writeProjectBundle(url, copy);
}

void ProjectFileController::adoptProjectIdentity(const std::optional<ProjectIdentity> &adopt)
{
    if (!adopt)
        return;
    m_app->m_project.setId(adopt->id);
    if (m_app->m_project.name() != adopt->name) {
        m_app->m_project.setName(adopt->name);
        emit projectNameChanged();
    }
}

void ProjectFileController::writeProjectBundle(const QUrl &url, const std::optional<ProjectIdentity> &adopt)
{
    const QString path = writeTargetPath(url);
    if (path.isEmpty()) {
        m_app->setLastMessage(tr("That save location isn’t valid"), QStringLiteral("error"));
        return;
    }
    if (m_packaging) {
        m_app->setLastMessage(tr("Already saving"), QStringLiteral("warning"));
        return;
    }
    // One write at a time, in the order asked. Each captures the document when it starts, so a
    // save queued behind a slow one still writes what is on screen by then.
    ++m_saveRequests;
    if (m_saveInFlight) {
        m_queuedSaves.append({url, adopt, m_documentSerial});
        return;
    }
    runBundleSave(url, adopt);
}

void ProjectFileController::startNextQueuedSave()
{
    while (!m_saveInFlight && !m_queuedSaves.isEmpty()) {
        const QueuedSave next = m_queuedSaves.takeFirst();
        if (next.document == m_documentSerial) {
            runBundleSave(next.url, next.adopt);
            return;
        }
        // Dafin: it captures the document when it starts, so after New or Open it would write the
        // new document over the old one's file.
        m_app->setLastMessage(tr("A waiting save was not written: another project is open now"),
                              QStringLiteral("warning"));
        ++m_savesSettled;
        emit projectSaved(false);
        emit saveSettled(m_savesSettled, false);
    }
}

void ProjectFileController::waitForSave()
{
    while (m_saveInFlight) {
        m_saveWrite.waitForFinished();
        // The worker queued its completion before it finished; deliver it here.
        QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);
    }
}

void ProjectFileController::runBundleSave(const QUrl &url, const std::optional<ProjectIdentity> &adopt)
{
    const QString path = writeTargetPath(url);

    m_app->m_project.setModifiedAt(QDateTime::currentDateTimeUtc());

    // Dafin: a project saved as .zip is one portable file, so every source travels inside it. Only
    // what changed since the archive was opened is written again (ZipProject::write).
    const bool zipTarget = url.fileName().endsWith(QLatin1String(".zip"), Qt::CaseInsensitive)
                           || path.endsWith(QLatin1String(".zip"), Qt::CaseInsensitive);
    drift::zipproject::WriteOptions zipOptions;
    if (zipTarget) {
        // The open archive's media was unpacked here; a file still there is its own entry.
        zipOptions.extractionDir =
            QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                .filePath(QStringLiteral("projects/%1/media").arg(m_app->m_project.id()));
        // Only the archive this project was opened from is added to (or appended to) in place; a
        // file anywhere else that the user chose to overwrite is replaced whole.
        const bool inPlace = !adopt && url.isLocalFile() && !m_currentProjectPath.isEmpty()
                             && QFileInfo(m_currentProjectPath) == QFileInfo(path);
        zipOptions.replaceExisting = !inPlace;
        zipOptions.allowAppend = inPlace && zipFastAppend();
    }

    // Captured up front: the worker must not be reading the project while the timeline is free to
    // change under it.
    auto capture = std::make_shared<SaveCapture>(captureSave(/*embedSource=*/zipTarget));
    // Save As writes the copy's identity into the file but leaves the open document alone until
    // the write lands, so a failed one cannot strand the session under a name and an id that
    // belong to a file that does not exist — with the original still one Ctrl+S away.
    if (adopt) {
        capture->request.projectId = adopt->id;
        capture->request.title = adopt->name;
    }

    // A project that arrived as a package keeps its media inside it (see captureSave), so a plain
    // Save of one streams every embedded source through the bundle writer and then a second time
    // into the SAF document — gigabytes, and off the GUI thread with progress and a way out.
    //
    // Only on Android, and only for that case: a project whose media is referenced rather than
    // embedded writes a JSON manifest and nothing else, and putting *every* Save behind a modal
    // progress dialog would be a bad trade for the common one. Elsewhere the write is still on a
    // worker, but silent.
    bool modal = false;
#ifdef Q_OS_ANDROID
    modal = std::any_of(capture->request.media.cbegin(), capture->request.media.cend(),
                        [](const drift::bundle::MediaEntry &entry) {
                            return entry.embedded && entry.role == drift::bundle::MediaRole::Source;
                        });
#endif
    if (modal) {
        m_packageCancel = 0;
        m_packaging = true;
        m_packageProgress = 0.0;
        emit packagingChanged();
        emit packageProgressChanged();
    }

    m_saveInFlight = true;
    const quint64 document = m_documentSerial;
    // `adopt` is captured by value on both hops: it is a reference parameter, and the identity
    // has to outlive this call to reach the completion that applies it.
    m_saveWrite = QtConcurrent::run([this, path, url, capture, adopt, modal, document, zipTarget, zipOptions]() mutable {
        Exporter::BackgroundHold hold(QStringLiteral("Saving project"));
        QString error;
        const drift::bundle::WriteRequest request = completeRequest(*capture);
        drift::bundle::ProgressFn progress;
        if (modal) {
            progress = [this](qint64 done, qint64 total) {
                if (m_packageCancel.loadRelaxed())
                    return false;
                const double fraction = total > 0 ? double(done) / double(total) : 0.0;
                QMetaObject::invokeMethod(
                    this,
                    [this, fraction]() {
                        m_packageProgress = fraction;
                        emit packageProgressChanged();
                    },
                    Qt::QueuedConnection);
                return true;
            };
        }
        // Dafin: the file about to be replaced is kept (last five, in a backups folder beside the
        // project). Only a file that still opens is kept, so a damaged one never pushes a good
        // backup out. Not for a content:// document, whose staged path is a cache copy.
        const auto keepBackup = [&path, &url]() {
            if (!AndroidUri::isContentUri(url))
                dafin::project::backupBeforeOverwrite(path, isOpenableProject);
        };
        bool written = false;
        if (zipTarget) {
            // The backup is a hard link to the archive, which an append would change along with
            // it; ZipProject keeps the last manifests inside the archive instead, and asks for
            // this backup only when it rewrites the file.
            zipOptions.beforeRewrite = keepBackup;
            written = drift::zipproject::write(path, request, progress, &error, zipOptions);
        } else {
            keepBackup();
            written = drift::bundle::write(path, request, progress, &error);
        }
        bool ok = written;
        if (ok) {
            // Reports progress but never returns false. commitWriteTarget opens the
            // destination WriteOnly|Truncate, so the user's existing project is gone the
            // moment the copy starts; honouring Cancel here would leave that document
            // truncated and then delete the staged bundle that was about to replace it.
            // Cancel therefore only reaches the bundle writer above, which is still working
            // against the staging file and can be abandoned safely.
            std::function<bool(qint64, qint64)> reportOnly;
            if (progress) {
                reportOnly = [&progress](qint64 done, qint64 total) {
                    (void)progress(done, total);
                    return true;
                };
            }
            ok = commitWriteTarget(path, url, reportOnly, &error);
        }
        // Never deletes the destination document: on the Save-in-place path this URL is
        // the user's existing project, and a failed write is no reason to take it away.
        if (!ok)
            discardWriteTarget(path, url);
        QMetaObject::invokeMethod(
            this,
            [this, ok, written, error, url, capture, media = request.media, adopt, modal, document]() {
                m_saveInFlight = false;
                if (modal) {
                    m_packaging = false;
                    emit packagingChanged();
                }
                if (!ok) {
                    // Only a failed commit says anything about the document: a bundle
                    // writer failure is about the staging file. A commit most likely lost
                    // its write grant across a restart, so drop the association and let
                    // the next Save ask for a location. Not on Save As: the document that
                    // failed is the copy, and the grant on it came from the picker moments
                    // ago — the remembered path still names the original, which is fine.
                    if (written && !adopt && m_documentSerial == document)
                        setCurrentProjectPath(QString());
                    m_app->setLastMessage(error, QStringLiteral("error"));
                    ++m_savesSettled;
                    emit projectSaved(false);
                    emit saveSettled(m_savesSettled, false);
                    startNextQueuedSave();
                    return;
                }
                // A load or New Project replaced the document while this was writing: the file
                // is fine, but it says nothing about what is open now.
                const bool sameDocument = m_documentSerial == document
                                          && m_app->m_project.id() == capture->projectId;
                if (sameDocument) {
                    rememberEmbeddedSources(media);
                    adoptProjectIdentity(adopt);
                }
                if (modal) {
                    m_packageProgress = 1.0;
                    emit packageProgressChanged();
                }
                const QString location = projectLocation(url);
                if (sameDocument) {
                    setCurrentProjectPath(location);
                    addRecentProject(location);
                    queueSaveThumbnail(location);
                    // Clean only if nothing changed since the snapshot that was written.
                    if (m_dirtyRevision == capture->dirtyRevision) {
                        setDirty(false);
                        deleteRecoveryFile();
                    }
                    emit projectMetadataChanged();
                }
                // Dafin: shown briefly (a save is the one routine action users want confirmed).
                m_app->setLastMessage(adopt ? tr("Saved a copy") : tr("Project saved"),
                                      QStringLiteral("hint"));
                ++m_savesSettled;
                emit projectSaved(true);
                emit saveSettled(m_savesSettled, sameDocument && !m_dirty);
                startNextQueuedSave();
            },
            Qt::QueuedConnection);
    });
}

void ProjectFileController::saveProjectJson(const QUrl &url)
{
    // Not toLocalFile: a content:// URI has no local path, so the write goes through AndroidUri,
    // which opens the SAF document itself (Qt's engine mangles some document ids).
    const QString path = AndroidUri::filePath(url);
    if (path.isEmpty()) {
        m_app->setLastMessage(tr("That save location isn’t valid"), QStringLiteral("error"));
        return;
    }

    std::unique_ptr<QFile> file = AndroidUri::openForWrite(url);
    if (!file) {
        m_app->setLastMessage(tr("Couldn’t write %1").arg(QFileInfo(path).fileName()),
                       QStringLiteral("error"));
        return;
    }
    const QByteArray json = m_app->serializeProjectJson();
    if (file->write(json) != json.size() || !file->flush()) {
        m_app->setLastMessage(tr("Couldn’t write %1: %2").arg(QFileInfo(path).fileName(),
                                                       file->errorString()),
                       QStringLiteral("error"));
        return;
    }
    m_app->setLastMessage(tr("Project JSON saved"), QStringLiteral("success"));
}

namespace {

// Qt's content file engine re-encodes some SAF document ids, so content:// paths go through AndroidUri.
std::unique_ptr<QFile> openProjectFile(const QString &path)
{
    const QUrl url(path);
    if (AndroidUri::isContentUri(url))
        return AndroidUri::openForRead(url);
    auto file = std::make_unique<QFile>(path);
    if (!file->open(QIODevice::ReadOnly))
        return {};
    return file;
}

// saveProjectJson writes a JSON object; a .drift bundle starts with the "DRIFTPRJ" magic.
// Peeking lets loadProject accept a dropped / CLI / MCP JSON path without relying on the suffix.
bool fileStartsWithJsonObject(const QString &path)
{
    const std::unique_ptr<QFile> file = openProjectFile(path);
    if (!file)
        return false;
    QByteArray head = file->read(64);
    if (head.startsWith("\xEF\xBB\xBF"))
        head.remove(0, 3);
    for (int i = 0; i < head.size(); ++i) {
        const char c = head.at(i);
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
            continue;
        return c == '{';
    }
    return false;
}

// Thread-safe: runs on the load worker.
std::optional<AppController::ParsedProject> readProjectJsonFile(const QString &path, QString *error)
{
    const std::unique_ptr<QFile> file = openProjectFile(path);
    if (!file) {
        *error = QCoreApplication::translate("ProjectFileController", "Couldn’t read %1")
                     .arg(QFileInfo(path).fileName());
        return std::nullopt;
    }
    return AppController::parseProjectJson(file->readAll(), error);
}

std::optional<AppController::ParsedProject> readRecoveryFile(const QString &path, QString *error)
{
    const QByteArray json = readRecoveryJson(path, error);
    if (json.isEmpty()) {
        if (error->isEmpty())
            *error = QCoreApplication::translate("ProjectFileController", "Couldn’t read %1")
                         .arg(QFileInfo(path).fileName());
        return std::nullopt;
    }
    return AppController::parseProjectJson(json, error);
}

} // namespace

struct ProjectFileController::LoadResult
{
    enum class Kind { Bundle, Json, Recovery };

    QString error;
    Kind kind = Kind::Bundle;
    // Empty on failure, with `error` saying why.
    std::optional<AppController::ParsedProject> parsed;
    // Recovery loads only: the file the snapshot was taken of.
    QString originalPath;
    // Bundle loads only.
    drift::bundle::BundleInfo bundle;
    QHash<QString, QString> remap;
};

bool ProjectFileController::beginProjectLoad()
{
    if (m_projectLoadPending)
        return false;
    m_projectLoadPending = true;
    m_projectLoadProgress = 0.0;
    emit projectLoadPendingChanged();
    emit projectLoadProgressChanged();
    return true;
}

void ProjectFileController::finishProjectLoad(bool ok, const QString &message)
{
    // Only the call that actually acquired the flag (beginProjectLoad() returned true)
    // reaches here — a rejected request returns before ever calling this — so it is
    // always safe to release: nothing else can be mid-load while we are.
    m_projectLoadPending = false;
    m_importActive = false;
    emit projectLoadPendingChanged();
    emit projectLoadFinished(ok, message);
}

void ProjectFileController::loadProjectJson(const QUrl &url)
{
    if (!beginProjectLoad()) {
        m_app->setLastMessage(tr("Still opening a project — try again in a moment."),
                       QStringLiteral("warning"));
        return;
    }

    const QString path = AndroidUri::filePath(url);
    if (path.isEmpty()) {
        const QString message = tr("That project location isn’t valid");
        m_app->setLastMessage(message, QStringLiteral("error"));
        finishProjectLoad(false, message);
        return;
    }

    // Drop an in-flight bundle extract so it cannot land on top of this document.
    const int generation = ++m_loadGeneration;
    (void)QtConcurrent::run([this, url, path, generation]() {
        auto result = std::make_shared<LoadResult>();
        result->kind = LoadResult::Kind::Json;
        result->parsed = readProjectJsonFile(path, &result->error);
        QMetaObject::invokeMethod(
            this, [this, generation, url, result]() { finishLoad(generation, url, result); },
            Qt::QueuedConnection);
    });
}

// Dafin: Premiere Pro (.prproj) and Filmora (.wfp) projects. The readers take the edit out of the
// file (core/interchange); here it becomes the open, untitled project, every visual clip fitted to
// its media's shape the way adding it from the bin would.
namespace {

// What the import knows how to ask about a file: its duration (to tell apart files of the same
// name) and the shape of its picture (to fit the clip). Runs on the import's worker thread.
drift::interchange::MediaFacts probeForImport(const QString &path)
{
    drift::interchange::MediaFacts facts;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    if (reader.canRead()) {
        QSize size = reader.size();
        if (reader.transformation() & QImageIOHandler::TransformationRotate90)
            size.transpose();
        if (size.isValid()) {
            facts.known = true;
            facts.size = size;
            return facts;
        }
    }
    const MediaInfo info = MediaProbe::probe(path);
    for (const StreamInfo &stream : info.streams) {
        if (stream.type == StreamInfo::Type::Video && !stream.attachedPicture && stream.width > 0) {
            QSize size(stream.width, stream.height);
            if (stream.rotationDegrees == 90 || stream.rotationDegrees == 270)
                size.transpose();
            facts.size = size;
            break;
        }
    }
    facts.known = info.ok || facts.size.isValid();
    if (info.durationUs > 0)
        facts.durationUs = info.durationUs;
    return facts;
}

} // namespace

void ProjectFileController::loadOtherEditorProject(const QUrl &url, const QString &format)
{
    // Premiere Pro. (Filmora has its own background path: loadFilmoraProject.)
    Q_UNUSED(format);
    const QString path = readTargetPath(url);
    if (path.isEmpty()) {
        m_app->setLastMessage(tr("That project location isn’t valid"), QStringLiteral("error"));
        return;
    }
    const QString appName = QStringLiteral("Premiere Pro");

    QString readError;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_app->setLastMessage(tr("Can’t open %1").arg(QFileInfo(path).fileName()), QStringLiteral("error"));
        return;
    }
    const std::optional<drift::interchange::ImportedTimeline> timeline =
        drift::interchange::premiere::parse(file.readAll(), &readError);
    if (!timeline) {
        m_app->setLastMessage(readError.isEmpty() ? tr("Failed to open the %1 project").arg(appName) : readError,
                              QStringLiteral("error"));
        return;
    }

    drift::interchange::ProjectBuildResult built = drift::interchange::toProject(*timeline, path);
    drift::interchange::fitImportedLayouts(built.project, probeForImport, {});

    // Drop an in-flight bundle extract so it cannot land on top of this document.
    ++m_loadGeneration;
    const QByteArray data = QJsonDocument(built.project.toJson()).toJson(QJsonDocument::Compact);
    QString error;
    if (!m_app->applyProjectJson(data, &error)) {
        m_app->setLastMessage(error, QStringLiteral("error"));
        return;
    }
    m_embeddedSources.clear();
    // Untitled: Save writes a Dafin project, never over the file it came from.
    setCurrentProjectPath(QString());
    setDirty(true);
    discardRecoveryFile();
    m_app->setProjectLayoutChosen(true);
    m_app->setLastMessage(drift::interchange::summary(*timeline, built, appName),
                          built.missingMedia.isEmpty() && timeline->skippedClips == 0 && !timeline->report.hasLoss()
                              ? QStringLiteral("success")
                              : QStringLiteral("warning"));
}

void ProjectFileController::loadFilmoraProject(const QUrl &url)
{
    const QString path = readTargetPath(url);
    if (path.isEmpty()) {
        m_app->setLastMessage(tr("That project location isn’t valid"), QStringLiteral("error"));
        return;
    }
    if (!beginProjectLoad()) {
        m_app->setLastMessage(tr("Still opening a project — try again in a moment."), QStringLiteral("warning"));
        return;
    }
    m_importActive = true;
    emit projectLoadPendingChanged(); // importCancellable follows it
    m_app->setLastMessage(tr("Reading the Filmora project…"));
    startFilmoraImport(path, {});
}

void ProjectFileController::startFilmoraImport(const QString &path, const QHash<QString, QString> &choices)
{
    m_importPath = path;
    m_importWaitingForAnswers = false;
    m_importCancel = std::make_shared<drift::interchange::CancelToken>();
    const int generation = ++m_loadGeneration;
    // The previous worker (the one that asked its questions) has already returned.
    m_importFuture.waitForFinished();
    m_importFuture = QtConcurrent::run([this, path, choices, cancel = m_importCancel, generation]() {
        drift::interchange::ImportRequest request;
        request.wfpPath = path;
        request.probe = probeForImport;
        request.cancel = cancel;
        request.relinkChoices = choices;
        auto outcome = std::make_shared<drift::interchange::ImportOutcome>(drift::interchange::runFilmoraImport(request));
        QMetaObject::invokeMethod(
            this, [this, generation, outcome]() { finishFilmoraImport(generation, outcome); }, Qt::QueuedConnection);
    });
}

void ProjectFileController::finishFilmoraImport(int generation,
                                                const std::shared_ptr<drift::interchange::ImportOutcome> &outcome)
{
    using Status = drift::interchange::ImportOutcome::Status;
    if (generation != m_loadGeneration) {
        // Something else took the document over while this was reading; it owns the screen now.
        finishProjectLoad(false, tr("The Filmora import was replaced by another one."));
        return;
    }
    switch (outcome->status) {
    case Status::Cancelled: {
        const QString message = tr("Filmora import cancelled. The project was not changed.");
        m_app->setLastMessage(message);
        finishProjectLoad(false, message);
        return;
    }
    case Status::Failed:
        m_app->setLastMessage(outcome->error, QStringLiteral("error"));
        finishProjectLoad(false, outcome->error);
        return;
    case Status::NeedsChoice: {
        QVariantList questions;
        for (const drift::interchange::ImportQuestion &q : outcome->built.questions) {
            QVariantList candidates;
            for (const drift::interchange::MediaCandidate &c : q.candidates) {
                candidates.append(QVariantMap{
                    {QStringLiteral("path"), c.path},
                    {QStringLiteral("folder"), QDir::toNativeSeparators(QFileInfo(c.path).absolutePath())},
                    {QStringLiteral("sizeBytes"), double(c.size)},
                    {QStringLiteral("durationUs"), double(c.durationUs)},
                    {QStringLiteral("checked"), c.verifiedBy.join(QStringLiteral(", "))},
                });
            }
            questions.append(QVariantMap{{QStringLiteral("key"), q.key},
                                         {QStringLiteral("clipName"), q.clipName},
                                         {QStringLiteral("candidates"), candidates}});
        }
        m_importWaitingForAnswers = true;
        m_app->setLastMessage(tr("Choose the files this Filmora project uses…"));
        emit importRelinkQuestions(questions);
        return; // the load stays pending until the person answers or cancels
    }
    case Status::Ok:
        break;
    }

    // Dafin: Cancel pressed after the worker's last check but before this ran still counts: the
    // apply below is the point of no return.
    if (drift::interchange::isCancelled(m_importCancel)) {
        const QString message = tr("Filmora import cancelled. The project was not changed.");
        m_app->setLastMessage(message);
        finishProjectLoad(false, message);
        return;
    }

    // One apply, of a project that is complete.
    drift::interchange::ProjectBuildResult &built = outcome->built;
    const drift::interchange::ImportedTimeline &timeline = *outcome->timeline;
    ++m_loadGeneration;
    const QByteArray data = QJsonDocument(built.project.toJson()).toJson(QJsonDocument::Compact);
    QString error;
    if (!m_app->applyProjectJson(data, &error)) {
        m_app->setLastMessage(error, QStringLiteral("error"));
        finishProjectLoad(false, error);
        return;
    }
    m_embeddedSources.clear();
    // Untitled: Save writes a Dafin project, never over the file it came from.
    setCurrentProjectPath(QString());
    setDirty(true);
    discardRecoveryFile();
    m_app->setProjectLayoutChosen(true);
    const QString message = drift::interchange::summary(timeline, built, QStringLiteral("Filmora"));
    m_app->setLastMessage(message,
                          built.missingMedia.isEmpty() && timeline.skippedClips == 0 && !timeline.report.hasLoss()
                              ? QStringLiteral("success")
                              : QStringLiteral("warning"));
    finishProjectLoad(true, message);
}

void ProjectFileController::cancelOtherEditorImport()
{
    if (m_importWaitingForAnswers) {
        // No worker is running: the person closed the question dialog.
        m_importWaitingForAnswers = false;
        const QString message = tr("Filmora import cancelled. The project was not changed.");
        m_app->setLastMessage(message);
        finishProjectLoad(false, message);
        return;
    }
    if (m_importCancel)
        m_importCancel->cancel(); // the worker ends at its next check and finishFilmoraImport reports it
}

void ProjectFileController::answerImportRelinkQuestions(const QVariantMap &choices)
{
    if (!m_importWaitingForAnswers)
        return;
    QHash<QString, QString> answers;
    for (auto it = choices.constBegin(); it != choices.constEnd(); ++it)
        answers.insert(it.key(), it.value().toString());
    m_app->setLastMessage(tr("Reading the Filmora project…"));
    startFilmoraImport(m_importPath, answers);
}

void ProjectFileController::loadPremiereProject(const QUrl &url)
{
    const QString path = readTargetPath(url);
    if (path.isEmpty()) {
        m_app->setLastMessage(tr("That project location isn’t valid"), QStringLiteral("error"));
        return;
    }

    // A real .prproj (Premiere's object graph) goes through the Dafin reader; Final Cut XML still
    // takes the older path below.
    {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly)) {
            const QByteArray head = drift::interchange::premiere::gunzip(file.read(4 << 20)).left(4096);
            if (drift::interchange::premiere::looksLikePremiereXml(head)
                || path.endsWith(QLatin1String(".prproj"), Qt::CaseInsensitive)) {
                file.close();
                loadOtherEditorProject(url, QStringLiteral("premiere"));
                return;
            }
        }
    }

    QString readError;
    const std::optional<drift::Project> proj = drift::prproj::readProject(path, &readError);
    if (!proj) {
        m_app->setLastMessage(readError.isEmpty() ? tr("Failed to open Premiere Pro project") : readError,
                       QStringLiteral("error"));
        return;
    }

    // Drop an in-flight bundle extract so it cannot land on top of this document.
    ++m_loadGeneration;

    const QByteArray data = QJsonDocument(proj->toJson()).toJson(QJsonDocument::Compact);

    QString error;
    if (!m_app->applyProjectJson(data, &error)) {
        m_app->setLastMessage(error, QStringLiteral("error"));
        return;
    }

    m_embeddedSources.clear();
    // Untitled: Save must not write a .drift bundle over this .prproj, and recents stay .drift.
    setCurrentProjectPath(QString());
    setDirty(true);
    discardRecoveryFile();
    m_app->setProjectLayoutChosen(true);
    m_app->setLastMessage(tr("Premiere Pro project imported: %1").arg(proj->name()), QStringLiteral("success"));
}

void ProjectFileController::importMogrt(const QUrl &url)
{
    const QString path = readTargetPath(url);
    if (path.isEmpty()) {
        m_app->setLastMessage(tr("That template location isn’t valid"), QStringLiteral("error"));
        return;
    }

    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString destDir =
        QDir(base).filePath(QStringLiteral("templates/%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    QDir().mkpath(destDir);

    QString readError;
    const std::optional<drift::mogrt::MogrtTemplate> tmpl = drift::mogrt::readTemplate(path, destDir, &readError);
    if (!tmpl) {
        m_app->setLastMessage(readError.isEmpty() ? tr("Failed to unpack Motion Graphics Template") : readError,
                       QStringLiteral("error"));
        return;
    }

    const drift::Project before = m_app->m_project;

    // Insert at current playhead if project already has clips; otherwise at start (0).
    drift::TimeUs insertTime = 0;
    bool hasClips = false;
    for (const drift::Track &t : m_app->m_project.tracks()) {
        if (!t.clips.isEmpty()) {
            hasClips = true;
            break;
        }
    }
    if (hasClips) {
        insertTime = m_app->m_playheadUs;
    }

    QString applyError;
    if (!drift::mogrt::applyTemplateToProject(*tmpl, m_app->m_project, insertTime, &applyError)) {
        m_app->setLastMessage(applyError.isEmpty() ? tr("Failed to apply template to project") : applyError,
                       QStringLiteral("error"));
        return;
    }

    m_app->pushProjectEdit(before, tr("Import template: %1").arg(tmpl->title));

    if (m_app->m_assetLibrary)
        m_app->m_assetLibrary->setProject(&m_app->m_project);
    m_app->m_bin->folderModel()->setProject(&m_app->m_project);

    setDirty(true);
    m_app->finishEdit(tr("Template imported: %1").arg(tmpl->title));
    m_app->setLastMessage(tr("Template imported: %1").arg(tmpl->title), QStringLiteral("success"));
}

void ProjectFileController::loadKdenliveProject(const QUrl &url)
{
    const QString path = readTargetPath(url);
    if (path.isEmpty()) {
        m_app->setLastMessage(tr("That project location isn’t valid"), QStringLiteral("error"));
        return;
    }

    QString readError;
    const std::optional<drift::Project> proj = drift::kdenlive::readProject(path, &readError);
    if (!proj) {
        m_app->setLastMessage(readError.isEmpty() ? tr("Failed to open Kdenlive / MLT project") : readError,
                       QStringLiteral("error"));
        return;
    }

    // Drop an in-flight bundle extract so it cannot land on top of this document.
    ++m_loadGeneration;

    const QByteArray data = QJsonDocument(proj->toJson()).toJson(QJsonDocument::Compact);

    QString error;
    if (!m_app->applyProjectJson(data, &error)) {
        m_app->setLastMessage(error, QStringLiteral("error"));
        return;
    }

    m_embeddedSources.clear();
    // Untitled: Save must not write a .drift bundle over this project, and recents stay .drift.
    setCurrentProjectPath(QString());
    setDirty(true);
    discardRecoveryFile();
    m_app->setProjectLayoutChosen(true);
    m_app->setLastMessage(tr("Kdenlive project imported: %1").arg(proj->name()), QStringLiteral("success"));
}

void ProjectFileController::loadResolveProject(const QUrl &url)
{
    const QString path = readTargetPath(url);
    if (path.isEmpty()) {
        m_app->setLastMessage(tr("That project location isn’t valid"), QStringLiteral("error"));
        return;
    }

    QString readError;
    const std::optional<drift::Project> proj = drift::resolve::readProject(path, &readError);
    if (!proj) {
        m_app->setLastMessage(readError.isEmpty() ? tr("Failed to open DaVinci Resolve project / timeline") : readError,
                       QStringLiteral("error"));
        return;
    }

    // Drop an in-flight bundle extract so it cannot land on top of this document.
    ++m_loadGeneration;

    const QByteArray data = QJsonDocument(proj->toJson()).toJson(QJsonDocument::Compact);

    QString error;
    if (!m_app->applyProjectJson(data, &error)) {
        m_app->setLastMessage(error, QStringLiteral("error"));
        return;
    }

    m_embeddedSources.clear();
    setCurrentProjectPath(QString());
    setDirty(true);
    discardRecoveryFile();
    m_app->setProjectLayoutChosen(true);
    m_app->setLastMessage(tr("DaVinci Resolve project imported: %1").arg(proj->name()), QStringLiteral("success"));
}

void ProjectFileController::loadEdlTimeline(const QUrl &url)
{
    const QString path = readTargetPath(url);
    if (path.isEmpty()) {
        m_app->setLastMessage(tr("That project location isn’t valid"), QStringLiteral("error"));
        return;
    }

    QString readError;
    const std::optional<drift::Project> proj = drift::edl::readProject(path, &readError);
    if (!proj) {
        m_app->setLastMessage(readError.isEmpty() ? tr("Failed to open Edit Decision List (.edl)") : readError,
                       QStringLiteral("error"));
        return;
    }

    ++m_loadGeneration;

    const QByteArray data = QJsonDocument(proj->toJson()).toJson(QJsonDocument::Compact);

    QString error;
    if (!m_app->applyProjectJson(data, &error)) {
        m_app->setLastMessage(error, QStringLiteral("error"));
        return;
    }

    m_embeddedSources.clear();
    setCurrentProjectPath(QString());
    setDirty(true);
    discardRecoveryFile();
    m_app->setProjectLayoutChosen(true);
    m_app->setLastMessage(tr("EDL imported: %1").arg(proj->name()), QStringLiteral("success"));
}

void ProjectFileController::loadOtioTimeline(const QUrl &url)
{
    const QString path = readTargetPath(url);
    if (path.isEmpty()) {
        m_app->setLastMessage(tr("That project location isn’t valid"), QStringLiteral("error"));
        return;
    }

    QString readError;
    const std::optional<drift::Project> proj = drift::otio::readProject(path, &readError);
    if (!proj) {
        m_app->setLastMessage(readError.isEmpty() ? tr("Failed to open OpenTimelineIO (.otio) sequence") : readError,
                       QStringLiteral("error"));
        return;
    }

    ++m_loadGeneration;

    const QByteArray data = QJsonDocument(proj->toJson()).toJson(QJsonDocument::Compact);

    QString error;
    if (!m_app->applyProjectJson(data, &error)) {
        m_app->setLastMessage(error, QStringLiteral("error"));
        return;
    }

    m_embeddedSources.clear();
    setCurrentProjectPath(QString());
    setDirty(true);
    discardRecoveryFile();
    m_app->setProjectLayoutChosen(true);
    m_app->setLastMessage(tr("OpenTimelineIO imported: %1").arg(proj->name()), QStringLiteral("success"));
}

void ProjectFileController::packageProject(const QUrl &url)
{
    // The bundle writer needs a real file to seek in, so on Android this stages into app storage
    // and the finished bundle is streamed into the picked document below.
    // Dafin: a shareable copy can also be a ZIP project (one file any unzip tool opens).
    const bool zipTarget = url.fileName().endsWith(QLatin1String(".zip"), Qt::CaseInsensitive);
    const QString path = writeTargetPath(url, zipTarget ? QStringLiteral("zip") : QStringLiteral("drift"));
    if (path.isEmpty()) {
        m_app->setLastMessage(tr("That save location isn’t valid"), QStringLiteral("error"));
        return;
    }
    if (m_packaging)
        return;

    m_app->m_project.setModifiedAt(QDateTime::currentDateTimeUtc());
    m_packageCancel = 0;
    m_packaging = true;
    m_packageProgress = 0.0;
    emit packagingChanged();
    emit packageProgressChanged();

    // Captured here, on the GUI thread: the worker copies gigabytes and must not be reading the
    // project while the timeline is free to change under it.
    const auto capture = std::make_shared<SaveCapture>(captureSave(/*embedSource=*/true));

    // Before the job, not inside it: commitWriteTarget truncates the destination the moment it
    // opens, so afterwards every document looks disposable.
    const bool disposable = writeTargetIsDisposable(url);

    (void)QtConcurrent::run([this, path, url, capture, disposable, zipTarget]() {
        Exporter::BackgroundHold hold(QStringLiteral("Saving project"));
        QString error;
        const drift::bundle::WriteRequest request = completeRequest(*capture);
        const auto progress = [this](qint64 done, qint64 total) {
            if (m_packageCancel.loadRelaxed())
                return false;
            const double fraction = total > 0 ? double(done) / double(total) : 0.0;
            QMetaObject::invokeMethod(
                this,
                [this, fraction]() {
                    m_packageProgress = fraction;
                    emit packageProgressChanged();
                },
                Qt::QueuedConnection);
            return true;
        };
        drift::zipproject::WriteOptions replace;
        replace.replaceExisting = true;
        bool ok = zipTarget ? drift::zipproject::write(path, request, progress, &error, replace)
                            : drift::bundle::write(path, request, progress, &error);
        if (ok) {
            // See saveProject: commitWriteTarget has already truncated the destination by the time
            // it reports anything, so Cancel reaches the bundle writer above and no further.
            const auto reportOnly = [&progress](qint64 done, qint64 total) {
                (void)progress(done, total);
                return true;
            };
            ok = commitWriteTarget(path, url, reportOnly, &error);
        }
        // A shareable copy always goes to a document the picker just created, so a failed write
        // has nothing worth keeping behind it.
        if (!ok)
            discardWriteTarget(path, url, disposable);
        QMetaObject::invokeMethod(
            this,
            [this, ok, error, url, media = request.media]() {
                m_packaging = false;
                emit packagingChanged();
                if (!ok) {
                    m_app->setLastMessage(error, QStringLiteral("error"));
                    emit packageFinished(false, error);
                    return;
                }
                rememberEmbeddedSources(media);
                m_packageProgress = 1.0;
                emit packageProgressChanged();
                const QString location = projectLocation(url);
                setCurrentProjectPath(location);
                addRecentProject(location);
                setDirty(false);
                deleteRecoveryFile();
                emit projectMetadataChanged();
                m_app->setLastMessage(tr("Shareable copy ready"), QStringLiteral("important"));
                emit packageFinished(true, QStringLiteral("Shareable copy ready"));
            },
            Qt::QueuedConnection);
    });
}

void ProjectFileController::cancelPackage()
{
    m_packageCancel = 1;
}

void ProjectFileController::collectMediaToFolder(const QUrl &folder, bool move)
{
    const QString dest = folder.toLocalFile();
    if (dest.isEmpty() || !QFileInfo(dest).isDir()) {
        m_app->setLastMessage(tr("That folder isn’t valid"), QStringLiteral("error"));
        return;
    }
    if (m_collectingMedia)
        return;

    // Built here, on the GUI thread, for the same reason packageProject builds its request here.
    const QList<drift::bundle::MediaEntry> media = drift::bundle::collectMedia(m_app->m_project, false);
    QHash<QString, QString> subfolders;
    for (const drift::bundle::MediaEntry &entry : media) {
        if (!entry.resourceOf.isEmpty())
            continue;
        QString folderName = QStringLiteral("Other");
        if (entry.role != drift::bundle::MediaRole::Source)
            folderName = QStringLiteral("Derived");
        else if (drift::isImageSequencePath(entry.originalPath)
                 || AssetLibrary::isVideoPath(entry.originalPath))
            folderName = QStringLiteral("Video");
        else if (AssetLibrary::isAudioPath(entry.originalPath))
            folderName = QStringLiteral("Audio");
        else if (AssetLibrary::isImagePath(entry.originalPath))
            folderName = QStringLiteral("Images");
        subfolders.insert(entry.originalPath, folderName);
    }

    m_collectMediaCancel = 0;
    m_collectingMedia = true;
    m_collectMediaProgress = 0.0;
    emit collectingMediaChanged();
    emit collectMediaProgressChanged();

    const int generation = m_loadGeneration;
    (void)QtConcurrent::run([this, media, subfolders, dest, move, generation]() {
        const auto progress = [this](qint64 done, qint64 total) {
            if (m_collectMediaCancel.loadRelaxed())
                return false;
            const double fraction = total > 0 ? double(done) / double(total) : 0.0;
            QMetaObject::invokeMethod(
                this,
                [this, fraction]() {
                    m_collectMediaProgress = fraction;
                    emit collectMediaProgressChanged();
                },
                Qt::QueuedConnection);
            return true;
        };
        QHash<QString, QString> remap;
        int undeleted = 0;
        QString error;
        const bool ok = drift::bundle::collectToFolder(media, subfolders, dest, move, progress,
                                                       &remap, &undeleted, &error);
        QMetaObject::invokeMethod(
            this,
            [this, ok, remap, undeleted, error, move, generation]() {
                m_collectingMedia = false;
                emit collectingMediaChanged();
                if (!ok) {
                    m_app->setLastMessage(error, QStringLiteral("error"));
                    return;
                }
                // The dialog is modal, so only a project opened from outside the UI (MCP, a
                // second instance handing over a file) can get here; its paths are not these.
                if (generation != m_loadGeneration)
                    return;
                if (remap.isEmpty()) {
                    m_app->setLastMessage(tr("All media is already in that folder"), QStringLiteral("hint"));
                    return;
                }

                const drift::Project before = m_app->m_project;
                remapProjectPaths(remap);
                if (move) {
                    m_app->m_undoStack.clear();
                } else {
                    m_app->pushProjectEdit(before, tr("Collect media"));
                    m_app->settleUndoRefresh();
                }
                if (m_app->m_assetLibrary)
                    m_app->m_assetLibrary->setProject(&m_app->m_project);
                m_app->m_bin->folderModel()->setProject(&m_app->m_project);
                m_app->restoreFilmstripsAfterLoad();
                m_app->notifyTracksChanged();
                setDirty(true);

                if (undeleted > 0)
                    m_app->setLastMessage(tr("Media collected, but %n original(s) couldn’t be deleted", "",
                                      undeleted),
                                   QStringLiteral("warning"));
                else
                    m_app->setLastMessage(move ? tr("Media moved and relinked")
                                        : tr("Media copied and relinked"),
                                   QStringLiteral("success"));
            },
            Qt::QueuedConnection);
    });
}

void ProjectFileController::cancelCollectMedia()
{
    m_collectMediaCancel = 1;
}

void ProjectFileController::loadProject(const QUrl &url)
{
    // Dafin: projects from Premiere Pro and Filmora open as an untitled Dafin project. Filmora's is
    // read on a worker thread and can be cancelled; Premiere's is read here, as before.
    {
        const QString local = url.isLocalFile() ? url.toLocalFile() : url.toString();
        if (local.endsWith(QLatin1String(".prproj"), Qt::CaseInsensitive)) {
            loadPremiereProject(url);
            return;
        }
        if (local.endsWith(QLatin1String(".wfp"), Qt::CaseInsensitive)) {
            loadFilmoraProject(url);
            return;
        }
        // Dafin: a ZIP that is not a Dafin project (footage, a sticker pack) is browsed, not
        // opened: the user picks what to preview or import from it.
        if (url.isLocalFile() && drift::zipproject::isZipFile(local)
            && !drift::zipproject::isZipProject(local)) {
            emit zipBrowseRequested(url);
            return;
        }
    }
    if (!beginProjectLoad()) {
        m_app->setLastMessage(tr("Still opening a project — try again in a moment."),
                       QStringLiteral("warning"));
        return;
    }

    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    // Drop an in-flight bundle extract so it cannot land on top of this document.
    const int generation = ++m_loadGeneration;

    // Staging, reading, unpacking and parsing all run here; only applying the parsed document
    // touches the controllers, and that waits for the GUI thread in finishLoad.
    (void)QtConcurrent::run([this, url, base, generation]() {
        auto result = std::make_shared<LoadResult>();
        const auto deliver = [this, url, generation, result]() {
            QMetaObject::invokeMethod(
                this, [this, generation, url, result]() { finishLoad(generation, url, result); },
                Qt::QueuedConnection);
        };

        // The bundle reader seeks through its input and hands media paths to FFmpeg, so a SAF
        // document is staged to a real file first.
        const QString path = readTargetPath(url);
        if (path.isEmpty()) {
            result->error = tr("That project location isn’t valid");
            deliver();
            return;
        }

        // Disabled: external project imports (Premiere Pro, DaVinci Resolve/FCPXML, Kdenlive/Shotcut,
        // .mogrt, EDL, OTIO) landed in the last two weeks but need more fixing before they ship. Leave
        // the branches commented out; uncomment to re-enable once the readers are stable.
        // This is the load worker now and those importers apply on the spot, so hop them back to
        // the GUI thread when they return.
        // if (path.endsWith(QLatin1String(".prproj"), Qt::CaseInsensitive)
        //     || path.endsWith(QLatin1String(".xml"), Qt::CaseInsensitive)
        //     || drift::prproj::isPremiereProject(path)) {
        //     loadPremiereProject(url);
        //     return;
        // }
        //
        // if (path.endsWith(QLatin1String(".drp"), Qt::CaseInsensitive)
        //     || path.endsWith(QLatin1String(".fcpxml"), Qt::CaseInsensitive)
        //     || drift::resolve::isResolveProject(path)) {
        //     loadResolveProject(url);
        //     return;
        // }
        //
        // if (path.endsWith(QLatin1String(".mogrt"), Qt::CaseInsensitive)
        //     || drift::mogrt::isMogrtFile(path)) {
        //     importMogrt(url);
        //     return;
        // }
        //
        // if (path.endsWith(QLatin1String(".kdenlive"), Qt::CaseInsensitive)
        //     || path.endsWith(QLatin1String(".mlt"), Qt::CaseInsensitive)
        //     || drift::kdenlive::isKdenliveProject(path)) {
        //     loadKdenliveProject(url);
        //     return;
        // }
        //
        // if (path.endsWith(QLatin1String(".edl"), Qt::CaseInsensitive)
        //     || drift::edl::isEdlTimeline(path)) {
        //     loadEdlTimeline(url);
        //     return;
        // }
        //
        // if (path.endsWith(QLatin1String(".otio"), Qt::CaseInsensitive)
        //     || drift::otio::isOtioTimeline(path)) {
        //     loadOtioTimeline(url);
        //     return;
        // }

        if (fileStartsWithJsonObject(path)) {
            result->kind = LoadResult::Kind::Json;
            result->parsed = readProjectJsonFile(path, &result->error);
            deliver();
            return;
        }

        const bool zip = drift::zipproject::isZipFile(path);
        const std::optional<drift::bundle::BundleInfo> info =
            readProjectManifest(path, &result->error);
        if (!info) {
            deliver();
            return;
        }
        result->bundle = *info;

        if (info->embeddedBytes > 0) {
            QMetaObject::invokeMethod(
                this,
                [this, generation]() {
                    if (generation == m_loadGeneration)
                        m_app->setLastMessage(tr("Unpacking project media…"));
                },
                Qt::QueuedConnection);
            const auto progress = [this, generation](qint64 done, qint64 total) {
                const double fraction = total > 0 ? double(done) / double(total) : 0.0;
                QMetaObject::invokeMethod(
                    this,
                    [this, fraction, generation]() {
                        if (generation != m_loadGeneration)
                            return;
                        m_projectLoadProgress = fraction;
                        emit projectLoadProgressChanged();
                    },
                    Qt::QueuedConnection);
                return true;
            };
            // Named by the project's own id, which survives the round-trip, so reopening the same
            // bundle lands on the files it already unpacked.
            const QString destDir =
                QDir(base).filePath(QStringLiteral("projects/%1/media").arg(info->projectId));
            const bool extracted =
                zip ? drift::zipproject::extract(path, destDir, progress, &result->remap, &result->error)
                    : drift::bundle::extract(path, destDir, progress, &result->remap, &result->error);
            if (!extracted) {
                deliver();
                return;
            }
        }

        result->parsed = AppController::parseProjectJson(info->document, &result->error);
        deliver();
    });
}

namespace {
QString keepUnreadableRecovery(const QString &path);
} // namespace

void ProjectFileController::finishLoad(int generation, const QUrl &url,
                                       const std::shared_ptr<LoadResult> &result)
{
    if (generation != m_loadGeneration)
        return;
    if (!result->parsed) {
        m_backupBeingOpened.clear();
        m_backupStandsFor.clear();
        QString error = result->error;
        // Dafin: autosave will write over the recovery file once the person edits again, so a
        // copy of one that would not restore is put aside first. The question is then asked
        // again, because Restore / New session is still unanswered.
        if (result->kind == LoadResult::Kind::Recovery) {
            if (const QString kept = keepUnreadableRecovery(recoveryFilePath()); !kept.isEmpty())
                error = tr("%1 A copy of the recovery file was kept: %2")
                            .arg(error, QDir::toNativeSeparators(kept));
        }
        m_app->setLastMessage(error, QStringLiteral("error"));
        finishProjectLoad(false, error);
        offerBackupFor(url);
        if (result->kind == LoadResult::Kind::Recovery && m_recoveryAvailable)
            emit recoveryChanged();
        return;
    }

    if (result->kind == LoadResult::Kind::Recovery) {
        m_app->applyParsedProject(std::move(*result->parsed));
        // Restore the association with the original file (if any) and mark unsaved so
        // the user is nudged to re-save; keep the recovery file until the next save.
        setCurrentProjectPath(result->originalPath);
        setDirty(true);
        m_recoveryAvailable = false;
        m_recoveryInfo.clear();
        emit recoveryChanged();
        m_app->setProjectLayoutChosen(true);
        const QString message = tr("Recovered unsaved work");
        m_app->setLastMessage(message, QStringLiteral("success"));
        finishProjectLoad(true, message);
        return;
    }

    if (result->kind == LoadResult::Kind::Json) {
        m_app->applyParsedProject(std::move(*result->parsed));
        // Referenced media only — a previous packaged project's extraction paths must not hitch a
        // ride into the next Save.
        m_embeddedSources.clear();
        // Untitled: Save must not write a .drift bundle over this .json, and recents stay .drift.
        setCurrentProjectPath(QString());
        setDirty(true);
        discardRecoveryFile();
        m_app->setProjectLayoutChosen(true);
        const int missing = m_app->m_assetLibrary->missingCount();
        const QString message = missing > 0
            ? tr("Project JSON loaded, but %n media file(s) could not be found", nullptr, missing)
            : tr("Project JSON loaded");
        m_app->setLastMessage(message, missing > 0 ? QStringLiteral("warning") : QStringLiteral("success"));
        finishProjectLoad(true, message);
        return;
    }

    const drift::bundle::BundleInfo &bundle = result->bundle;
    const QHash<QString, QString> &remap = result->remap;
    m_pendingPathRemap = remap;
    m_app->applyParsedProject(std::move(*result->parsed));

    m_embeddedSources.clear();
    for (const drift::bundle::MediaEntry &entry : bundle.media) {
        if (entry.embedded && entry.role == drift::bundle::MediaRole::Source
            && entry.resourceOf.isEmpty())
            m_embeddedSources.insert(remap.value(entry.originalPath, entry.originalPath));
    }

    // Not the staged path: on Android that lives in the cache the startup sweep clears, and
    // Save-in-place has to write back to the document the user actually opened. projectLocation
    // upgrades the picker's one-shot grant to a persistable read+write one on the way.
    QString location = projectLocation(url);
    // Dafin: a backup opened in place of a damaged project is the project: Save writes over it, and
    // the document counts as unsaved until it does.
    const bool openedBackup = !m_backupBeingOpened.isEmpty() && url.isLocalFile()
                              && QFileInfo(url.toLocalFile()) == QFileInfo(m_backupBeingOpened);
    if (openedBackup)
        location = m_backupStandsFor;
    m_backupBeingOpened.clear();
    m_backupStandsFor.clear();
    setCurrentProjectPath(location);
    addRecentProject(location);
    if (openedBackup)
        setDirty(true);
    discardRecoveryFile();
    m_app->setProjectLayoutChosen(true);
    const int missing = m_app->m_assetLibrary->missingCount();
    const QString message = openedBackup
        ? tr("Opened the backup. Save to replace the damaged project file.")
        : missing > 0
            ? tr("Project loaded, but %n media file(s) could not be found", nullptr, missing)
            : tr("Project loaded");
    m_app->setLastMessage(message, missing > 0 ? QStringLiteral("warning") : QStringLiteral("success"));
    reportMissingAddons(bundle.addons);
    finishProjectLoad(true, message);
    if (missing > 0 && !openedBackup)
        emit missingMediaFound(missing);
}

void ProjectFileController::offerBackupFor(const QUrl &url)
{
    if (!url.isLocalFile())
        return;
    const QString path = url.toLocalFile();
    // A backup that itself fails to open is not offered more backups: that would loop.
    if (QFileInfo(path).dir().dirName() == QLatin1String("backups"))
        return;
    const QString backup = dafin::project::newestGoodBackup(path, isOpenableProject);
    if (backup.isEmpty())
        return;
    emit backupAvailable(path, backup,
                         QLocale().toString(QFileInfo(backup).lastModified(), QLocale::ShortFormat));
}

void ProjectFileController::openBackup(const QString &projectPath, const QString &backupPath)
{
    m_backupBeingOpened = backupPath;
    m_backupStandsFor = projectPath;
    loadProject(QUrl::fromLocalFile(backupPath));
}

void ProjectFileController::reportMissingAddons(const QList<drift::bundle::AddonRef> &addons)
{
    QVariantList missing;
    for (const drift::bundle::AddonRef &addon : addons) {
        if (drift::addon::installedAddon(addon.id))
            continue;
        missing.append(QVariantMap{
            {QStringLiteral("id"), addon.id},
            {QStringLiteral("name"), addon.name.isEmpty() ? addon.id : addon.name},
            {QStringLiteral("version"), addon.version},
            {QStringLiteral("kinds"), addon.kinds},
        });
    }
    if (!missing.isEmpty())
        emit missingAddons(missing);
}

void ProjectFileController::remapProjectPaths(const QHash<QString, QString> &remap)
{
    if (remap.isEmpty())
        return;

    // Tiles are keyed on the old paths, and a source that was missing is blacklisted until
    // this runs — without it a relinked clip's filmstrip never comes back.
    m_app->m_filmstripTiles.clear();
    remapPaths(m_app->m_project, remap);
}

void ProjectFileController::remapPaths(drift::Project &project, const QHash<QString, QString> &remap)
{
    if (remap.isEmpty())
        return;
    const auto repoint = [&remap](QString &path) {
        const auto it = remap.constFind(path);
        if (it == remap.constEnd())
            return false;
        path = it.value();
        return true;
    };

    for (drift::MediaAsset &asset : project.assets()) {
        if (repoint(asset.path)) {
            asset.thumbnailPath.clear();
            asset.filmstripPath.clear();
            drift::stampSourceFingerprint(asset);
        }
    }

    // A relinked copy has a new path and mtime, which the fingerprint reads as a different file.
    // The size still has to agree: the transcript is only carried over for the same bytes.
    QHash<QString, drift::TranscriptPtr> transcripts = project.transcripts();
    for (auto it = transcripts.begin(); it != transcripts.end(); ++it) {
        if (!it.value())
            continue;
        QString path = it.value()->source.path;
        if (!repoint(path))
            continue;
        const drift::SourceFingerprint moved = drift::SourceFingerprint::of(path);
        if (moved.size != it.value()->source.size)
            continue;
        auto updated = std::make_shared<drift::Transcript>(*it.value());
        updated->source = moved;
        it.value() = std::move(updated);
    }
    project.setTranscripts(transcripts);

    project.forEachTrackList([&](QList<drift::Track> &tracks) {
        for (drift::Track &track : tracks) {
            for (drift::Clip &clip : track.clips) {
                // Masks live on adjustment clips, which this flat walk already covers.
                repoint(clip.mask.mediaPath);
                repoint(clip.mask.mediaFgrPath);
                repoint(clip.mask.brushOrderPath);
                repoint(clip.mask.brushBasePath);
                for (QString &patch : clip.mask.mediaPatches)
                    repoint(patch);
                repoint(clip.faceTrackPath);
                repoint(clip.depthPath);
                repoint(clip.legacyStabilizePath);
                repoint(clip.mogrt.templatePath);
                // Dafin: the models placed inside a 3D scene clip.
                for (drift::Model3dObject &object : clip.model3d.objects)
                    repoint(object.path);
                // Dafin: animations taken from other files.
                for (drift::Model3dAnimationRef &animation : clip.model3d.animations) {
                    if (animation.isImported())
                        repoint(animation.file);
                }
                for (drift::VectorSlotValue &slot : clip.vector.slotValues) {
                    if (slot.type == drift::VectorSlotValue::Type::Image)
                        repoint(slot.image);
                }
                for (drift::TextShadingLayer &layer : clip.textStyle.layers)
                    repoint(layer.paint.texture.path);
                for (drift::TextShadingLayer &layer : clip.shapeStyle.layers)
                    repoint(layer.paint.texture.path);
                for (drift::Effect &effect : clip.effects) {
                    const EffectPresetEntry *def = effectDefForId(effect.catalogId);
                    if (!def)
                        continue;
                    for (const drift::EffectParamSpec &spec : def->meta.parameters) {
                        if (!spec.isFilePath())
                            continue;
                        auto it = effect.parameters.find(spec.key);
                        if (it == effect.parameters.end())
                            continue;
                        QString path = it.value().toString();
                        if (repoint(path))
                            it.value() = path;
                    }
                }
                if (repoint(clip.path)) {
                    // Cache renders keyed on the old path; AssetLibrary and
                    // restoreFilmstripsAfterLoad regenerate them for the new one.
                    clip.thumbnailPath.clear();
                    clip.filmstripPath.clear();
                    // The renderer reads the vector document via clip.vector, not clip.path.
                    if (clip.type == drift::ClipType::Vector && !clip.vector.isInline())
                        clip.vector.path = clip.path;
                    if (clip.type == drift::ClipType::Model3d)
                        clip.model3d.path = clip.path;
                    if (clip.type == drift::ClipType::Pdf)
                        clip.pdf.path = clip.path;
                }
            }
        }
    });
}

void ProjectFileController::rehydrateMissingSources()
{
#ifdef Q_OS_ANDROID
    // <AppData>/imports is where every SAF import lands, and nothing sweeps it — so a missing file
    // means the whole app-storage tree went (uninstall, "clear storage") or the project came from
    // another device. The document the media was picked from is the only way back.
    QList<QUrl> pending;
    QStringList missingPaths;
    for (const drift::MediaAsset &asset : m_app->m_project.assets()) {
        if (asset.sourceUri.isEmpty() || QFileInfo::exists(asset.path))
            continue;
        pending.append(QUrl(asset.sourceUri));
        missingPaths.append(asset.path);
    }
    if (pending.isEmpty())
        return;

    const int generation = ++m_loadGeneration;
    auto *watcher = new QFutureWatcher<QHash<QString, QString>>(this);
    connect(watcher, &QFutureWatcher<QHash<QString, QString>>::finished, this,
            [this, watcher, generation]() {
                watcher->deleteLater();
                // Another project opened while the copies ran; this one's paths are gone.
                if (generation != m_loadGeneration)
                    return;

                const QHash<QString, QString> remap = watcher->result();
                if (remap.isEmpty())
                    return;

                // Rewrites the assets, the clips' duplicated paths, matte and face-track paths and
                // every file-path effect param, and clears the caches keyed on the old ones.
                remapProjectPaths(remap);

                // remapProjectPaths edits the document directly, so the bin and the timeline have
                // to be told; a load has already cleared undo, and a restored file is not an edit.
                if (m_app->m_assetLibrary)
                    m_app->m_assetLibrary->setProject(&m_app->m_project);
                m_app->m_bin->folderModel()->setProject(&m_app->m_project);
                m_app->restoreFilmstripsAfterLoad();
                m_app->notifyTracksChanged();
            });

    watcher->setFuture(QtConcurrent::run([pending, missingPaths]() {
        QHash<QString, QString> remap;
        for (int i = 0; i < pending.size(); ++i) {
            // Empty when the grant expired or the user revoked it, or the document is simply gone.
            // The asset then stays missing, which is exactly where it was a moment ago.
            const QString restored = materializeContentUrl(pending.at(i));
            if (!restored.isEmpty())
                remap.insert(missingPaths.at(i), restored);
        }
        return remap;
    }));
#endif
}

void ProjectFileController::newProject(bool silent)
{
    m_app->setPlaying(false);
    m_app->resetSessionState();
    // Whole-document replacement rather than resetToDefaultTimeline(), which only clears the
    // tracks — the asset pool, name, canvas size, bookmarks, work area and background all used to
    // survive into the "new" project.
    m_app->m_project = drift::Project{};
    m_app->m_project.setAuthor(QSettings().value(QStringLiteral("authorName")).toString());
    m_embeddedSources.clear();
    if (m_app->m_assetLibrary)
        m_app->m_assetLibrary->setProject(&m_app->m_project, true);
    m_app->m_bin->folderModel()->setProject(&m_app->m_project);
    m_app->m_bin->setCurrentFolderId(QString());
    m_app->m_playback.setProject(&m_app->m_project);
    m_app->m_undoStack.clear();
    m_app->clearSelection();
    m_app->setPlayheadUs(0);
    setCurrentProjectPath(QString());
    // Per-project editor prefs: these travel in the project file, so they belong to the document
    // that was just discarded. Same defaults applyProjectJson falls back to.
    m_app->m_snapEnabled = true;
    m_app->m_rippleEnabled = false;
    m_app->m_allowClipOverlap = false;
    m_app->setLoopWorkAreaEnabled(false);
    m_app->setMediaGridMode(true);
    m_app->m_preferences->setAudioMixerVisible(false);
    setDirty(false);
    discardRecoveryFile();
    sweepBrushMattes();
    // Always notify — even when already false — so the layout chooser reopens
    // after "Decide later" + New Project.
    m_app->m_projectLayoutChosen = false;
    emit m_app->projectLayoutChosenChanged();
    emit m_app->snapEnabledChanged();
    emit m_app->rippleEnabledChanged();
    emit m_app->allowClipOverlapChanged();
    m_app->notifyTracksChanged();
    emit m_app->sequenceTabsChanged();
    emit m_app->bookmarksChanged();
    emit m_app->workAreaChanged();
    emit projectNameChanged();
    emit projectMetadataChanged();
    emit backgroundChanged();
    if (!silent)
        m_app->setLastMessage(tr("New project"));
}

void ProjectFileController::openRecentProject(const QString &path)
{
    if (path.isEmpty())
        return;
    // Recents hold a SAF document as its encoded URI, which fromLocalFile would mangle.
    loadProject(m_app->fileUrl(path));
}

QVariantList ProjectFileController::recentProjects() const
{
    QSettings settings;
    const QStringList paths = settings.value(QStringLiteral("recentProjects")).toStringList();
    QVariantMap ids = settings.value(QStringLiteral("recentProjectIds")).toMap();
    const QString thumbDir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                                 .filePath(QStringLiteral("thumbs"));
    bool idsChanged = false;
    QVariantList out;
    for (const QString &path : paths) {
        const bool isContent = path.startsWith(QLatin1String("content://"), Qt::CaseInsensitive);
        QString id = ids.value(path).toString();
        if (id.isEmpty() && !isContent && QFileInfo::exists(path)) {
            QString error;
            if (const auto manifest = readProjectManifest(path, &error)) {
                id = manifest->projectId;
                ids.insert(path, id);
                idsChanged = true;
            }
        }
        const QString thumbPath = id.isEmpty() ? QString() : QDir(thumbDir).filePath(id + QStringLiteral(".jpg"));
        const QString thumbnail =
            !thumbPath.isEmpty() && QFileInfo::exists(thumbPath) ? QUrl::fromLocalFile(thumbPath).toString()
                                                                 : QString();
        if (isContent) {
            // QFileInfo knows nothing about a document id, so every Android recent used to render
            // as "(missing)". The provider is the only thing that can answer either question.
            out.append(QVariantMap{
                {QStringLiteral("path"), path},
                {QStringLiteral("name"), AndroidUri::displayName(QUrl(path))},
                {QStringLiteral("exists"), projectLocationExists(path)},
                {QStringLiteral("thumbnail"), thumbnail},
                {QStringLiteral("modified"), QDateTime()},
                {QStringLiteral("sizeBytes"), qint64(0)},
            });
            continue;
        }
        const QFileInfo info(path);
        // Dafin: length (and a picture when Dafin kept none) from the project finder's reading.
        const ProjectScanner::Info scanned = m_scanner->info(path);
        const bool scannedCurrent = scanned.inspected && info.exists()
                                    && scanned.modified.toMSecsSinceEpoch() == info.lastModified().toMSecsSinceEpoch();
        const QString cover = thumbnail.isEmpty() && scannedCurrent && !scanned.cover.isEmpty()
                                  ? QUrl::fromLocalFile(scanned.cover).toString()
                                  : thumbnail;
        out.append(QVariantMap{
            {QStringLiteral("path"), path},
            {QStringLiteral("name"), info.fileName()},
            {QStringLiteral("exists"), info.exists()},
            {QStringLiteral("thumbnail"), cover},
            {QStringLiteral("modified"), info.exists() ? info.lastModified() : QDateTime()},
            {QStringLiteral("sizeBytes"), info.exists() ? info.size() : qint64(0)},
            {QStringLiteral("kind"), ProjectScanner::kindFor(path)},
            {QStringLiteral("durationUs"), scannedCurrent ? double(scanned.durationUs) : 0.0},
        });
    }
    if (idsChanged)
        settings.setValue(QStringLiteral("recentProjectIds"), ids);
    return out;
}

QObject *ProjectFileController::scannerObject() const
{
    return m_scanner;
}

void ProjectFileController::queueSaveThumbnail(const QString &location)
{
    // Compositing drives the decoder pool that playback is also using, so a save while playing
    // simply goes without a new thumbnail rather than interrupting it.
    if (location.isEmpty() || m_isolatedSession || m_app->m_playing || m_app->m_project.tracks().isEmpty())
        return;
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        return;
    const QString projectId = m_app->m_project.id();
    const QString outPath = QDir(base).filePath(QStringLiteral("thumbs/%1.jpg").arg(projectId));
    {
        QSettings settings;
        QVariantMap ids = settings.value(QStringLiteral("recentProjectIds")).toMap();
        ids.insert(location, projectId);
        settings.setValue(QStringLiteral("recentProjectIds"), ids);
        // Dafin: a thumbnail the user picked with a screenshot ("Set the snapshot as thumbnail")
        // stays; saving does not draw a new one over it.
        if (settings.value(QStringLiteral("pinnedThumbnails/%1").arg(projectId), false).toBool())
            return;
    }

    const drift::TimeUs playheadUs = m_app->m_playheadUs;
    const double previewScale = m_app->m_project.width() > 640 ? 640.0 / m_app->m_project.width() : 1.0;
    const auto snapshot = std::make_shared<const drift::Project>(m_app->m_project.detachedCopy());
    const QPointer<ProjectFileController> self(this);
    (void)QtConcurrent::run([self, snapshot, playheadUs, previewScale, outPath]() {
        FrameCompositor compositor;
        compositor.setProject(snapshot.get());
        FrameCompositor::RenderOptions options;
        options.previewScale = previewScale;
        QImage frame = compositor.compositeAt(playheadUs, options);
        if (frame.isNull())
            return;
        if (frame.width() > 320)
            frame = frame.scaledToWidth(320, Qt::SmoothTransformation);
        QDir().mkpath(QFileInfo(outPath).absolutePath());
        if (!frame.convertToFormat(QImage::Format_RGB32).save(outPath, "JPEG", 85))
            return;
        if (self)
            QMetaObject::invokeMethod(self, [self]() { if (self) emit self->recentProjectsChanged(); }, Qt::QueuedConnection);
    });
}

void ProjectFileController::addRecentProject(const QString &path)
{
    if (path.isEmpty() || m_isolatedSession)
        return;
    QSettings settings;
    QStringList paths = settings.value(QStringLiteral("recentProjects")).toStringList();
    paths.removeAll(path);
    paths.prepend(path);
    while (paths.size() > kMaxRecentProjects)
        paths.removeLast();
    settings.setValue(QStringLiteral("recentProjects"), paths);
    // Dafin: the recents keep ten; downloads stay for as long as any of these projects exists.
    QStringList known = settings.value(QStringLiteral("downloadProjects")).toStringList();
    known.removeAll(path);
    known.prepend(path);
    while (known.size() > kMaxDownloadProjects)
        known.removeLast();
    settings.setValue(QStringLiteral("downloadProjects"), known);
    emit recentProjectsChanged();
}

void ProjectFileController::clearRecentProjects()
{
    QSettings settings;
    settings.remove(QStringLiteral("recentProjects"));
    emit recentProjectsChanged();
}

void ProjectFileController::removeRecentProject(const QString &path)
{
    if (path.isEmpty())
        return;
    QSettings settings;
    QStringList paths = settings.value(QStringLiteral("recentProjects")).toStringList();
    if (paths.removeAll(path) == 0)
        return;
    settings.setValue(QStringLiteral("recentProjects"), paths);
    emit recentProjectsChanged();
}

bool ProjectFileController::deleteProjectFile(const QString &path)
{
    if (path.isEmpty() || path.startsWith(QLatin1String("content://"), Qt::CaseInsensitive))
        return false;
    // Already gone (a "missing" card): nothing to trash, just forget it.
    if (QFileInfo::exists(path) && !QFile::moveToTrash(path))
        return false;
    removeRecentProject(path);
    if (m_scanner)
        m_scanner->hide(path);
    return true;
}

bool ProjectFileController::relocateRecentProject(const QString &oldPath, const QUrl &newLocation)
{
    if (oldPath.isEmpty() || !newLocation.isLocalFile())
        return false;
    const QString newPath = newLocation.toLocalFile();
    if (newPath.isEmpty() || newPath == oldPath || !QFileInfo(newPath).isFile())
        return false;
    QSettings settings;
    QStringList paths = settings.value(QStringLiteral("recentProjects")).toStringList();
    const int index = paths.indexOf(oldPath);
    if (index < 0)
        return false;
    // The new place may already be in the list: keep one entry, at the old one's position.
    paths.removeAll(newPath);
    paths.replace(paths.indexOf(oldPath), newPath);
    settings.setValue(QStringLiteral("recentProjects"), paths);
    QVariantMap ids = settings.value(QStringLiteral("recentProjectIds")).toMap();
    if (ids.contains(oldPath)) {
        ids.insert(newPath, ids.take(oldPath));
        settings.setValue(QStringLiteral("recentProjectIds"), ids);
    }
    emit recentProjectsChanged();
    return true;
}

void ProjectFileController::setDirty(bool dirty)
{
    if (dirty)
        ++m_dirtyRevision;
    if (m_dirty == dirty)
        return;
    m_dirty = dirty;
    emit dirtyChanged();
}

void ProjectFileController::setCurrentProjectPath(const QString &path)
{
    if (m_currentProjectPath == path)
        return;
    m_currentProjectPath = path;
    // Cleared by newProject(); set after load/save/package so next launch can reopen.
    if (!m_isolatedSession)
        QSettings().setValue(QStringLiteral("lastSessionPath"), path);
    emit currentProjectPathChanged();
}

drift::refs::Collection ProjectFileController::liveMediaReferences() const
{
    using namespace drift::refs;
    Collection all = collectProject(m_app->m_project, Place::Current);
    const drift::HistoryCapture capture = drift::captureHistory(m_app->m_undoStack);
    if (capture.steps.size() < m_app->m_undoStack.count())
        all.markIncomplete(QStringLiteral("an undo step holds no project snapshot"));
    int step = 0;
    for (const drift::HistoryCapture::Step &s : capture.steps) {
        const QString label = QStringLiteral("step %1").arg(++step);
        if (s.before)
            all.merge(collectProject(s.before->project(), Place::History, label));
        if (s.after)
            all.merge(collectProject(s.after->project(), Place::History, label));
    }
    // The worker writing a save still reads the media the captured copy names, which may differ
    // from the live project by now.
    if (m_saveInFlight || !m_queuedSaves.isEmpty() || m_saveWrite.isRunning())
        all.markIncomplete(QStringLiteral("a project save is still being written"));
    return all;
}

drift::refs::Collection ProjectFileController::allMediaReferences() const
{
    using namespace drift::refs;
    Collection all = liveMediaReferences();
    if (drift::instances::otherInstanceRunning())
        all.markIncomplete(QStringLiteral("another Dafin is running"));

    const auto readBundle = [&all](const QString &path, Place place) {
        QString error;
        if (!addProjectReferences(all, path, place, &error))
            all.markIncomplete(QStringLiteral("cannot read %1 (%2)").arg(QDir::toNativeSeparators(path), error));
    };

    QStringList projects;
    for (const QVariant &entry : recentProjects())
        projects.append(entry.toMap().value(QStringLiteral("path")).toString());
    projects.append(m_currentProjectPath);
    projects.removeAll(QString());
    projects.removeDuplicates();
    for (const QString &path : std::as_const(projects)) {
        // A recent that cannot be found may be on a drive that is not plugged in: it still counts,
        // so nothing is decided without it (as sweepExtractionDirs does).
        readBundle(path, Place::SavedProject);
        for (const QString &backup : dafin::project::backupsOf(path))
            readBundle(backup, Place::Backup);
    }

    const QString recovery = recoveryFilePath();
    if (QFileInfo::exists(recovery)) {
        QString error;
        const QByteArray json = readRecoveryJson(recovery, &error);
        if (json.isEmpty())
            all.markIncomplete(QStringLiteral("cannot read the recovery file (%1)").arg(error));
        else
            all.merge(collectDocument(json, Place::Recovery, recovery));
    }

    // Agent history snapshots (McpController) are project documents an agent can restore.
    const QDir snapshots(AppController::historySnapshotDir());
    for (const QFileInfo &file : snapshots.entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        QFile in(file.absoluteFilePath());
        if (!in.open(QIODevice::ReadOnly)) {
            all.markIncomplete(QStringLiteral("cannot read %1").arg(file.absoluteFilePath()));
            continue;
        }
        all.merge(collectDocument(in.readAll(), Place::History, file.absoluteFilePath()));
    }
    return all;
}

// Dafin: what keeps a downloaded file on disk. The rule: a project saved on this computer uses it.
//
// While quitting, the open project and its undo history do not count: what was saved is read from
// disk, and what was not saved is being thrown away (unsaved work that must survive is in the
// recovery file). A project that is no longer where it was (deleted, or moved to a USB stick) does
// not count either. Its .drift carries the downloads it was saved with.
drift::refs::Collection ProjectFileController::downloadReferences(const QStringList &candidates, bool closing) const
{
    using namespace drift::refs;
    Collection all;
    if (!closing) {
        all = liveMediaReferences();
    } else if (m_saveInFlight || !m_queuedSaves.isEmpty() || m_saveWrite.isRunning()) {
        all.markIncomplete(QStringLiteral("a project save is still being written"));
    }
    if (drift::instances::otherInstanceRunning())
        all.markIncomplete(QStringLiteral("another Dafin is running"));

    QStringList projects;
    for (const QVariant &entry : recentProjects())
        projects.append(entry.toMap().value(QStringLiteral("path")).toString());
    projects.append(m_currentProjectPath);
    projects.append(QSettings().value(QStringLiteral("downloadProjects")).toStringList());
    projects.removeAll(QString());
    projects.removeDuplicates();

    bool oneIsGone = false;
    for (const QString &path : std::as_const(projects)) {
        const bool isContent = path.startsWith(QLatin1String("content://"), Qt::CaseInsensitive);
        if (!isContent && !QFileInfo::exists(path)) {
            oneIsGone = true;
            continue;
        }
        QString error;
        if (!addProjectReferences(all, path, Place::SavedProject, &error)) {
            // It is there but cannot be read, so what it uses is unknown: keep everything.
            all.markIncomplete(QStringLiteral("cannot read %1 (%2)").arg(QDir::toNativeSeparators(path), error));
            continue;
        }
        for (const QString &backup : dafin::project::backupsOf(path))
            addProjectReferences(all, backup, Place::Backup, &error);
    }

    // A project that is gone from its old place may only have moved on this computer: look at
    // what the start screen's project finder found, if anything would otherwise be deleted.
    if (oneIsGone && m_scanner && decideKeep(candidates, all).keep.size() < candidates.size()) {
        for (const QVariant &entry : m_scanner->projects()) {
            const QVariantMap found = entry.toMap();
            const QString path = found.value(QStringLiteral("path")).toString();
            QString error;
            if (found.value(QStringLiteral("kind")).toString() == QLatin1String("dafin") && !projects.contains(path))
                addProjectReferences(all, path, Place::SavedProject, &error); // unreadable: not ours
        }
    }

    const QString recovery = recoveryFilePath();
    if (QFileInfo::exists(recovery)) {
        QString error;
        const QByteArray json = readRecoveryJson(recovery, &error);
        if (json.isEmpty())
            all.markIncomplete(QStringLiteral("cannot read the recovery file (%1)").arg(error));
        else
            all.merge(collectDocument(json, Place::Recovery, recovery));
    }

#ifndef Q_OS_ANDROID
    // A paused export can be resumed after a restart, and reads the media its snapshot names.
    for (const SegmentedExport::PendingJob &job : SegmentedExport::pendingJobs()) {
        QFile snapshot(QDir(job.dir).filePath(QStringLiteral("project.json")));
        if (snapshot.open(QIODevice::ReadOnly))
            all.merge(collectDocument(snapshot.readAll(), Place::PendingSave, job.dir));
    }
#endif
    return all;
}

bool ProjectFileController::addProjectReferences(drift::refs::Collection &all, const QString &path,
                                                 drift::refs::Place place, QString *error)
{
    using namespace drift::refs;
    const auto info = readProjectManifest(path, error);
    if (!info)
        return false;
    QList<ManifestEntry> media;
    for (const drift::bundle::MediaEntry &entry : info->media) {
        const bool derived = entry.role == drift::bundle::MediaRole::Matte
                             || entry.role == drift::bundle::MediaRole::FaceTrack
                             || entry.role == drift::bundle::MediaRole::Depth
                             || entry.role == drift::bundle::MediaRole::Stabilized;
        media.append({entry.originalPath, entry.resourceOf, derived,
                      entry.role == drift::bundle::MediaRole::Model3d});
    }
    all.merge(collectManifest(media, place, path));
    all.merge(collectDocument(info->document, place, path));
    return true;
}

QString ProjectFileController::recoveryFilePath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    // One zstd frame of JSON (older builds wrote plain JSON here, and it still reads), not a
    // bundle: this is an internal crash snapshot written every few seconds and
    // never opened through the file dialog, so it must not repack the project's media.
    return dir + QStringLiteral("/recovery/autosave.json");
}

void ProjectFileController::flushRecoverySnapshot()
{
    // Same two things aboutToQuit does, because on Android it never runs: without the settings
    // write, "reopen last project at startup" also silently never has a path to reopen.
    if (!m_isolatedSession)
        QSettings().setValue(QStringLiteral("lastSessionPath"), m_currentProjectPath);
    if (m_dirty)
        writeRecoveryFile();
}
namespace {

// Serializes and writes a recovery file to a temp sibling of `path`. Returns the temp path, or an
// empty string on failure. Runs on any thread: everything it reads is its own copy.
//
// Dafin: streamed. The snapshot is the project plus every kept undo state, each a whole project
// (~350 MB of JSON at 900 clips), and it used to be built as one QJsonObject, one text and one
// compressed copy: well over a gigabyte at once, every autosave, on a worker whose freed memory
// the allocator kept. Now the project part is serialised alone, then each undo state is
// serialised, compressed and dropped in turn (AppController::writeHistoryJson), so the peak is one
// state. The file holds the same JSON as before, in one zstd frame without a stated size.
QString writeRecoveryTemp(const drift::Project &project, QJsonObject session,
                          const drift::HistoryCapture &history, const QJsonObject &meta,
                          const QString &path)
{
    QJsonObject root = project.toJson();
    for (auto it = session.constBegin(); it != session.constEnd(); ++it)
        root.insert(it.key(), it.value());
    dafin::project::stampVersion(root);
    root.insert(QStringLiteral("__recovery"), meta);

    // The sidecar lists every string in the snapshot; the undo states' strings are gathered as
    // each state goes by.
    QSet<QString> strings;
    collectJsonStrings(root, &strings);
    QByteArray head = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (head.size() < 2 || !head.endsWith('}'))
        return {};

    // Write to a temp sibling and rename so a crash mid-write can't corrupt the recovery file
    // itself. Dafin: the temp file is itself written atomically (flushed to disk before it exists
    // under its name), so a power cut can't leave a short one to be renamed into place.
    const QString tmpPath = path + QStringLiteral(".tmp");
    QSaveFile file(tmpPath);
    if (!file.open(QIODevice::WriteOnly))
        return {};
    // A low level: this runs every minute or so, and the long-range window is what shrinks a
    // history of near-identical states, not the level. The window spans about two states.
    drift::bundle::TextCompressStream stream(&file, 3, drift::bundle::TextCompressStream::windowLogFor(head.size()));
    bool ok = true;
    if (history.steps.isEmpty()) {
        ok = stream.write(head);
    } else {
        head.chop(1); // the root's closing brace: "undoHistory" goes in before it
        ok = stream.write(head) && stream.write(",\"undoHistory\":")
             && AppController::writeHistoryJson(
                 history, [&stream](QByteArrayView text) { return stream.write(text); },
                 [&strings](const QJsonObject &state) { collectJsonStrings(state, &strings); }, &strings)
             && stream.write("}");
        if (ok) {
            for (const drift::HistoryCapture::Step &step : history.steps)
                strings.insert(step.text);
        }
    }
    head.clear();
    if (!ok || !stream.finish() || !file.flush()) {
        file.cancelWriting();
        return {};
    }
    if (!file.commit())
        return {};
    // The sidecar goes beside it and is promoted with it; a failed write only costs the fast path.
    dafin::project::atomicWrite(recoverySidecarPath(path) + QStringLiteral(".tmp"),
                                QJsonDocument(recoverySidecarFor(root, QFileInfo(tmpPath).size(), strings))
                                    .toJson(QJsonDocument::Compact));
    return tmpPath;
}

void promoteRecoveryTemp(const QString &tmpPath, const QString &path)
{
    // One rename over the old file: there is never a moment with no recovery file.
    dafin::project::atomicReplace(tmpPath, path);
    // Dafin: then its sidecar. Between the two renames the sidecar's size does not match, so
    // readers fall back to the snapshot itself rather than trust a stale one.
    const QString sidecarTmp = recoverySidecarPath(path) + QStringLiteral(".tmp");
    if (!tmpPath.isEmpty() && QFile::exists(sidecarTmp))
        dafin::project::atomicReplace(sidecarTmp, recoverySidecarPath(path));
}

// Dafin: copies a recovery file that would not restore to a sibling named after its content, so
// trying again does not pile up copies. Returns the copy's path, or an empty string.
QString keepUnreadableRecovery(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha1);
    if (!hash.addData(&file))
        return {};
    const QString kept = QFileInfo(path).absolutePath() + QStringLiteral("/unreadable-")
                         + QString::fromLatin1(hash.result().toHex().left(12)) + QStringLiteral(".json");
    if (QFile::exists(kept) || QFile::copy(path, kept))
        return kept;
    return {};
}

constexpr int kDiscardedRecoveriesKept = 3;

// Dafin: a crash snapshot that is being thrown away unsaved (New session, an import, opening
// another project, Don't Save, a snapshot older than its project) is moved to a discarded/ folder
// beside it instead of deleted, so one wrong click no longer costs the work. Only the newest few
// stay. Its sidecar is just a start-up cache and is left for deleteRecoveryFile() to remove.
void keepDiscardedRecovery(const QString &path)
{
    if (!QFile::exists(path))
        return;
    const QString folder = QFileInfo(path).absolutePath() + QStringLiteral("/discarded");
    if (!QDir().mkpath(folder))
        return;
    // Names sort by time; a clash moves on by a millisecond so the order holds.
    QDateTime when = QDateTime::currentDateTime();
    QString target;
    do {
        target = folder + QStringLiteral("/autosave-")
                 + when.toString(QStringLiteral("yyyyMMdd-HHmmss-zzz")) + QStringLiteral(".json");
        when = when.addMSecs(1);
    } while (QFile::exists(target));
    // A failed move leaves the file for the caller's delete, as before.
    if (!QFile::rename(path, target))
        return;
    const QStringList newestFirst = QDir(folder).entryList({QStringLiteral("autosave-*.json")}, QDir::Files,
                                                           QDir::Name | QDir::Reversed);
    for (qsizetype i = kDiscardedRecoveriesKept; i < newestFirst.size(); ++i)
        QFile::remove(folder + QLatin1Char('/') + newestFirst.at(i));
}

} // namespace

void ProjectFileController::writeRecoveryFile(bool synchronous)
{
    // There is one recovery file per user: an isolated instance writing it would replace
    // the snapshot of the user's own unsaved work.
    if (m_isolatedSession)
        return;
    // Dafin: a crash snapshot still waiting for Restore / New session is the only copy of that
    // work. The tick, an interrupted quit or an edit made before answering must not replace it
    // with the current (maybe empty) session; it goes only when the person answers.
    if (m_recoveryAvailable)
        return;
    const QString path = recoveryFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    QJsonObject meta;
    meta.insert(QStringLiteral("originalPath"), m_currentProjectPath);
    meta.insert(QStringLiteral("projectName"), m_app->m_project.name());
    meta.insert(QStringLiteral("savedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    const QJsonObject session = m_app->sessionJson();

    const quint64 revision = m_dirtyRevision;
    if (synchronous) {
        // Waits on the worker only: its continuation needs this thread's event loop.
        m_recoveryWrite.waitForFinished();
        ++m_recoveryGeneration;
        const QString tmpPath = writeRecoveryTemp(
            m_app->m_project, session,
            drift::recentHistory(drift::captureHistory(m_app->m_undoStack), kRecoveryHistorySteps),
            meta, path);
        promoteRecoveryTemp(tmpPath, path);
        m_recoveryCurrent = !tmpPath.isEmpty();
        m_recoveryDirtyRevision = revision;
        return;
    }

    // Serializing a large project took tens of milliseconds on the GUI thread every 15 seconds,
    // playing or not. The snapshot playback already keeps is reused when it is current, so the
    // only GUI-thread cost left is the session fields above.
    if (m_recoveryWrite.isRunning())
        return;
    std::shared_ptr<const drift::Project> snapshot = m_app->m_playback.projectSnapshot(&m_app->m_project);
    if (!snapshot)
        snapshot = std::make_shared<const drift::Project>(m_app->m_project.detachedCopy());
    const drift::HistoryCapture history =
        drift::recentHistory(drift::captureHistory(m_app->m_undoStack), kRecoveryHistorySteps);
    const quint64 generation = m_recoveryGeneration;
    m_recoveryWrite = QtConcurrent::run([snapshot, session, history, meta, path] {
        QString tmp = writeRecoveryTemp(*snapshot, session, history, meta, path);
        // Dafin: the serialised states were freed on this worker; give the memory back.
        drift::resources::releaseFreedMemory();
        return tmp;
    });
    m_recoveryWrite.then(this, [this, generation, revision, path](const QString &tmpPath) {
        // The file was deleted (a save, a new project) while this was being written.
        if (generation != m_recoveryGeneration) {
            if (!tmpPath.isEmpty())
                QFile::remove(tmpPath);
            return;
        }
        promoteRecoveryTemp(tmpPath, path);
        // A failed write is retried on the next tick.
        m_recoveryCurrent = !tmpPath.isEmpty();
        m_recoveryDirtyRevision = revision;
    });
}

void ProjectFileController::deleteRecoveryFile()
{
    ++m_recoveryGeneration;
    m_recoveryCurrent = false;
    const QString path = recoveryFilePath();
    if (!m_isolatedSession && QFile::exists(path))
        QFile::remove(path);
    if (!m_isolatedSession)
        QFile::remove(recoverySidecarPath(path));
    if (m_recoveryAvailable) {
        m_recoveryAvailable = false;
        m_recoveryInfo.clear();
        emit recoveryChanged();
    }
}

void ProjectFileController::discardRecoveryFile()
{
    // An isolated instance neither writes nor owns the user's snapshot (deleteRecoveryFile).
    if (!m_isolatedSession)
        keepDiscardedRecovery(recoveryFilePath());
    deleteRecoveryFile();
}

void ProjectFileController::snapshotBeforeExport()
{
    // The tick skips while an export renders, which can be long: without this the edits made since
    // the last snapshot would have none until it ends. Async, so the export start is not held up.
    if (!m_dirty || (m_recoveryCurrent && m_recoveryDirtyRevision == m_dirtyRevision))
        return;
    writeRecoveryFile();
}

void ProjectFileController::detectRecoveryFile()
{
    if (m_isolatedSession)
        return;
    const QString path = recoveryFilePath();
    if (!QFile::exists(path))
        return;

    const std::optional<QJsonObject> sidecar = readRecoverySidecar(path);
    const QJsonObject meta = sidecar ? sidecar->value(QStringLiteral("meta")).toObject()
                                     : QJsonDocument::fromJson(readRecoveryJson(path)).object()
                                           .value(QStringLiteral("__recovery")).toObject();
    // Dafin: a snapshot older than the project it was taken of (saved after it, then the app died
    // before the snapshot was cleared) holds nothing the saved file doesn't — don't ask about it.
    if (!dafin::project::recoveryIsNewer(path, meta.value(QStringLiteral("originalPath")).toString())) {
        keepDiscardedRecovery(path);
        QFile::remove(path);
        QFile::remove(recoverySidecarPath(path));
        return;
    }
    m_recoveryInfo = QVariantMap{
        {QStringLiteral("originalPath"), meta.value(QStringLiteral("originalPath")).toString()},
        {QStringLiteral("projectName"), meta.value(QStringLiteral("projectName")).toString()},
        {QStringLiteral("savedAt"), meta.value(QStringLiteral("savedAt")).toString()},
    };
    m_recoveryAvailable = true;
    emit recoveryChanged();
}

void ProjectFileController::restoreAutosave()
{
    const QString path = recoveryFilePath();
    if (!QFileInfo::exists(path)) {
        m_app->setLastMessage(tr("No recovery file found"), QStringLiteral("warning"));
        return;
    }
    if (!beginProjectLoad()) {
        m_app->setLastMessage(tr("Still opening a project — try again in a moment."),
                       QStringLiteral("warning"));
        return;
    }

    const QString originalPath = m_recoveryInfo.value(QStringLiteral("originalPath")).toString();
    const int generation = ++m_loadGeneration;
    (void)QtConcurrent::run([this, path, originalPath, generation]() {
        auto result = std::make_shared<LoadResult>();
        result->kind = LoadResult::Kind::Recovery;
        result->originalPath = originalPath;
        result->parsed = readRecoveryFile(path, &result->error);
        QMetaObject::invokeMethod(
            this, [this, generation, result]() { finishLoad(generation, QUrl(), result); },
            Qt::QueuedConnection);
    });
}

void ProjectFileController::discardAutosave()
{
    // Fresh timeline and clear the autosave snapshot from the previous session.
    newProject();
    m_app->setLastMessage(tr("Started new session"));
}

void ProjectFileController::setIsolatedSession(bool isolated)
{
    m_isolatedSession = isolated;
    // AppController's constructor already looked for the user's recovery file; an isolated
    // instance must not offer it.
    if (isolated && m_recoveryAvailable) {
        m_recoveryAvailable = false;
        m_recoveryInfo.clear();
        emit recoveryChanged();
    }
}

bool ProjectFileController::restoreLastSessionIfEnabled()
{
    if (m_isolatedSession || !m_app->m_preferences->reopenLastProject())
        return false;

    // Unsaved (or crashed) session takes priority over the last clean .drift path.
    if (m_recoveryAvailable) {
        restoreAutosave();
        return true;
    }

    const QString path = QSettings().value(QStringLiteral("lastSessionPath")).toString();
    if (path.isEmpty() || !projectLocationExists(path))
        return false;

    // fileUrl, not fromLocalFile: lastSessionPath mirrors currentProjectPath, which on Android is
    // the encoded content:// URI projectLocation() stored — fromLocalFile turns that into
    // "file:///content:/…" and the load fails with "That project location isn't valid".
    loadProject(m_app->fileUrl(path));
    return true;
}

QUrl ProjectFileController::startupProjectUrlFromArguments(const QStringList &args)
{
    for (int i = 1; i < args.size(); ++i) {
        const QString &arg = args.at(i);
        if (arg.isEmpty() || arg.startsWith(QLatin1Char('-')))
            continue;
        const QUrl url = QUrl::fromUserInput(arg, QDir::currentPath(), QUrl::AssumeLocalFile);
        if (url.isValid())
            return url;
    }
    return {};
}

void ProjectFileController::queueExternalProject(const QUrl &url)
{
    if (!url.isValid() || url.isEmpty())
        return;
    if (url == m_lastExternalProject)
        return;
    m_lastExternalProject = url;
    if (m_uiReady)
        emit m_app->externalProjectOpenRequested(url);
    else
        m_pendingStartupProject = url;
}

bool ProjectFileController::consumeStartupProject()
{
    m_uiReady = true;
    if (!m_pendingStartupProject.isValid() || m_pendingStartupProject.isEmpty())
        return false;
    const QUrl url = m_pendingStartupProject;
    m_pendingStartupProject.clear();
    // Dafin: loading a project clears the recovery snapshot, so a launched document must not jump the
    // queue while one is waiting for its Restore / New session answer. Start-up carries on to the
    // recovery prompt, and the document opens once that is answered.
    if (m_recoveryAvailable && !m_isolatedSession) {
        m_startupProjectAfterRecovery = url;
        return false;
    }
    loadProject(url);
    return true;
}

void ProjectFileController::discardUnsavedChanges()
{
    // Don't Save before quit: clear dirty so aboutToQuit does not write a
    // recovery file the user just chose to throw away. Timeline is left alone —
    // the window is closing (or the caller is about to replace the project).
    setDirty(false);
    discardRecoveryFile();
}

#include "moc_ProjectFileController.cpp"

// ── Dafin: ZIP archives ──────────────────────────────────────────────────────────────────────

namespace {

QString localPathOf(const QUrl &url)
{
    return url.isLocalFile() ? url.toLocalFile() : QString();
}

// One cache folder per archive version: its path, size and time, so a changed archive is
// unpacked afresh rather than mixing its files with an older one's.
QString zipCacheFolder(const QString &zipPath)
{
    const QFileInfo info(zipPath);
    const QByteArray key = (info.canonicalFilePath() + QLatin1Char('\n') + QString::number(info.size())
                            + QLatin1Char('\n') + QString::number(info.lastModified().toMSecsSinceEpoch()))
                               .toUtf8();
    const QString id = QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha1).toHex().left(16));
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .filePath(QStringLiteral("zip-media/%1-%2").arg(info.completeBaseName(), id));
}

} // namespace

bool ProjectFileController::zipFastAppend() const
{
    if (qEnvironmentVariableIntValue("DAFIN_ZIP_FAST_APPEND") == 1)
        return true;
    return QSettings().value(QStringLiteral("Projects/zipFastAppend"), false).toBool();
}

void ProjectFileController::setZipFastAppend(bool enabled)
{
    if (QSettings().value(QStringLiteral("Projects/zipFastAppend"), false).toBool() == enabled)
        return;
    QSettings().setValue(QStringLiteral("Projects/zipFastAppend"), enabled);
    emit zipFastAppendChanged();
}

bool ProjectFileController::isZipArchive(const QUrl &url) const
{
    const QString path = localPathOf(url);
    return !path.isEmpty() && drift::zipproject::isZipFile(path);
}

bool ProjectFileController::openZip(const QUrl &url)
{
    const QString path = localPathOf(url);
    if (path.isEmpty() || !drift::zipproject::isZipFile(path))
        return false;
    // Dafin: a glTF model in a zip (Sketchfab's download) is media, not a folder to browse: hand it
    // back so Media imports it, packed into one .glb (GltfPackage.h).
    if (!drift::zipproject::isZipProject(path) && drift::gltf::isGltfPackagePath(path))
        return false;
    if (drift::zipproject::isZipProject(path))
        emit m_app->externalProjectOpenRequested(url);
    else
        emit zipBrowseRequested(url);
    return true;
}

QVariantList ProjectFileController::zipEntries(const QUrl &zip)
{
    const QString path = localPathOf(zip);
    QString error;
    const QList<drift::zipproject::ArchiveItem> items =
        path.isEmpty() ? QList<drift::zipproject::ArchiveItem>() : drift::zipproject::listArchive(path, &error);
    if (!error.isEmpty())
        m_app->setLastMessage(error, QStringLiteral("error"));
    QVariantList out;
    out.reserve(items.size());
    for (const drift::zipproject::ArchiveItem &item : items) {
        out.append(QVariantMap{
            {QStringLiteral("name"), item.name},
            {QStringLiteral("fileName"), QFileInfo(item.name).fileName()},
            {QStringLiteral("folder"), QFileInfo(item.name).path() == QLatin1String(".") ? QString()
                                                                                       : QFileInfo(item.name).path()},
            {QStringLiteral("kind"), item.kind},
            {QStringLiteral("size"), double(item.size)},
            {QStringLiteral("stored"), item.stored},
            {QStringLiteral("readable"), item.readable},
        });
    }
    return out;
}

void ProjectFileController::extractFromZip(const QUrl &zip, const QStringList &names, const QString &purpose)
{
    const QString path = localPathOf(zip);
    if (path.isEmpty() || names.isEmpty()) {
        emit zipEntriesReady(purpose, zip, {}, tr("Nothing to unpack"));
        return;
    }
    const QString dest = zipCacheFolder(path);
    ++m_zipBusy;
    emit zipBusyChanged();
    (void)QtConcurrent::run([this, path, names, purpose, zip, dest]() {
        QString error;
        const QStringList files = drift::zipproject::extractEntries(path, names, dest, {}, &error);
        QVariantList urls;
        for (const QString &file : files)
            urls.append(QUrl::fromLocalFile(file));
        QMetaObject::invokeMethod(
            this,
            [this, purpose, zip, urls, error]() {
                --m_zipBusy;
                emit zipBusyChanged();
                if (!error.isEmpty())
                    m_app->setLastMessage(error, QStringLiteral("error"));
                emit zipEntriesReady(purpose, zip, urls, error);
            },
            Qt::QueuedConnection);
    });
}

void ProjectFileController::keepImportedZipFiles(const QVariantList &fileUrls)
{
    for (const QVariant &value : fileUrls) {
        const QUrl url = value.toUrl();
        const QString path = url.isLocalFile() ? url.toLocalFile() : value.toString();
        if (!path.isEmpty())
            m_embeddedSources.insert(QFileInfo(path).absoluteFilePath());
    }
}

void ProjectFileController::addFilesToZip(const QUrl &zip, const QList<QUrl> &files, const QString &folder)
{
    const QString path = localPathOf(zip);
    if (path.isEmpty()) {
        emit zipFilesAdded(zip, false, tr("That archive location isn’t valid"));
        return;
    }
    QString prefix = QDir::cleanPath(folder.trimmed());
    prefix.remove(QRegularExpression(QStringLiteral("^[./]+")));
    if (prefix == QLatin1String("."))
        prefix.clear();
    if (!prefix.isEmpty() && !prefix.endsWith(QLatin1Char('/')))
        prefix += QLatin1Char('/');

    QList<QPair<QString, QString>> pairs;
    QSet<QString> names;
    for (const QUrl &file : files) {
        const QString source = file.toLocalFile();
        if (source.isEmpty() || !QFileInfo(source).isFile())
            continue;
        QString name = prefix + QFileInfo(source).fileName();
        for (int n = 2; names.contains(name); ++n)
            name = prefix + QFileInfo(source).completeBaseName() + QStringLiteral(" (%1).").arg(n)
                   + QFileInfo(source).suffix();
        names.insert(name);
        pairs.append({name, source});
    }
    if (pairs.isEmpty()) {
        emit zipFilesAdded(zip, false, tr("No files to add"));
        return;
    }

    const bool append = zipFastAppend();
    ++m_zipBusy;
    emit zipBusyChanged();
    (void)QtConcurrent::run([this, path, pairs, append, zip]() {
        QString error;
        drift::zipproject::SaveKind kind = drift::zipproject::SaveKind::Rewritten;
        const bool ok = drift::zipproject::addFiles(path, pairs, append, {}, &error, &kind);
        const int count = int(pairs.size());
        QMetaObject::invokeMethod(
            this,
            [this, zip, ok, error, count]() {
                --m_zipBusy;
                emit zipBusyChanged();
                const QString message =
                    ok ? tr("Added %n file(s) to %1", nullptr, count).arg(QFileInfo(zip.toLocalFile()).fileName())
                       : error;
                m_app->setLastMessage(message, ok ? QStringLiteral("success") : QStringLiteral("error"));
                emit zipFilesAdded(zip, ok, message);
            },
            Qt::QueuedConnection);
    });
}
