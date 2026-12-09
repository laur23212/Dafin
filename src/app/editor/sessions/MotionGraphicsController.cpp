#include "app/editor/sessions/MotionGraphicsController.h"

#include "app/editor/AppController.h"
#include "app/editor/sessions/WorkspaceController.h"
#include "core/project/Project.h"
#include "core/project/clip/Clip.h"
#include "engine/compositor/FrameCompositor.h"

#include <QBuffer>
#include <QUrl>
#include <QFileInfo>
#include <QDir>
#include <QImage>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>

#ifdef DRIFT_WITH_SKIA
#include "engine/render2d/scene/ScenePainter.h"
#endif

namespace mg = drift::scene::mg;

namespace {

QString libraryRoot()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("motion-graphics"));
}

const QString kModeKey = QStringLiteral("motionGraphics/mode");
const QString kTipsKey = QStringLiteral("motionGraphics/tipsDismissed");
const QString kBlurKey = QStringLiteral("motionGraphics/previewBlur");

// The Scene clip with this id on any timeline of the project (the open one first).
const drift::Clip *findSceneClip(const drift::Project &project, const QString &clipId)
{
    const drift::Clip *found = nullptr;
    project.forEachTrackList([&](const QList<drift::Track> &tracks) {
        for (const drift::Track &t : tracks)
            for (const drift::Clip &c : t.clips)
                if (!found && c.id == clipId && c.type == drift::ClipType::Scene)
                    found = &c;
    });
    return found;
}

} // namespace

MotionGraphicsController::MotionGraphicsController(AppController *app, QObject *parent)
    : QObject(parent)
    , m_app(app)
    , m_library(libraryRoot())
{
    // The open graphic is a clip of the project: any edit, undo or redo may change `dirty`, the
    // controls and the pin list.
    connect(m_app, &AppController::tracksChanged, this, &MotionGraphicsController::changed);
    setScenePreviewBlur(QSettings().value(kBlurKey, false).toBool());
}

// ---- state ---------------------------------------------------------------------------------------

bool MotionGraphicsController::sessionOpen() const
{
    return !m_sessionWorkspace.isEmpty() && m_app->workspaces()->exists(m_sessionWorkspace)
           && findSceneClip(m_app->m_project, m_sessionClip) != nullptr;
}

QJsonObject MotionGraphicsController::sessionDocument() const
{
    const drift::Clip *c = m_sessionWorkspace.isEmpty() ? nullptr : findSceneClip(m_app->m_project, m_sessionClip);
    return c ? c->scene.document : QJsonObject{};
}

QString MotionGraphicsController::name() const
{
    return isOpen() ? mg::assetInfo(sessionDocument()).value(QStringLiteral("name")).toString() : QString();
}

QString MotionGraphicsController::assetId() const
{
    return isOpen() ? mg::assetInfo(sessionDocument()).value(QStringLiteral("assetId")).toString() : QString();
}

bool MotionGraphicsController::dirty() const
{
    return isOpen() && sessionDocument() != m_savedDoc;
}

QVariantList MotionGraphicsController::controlsList() const
{
    return isOpen() ? mg::controls(sessionDocument()).toVariantList() : QVariantList{};
}

QVariantList MotionGraphicsController::pinnableList() const
{
    return isOpen() ? mg::pinnableProperties(sessionDocument()).toVariantList() : QVariantList{};
}

QVariantList MotionGraphicsController::presets() const
{
    return mg::starterPresets().toVariantList();
}

QVariantList MotionGraphicsController::aspects() const
{
    return mg::aspectChoices().toVariantList();
}

QVariantList MotionGraphicsController::assets() const
{
    QVariantList out;
    for (const mg::AssetEntry &e : m_library.list()) {
        QVariantMap m = e.toJson().toVariantMap();
        m.insert(QStringLiteral("hasPreview"), QFile::exists(m.value(QStringLiteral("preview")).toString()));
        m.insert(QStringLiteral("hasThumbnail"), QFile::exists(m.value(QStringLiteral("thumbnail")).toString()));
        m.insert(QStringLiteral("justSaved"), e.id == m_justSaved);
        out.append(m);
    }
    return out;
}

QString MotionGraphicsController::mode() const
{
    return QSettings().value(kModeKey, QStringLiteral("simple")).toString() == QLatin1String("pro") ? QStringLiteral("pro")
                                                                                                  : QStringLiteral("simple");
}

void MotionGraphicsController::setMode(const QString &mode)
{
    if (mode == this->mode() || (mode != QLatin1String("simple") && mode != QLatin1String("pro")))
        return;
    QSettings().setValue(kModeKey, mode);
    emit modeChanged();
}

bool MotionGraphicsController::showTips() const
{
    return !QSettings().value(kTipsKey, false).toBool();
}

bool MotionGraphicsController::previewBlur() const
{
    return scenePreviewBlur();
}

void MotionGraphicsController::setPreviewBlur(bool on)
{
    if (on == previewBlur())
        return;
    QSettings().setValue(kBlurKey, on);
    setScenePreviewBlur(on);
    m_app->setPlayheadSeconds(m_app->playheadSeconds()); // draw the paused frame again
    emit modeChanged();
}

void MotionGraphicsController::dismissTips()
{
    QSettings().setValue(kTipsKey, true);
    emit modeChanged();
}

void MotionGraphicsController::setPreviousLayout(const QString &id)
{
    if (m_previousLayout == id)
        return;
    m_previousLayout = id;
    emit changed();
}

bool MotionGraphicsController::isMotionGraphicClip(int trackIndex, int clipIndex) const
{
    const auto &tracks = m_app->m_project.tracks();
    if (trackIndex < 0 || trackIndex >= tracks.size() || clipIndex < 0 || clipIndex >= tracks.at(trackIndex).clips.size())
        return false;
    const drift::Clip &c = tracks.at(trackIndex).clips.at(clipIndex);
    return c.type == drift::ClipType::Scene && c.scene.document.contains(QStringLiteral("dafinMg"));
}

// ---- Host -------------------------------------------------------------------------------------------

bool MotionGraphicsController::switchToSession()
{
    WorkspaceController *ws = m_app->workspaces();
    return ws->activeId() == m_sessionWorkspace || ws->switchTo(m_sessionWorkspace);
}

bool MotionGraphicsController::switchToOrigin()
{
    WorkspaceController *ws = m_app->workspaces();
    if (m_originWorkspace.isEmpty() || !ws->exists(m_originWorkspace))
        return false;
    return ws->activeId() == m_originWorkspace || ws->switchTo(m_originWorkspace);
}

bool MotionGraphicsController::setSessionDocument(const QJsonObject &doc, const QString &undoText)
{
    if (!sessionOpen() || !switchToSession())
        return false;
    const QVariantList where = m_app->locateClip(m_sessionClip);
    if (where.size() != 2)
        return false;
    const QVariantMap r = m_app->commitSceneDocument(where.at(0).toInt(), where.at(1).toInt(), true, doc, {}, {}, undoText);
    emit changed();
    return r.value(QStringLiteral("ok")).toBool();
}

QString MotionGraphicsController::openSession(const QJsonObject &doc, const QString &originClipId)
{
    WorkspaceController *ws = m_app->workspaces();
    // An open session with unsaved work keeps its timeline (nothing is lost); a clean one goes.
    if (isOpen() && !dirty()) {
        const QString old = m_sessionWorkspace;
        switchToOrigin();
        ws->close(old);
    } else if (!isOpen()) {
        // A project with one implicit timeline gets its entry now, so Close has somewhere to go back to.
        m_app->m_project.ensureWorkspaces(WorkspaceController::tr("Main timeline"));
        m_originWorkspace = m_app->m_project.activeWorkspaceId();
    }
    double clipLength = doc.value(QStringLiteral("timing")).toObject().value(QStringLiteral("duration")).toDouble(6.0);
    if (!originClipId.isEmpty())
        if (const drift::Clip *c = findSceneClip(m_app->m_project, originClipId))
            clipLength = drift::usToSeconds(c->timelineDuration);

    const QString id = ws->addEmpty(); // opens it, with an empty history of its own
    const QString name = mg::assetInfo(doc).value(QStringLiteral("name")).toString();
    ws->rename(id, tr("Motion Graphics: %1").arg(name));
    // Never listed in the Workspace menu and never saved (Project::withoutTransientWorkspaces).
    if (drift::TimelineWorkspace *open = m_app->m_project.activeWorkspace()) {
        open->transient = true;
        open->returnTo = m_originWorkspace;
    }
    const QVariantMap placed = m_app->addSceneDocumentClip(doc, {}, 0.0, -1, name, clipLength);
    if (!placed.value(QStringLiteral("ok")).toBool()) {
        m_lastError = placed.value(QStringLiteral("error")).toString();
        switchToOrigin();
        ws->close(id);
        emit changed();
        return {};
    }
    // The graphic is the session's starting point, not an edit: Undo cannot take it away.
    m_app->m_undoStack.clear();
    m_sessionWorkspace = id;
    m_sessionClip = placed.value(QStringLiteral("id")).toString();
    m_originClip = originClipId;
    m_savedDoc = doc;
    m_pendingUses = 0;
    m_pendingAsset.clear();
    m_app->setPlayheadSeconds(0.0);
    m_app->selectClip(placed.value(QStringLiteral("track")).toInt(), placed.value(QStringLiteral("index")).toInt());
    emit changed();
    return id;
}

std::optional<mg::tools::ClipDoc> MotionGraphicsController::clipDocument(const QString &clipId) const
{
    const drift::Clip *c = findSceneClip(m_app->m_project, clipId);
    if (!c)
        return std::nullopt;
    return mg::tools::ClipDoc{c->scene.document, c->scene.params};
}

QStringList MotionGraphicsController::sceneClipIds() const
{
    QStringList ids;
    m_app->m_project.forEachTrackList([&](const QList<drift::Track> &tracks) {
        for (const drift::Track &t : tracks)
            for (const drift::Clip &c : t.clips)
                if (c.type == drift::ClipType::Scene && c.id != m_sessionClip)
                    ids.append(c.id);
    });
    return ids;
}

QString MotionGraphicsController::addSceneClip(const QJsonObject &doc, const QJsonObject &params, double at, int track, QString *error)
{
    // A graphic goes onto the main timeline, never into the workspace's own one.
    if (isOpen() && m_app->workspaces()->activeId() == m_sessionWorkspace)
        switchToOrigin();
    const QVariantMap r = m_app->addSceneDocumentClip(doc, params, at, track, mg::assetInfo(doc).value(QStringLiteral("name")).toString());
    if (!r.value(QStringLiteral("ok")).toBool()) {
        if (error)
            *error = r.value(QStringLiteral("error")).toString();
        return {};
    }
    return r.value(QStringLiteral("id")).toString();
}

bool MotionGraphicsController::replaceSceneClip(const QString &clipId, const QJsonObject &doc, const QJsonObject &params,
                                                const QString &undoText)
{
    drift::Project &project = m_app->m_project;
    if (!findSceneClip(project, clipId))
        return false;
    // The open timeline's clips are one undo step; a clip in another workspace's stored timeline is
    // changed there (workspaces are not undoable: Project::keepWorkspacesFrom).
    const drift::Project before = project;
    bool done = false;
    project.forEachTrackList([&](QList<drift::Track> &tracks) {
        for (drift::Track &t : tracks)
            for (drift::Clip &c : t.clips)
                if (!done && c.id == clipId) {
                    c.scene.document = doc;
                    c.scene.params = params;
                    done = true;
                }
    });
    if (done) {
        m_app->pushProjectEdit(before, undoText);
        m_app->finishEdit(undoText);
    }
    return done;
}

int MotionGraphicsController::replaceSceneClips(const QList<ClipChange> &changes, const QString &undoText)
{
    WorkspaceController *ws = m_app->workspaces();
    const QString start = ws->activeId();
    // Which timeline workspace holds each clip: a stored (not open) one, or the open project.
    QHash<QString, QString> where; // clip id -> workspace id ("" = the open timeline)
    for (const drift::TimelineWorkspace &w : m_app->m_project.workspaces()) {
        if (w.id == m_app->m_project.activeWorkspaceId())
            continue;
        for (const drift::Track &t : w.tracks)
            for (const drift::Clip &c : t.clips)
                where.insert(c.id, w.id);
    }
    QMap<QString, QList<ClipChange>> byTimeline;
    for (const ClipChange &c : changes)
        byTimeline[where.value(c.clipId)].append(c);
    const auto applyOpen = [&](const QList<ClipChange> &list) {
        const drift::Project before = m_app->m_project;
        int n = 0;
        m_app->m_project.forEachTrackList([&](QList<drift::Track> &tracks) {
            for (drift::Track &t : tracks)
                for (drift::Clip &c : t.clips)
                    for (const ClipChange &ch : list)
                        if (c.id == ch.clipId) {
                            c.scene.document = ch.doc;
                            c.scene.params = ch.params;
                            ++n;
                        }
        });
        if (n > 0) {
            m_app->pushProjectEdit(before, undoText);
            m_app->finishEdit(undoText);
        }
        return n;
    };
    int done = 0;
    if (byTimeline.contains(QString()))
        done += applyOpen(byTimeline.take(QString()));
    for (auto it = byTimeline.begin(); it != byTimeline.end(); ++it)
        if (ws->switchTo(it.key()))
            done += applyOpen(it.value()); // one undo step in that timeline's own history
    if (ws->activeId() != start)
        ws->switchTo(start);
    emit changed();
    return done;
}

mg::tools::Host::EncodedImage MotionGraphicsController::loadImage(const QString &pathOrUrl) const
{
    EncodedImage out;
    const QString path = pathOrUrl.startsWith(QLatin1String("file:")) ? QUrl(pathOrUrl).toLocalFile() : pathOrUrl;
    QImage img(path);
    if (img.isNull()) {
        out.error = tr("“%1” is not a picture Dafin can read (PNG, JPEG or WebP).").arg(QFileInfo(path).fileName());
        return out;
    }
    // Embedded in the graphic, so kept small: at most 1920 px on the long side, PNG with transparency,
    // JPEG (quality 90) without.
    if (std::max(img.width(), img.height()) > 1920)
        img = img.scaled(1920, 1920, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    const bool alpha = img.hasAlphaChannel();
    QByteArray bytes;
    QBuffer buf(&bytes);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, alpha ? "PNG" : "JPEG", alpha ? -1 : 90);
    if (bytes.size() > 8 * 1024 * 1024) {
        out.error = tr("This picture is too big to put inside a graphic, even made smaller. Try a smaller picture.");
        return out;
    }
    out.dataUri = QStringLiteral("data:image/%1;base64,").arg(alpha ? QStringLiteral("png") : QStringLiteral("jpeg"))
                  + QString::fromLatin1(bytes.toBase64());
    out.width = img.width();
    out.height = img.height();
    return out;
}

mg::tools::Thumbnails MotionGraphicsController::renderThumbnails(const QJsonObject &doc) const
{
    mg::tools::Thumbnails out;
#ifdef DRIFT_WITH_SKIA
    const drift::skia::SceneBuild build = drift::skia::sceneRenderer(doc);
    if (!build.renderer)
        return out;
    const drift::scene::Scene &sc = drift::skia::sceneOf(*build.renderer);
    const QSize canvas(qMax(1, sc.width), qMax(1, sc.height));
    const auto frame = [&](double t, int width) {
        const QSize size(width, qMax(1, width * canvas.height() / canvas.width()));
        const QImage matte = drift::skia::scenePreviewMatte(sc, size);
        return drift::skia::compositeOverMatte(drift::skia::renderSceneFrame(build.renderer, t, size), matte);
    };
    const auto png = [](const QImage &img) {
        QByteArray bytes;
        QBuffer buf(&bytes);
        buf.open(QIODevice::WriteOnly);
        img.save(&buf, "PNG");
        return bytes;
    };
    // The thumbnail: the middle of the hold, where everything has entered.
    const double hold = sc.holdEnd > sc.holdStart ? (sc.holdStart + sc.holdEnd) / 2.0 : sc.duration / 2.0;
    out.thumbPng = png(frame(hold, 320));
    // The hover preview: 12 frames across the whole graphic, side by side (QML steps through them).
    const int n = 12, w = 192;
    const QImage first = frame(0.0, w);
    QImage strip(first.width() * n, first.height(), QImage::Format_ARGB32_Premultiplied);
    strip.fill(Qt::black);
    QPainter p(&strip);
    for (int i = 0; i < n; ++i)
        p.drawImage(i * first.width(), 0, frame(sc.duration * (i + 0.5) / n, w));
    p.end();
    out.previewPng = png(strip);
    out.previewFrames = n;
#else
    Q_UNUSED(doc)
#endif
    return out;
}

// ---- buttons ---------------------------------------------------------------------------------------

QVariantMap MotionGraphicsController::remember(const QVariantMap &result)
{
    m_lastError = result.value(QStringLiteral("ok")).toBool() ? QString() : result.value(QStringLiteral("error")).toString();
    emit changed();
    return result;
}

QVariantMap MotionGraphicsController::run(const QString &tool, const QVariantMap &args)
{
    const QVariantMap r = mg::tools::run(*this, tool, args);
    if (tool == QLatin1String("save_to_media") && r.value(QStringLiteral("ok")).toBool()) {
        m_justSaved = r.value(QStringLiteral("assetId")).toString();
        m_savedDoc = sessionDocument();
        // Uses other than the clip being edited (Close puts this one right itself).
        int others = r.value(QStringLiteral("uses")).toInt();
        if (!m_originClip.isEmpty())
            if (const auto cd = clipDocument(m_originClip); cd && mg::isInstanceOf(cd->doc, m_justSaved))
                --others;
        m_pendingAsset = m_justSaved;
        m_pendingUses = qMax(0, others);
        emit assetsChanged();
    }
    if (tool == QLatin1String("update_asset_instances") || tool == QLatin1String("insert_motion_graphic")) {
        m_pendingUses = 0;
        emit assetsChanged();
    }
    return remember(r);
}

QVariantMap MotionGraphicsController::newGraphic(const QString &preset, double duration, const QString &aspect, const QString &name)
{
    return run(QStringLiteral("create_motion_graphic"), {{QStringLiteral("preset"), preset}, {QStringLiteral("duration"), duration},
                                                         {QStringLiteral("aspect"), aspect}, {QStringLiteral("name"), name}});
}

QVariantMap MotionGraphicsController::openClip(int trackIndex, int clipIndex)
{
    const auto &tracks = m_app->m_project.tracks();
    if (trackIndex < 0 || trackIndex >= tracks.size() || clipIndex < 0 || clipIndex >= tracks.at(trackIndex).clips.size())
        return remember({{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Select a Scene clip first.")}});
    return run(QStringLiteral("open_in_workspace"), {{QStringLiteral("clip"), tracks.at(trackIndex).clips.at(clipIndex).id}});
}

QVariantMap MotionGraphicsController::pin(const QString &path, const QString &label)
{
    return run(QStringLiteral("pin_property"), {{QStringLiteral("path"), path}, {QStringLiteral("label"), label}});
}

QVariantMap MotionGraphicsController::unpin(const QString &path)
{
    return run(QStringLiteral("pin_property"), {{QStringLiteral("path"), path}, {QStringLiteral("unpin"), true}});
}

QVariantMap MotionGraphicsController::editControl(const QString &path, const QString &label, int index)
{
    return run(QStringLiteral("pin_property"), {{QStringLiteral("path"), path}, {QStringLiteral("label"), label},
                                                {QStringLiteral("index"), index}});
}

QVariantMap MotionGraphicsController::saveToMedia(const QString &name, bool asNew)
{
    return run(QStringLiteral("save_to_media"), {{QStringLiteral("name"), name}, {QStringLiteral("as_new"), asNew}});
}

QVariantMap MotionGraphicsController::updateAllUses()
{
    if (m_pendingAsset.isEmpty())
        return remember({{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Save the graphic to Media first.")}});
    return run(QStringLiteral("update_asset_instances"), {{QStringLiteral("asset"), m_pendingAsset}});
}

void MotionGraphicsController::dismissUsesPrompt()
{
    m_pendingUses = 0;
    emit changed();
}

QVariantMap MotionGraphicsController::insertAsset(const QString &assetId, double atSeconds, int track)
{
    return run(QStringLiteral("insert_motion_graphic"), {{QStringLiteral("asset"), assetId}, {QStringLiteral("time"), atSeconds},
                                                         {QStringLiteral("track"), track}});
}

bool MotionGraphicsController::renameAsset(const QString &assetId, const QString &name)
{
    QString error;
    const bool ok = m_library.rename(assetId, name, &error);
    m_lastError = ok ? QString() : error;
    emit assetsChanged();
    emit changed();
    return ok;
}

bool MotionGraphicsController::removeAsset(const QString &assetId)
{
    const bool ok = m_library.remove(assetId);
    emit assetsChanged();
    return ok;
}

QVariantList MotionGraphicsController::keyCurves() const
{
    return isOpen() ? mg::keyCurves(sessionDocument()).toVariantList() : QVariantList{};
}

QString MotionGraphicsController::bezierEase(double x1, double y1, double x2, double y2) const
{
    return mg::bezierEase(x1, y1, x2, y2);
}

int MotionGraphicsController::usesOf(const QString &assetId) const
{
    return mg::tools::countUses(*this, assetId);
}

QVariantMap MotionGraphicsController::close(bool apply)
{
    if (!isOpen()) {
        forgetSession();
        return {{QStringLiteral("ok"), true}};
    }
    const QJsonObject doc = sessionDocument();
    const QString session = m_sessionWorkspace;
    if (!switchToOrigin())
        return remember({{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("The timeline this graphic came from is gone.")}});
    QVariantMap r{{QStringLiteral("ok"), true}};
    if (apply && !m_originClip.isEmpty() && doc != m_savedDoc) {
        // applyToClip reads the session document; it lives in the session's stored timeline now.
        r = mg::tools::applyToClip(*this);
        if (!r.value(QStringLiteral("ok")).toBool()) {
            switchToSession();
            return remember(r);
        }
    }
    m_app->workspaces()->close(session);
    const QString origin = m_originClip;
    forgetSession();
    if (!origin.isEmpty()) {
        const QVariantList where = m_app->locateClip(origin);
        if (where.size() == 2)
            m_app->selectClip(where.at(0).toInt(), where.at(1).toInt());
    }
    return remember(r);
}

void MotionGraphicsController::forgetSession()
{
    m_sessionWorkspace.clear();
    m_sessionClip.clear();
    m_originWorkspace.clear();
    m_originClip.clear();
    m_savedDoc = {};
    m_pendingUses = 0;
    m_pendingAsset.clear();
    emit changed();
}
