// Dafin: Scene Titles in the editor (docs/scene-titles.md) — the library (Titles › Scenes),
// installing a scene file with a report, placing one on the timeline as a single clip, and its
// params as inspector fields, each change one undo step.

#include <QCoreApplication>
#include "app/editor/appcontroller/AppControllerInternal.h"
#include "core/edit/TimelineOps.h"
#include "core/scene/SceneCatalog.h"
#include "core/scene/SceneMaskEdit.h"
#include "core/scene/SceneFxUi.h"
#include "core/scene/SceneMaskUi.h"
#include "core/scene/SceneShapesEdit.h"
#include "core/scene/SceneMotionEdit.h"
#include "core/scene/SceneMotionTools.h"
#include "core/scene/SceneMotionUi.h"
#include "core/scene/SceneTextSlots.h"
#include "core/scene/SceneTitle.h"
#include "core/text/TitleIndex.h"
#include "engine/render2d/scene/SceneGoldEffects.h" // Dafin: gold::wrapsText (header only, no Skia)
#include "engine/packages/assets/FontCatalog.h"     // Dafin: the font a text is set in (sceneTextStyle)
#ifdef DRIFT_WITH_SKIA
#include "engine/render2d/scene/ScenePainter.h"
#endif

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTimer>
#include <QUuid>

#include <cmath>

namespace {

QString localPath(const QUrl &url)
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

// QML hands numbers over as doubles; an int param must stay an integer to pass the check.
QJsonValue paramJson(const drift::scene::Scene &scene, const QString &id, const QVariant &value)
{
    for (const drift::scene::ParamSpec &p : scene.params) {
        if (p.id != id)
            continue;
        if (p.type == QLatin1String("int") && value.canConvert<double>()) {
            const double d = value.toDouble();
            if (std::floor(d) == d)
                return QJsonValue(qint64(d));
        }
        if (p.type == QLatin1String("number"))
            return QJsonValue(value.toDouble());
    }
    return QJsonValue::fromVariant(value);
}

} // namespace

QVariantList AppController::sceneTitles() const
{
    // The probe below parses each scene for its duration: keep the list until the catalog reloads.
    const QString key = QString::number(drift::scene::SceneCatalog::instance().generation()) + QLatin1Char('|')
                        + QCoreApplication::translate("AppController", "Built-in");
    if (key == m_sceneTitlesCacheKey)
        return m_sceneTitlesCache;
    QVariantList out;
    for (const drift::scene::SceneEntry &e : drift::scene::SceneCatalog::instance().entries()) {
        const drift::scene::Scene probe = *drift::scene::loadScene(e.document);
        QStringList fileTags;
        for (const QJsonValue &t : e.document.value(QStringLiteral("tags")).toArray())
            fileTags << t.toString();
        out << QVariantMap{{QStringLiteral("id"), e.id},
                           // Dafin: Titles panel category and hidden search tags (TitleIndex.h).
                           {QStringLiteral("panelCategory"), drift::TitleIndex::instance().categoryFor(e.id, e.category)},
                           {QStringLiteral("searchTags"), drift::TitleIndex::instance().tagsFor(e.id) + fileTags},
                           {QStringLiteral("label"), e.label},
                           {QStringLiteral("category"), e.category},
                           {QStringLiteral("origin"), e.origin},
                           {QStringLiteral("duration"), probe.duration},
                           {QStringLiteral("status"), e.document.value(QStringLiteral("source")).toObject()
                                                          .value(QStringLiteral("status")).toString()}};
    }
    m_sceneTitlesCache = out;
    m_sceneTitlesCacheKey = key;
    return out;
}

QVariantMap AppController::checkSceneTitleFile(const QUrl &fileUrl) const
{
    const QString path = localPath(fileUrl);
    QVariantMap out{{QStringLiteral("path"), path}, {QStringLiteral("ok"), false}};
    QStringList problems;
    QJsonObject doc;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        problems << QStringLiteral("cannot open the file");
    } else {
        QJsonParseError err;
        const QJsonDocument d = QJsonDocument::fromJson(file.readAll(), &err);
        if (!d.isObject())
            problems << QStringLiteral("not JSON: %1 (offset %2)").arg(err.errorString()).arg(err.offset);
        doc = d.object();
    }
    if (problems.isEmpty()) {
        QString error;
        const std::optional<drift::scene::Scene> sc = drift::scene::loadScene(doc, {}, &error);
        if (!sc) {
            problems << error;
        } else {
            out.insert(QStringLiteral("id"), sc->id);
            out.insert(QStringLiteral("label"), sc->label);
#ifdef DRIFT_WITH_SKIA
            // The fonts are part of the check: a scene whose exact files are missing would not draw.
            const drift::skia::SceneBuild build = drift::skia::sceneRenderer(doc);
            if (!build.renderer)
                problems << build.error;
#endif
        }
    }
    out.insert(QStringLiteral("ok"), problems.isEmpty());
    QVariantList issues;
    for (const QString &p : std::as_const(problems))
        issues << QVariantMap{{QStringLiteral("severity"), QStringLiteral("error")}, {QStringLiteral("message"), p}};
    out.insert(QStringLiteral("issues"), issues);
    // The block a user pastes back to the scene's author, word for word.
    out.insert(QStringLiteral("report"),
               QStringLiteral("Dafin scene title check for %1 (format %2 v%3)\n%4")
                   .arg(QFileInfo(path).fileName(), QLatin1String(drift::scene::kFormat))
                   .arg(drift::scene::kVersion)
                   .arg(problems.isEmpty() ? QStringLiteral("no problems found")
                                           : QStringLiteral("error: ") + problems.join(QStringLiteral("\nerror: "))));
    return out;
}

QVariantMap AppController::installSceneTitle(const QUrl &fileUrl)
{
    QVariantMap result = checkSceneTitleFile(fileUrl);
    if (!result.value(QStringLiteral("ok")).toBool())
        return result;
    const QString dir = drift::scene::SceneCatalog::installedDir();
    if (dir.isEmpty() || !QDir().mkpath(dir)) {
        result.insert(QStringLiteral("ok"), false);
        return result;
    }
    QString name = result.value(QStringLiteral("id")).toString();
    for (QChar &c : name)
        if (!c.isLetterOrNumber() && c != QLatin1Char('.') && c != QLatin1Char('-') && c != QLatin1Char('_'))
            c = QLatin1Char('_');
    QFile source(result.value(QStringLiteral("path")).toString());
    QSaveFile out(QDir(dir).filePath(name + QStringLiteral(".json")));
    if (!source.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly) || out.write(source.readAll()) < 0
        || !out.commit()) {
        result.insert(QStringLiteral("ok"), false);
        setLastMessage(tr("Could not install the scene title"), QStringLiteral("error"));
        return result;
    }
    drift::scene::SceneCatalog::instance().reload();
    emit sceneTitlesChanged();
    setLastMessage(tr("Installed “%1”").arg(result.value(QStringLiteral("label")).toString()), QStringLiteral("success"));
    return result;
}

bool AppController::uninstallSceneTitle(const QString &sceneId)
{
    const std::optional<drift::scene::SceneEntry> e = drift::scene::SceneCatalog::instance().find(sceneId);
    if (!e || e->origin != QLatin1String("installed") || !QFile::remove(e->path))
        return false;
    drift::scene::SceneCatalog::instance().reload();
    emit sceneTitlesChanged();
    return true;
}

QVariantMap AppController::addSceneTitleClip(const QString &sceneId, double atSeconds, int trackIndex)
{
    const std::optional<drift::scene::SceneEntry> entry = drift::scene::SceneCatalog::instance().find(sceneId);
    if (!entry)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unknown scene title")}};
    return addSceneDocumentClip(entry->document, {}, atSeconds, trackIndex);
}

QVariantMap AppController::addSceneDocumentClip(const QJsonObject &document, const QJsonObject &params, double atSeconds,
                                                int trackIndex, const QString &name, double lengthSeconds)
{
    QString error;
    const std::optional<drift::scene::Scene> sc = drift::scene::loadScene(document, params, &error);
    if (!sc)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), error}};

    const drift::Project before = m_project;
    const double seconds = lengthSeconds > 0.0 ? lengthSeconds : sc->duration;
    const drift::TimeUs duration = qMax(drift::secondsToUs(seconds), drift::minClipDurationUs(m_project.fps()));
    const drift::TimeUs startUs = atSeconds < 0.0 ? m_playheadUs : drift::secondsToUs(atSeconds);
    int target = trackIndex;
    if (target < 0 || target >= m_project.tracks().size()
        || !m_project.tracks().at(target).allowsClipType(drift::ClipType::Scene)) {
        target = drift::ensureFreeTrackForClipType(m_project, drift::ClipType::Scene, startUs, duration, true);
    }
    if (target < 0)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no graphic track")}};
    drift::Track &track = m_project.tracks()[target];
    const drift::TimeUs start = drift::resolveClipStart(m_project, track, -1, startUs, duration, m_snapEnabled, m_playheadUs);

    drift::Clip clip;
    clip.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    clip.type = drift::ClipType::Scene;
    clip.scene.document = document;
    clip.scene.params = params;
    clip.name = name.isEmpty() ? sc->label : name;
    clip.timelineStart = start;
    clip.timelineDuration = duration;
    clip.srcIn = 0;
    clip.srcOut = duration;
    track.clips.append(clip);
    pushProjectEdit(before, tr("Scene title added"));
    finishEdit(tr("Scene title added"));
    // Normalisation can insert rows above the target: find the clip again by its id.
    int placedTrack = -1;
    int placedIndex = -1;
    const QVariantList where = locateClip(clip.id);
    if (where.size() == 2) {
        placedTrack = where.at(0).toInt();
        placedIndex = where.at(1).toInt();
    }
    selectClip(placedTrack, placedIndex);
#ifdef DRIFT_WITH_SKIA
    // Dafin: building the renderer loads the scene's fonts and its whole draw list, which on a
    // drop ran inside the drop handler and held the window there. The preview needs it either
    // way and builds it on its own thread, so this only has to report a scene that cannot be
    // drawn — which it can do a turn later, once the clip is on the timeline. Both share one
    // cache, so whichever gets there first does the work.
    const QJsonObject doc = clip.scene.document;
    const QJsonObject values = clip.scene.params;
    const QString label = clip.name;
    QTimer::singleShot(0, this, [this, doc, values, label] {
        const drift::skia::SceneBuild build = drift::skia::sceneRenderer(doc, values);
        if (!build.renderer)
            setLastMessage(tr("“%1” cannot be drawn: %2").arg(label, build.error), QStringLiteral("error"));
    });
#endif
    return {{QStringLiteral("ok"), true}, {QStringLiteral("id"), clip.id},
            {QStringLiteral("track"), placedTrack}, {QStringLiteral("index"), placedIndex}};
}

QVariantList AppController::sceneParams(int trackIndex, int clipIndex) const
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return {};
    const drift::Clip &clip = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (clip.type != drift::ClipType::Scene)
        return {};
    const std::optional<drift::scene::Scene> sc = drift::scene::loadScene(clip.scene.document, clip.scene.params);
    return sc ? drift::scene::paramRows(*sc) : QVariantList();
}

QVariantMap AppController::setSceneParam(int trackIndex, int clipIndex, const QString &paramId, const QVariant &value)
{
    if (!isValidClipIndex(trackIndex, clipIndex)
        || m_project.tracks().at(trackIndex).clips.at(clipIndex).type != drift::ClipType::Scene)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("not a scene title clip")}};
    const drift::Clip &current = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    const std::optional<drift::scene::Scene> base = drift::scene::loadScene(current.scene.document, current.scene.params);
    if (!base)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("scene does not load")}};
    QJsonObject params = current.scene.params;
    params.insert(paramId, paramJson(*base, paramId, value));
    QString error;
    const std::optional<drift::scene::Scene> next = drift::scene::loadScene(current.scene.document, params, &error);
    if (!next)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), error}};
    // A clamped param keeps the value it was clamped to, so the field shows what is drawn.
    params.insert(paramId, QJsonValue::fromVariant(next->values.value(paramId)));
    if (params == current.scene.params)
        return {{QStringLiteral("ok"), true}};
    const drift::Project before = m_project;
    m_project.tracks()[trackIndex].clips[clipIndex].scene.params = params;
    pushProjectEdit(before, tr("Scene title changed"));
    finishEdit(tr("Scene title changed"));
    return {{QStringLiteral("ok"), true}};
}

QVariantMap AppController::commitSceneDocument(int trackIndex, int clipIndex, bool ok, const QJsonObject &doc,
                                               const QString &error, const QString &id, const QString &undoText)
{
    if (!ok)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), error}};
    if (doc == m_project.tracks().at(trackIndex).clips.at(clipIndex).scene.document)
        return {{QStringLiteral("ok"), true}, {QStringLiteral("id"), id}};
    // Copy first, then write: the tracks are implicitly shared with the copy until written.
    const drift::Project before = m_project;
    m_project.tracks()[trackIndex].clips[clipIndex].scene.document = doc;
    pushProjectEdit(before, undoText);
    finishEdit(undoText);
    return {{QStringLiteral("ok"), true}, {QStringLiteral("id"), id}};
}

namespace {

// The scene clip at (track, clip), or nullptr.
const drift::Clip *sceneClipAt(const drift::Project &project, int trackIndex, int clipIndex)
{
    if (trackIndex < 0 || trackIndex >= project.tracks().size())
        return nullptr;
    const auto &clips = project.tracks().at(trackIndex).clips;
    if (clipIndex < 0 || clipIndex >= clips.size() || clips.at(clipIndex).type != drift::ClipType::Scene)
        return nullptr;
    return &clips.at(clipIndex);
}

QVariantMap notASceneClip()
{
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("not a scene title clip")}};
}

} // namespace

#define DAFIN_SCENE_EDIT(call, undo)                                                                                   \
    const drift::Clip *clip = sceneClipAt(m_project, trackIndex, clipIndex);                                           \
    if (!clip)                                                                                                         \
        return notASceneClip();                                                                                        \
    const drift::scene::edit::Result r = drift::scene::edit::call;                                                     \
    return commitSceneDocument(trackIndex, clipIndex, r.ok, r.doc, r.error, r.id, undo)

QVariantMap AppController::sceneAddCamera(int trackIndex, int clipIndex, const QString &preset, double start, double duration)
{
    DAFIN_SCENE_EDIT(addCamera(clip->scene.document, preset, start, duration, clip->scene.params), tr("Scene camera added"));
}

QVariantMap AppController::sceneAddNull(int trackIndex, int clipIndex, double x, double y)
{
    DAFIN_SCENE_EDIT(addNull(clip->scene.document, QPointF(x, y), {}, clip->scene.params), tr("Scene null added"));
}

namespace {
QPointF pointOf(const QVariant &v)
{
    const QVariantList l = v.toList();
    return l.size() >= 2 ? QPointF(l.at(0).toDouble(), l.at(1).toDouble()) : QPointF();
}
} // namespace

QVariantMap AppController::sceneAddPath(int trackIndex, int clipIndex, const QVariantList &points, bool closed, const QString &id)
{
    QList<QPointF> pts;
    for (const QVariant &p : points)
        pts << pointOf(p);
    DAFIN_SCENE_EDIT(addPath(clip->scene.document, pts, closed, id, clip->scene.params), tr("Path added"));
}

QVariantMap AppController::sceneSetNode(int trackIndex, int clipIndex, const QString &actorId, int index, double x, double y,
                                        double inX, double inY, double outX, double outY)
{
    DAFIN_SCENE_EDIT(setNode(clip->scene.document, actorId, index, QPointF(x, y), QPointF(inX, inY), QPointF(outX, outY),
                             clip->scene.params),
                     tr("Path point moved"));
}

QVariantMap AppController::sceneRemoveNode(int trackIndex, int clipIndex, const QString &actorId, int index)
{
    DAFIN_SCENE_EDIT(removeNode(clip->scene.document, actorId, index, clip->scene.params), tr("Path point removed"));
}

QVariantMap AppController::sceneSetPathClosed(int trackIndex, int clipIndex, const QString &actorId, bool closed)
{
    DAFIN_SCENE_EDIT(setClosed(clip->scene.document, actorId, closed, clip->scene.params), tr("Path opened or closed"));
}

QVariantMap AppController::sceneSetPathStroke(int trackIndex, int clipIndex, const QString &actorId, const QVariantMap &stroke)
{
    DAFIN_SCENE_EDIT(setStroke(clip->scene.document, actorId, QJsonObject::fromVariantMap(stroke), clip->scene.params),
                     tr("Path outline changed"));
}

QVariantMap AppController::sceneSetPathFill(int trackIndex, int clipIndex, const QString &actorId, const QVariant &fill)
{
    DAFIN_SCENE_EDIT(setFill(clip->scene.document, actorId, QJsonValue::fromVariant(fill), clip->scene.params),
                     tr("Path fill changed"));
}

QVariantMap AppController::sceneSetPathTrim(int trackIndex, int clipIndex, const QString &actorId, double start, double end,
                                            double offset)
{
    DAFIN_SCENE_EDIT(setTrim(clip->scene.document, actorId, start, end, offset, clip->scene.params), tr("Path trim changed"));
}

QVariantMap AppController::sceneSetPathDrawOn(int trackIndex, int clipIndex, const QString &actorId, double start, double duration)
{
    DAFIN_SCENE_EDIT(setDrawOn(clip->scene.document, actorId, start, duration, clip->scene.params), tr("Path draw-on set"));
}

QVariantMap AppController::sceneAddOperator(int trackIndex, int clipIndex, const QString &actorId, const QString &type,
                                            const QVariantMap &values)
{
    DAFIN_SCENE_EDIT(addOperator(clip->scene.document, actorId, type, QJsonObject::fromVariantMap(values), clip->scene.params),
                     tr("Operator added"));
}

QVariantMap AppController::sceneSetOperator(int trackIndex, int clipIndex, const QString &actorId, int index,
                                            const QVariantMap &values)
{
    DAFIN_SCENE_EDIT(setOperator(clip->scene.document, actorId, index, QJsonObject::fromVariantMap(values), clip->scene.params),
                     tr("Operator changed"));
}

QVariantMap AppController::sceneRemoveOperator(int trackIndex, int clipIndex, const QString &actorId, int index)
{
    DAFIN_SCENE_EDIT(removeOperator(clip->scene.document, actorId, index, clip->scene.params), tr("Operator removed"));
}

QVariantMap AppController::sceneClearOperators(int trackIndex, int clipIndex, const QString &actorId)
{
    DAFIN_SCENE_EDIT(clearOperators(clip->scene.document, actorId, clip->scene.params), tr("Operators reset"));
}

QVariantMap AppController::sceneApplyOperatorPreset(int trackIndex, int clipIndex, const QString &actorId, const QString &preset)
{
    DAFIN_SCENE_EDIT(applyOperatorPreset(clip->scene.document, actorId, preset, clip->scene.params), tr("Operator preset applied"));
}

void AppController::setScenePenActive(bool on)
{
    if (m_scenePenActive == on)
        return;
    m_scenePenActive = on;
    emit scenePenChanged();
}

void AppController::setScenePathId(const QString &id)
{
    if (m_scenePathId == id)
        return;
    m_scenePathId = id;
    emit scenePenChanged();
}

QStringList AppController::sceneOperatorPresets() const
{
    return drift::scene::edit::operatorPresets();
}

QVariantMap AppController::sceneDocument(int trackIndex, int clipIndex) const
{
    const drift::Clip *clip = sceneClipAt(m_project, trackIndex, clipIndex);
    if (!clip)
        return notASceneClip();
    return {{QStringLiteral("ok"), true}, {QStringLiteral("document"), clip->scene.document.toVariantMap()}};
}

QVariantMap AppController::sceneSetKeyframe(int trackIndex, int clipIndex, const QString &actorId, const QString &property,
                                            double t, const QVariant &value, const QString &ease)
{
    DAFIN_SCENE_EDIT(setKeyframe(clip->scene.document, actorId, property, t, QJsonValue::fromVariant(value), ease,
                                 clip->scene.params),
                     tr("Scene keyframe set"));
}

QVariantMap AppController::sceneRemoveKeyframe(int trackIndex, int clipIndex, const QString &actorId, const QString &property,
                                               double t)
{
    DAFIN_SCENE_EDIT(removeKeyframe(clip->scene.document, actorId, property, t, clip->scene.params),
                     tr("Scene keyframe removed"));
}

QVariantMap AppController::sceneSetParent(int trackIndex, int clipIndex, const QString &childId, const QString &parentId,
                                          double offsetFrames)
{
    DAFIN_SCENE_EDIT(setParent(clip->scene.document, childId, parentId, offsetFrames, clip->scene.params),
                     parentId.isEmpty() ? tr("Scene actor unparented") : tr("Scene actor parented"));
}

QVariantMap AppController::sceneSetShutter(int trackIndex, int clipIndex, bool enabled, double angleDeg, double phaseDeg,
                                           int samples)
{
    DAFIN_SCENE_EDIT(setShutter(clip->scene.document, enabled, angleDeg, phaseDeg, samples, clip->scene.params),
                     tr("Scene motion blur changed"));
}

QVariantMap AppController::sceneSetDepth(int trackIndex, int clipIndex, const QString &actorId, double depthPx)
{
    DAFIN_SCENE_EDIT(setDepth(clip->scene.document, actorId, depthPx, clip->scene.params), tr("Scene depth changed"));
}

QVariantMap AppController::sceneConvertToNull(int trackIndex, int clipIndex, const QString &actorId)
{
    DAFIN_SCENE_EDIT(convertToNull(clip->scene.document, actorId, clip->scene.params), tr("Scene actor converted to null"));
}

#undef DAFIN_SCENE_EDIT

namespace {

QString sceneToolUndoText(const QString &tool)
{
    using T = QCoreApplication;
    if (tool == QLatin1String("add_scene_camera"))
        return T::translate("AppController", "Scene camera added");
    if (tool == QLatin1String("apply_camera_preset"))
        return T::translate("AppController", "Scene camera move changed");
    if (tool == QLatin1String("set_camera_keyframe") || tool == QLatin1String("reframe_camera"))
        return T::translate("AppController", "Scene camera framed");
    if (tool == QLatin1String("remove_scene_camera"))
        return T::translate("AppController", "Scene camera removed");
    if (tool == QLatin1String("set_camera_shake"))
        return T::translate("AppController", "Scene camera shake changed");
    if (tool == QLatin1String("retime_camera_keys"))
        return T::translate("AppController", "Scene camera keys moved");
    if (tool == QLatin1String("set_parent"))
        return T::translate("AppController", "Scene parent changed");
    if (tool == QLatin1String("add_null"))
        return T::translate("AppController", "Scene null added");
    if (tool == QLatin1String("delete_scene_actor"))
        return T::translate("AppController", "Scene layer deleted");
    if (tool == QLatin1String("set_motion_blur"))
        return T::translate("AppController", "Scene motion blur changed");
    if (tool == QLatin1String("add_scene_mask"))
        return T::translate("AppController", "Scene mask added");
    if (tool == QLatin1String("remove_scene_mask"))
        return T::translate("AppController", "Scene mask removed");
    if (tool == QLatin1String("duplicate_scene_mask"))
        return T::translate("AppController", "Scene mask duplicated");
    if (tool == QLatin1String("reorder_scene_mask"))
        return T::translate("AppController", "Scene mask moved");
    if (tool == QLatin1String("reset_scene_mask"))
        return T::translate("AppController", "Scene mask reset");
    if (tool == QLatin1String("set_scene_mask") || tool == QLatin1String("remove_scene_mask_key")
        || tool == QLatin1String("edit_scene_mask_point"))
        return T::translate("AppController", "Scene mask changed");
    if (tool == QLatin1String("set_scene_matte"))
        return T::translate("AppController", "Scene matte set");
    if (tool == QLatin1String("clear_scene_matte"))
        return T::translate("AppController", "Scene matte removed");
    if (tool == QLatin1String("add_scene_wiggle"))
        return T::translate("AppController", "Scene wiggle added");
    if (tool == QLatin1String("add_scene_loop"))
        return T::translate("AppController", "Scene loop added");
    if (tool == QLatin1String("add_scene_link"))
        return T::translate("AppController", "Scene link added");
    if (tool == QLatin1String("set_scene_time_offset"))
        return T::translate("AppController", "Scene delay changed");
    if (tool == QLatin1String("add_scene_expression"))
        return T::translate("AppController", "Scene formula added");
    if (tool == QLatin1String("remove_scene_motion"))
        return T::translate("AppController", "Scene motion removed");
    if (tool == QLatin1String("reset_scene_motion"))
        return T::translate("AppController", "Scene motion reset");
    if (tool == QLatin1String("set_scene_motion") || tool == QLatin1String("reroll_scene_wiggle"))
        return T::translate("AppController", "Scene motion changed");
    if (tool == QLatin1String("set_scene_key_feel"))
        return T::translate("AppController", "Scene key feel changed");
    return T::translate("AppController", "Scene depth changed");
}

// Where the painter draws each actor at rest (the same cached build the preview uses); empty without Skia.
QHash<QString, QRectF> sceneRestBoxesOf(const drift::Clip &clip)
{
#ifdef DRIFT_WITH_SKIA
    const drift::skia::SceneBuild build = drift::skia::sceneRenderer(clip.scene.document, clip.scene.params);
    if (build.renderer)
        return drift::skia::sceneRestBoxes(*build.renderer);
#else
    Q_UNUSED(clip)
#endif
    return {};
}

} // namespace

QVariantMap AppController::sceneTool(int trackIndex, int clipIndex, const QString &tool, const QVariantMap &args)
{
    const drift::Clip *clip = sceneClipAt(m_project, trackIndex, clipIndex);
    if (!clip)
        return notASceneClip();
    if (!drift::scene::tools::isEditTool(tool))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("'%1' does not change a scene").arg(tool)}};
    const drift::scene::ui::Outcome o = drift::scene::tools::run(tool, QJsonObject::fromVariantMap(args),
                                                                 clip->scene.document, clip->scene.params);
    QVariantMap result = commitSceneDocument(trackIndex, clipIndex, o.ok, o.doc, o.error, o.info.value(QStringLiteral("id")).toString(),
                                             sceneToolUndoText(tool));
    if (o.ok)
        result.insert(QStringLiteral("info"), o.info.toVariantMap());
    return result;
}

QVariantMap AppController::sceneQuery(int trackIndex, int clipIndex, const QString &query, const QVariantMap &args) const
{
    namespace ui = drift::scene::ui;
    const drift::Clip *clip = sceneClipAt(m_project, trackIndex, clipIndex);
    if (!clip)
        return notASceneClip();
    const QJsonObject a = QJsonObject::fromVariantMap(args);
    const QJsonObject &doc = clip->scene.document;
    const QJsonObject &params = clip->scene.params;
    const double t = a.value(QStringLiteral("t")).toDouble(0.0);
    const auto done = [](const QJsonValue &v) {
        return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("value"), v.toVariant()}};
    };
    if (query == QLatin1String("describe"))
        return done(drift::scene::tools::describe(a, doc, sceneRestBoxesOf(*clip), params));
    // Motion expressions (docs/scene-fx-ui.md): what the Add Motion menu, the panels, the badges and the pick whip ask.
    if (query == QLatin1String("motionList"))
        return done(drift::scene::tools::listMotion(a, doc, params));
    if (query == QLatin1String("motionMenu"))
        return done(ui::addMotionMenu(doc, a.value(QStringLiteral("target")).toString(), params));
    if (query == QLatin1String("motionPanel"))
        return done(ui::motionPanel(doc, a.value(QStringLiteral("kind")).toString(), a.value(QStringLiteral("target")).toString(),
                                    a.value(QStringLiteral("id")).toString(), params));
    if (query == QLatin1String("motionRows"))
        return done(ui::motionRows(doc, t, params));
    if (query == QLatin1String("motionBadges"))
        return done(ui::motionBadges(doc));
    if (query == QLatin1String("pickwhipTargets"))
        return done(ui::pickwhipTargets(doc, a.value(QStringLiteral("target")).toString(), params));
    if (query == QLatin1String("layerRows"))
        return done(ui::layerRows(doc, t, sceneRestBoxesOf(*clip), params));
    if (query == QLatin1String("presetInfos"))
        return done(ui::presetInfos());
    if (query == QLatin1String("presetPreview"))
        return done(ui::presetPreview(doc, a.value(QStringLiteral("preset")).toString(), a.value(QStringLiteral("start")).toDouble(0.0),
                                      a.value(QStringLiteral("duration")).toDouble(2.0), a.value(QStringLiteral("intensity")).toDouble(1.0),
                                      params));
    if (query == QLatin1String("cameraPath"))
        return done(ui::cameraPath(doc, a.value(QStringLiteral("t0")).toDouble(0.0), a.value(QStringLiteral("t1")).toDouble(t), 24, params));
    if (query == QLatin1String("cameraLane"))
        return done(ui::cameraLane(doc, params));
    if (query == QLatin1String("cameraSummary"))
        return done(ui::cameraSummary(doc, t, params));
    if (query == QLatin1String("visibleRegion"))
        return done(ui::visibleRegion(doc, t, params));
    if (query == QLatin1String("depthRuler"))
        return done(ui::depthRuler(doc, params));
    if (query == QLatin1String("actorBoxes")) { // {id: [x, y, w, h]} at rest, design px (empty without Skia)
        QJsonObject boxes;
        const QHash<QString, QRectF> rest = sceneRestBoxesOf(*clip);
        for (auto it = rest.begin(); it != rest.end(); ++it)
            boxes.insert(it.key(), QJsonArray{it.value().x(), it.value().y(), it.value().width(), it.value().height()});
        return done(boxes);
    }
    // Masks and mattes (docs/scene-mask-ui.md): what the mask list, the matte section and the preview gizmo ask.
    if (query == QLatin1String("maskRows"))
        return done(ui::maskRows(doc, a.value(QStringLiteral("actor")).toString(), t, params));
    if (query == QLatin1String("mattePanel"))
        return done(ui::mattePanel(doc, a.value(QStringLiteral("actor")).toString(), sceneRestBoxesOf(*clip), params));
    if (query == QLatin1String("maskGizmo"))
        return done(ui::maskGizmo(doc, a.value(QStringLiteral("actor")).toString(), a.value(QStringLiteral("mask")).toString(), t, params));
    if (query == QLatin1String("featherFromDrag"))
        return done(ui::featherFromDrag(a.value(QStringLiteral("start")).toDouble(0.0), a.value(QStringLiteral("drag")).toDouble(0.0)));
    if (query == QLatin1String("shapeFromDrag"))
        return done(ui::shapeFromDrag(a.value(QStringLiteral("shape")).toString(), a.value(QStringLiteral("x0")).toDouble(), a.value(QStringLiteral("y0")).toDouble(),
                                      a.value(QStringLiteral("x1")).toDouble(), a.value(QStringLiteral("y1")).toDouble(),
                                      a.value(QStringLiteral("fromCenter")).toBool(), a.value(QStringLiteral("square")).toBool()));
    if (query == QLatin1String("simplifyStroke"))
        return done(drift::scene::edit::simplifyStroke(a.value(QStringLiteral("points")).toArray(), a.value(QStringLiteral("tolerance")).toDouble(1.5)));
    if (query == QLatin1String("blurState"))
        return done(ui::blurState(doc));
    if (query == QLatin1String("blurPresets"))
        return done(ui::blurPresets());
    if (query == QLatin1String("blurQualities"))
        return done(ui::blurQualities());
    if (query == QLatin1String("parentChoices"))
        return done(ui::parentChoices(doc, a.value(QStringLiteral("child")).toString(), params));
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unknown scene question '%1'").arg(query)}};
}

bool AppController::resetSceneParams(int trackIndex, int clipIndex)
{
    if (!isValidClipIndex(trackIndex, clipIndex)
        || m_project.tracks().at(trackIndex).clips.at(clipIndex).type != drift::ClipType::Scene
        || m_project.tracks().at(trackIndex).clips.at(clipIndex).scene.params.isEmpty())
        return false;
    const drift::Project before = m_project;
    m_project.tracks()[trackIndex].clips[clipIndex].scene.params = {};
    pushProjectEdit(before, tr("Scene title reset"));
    finishEdit(tr("Scene title reset"));
    return true;
}

QVariantList AppController::sceneTextSlots(int trackIndex, int clipIndex) const
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return {};
    const drift::Clip &clip = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (clip.type != drift::ClipType::Scene)
        return {};
    const std::optional<drift::scene::Scene> sc = drift::scene::loadScene(clip.scene.document, clip.scene.params);
    if (!sc)
        return {};
    QHash<QString, QRectF> boxes;
    QHash<QString, QVector<double>> bounds;
    QHash<QString, QPair<QVector<double>, QVector<double>>> lines; // Dafin: wrapped text, tops and heights
    QHash<QString, double> wrapWidths;                              // Dafin: texts that wrap in a box
#ifdef DRIFT_WITH_SKIA
    // Where the painter draws each text at rest, from the same cached build the preview uses.
    const drift::skia::SceneBuild build = drift::skia::sceneRenderer(clip.scene.document, clip.scene.params);
    if (build.renderer) {
        boxes = drift::skia::sceneRestBoxes(*build.renderer);
        const QHash<QString, drift::skia::SceneTextCaret> carets = drift::skia::sceneTextCarets(*build.renderer);
        for (auto it = carets.begin(); it != carets.end(); ++it) {
            bounds.insert(it.key(), it.value().bounds);
            if (!it.value().tops.isEmpty())
                lines.insert(it.key(), {it.value().tops, it.value().heights});
            if (it.value().wrapWidth > 0)
                wrapWidths.insert(it.key(), it.value().wrapWidth);
        }
    }
#endif
    QVariantList out;
    for (const drift::scene::TextSlot &s : drift::scene::textSlots(*sc)) {
        QVariantMap row{{QStringLiteral("id"), s.id},
                        {QStringLiteral("kind"), s.kind},
                        {QStringLiteral("label"), s.label},
                        {QStringLiteral("value"), s.value},
                        {QStringLiteral("paramId"), s.paramId},
                        {QStringLiteral("direct"), s.direct},
                        {QStringLiteral("sceneWidth"), sc->width},
                        {QStringLiteral("sceneHeight"), sc->height}};
        QRectF box = boxes.value(s.actorId);
        if (box.isEmpty()) // no Skia: the actor's own rect when it has one
            for (const QString &a : s.drawn)
                if (const drift::scene::Actor *actor = sc->actor(a); actor && actor->hasBox)
                    box = drift::scene::currentBox(*actor, drift::scene::Channels{});
        if (!box.isEmpty()) {
            row.insert(QStringLiteral("box"), QVariantList{box.x(), box.y(), box.width(), box.height()});
            // The caret stops: measured when the drawn words are the value, else spread over the box
            // (a key prints "⌘" for "Cmd"; a text with a number in it shows more than the param).
            QVector<double> b = s.direct ? bounds.value(s.actorId) : QVector<double>{};
            if (b.size() != s.value.size() + 1) {
                const double pad = s.kind == QLatin1String("key") ? qMin(box.width() * 0.2, 12.0) : 0.0;
                b = drift::scene::evenBounds(box.left() + pad, box.right() - pad, s.value);
            }
            QVariantList list;
            for (const double x : std::as_const(b))
                list << x;
            row.insert(QStringLiteral("bounds"), list);
            // Dafin: the line of each caret position, once the text wraps onto several lines.
            if (s.direct && lines.contains(s.actorId) && lines.value(s.actorId).first.size() == b.size()) {
                QVariantList tops, heights;
                for (const double v : std::as_const(lines[s.actorId].first))
                    tops << v;
                for (const double v : std::as_const(lines[s.actorId].second))
                    heights << v;
                row.insert(QStringLiteral("tops"), tops);
                row.insert(QStringLiteral("heights"), heights);
            }
        }
        // Dafin: a text with a box (Filmora-style): its width and the font size the handles change.
        if (s.direct && wrapWidths.contains(s.actorId)) {
            const drift::scene::Actor *actor = sc->actor(s.actorId);
            row.insert(QStringLiteral("wraps"), true);
            row.insert(QStringLiteral("actorId"), s.actorId);
            row.insert(QStringLiteral("wrapWidth"), wrapWidths.value(s.actorId));
            row.insert(QStringLiteral("size"), actor ? actor->size : 0.0);
        } else if (s.direct && s.kind != QLatin1String("key") && !s.actorId.isEmpty() && row.contains(QStringLiteral("box"))) {
            // Dafin: a one-line text (no wrapping box, e.g. Revolve) still gets a frame with handles on
            // the preview; they change its font size, so a text that is too big can be made smaller.
            const drift::scene::Actor *actor = sc->actor(s.actorId);
            if (actor && actor->size > 0.0) {
                row.insert(QStringLiteral("sizable"), true);
                row.insert(QStringLiteral("actorId"), s.actorId);
                row.insert(QStringLiteral("size"), actor->size);
            }
        }
        out << row;
    }
    return out;
}

QVariantMap AppController::setSceneTextSlot(int trackIndex, int clipIndex, const QString &slotId, const QString &text)
{
    if (!isValidClipIndex(trackIndex, clipIndex)
        || m_project.tracks().at(trackIndex).clips.at(clipIndex).type != drift::ClipType::Scene)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("not a scene title clip")}};
    const drift::Clip &current = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    QString error;
    const std::optional<drift::scene::TextSlotEdit> edit =
        drift::scene::applyTextSlot(current.scene.document, current.scene.params, slotId, text, &error);
    if (!edit)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), error}};
    if (edit->doc == current.scene.document && edit->params == current.scene.params)
        return {{QStringLiteral("ok"), true}};
    const drift::Project before = m_project;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    clip.scene.document = edit->doc;
    clip.scene.params = edit->params;
    pushProjectEdit(before, tr("Title text changed"));
    finishEdit(tr("Title text changed"));
    return {{QStringLiteral("ok"), true}};
}

QVariantMap AppController::sceneTextStyle(int trackIndex, int clipIndex, const QString &slotId) const
{
    QVariantMap none;
    none.insert(QStringLiteral("ok"), false);
    if (!isValidClipIndex(trackIndex, clipIndex)
        || m_project.tracks().at(trackIndex).clips.at(clipIndex).type != drift::ClipType::Scene)
        return none;
    const drift::Clip &clip = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    const std::optional<drift::scene::Scene> sc = drift::scene::loadScene(clip.scene.document, clip.scene.params);
    const std::optional<drift::scene::TextSlot> slot = sc ? drift::scene::findTextSlot(*sc, slotId) : std::nullopt;
    if (!slot || slot->kind == QLatin1String("key") || slot->actorId.isEmpty())
        return none;
    const drift::scene::Actor *actor = sc->actor(slot->actorId);
    if (!actor || actor->type != QLatin1String("text") || actor->size <= 0.0)
        return none;
    return {{QStringLiteral("ok"), true},
            {QStringLiteral("family"), sc->fonts.value(actor->font).family},
            {QStringLiteral("size"), qRound(actor->size)}};
}

QVariantMap AppController::setSceneTextStyle(int trackIndex, int clipIndex, const QString &slotId, const QString &family,
                                             double size)
{
    const auto fail = [](const QString &why) -> QVariantMap {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), why}};
    };
    if (!isValidClipIndex(trackIndex, clipIndex)
        || m_project.tracks().at(trackIndex).clips.at(clipIndex).type != drift::ClipType::Scene)
        return fail(QStringLiteral("not a scene title clip"));
    const drift::Clip &current = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    const std::optional<drift::scene::Scene> sc = drift::scene::loadScene(current.scene.document, current.scene.params);
    const std::optional<drift::scene::TextSlot> slot = sc ? drift::scene::findTextSlot(*sc, slotId) : std::nullopt;
    if (!slot || slot->kind == QLatin1String("key") || slot->actorId.isEmpty())
        return fail(QStringLiteral("this text has no font or size to set"));
    const drift::scene::Actor *actor = sc->actor(slot->actorId);
    if (!actor || actor->type != QLatin1String("text"))
        return fail(QStringLiteral("this text has no font or size to set"));

    // The clip's own copy of the scene: the actor's size, and its font (a new entry of the scene's fonts).
    QJsonObject doc = current.scene.document;
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    QJsonObject fonts = doc.value(QStringLiteral("fonts")).toObject();
    const drift::scene::FontSpec now = sc->fonts.value(actor->font);
    const bool newFamily = !family.isEmpty() && family != now.family;
    bool found = false;
    for (int i = 0; i < actors.size(); ++i) {
        QJsonObject a = actors.at(i).toObject();
        if (a.value(QStringLiteral("id")).toString() != slot->actorId)
            continue;
        if (size > 0)
            a.insert(QStringLiteral("size"), qRound(qBound(8.0, size, 1000.0)));
        if (newFamily) {
            QJsonObject spec;
            int weight = now.weight;
            // A font Dafin ships (the catalog) is read from its file, the nearest upright weight to the
            // one the text had; any other (installed, or added by the person) is matched by its name.
            if (const FontFamilyEntry *entry = ::fontFamilyForName(family); entry && !entry->faces.isEmpty()) {
                const FontFace *best = nullptr;
                for (const FontFace &face : entry->faces)
                    if (!face.italic && (!best || qAbs(face.weight - now.weight) < qAbs(best->weight - now.weight)))
                        best = &face;
                if (!best)
                    best = &entry->faces.constFirst();
                weight = best->weight;
                spec = QJsonObject{{QStringLiteral("family"), entry->family},
                                   {QStringLiteral("weight"), weight},
                                   {QStringLiteral("file"), best->file}};
            } else {
                spec = QJsonObject{{QStringLiteral("family"), family},
                                   {QStringLiteral("weight"), weight},
                                   {QStringLiteral("system"), true}};
            }
            QString key = QStringLiteral("pick_");
            for (const QChar c : family)
                key += (c.isLetterOrNumber() && c.unicode() < 128) ? c : QLatin1Char('_');
            key += QLatin1Char('_') + QString::number(weight);
            fonts.insert(key, spec);
            a.insert(QStringLiteral("font"), key);
        }
        actors.replace(i, a);
        found = true;
        break;
    }
    if (!found)
        return fail(QStringLiteral("no such text"));
    doc.insert(QStringLiteral("actors"), actors);
    doc.insert(QStringLiteral("fonts"), fonts);
    if (doc == current.scene.document)
        return {{QStringLiteral("ok"), true}};
    QString error;
    if (!drift::scene::loadScene(doc, current.scene.params, &error))
        return fail(error);
#ifdef DRIFT_WITH_SKIA
    // A font that is not installed is only found when the scene is built: say so now, and keep what the clip had.
    if (newFamily) {
        const drift::skia::SceneBuild build = drift::skia::sceneRenderer(doc, current.scene.params);
        if (!build.renderer)
            return fail(build.error.isEmpty() ? QStringLiteral("this font can't be used here") : build.error);
    }
#endif
    const drift::Project before = m_project;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    clip.scene.document = doc;
    pushProjectEdit(before, tr("Title text style changed"));
    finishEdit(tr("Title text style changed"));
    return {{QStringLiteral("ok"), true}};
}

bool AppController::beginSceneTextEdit(int trackIndex, int clipIndex)
{
    if (!isValidClipIndex(trackIndex, clipIndex)
        || m_project.tracks().at(trackIndex).clips.at(clipIndex).type != drift::ClipType::Scene)
        return false;
    if (m_sceneTextEdit.active)
        endSceneTextEdit(true);
    if (!m_previewDragActive)
        beginPreviewDrag(tr("Title text changed"));
    m_sceneTextEdit.active = true;
    m_sceneTextEdit.track = trackIndex;
    m_sceneTextEdit.clip = clipIndex;
    m_sceneTextEdit.clipId = m_project.tracks().at(trackIndex).clips.at(clipIndex).id;
    return true;
}

QVariantMap AppController::updateSceneTextEdit(const QString &slotId, const QString &text)
{
    const SceneTextEdit &e = m_sceneTextEdit;
    if (!e.active || !isValidClipIndex(e.track, e.clip)
        || m_project.tracks().at(e.track).clips.at(e.clip).id != e.clipId)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("not editing")}};
    drift::Clip &clip = m_project.tracks()[e.track].clips[e.clip];
    QString error;
    const std::optional<drift::scene::TextSlotEdit> edit =
        drift::scene::applyTextSlot(clip.scene.document, clip.scene.params, slotId, text, &error);
    if (!edit)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), error}};
    if (edit->doc != clip.scene.document || edit->params != clip.scene.params) {
        clip.scene.document = edit->doc;
        clip.scene.params = edit->params;
        if (m_previewDragActive)
            m_previewDragDirty = true;
        emitPreviewFrame();
    }
    return {{QStringLiteral("ok"), true}};
}

QVariantMap AppController::updateSceneTextBox(const QString &slotId, double wrapWidth, double size)
{
    const SceneTextEdit &e = m_sceneTextEdit;
    if (!e.active || !isValidClipIndex(e.track, e.clip)
        || m_project.tracks().at(e.track).clips.at(e.clip).id != e.clipId)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("not editing")}};
    drift::Clip &clip = m_project.tracks()[e.track].clips[e.clip];
    const std::optional<drift::scene::Scene> sc = drift::scene::loadScene(clip.scene.document, clip.scene.params);
    const std::optional<drift::scene::TextSlot> slot = sc ? drift::scene::findTextSlot(*sc, slotId) : std::nullopt;
    if (!slot || slot->actorId.isEmpty())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no such text")}};
    // The clip's own copy of the scene: the actor's font size and its effect's box width.
    QJsonObject doc = clip.scene.document;
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    bool found = false;
    for (int i = 0; i < actors.size(); ++i) {
        QJsonObject actor = actors.at(i).toObject();
        if (actor.value(QStringLiteral("id")).toString() != slot->actorId)
            continue;
        // Dafin: the font size can change for any text; the box width only for a text that wraps.
        if (wrapWidth > 0) {
            QJsonObject effect = actor.value(QStringLiteral("effect")).toObject();
            if (!drift::scene::gold::wrapsText(effect))
                return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("this text has no box")}};
            effect.insert(QStringLiteral("wrapWidth"), qRound(qBound(40.0, wrapWidth, 1880.0)));
            actor.insert(QStringLiteral("effect"), effect);
        }
        if (size > 0)
            actor.insert(QStringLiteral("size"), qRound(qBound(8.0, size, 1000.0)));
        actors.replace(i, actor);
        found = true;
        break;
    }
    if (!found)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no such text")}};
    doc.insert(QStringLiteral("actors"), actors);
    if (doc == clip.scene.document)
        return {{QStringLiteral("ok"), true}};
    if (!drift::scene::loadScene(doc, clip.scene.params))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("this size can't be drawn")}};
    clip.scene.document = doc;
    if (m_previewDragActive)
        m_previewDragDirty = true;
    emitPreviewFrame();
    return {{QStringLiteral("ok"), true}};
}

void AppController::endSceneTextEdit(bool commit)
{
    if (!m_sceneTextEdit.active)
        return;
    m_sceneTextEdit = SceneTextEdit{};
    if (!m_previewDragActive)
        return;
    // Nothing typed, or cancelled: no undo step (commitPreviewDrag skips a clean drag).
    if (commit)
        commitPreviewDrag();
    else
        cancelPreviewDrag();
}

QVariantMap AppController::sceneEditTime(int trackIndex, int clipIndex) const
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return {};
    const drift::Clip &clip = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    const std::optional<drift::scene::Scene> sc =
        clip.type == drift::ClipType::Scene ? drift::scene::loadScene(clip.scene.document, clip.scene.params)
                                            : std::nullopt;
    const double start = drift::usToSeconds(clip.timelineStart);
    const double length = drift::usToSeconds(clip.timelineDuration);
    if (!sc || length <= 0.0)
        return {{QStringLiteral("seconds"), start}, {QStringLiteral("from"), start}, {QStringLiteral("to"), start + length}};
    // The texts stand at rest during the hold; the clip may stretch or squeeze it (timeMap), so the
    // hold is found on the clip's own time.
    const bool hasHold = sc->holdEnd > sc->holdStart;
    const double lo = hasHold ? sc->holdStart : sc->duration * 0.5;
    const double hi = hasHold ? sc->holdEnd : sc->duration * 0.5;
    const int steps = 240;
    double from = -1.0, to = -1.0, best = 0.0, bestDistance = 1e9;
    for (int i = 0; i < steps; ++i) {
        const double t = length * (i + 0.5) / steps;
        const double d = drift::scene::timeMap(*sc, length, t);
        if (d >= lo && d <= hi) {
            if (from < 0.0)
                from = t;
            to = t;
        }
        const double distance = std::abs(d - (lo + hi) * 0.5);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = t;
        }
    }
    const double seconds = from >= 0.0 ? (from + to) * 0.5 : best;
    return {{QStringLiteral("seconds"), start + seconds},
            {QStringLiteral("from"), start + (from >= 0.0 ? from : seconds)},
            {QStringLiteral("to"), start + (to >= 0.0 ? to : seconds)}};
}

