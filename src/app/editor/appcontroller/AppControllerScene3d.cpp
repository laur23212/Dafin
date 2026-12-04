// Dafin: building a 3D scene in the preview: real-size models, camera follow, the project sun and
// model shadows, 360° skies, and 3D scene clips that hold many models (Model3dObject).

#include "app/editor/AppController.h"
#include "app/editor/AppControllerDetail.h"
#include "app/editor/appcontroller/AppControllerInternal.h"
#include "app/bin/AssetLibrary.h"
#include "engine/render3d/models/ModelAsset.h"
#include "engine/render3d/models/ModelClipTransform.h"
#include "engine/render3d/scene/ClipTransform3d.h"
#include "engine/render3d/scene/SceneCamera3d.h"
#include "core/edit/TimelineOps.h"

#include <QFileInfo>
#include <QUrl>
#include <QSet>
#include <QSettings>

#include <algorithm>
#include <cmath>

using namespace drift::appcontroller_detail;

namespace {

bool isMeshModelClip(const drift::Clip &clip)
{
    return clip.type == drift::ClipType::Model3d && !clip.model3d.path.isEmpty()
           && !isSplatSourcePath(clip.model3d.path);
}

double positivePxPerMetre(double pxPerMetre)
{
    return std::isfinite(pxPerMetre) && pxPerMetre > 0.0 ? std::clamp(pxPerMetre, 0.01, 1.0e5)
                                                         : rememberedModelPxPerMetre();
}

// The clip's true size in metres, probing the file again for a clip saved before it was recorded.
QVector3D realExtentOf(drift::Clip &clip)
{
    if (clip.model3d.realExtent.isNull())
        probeModel3dSource(clip.model3d);
    return clip.model3d.realExtent;
}

// Sets the clip's box to w x h about its centre at the playhead's place. Width and height become
// static; position keys all move by the same amount, so a keyed path keeps its shape.
void resizeAboutCentre(drift::Clip &clip, double w, double h, drift::TimeUs relative, const QSizeF &project)
{
    using drift::appdetail::clipTransformValue;
    const double oldW = clipTransformValue(clip.transformW, relative, project.width());
    const double oldH = clipTransformValue(clip.transformH, relative, project.height());
    const double dx = (oldW - w) * 0.5;
    const double dy = (oldH - h) * 0.5;
    const auto shift = [](drift::KeyframeTrack<double> &track, double by, double fallback) {
        if (track.isEmpty()) {
            track.setKeyframe(0, fallback + by);
            return;
        }
        const QList<drift::TimeUs> times = track.keyframes().keys();
        for (const drift::TimeUs at : times) {
            if (drift::Keyframe<double> *key = track.keyframeRef(at))
                key->value += by;
        }
    };
    shift(clip.transformX, dx, 0.0);
    shift(clip.transformY, dy, 0.0);
    clip.transformW = {};
    clip.transformH = {};
    clip.transformW.setKeyframe(0, std::max(1.0, w));
    clip.transformH.setKeyframe(0, std::max(1.0, h));
}

QVariantMap objectToMap(const drift::Model3dObject &object, int index)
{
    QVariantList animations;
    for (const drift::Model3dAnimationRef &a : object.animations)
        animations.append(QVariantMap{{QStringLiteral("name"), a.name},
                                      {QStringLiteral("durationSec"), drift::usToSeconds(a.durationUs)}});
    return QVariantMap{
        {QStringLiteral("index"), index},
        {QStringLiteral("name"), object.name.isEmpty() ? QFileInfo(object.path).completeBaseName() : object.name},
        {QStringLiteral("path"), object.path},
        {QStringLiteral("x"), object.x},
        {QStringLiteral("y"), object.y},
        {QStringLiteral("z"), object.z},
        {QStringLiteral("rotationX"), object.rotationX},
        {QStringLiteral("rotationY"), object.rotationY},
        {QStringLiteral("rotationZ"), object.rotationZ},
        {QStringLiteral("scale"), object.scale},
        {QStringLiteral("hidden"), object.hidden},
        {QStringLiteral("animation"), object.animation},
        {QStringLiteral("animations"), animations},
        {QStringLiteral("loop"), drift::vectorLoopToString(object.loop)},
        {QStringLiteral("offset"), drift::usToSeconds(object.startOffsetUs)},
        {QStringLiteral("realSize"),
         QVariantList{object.realExtent.x(), object.realExtent.y(), object.realExtent.z()}},
    };
}

// Applies the keys of `patch` an object understands. Unknown keys are left for the caller to report.
QStringList applyObjectPatch(drift::Model3dObject &object, const QVariantMap &patch)
{
    QStringList unknown;
    for (auto it = patch.cbegin(); it != patch.cend(); ++it) {
        const QString &key = it.key();
        bool ok = true;
        const double number = it.value().toDouble(&ok);
        const bool finite = ok && std::isfinite(number);
        if (key == QLatin1String("name")) {
            object.name = it.value().toString().trimmed();
        } else if (key == QLatin1String("x") && finite) {
            object.x = number;
        } else if (key == QLatin1String("y") && finite) {
            object.y = number;
        } else if (key == QLatin1String("z") && finite) {
            object.z = number;
        } else if ((key == QLatin1String("rotationX") || key == QLatin1String("rotX")) && finite) {
            object.rotationX = number;
        } else if ((key == QLatin1String("rotationY") || key == QLatin1String("rotY")) && finite) {
            object.rotationY = number;
        } else if ((key == QLatin1String("rotationZ") || key == QLatin1String("rotZ")
                    || key == QLatin1String("rotation")) && finite) {
            object.rotationZ = number;
        } else if (key == QLatin1String("scale") && finite) {
            object.scale = std::clamp(number, 1e-4, 1e4);
        } else if (key == QLatin1String("hidden")) {
            object.hidden = it.value().toBool();
        } else if (key == QLatin1String("animation") && finite) {
            object.animation = std::clamp(int(number), 0, std::max(0, int(object.animations.size()) - 1));
        } else if (key == QLatin1String("loop")) {
            object.loop = drift::vectorLoopFromString(it.value().toString());
        } else if (key == QLatin1String("offset") && finite) {
            object.startOffsetUs = drift::secondsToUs(number);
        } else {
            unknown.append(key);
        }
    }
    return unknown;
}

QString loadError(const QString &path)
{
    const QString warning = drift::modelAssetWarning(path);
    return warning.isEmpty() ? QStringLiteral("could not load the model") : warning;
}

QVariantMap fail(const QString &error)
{
    return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("error"), error}};
}

} // namespace

// ---- Real size --------------------------------------------------------------------------------

double AppController::modelPxPerMetre() const
{
    return rememberedModelPxPerMetre();
}

void AppController::setModelPxPerMetre(double pxPerMetre)
{
    if (!std::isfinite(pxPerMetre) || pxPerMetre <= 0.0)
        return;
    QSettings().setValue(QStringLiteral("model3d/pxPerMetre"), std::clamp(pxPerMetre, 0.01, 1.0e5));
}

bool AppController::newModelsAtRealSize() const
{
    return newModelsPlacedAtRealSize();
}

void AppController::setNewModelsAtRealSize(bool enabled)
{
    QSettings().setValue(QStringLiteral("model3d/newAtRealSize"), enabled);
}

QVariantMap AppController::setModelRealSize(int trackIndex, int clipIndex, double pxPerMetre)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return fail(QStringLiteral("no such clip"));
    if (!isMeshModelClip(m_project.tracks().at(trackIndex).clips.at(clipIndex)))
        return fail(QStringLiteral("not a 3D model clip (a splat has no real size)"));
    const double k = positivePxPerMetre(pxPerMetre);
    const drift::Project before = m_project;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    const QVector3D extent = realExtentOf(clip);
    if (!(extent.x() > 0.f && extent.y() > 0.f)) {
        m_project = before;
        return fail(QStringLiteral("the model's size could not be read"));
    }
    const drift::TimeUs relative =
        std::clamp<drift::TimeUs>(m_playheadUs - clip.timelineStart, 0, clip.timelineDuration);
    const double w = double(extent.x()) * k;
    const double h = double(extent.y()) * k;
    resizeAboutCentre(clip, w, h, relative, QSizeF(m_project.width(), m_project.height()));
    clip.model3d.pxPerMetre = k;
    pushProjectEdit(before, tr("Real size"));
    finishEdit(tr("3D model at real size: %1 × %2 × %3 m")
                   .arg(double(extent.x()), 0, 'f', 2)
                   .arg(double(extent.y()), 0, 'f', 2)
                   .arg(double(extent.z()), 0, 'f', 2));
    return QVariantMap{{QStringLiteral("ok"), true},
                       {QStringLiteral("w"), w},
                       {QStringLiteral("h"), h},
                       {QStringLiteral("depth"), double(extent.z()) * k},
                       {QStringLiteral("metres"), QVariantList{extent.x(), extent.y(), extent.z()}},
                       {QStringLiteral("pxPerMetre"), k}};
}

int AppController::setAllModelsRealSize(double pxPerMetre)
{
    const double k = positivePxPerMetre(pxPerMetre);
    const drift::Project before = m_project;
    const QSizeF project(m_project.width(), m_project.height());
    int changed = 0;
    for (drift::Track &track : m_project.tracks()) {
        for (drift::Clip &clip : track.clips) {
            if (!isMeshModelClip(clip))
                continue;
            const QVector3D extent = realExtentOf(clip);
            if (!(extent.x() > 0.f && extent.y() > 0.f))
                continue;
            const drift::TimeUs relative =
                std::clamp<drift::TimeUs>(m_playheadUs - clip.timelineStart, 0, clip.timelineDuration);
            resizeAboutCentre(clip, double(extent.x()) * k, double(extent.y()) * k, relative, project);
            clip.model3d.pxPerMetre = k;
            ++changed;
        }
    }
    if (changed == 0) {
        m_project = before;
        return 0;
    }
    pushProjectEdit(before, tr("Real size for all 3D models"));
    finishEdit(tr("%n 3D model(s) at real size", nullptr, changed));
    return changed;
}

// ---- Camera follow ----------------------------------------------------------------------------

bool AppController::setCameraFollow(int trackIndex, int clipIndex, const QString &targetId, bool aim)
{
    if (!isValidClipIndex(trackIndex, clipIndex)
        || !drift::isCameraClip(m_project.tracks().at(trackIndex).clips.at(clipIndex)))
        return false;
    const drift::Clip &camera = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (!targetId.isEmpty()) {
        if (targetId == camera.id)
            return false;
        const QVariantList where = locateClip(targetId);
        if (where.size() != 2)
            return false;
        const drift::Clip &target =
            m_project.tracks().at(where.at(0).toInt()).clips.at(where.at(1).toInt());
        if (drift::isCameraClip(target) || target.type == drift::ClipType::Audio)
            return false;
    }
    const bool followAim = !targetId.isEmpty() && aim;
    if (camera.cameraFollowId == targetId && camera.cameraFollowAim == followAim)
        return true;
    const drift::Project before = m_project;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    clip.cameraFollowId = targetId;
    clip.cameraFollowAim = followAim;
    pushProjectEdit(before, targetId.isEmpty() ? tr("Stop following") : tr("Camera follows a clip"));
    finishEdit(targetId.isEmpty() ? tr("Camera no longer follows a clip")
                                  : (followAim ? tr("Camera follows and faces the clip")
                                               : tr("Camera follows the clip")));
    return true;
}

QVariantList AppController::cameraFollowCandidates() const
{
    QVariantList threeD;
    QVariantList flat;
    for (const drift::Track &track : m_project.tracks()) {
        for (const drift::Clip &clip : track.clips) {
            if (drift::isCameraClip(clip) || clip.type == drift::ClipType::Audio
                || clip.type == drift::ClipType::Adjustment || clip.type == drift::ClipType::Subtitle)
                continue;
            const QVariantMap entry{{QStringLiteral("id"), clip.id},
                                    {QStringLiteral("name"), clip.name.isEmpty() ? clip.id : clip.name},
                                    {QStringLiteral("kind"), drift::clipTypeToString(clip.type)}};
            (clip.layer3d ? threeD : flat).append(entry);
        }
    }
    return threeD + flat;
}

// ---- Sun and shadows --------------------------------------------------------------------------

bool AppController::setClipShadows(int trackIndex, int clipIndex, bool cast, bool receive)
{
    if (!isValidClipIndex(trackIndex, clipIndex)
        || m_project.tracks().at(trackIndex).clips.at(clipIndex).type != drift::ClipType::Model3d)
        return false;
    const drift::Clip &current = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (current.castShadow == cast && current.receiveShadow == receive)
        return true;
    const drift::Project before = m_project;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    clip.castShadow = cast;
    clip.receiveShadow = receive;
    pushProjectEdit(before, tr("Model shadows"));
    finishEdit(tr("Shadows: %1, %2").arg(cast ? tr("casts") : tr("casts none"),
                                          receive ? tr("receives") : tr("receives none")));
    return true;
}

QVariantMap AppController::sunState() const
{
    const drift::SceneSun &sun = m_project.sun();
    return QVariantMap{
        {QStringLiteral("enabled"), sun.enabled},
        {QStringLiteral("azimuth"), sun.azimuth},
        {QStringLiteral("elevation"), sun.elevation},
        {QStringLiteral("strength"), sun.strength},
        {QStringLiteral("softness"), sun.softness},
        {QStringLiteral("ground"), drift::sceneSunGroundToString(sun.ground)},
        {QStringLiteral("groundY"), sun.groundY},
    };
}

bool AppController::setSun(const QVariantMap &patch)
{
    drift::SceneSun sun = m_project.sun();
    bool any = false;
    const auto number = [&](const char *key, double *out, double lo, double hi) {
        const QString k = QString::fromLatin1(key);
        if (!patch.contains(k))
            return;
        bool ok = false;
        const double v = patch.value(k).toDouble(&ok);
        if (!ok || !std::isfinite(v))
            return;
        *out = std::clamp(v, lo, hi);
        any = true;
    };
    if (patch.contains(QStringLiteral("enabled"))) {
        sun.enabled = patch.value(QStringLiteral("enabled")).toBool();
        any = true;
    }
    if (patch.contains(QStringLiteral("azimuth"))) {
        bool ok = false;
        double v = patch.value(QStringLiteral("azimuth")).toDouble(&ok);
        if (ok && std::isfinite(v)) {
            v = std::fmod(v, 360.0);
            sun.azimuth = v < 0.0 ? v + 360.0 : v;
            any = true;
        }
    }
    number("elevation", &sun.elevation, 1.0, 90.0);
    number("strength", &sun.strength, 0.0, 1.0);
    number("softness", &sun.softness, 0.0, 1.0);
    number("groundY", &sun.groundY, -1.0e6, 1.0e6);
    if (patch.contains(QStringLiteral("ground"))) {
        const QString ground = patch.value(QStringLiteral("ground")).toString();
        if (ground != QLatin1String("off") && ground != QLatin1String("auto") && ground != QLatin1String("fixed"))
            return false;
        sun.ground = drift::sceneSunGroundFromString(ground);
        any = true;
    }
    if (!any)
        return false;
    const drift::Project before = m_project;
    m_project.setSun(sun);
    pushProjectEdit(before, tr("Sun"));
    finishEdit(sun.enabled ? tr("Sun: %1° around, %2° high").arg(qRound(sun.azimuth)).arg(qRound(sun.elevation))
                           : tr("Sun off"));
    emit sunChanged();
    return true;
}

// ---- Sky --------------------------------------------------------------------------------------

bool AppController::setClipSky(int trackIndex, int clipIndex, bool enabled)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return false;
    const drift::Clip &current = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (current.type != drift::ClipType::Image && current.type != drift::ClipType::Video)
        return false;
    if (current.sky == enabled)
        return true;
    const drift::Project before = m_project;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    clip.sky = enabled;
    if (enabled)
        clip.depthOcclude = false;
    pushProjectEdit(before, enabled ? tr("360° sky") : tr("Flat picture"));
    finishEdit(enabled ? tr("The picture is a 360° sky around the scene") : tr("The picture is flat again"));
    return true;
}

// ---- 3D scene objects -------------------------------------------------------------------------

QVariantList AppController::model3dObjects(int trackIndex, int clipIndex) const
{
    QVariantList out;
    if (!isValidClipIndex(trackIndex, clipIndex))
        return out;
    const drift::Clip &clip = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (clip.type != drift::ClipType::Model3d)
        return out;
    for (int i = 0; i < clip.model3d.objects.size(); ++i)
        out.append(objectToMap(clip.model3d.objects.at(i), i));
    return out;
}

QVariantMap AppController::addModel3dObject(int trackIndex, int clipIndex, const QString &pathOrUrl,
                                            const QVariantMap &opts)
{
    // The inspector hands over the file dialog's URL; MCP a plain path.
    const QUrl url(pathOrUrl);
    const QString givenPath = url.isLocalFile() ? url.toLocalFile() : pathOrUrl;
    if (!isValidClipIndex(trackIndex, clipIndex))
        return fail(QStringLiteral("no such clip"));
    if (!isMeshModelClip(m_project.tracks().at(trackIndex).clips.at(clipIndex)))
        return fail(QStringLiteral("objects go into a 3D model clip (not a splat)"));
    if (givenPath.isEmpty() || !QFileInfo::exists(givenPath))
        return fail(QStringLiteral("file not found"));
    QString packError;
    const QString path = packedGltfModelPath(givenPath, &packError);
    if (path.isEmpty())
        return fail(packError);
    if (!AssetLibrary::isModelPath(path) || isSplatSourcePath(path))
        return fail(QStringLiteral("an object is a .glb, .gltf or a .zip holding one"));
    drift::Model3dObject object;
    object.path = QFileInfo(path).absoluteFilePath();
    if (!probeModel3dObject(object))
        return fail(loadError(object.path));
    const QStringList unknown = applyObjectPatch(object, opts);
    const drift::Project before = m_project;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    clip.model3d.objects.append(object);
    const int index = int(clip.model3d.objects.size()) - 1;
    pushProjectEdit(before, tr("Add object to 3D scene"));
    finishEdit(tr("Added %1 to the 3D scene").arg(QFileInfo(object.path).completeBaseName()));
    QVariantMap out{{QStringLiteral("ok"), true},
                    {QStringLiteral("index"), index},
                    {QStringLiteral("object"), objectToMap(object, index)}};
    if (!unknown.isEmpty())
        out.insert(QStringLiteral("unknownOptions"), unknown);
    return out;
}

QVariantMap AppController::setModel3dObject(int trackIndex, int clipIndex, int objectIndex, const QVariantMap &patch)
{
    if (!isValidClipIndex(trackIndex, clipIndex)
        || m_project.tracks().at(trackIndex).clips.at(clipIndex).type != drift::ClipType::Model3d)
        return fail(QStringLiteral("no such 3D model clip"));
    const drift::Clip &current = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (objectIndex < 0 || objectIndex >= current.model3d.objects.size())
        return fail(QStringLiteral("no such object"));
    drift::Model3dObject object = current.model3d.objects.at(objectIndex);
    const QStringList unknown = applyObjectPatch(object, patch);
    if (unknown.size() == patch.size() && !patch.isEmpty())
        return fail(QStringLiteral("nothing to change (unknown keys: %1)").arg(unknown.join(QStringLiteral(", "))));
    const drift::Project before = m_project;
    m_project.tracks()[trackIndex].clips[clipIndex].model3d.objects[objectIndex] = object;
    pushProjectEdit(before, tr("Change 3D scene object"));
    finishEdit(tr("3D scene object changed"));
    QVariantMap out{{QStringLiteral("ok"), true},
                    {QStringLiteral("index"), objectIndex},
                    {QStringLiteral("object"), objectToMap(object, objectIndex)}};
    if (!unknown.isEmpty())
        out.insert(QStringLiteral("unknownOptions"), unknown);
    return out;
}

bool AppController::removeModel3dObject(int trackIndex, int clipIndex, int objectIndex)
{
    if (!isValidClipIndex(trackIndex, clipIndex)
        || m_project.tracks().at(trackIndex).clips.at(clipIndex).type != drift::ClipType::Model3d)
        return false;
    if (objectIndex < 0 || objectIndex >= m_project.tracks().at(trackIndex).clips.at(clipIndex).model3d.objects.size())
        return false;
    const drift::Project before = m_project;
    m_project.tracks()[trackIndex].clips[clipIndex].model3d.objects.removeAt(objectIndex);
    pushProjectEdit(before, tr("Remove 3D scene object"));
    finishEdit(tr("Object removed from the 3D scene"));
    return true;
}

QStringList AppController::selectedModelClipIds(int trackIndex, int clipIndex) const
{
    QStringList ids;
    const QString self = isValidClipIndex(trackIndex, clipIndex)
                             ? m_project.tracks().at(trackIndex).clips.at(clipIndex).id
                             : QString();
    for (const QPair<int, int> &pair : m_selection) {
        if (!isValidClipIndex(pair.first, pair.second))
            continue;
        const drift::Clip &clip = m_project.tracks().at(pair.first).clips.at(pair.second);
        if (clip.id != self && isMeshModelClip(clip))
            ids.append(clip.id);
    }
    return ids;
}

QVariantMap AppController::mergeModelClipsIntoScene(int trackIndex, int clipIndex, const QStringList &clipIds)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return fail(QStringLiteral("no such clip"));
    const drift::Clip &host = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (!isMeshModelClip(host))
        return fail(QStringLiteral("the scene must be a 3D model clip (not a splat)"));
    const QSizeF project(m_project.width(), m_project.height());
    const auto placedAt = [&](const drift::Clip &clip, QRectF *rect, double *rotation, drift::ClipPose3d *pose,
                              double *scale, double *scaleZ) {
        using drift::appdetail::clipTransformValue;
        const drift::TimeUs relative =
            std::clamp<drift::TimeUs>(m_playheadUs - clip.timelineStart, 0, clip.timelineDuration);
        *rect = QRectF(clipTransformValue(clip.transformX, relative, 0.0),
                       clipTransformValue(clip.transformY, relative, 0.0),
                       clipTransformValue(clip.transformW, relative, project.width()),
                       clipTransformValue(clip.transformH, relative, project.height()));
        *rotation = clipTransformValue(clip.rotation, relative, 0.0);
        *pose = drift::clipPoseAt(clip, relative, 1.0, project.height());
        const drift::Model3dSource resolved =
            clip.model3d.isAnimated() ? clip.model3d.resolvedAt(relative) : clip.model3d;
        *scale = resolved.modelScale;
        *scaleZ = resolved.modelScaleZ;
    };

    QRectF hostRect;
    double hostRotation = 0.0;
    drift::ClipPose3d hostPose;
    double hostScale = 1.0;
    double hostScaleZ = 1.0;
    placedAt(host, &hostRect, &hostRotation, &hostPose, &hostScale, &hostScaleZ);
    const QMatrix4x4 frame = drift::modelClipFrame(hostRect, hostRotation, hostPose, hostScale, hostScaleZ);
    const double k = host.model3d.pxPerMetre;

    QVariantList skipped;
    QStringList warnings;
    QList<drift::Model3dObject> merged;
    QSet<QString> removeIds;
    for (const QString &id : clipIds) {
        if (id == host.id || removeIds.contains(id))
            continue;
        const QVariantList where = locateClip(id);
        if (where.size() != 2) {
            skipped.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("reason"), QStringLiteral("not found")}});
            continue;
        }
        const drift::Clip &clip = m_project.tracks().at(where.at(0).toInt()).clips.at(where.at(1).toInt());
        if (!isMeshModelClip(clip)) {
            skipped.append(QVariantMap{{QStringLiteral("id"), id},
                                       {QStringLiteral("reason"), QStringLiteral("not a mesh 3D model clip")}});
            continue;
        }
        const auto asset = drift::loadModelAssetCached(clip.model3d.path);
        if (!asset) {
            skipped.append(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("reason"), loadError(clip.model3d.path)}});
            continue;
        }
        QRectF rect;
        double rotation = 0.0;
        drift::ClipPose3d pose;
        double scale = 1.0;
        double scaleZ = 1.0;
        placedAt(clip, &rect, &rotation, &pose, &scale, &scaleZ);
        const bool rig = asset->rig != nullptr;
        QVector3D aabbMin;
        QVector3D aabbMax;
        drift::modelClipBounds(*asset, &aabbMin, &aabbMax);
        const QMatrix4x4 world = drift::modelClipWorld(rect, rotation, pose, aabbMin, aabbMax, project, scale, scaleZ);
        drift::Model3dObject object;
        object.path = clip.model3d.path;
        object.name = clip.name;
        double stretch = 1.0;
        if (!probeModel3dObject(object)
            || !drift::modelObjectFromWorld(frame, world, k, drift::modelUnitsPerNormalised(*asset, rig), aabbMin,
                                            aabbMax, &object, &stretch)) {
            skipped.append(QVariantMap{{QStringLiteral("id"), id},
                                       {QStringLiteral("reason"), QStringLiteral("its placement cannot be expressed as an object")}});
            continue;
        }
        object.animation = clip.model3d.animation;
        object.loop = clip.model3d.loop;
        object.startOffsetUs = clip.model3d.startOffsetUs + (clip.timelineStart - host.timelineStart);
        if (stretch > 1.02)
            warnings.append(tr("%1 was stretched; it comes in at its average scale").arg(clip.name));
        const auto animates = [](const drift::KeyframeTrack<double> &track) {
            return track.enabled() && track.keyframes().size() > 1;
        };
        const bool animatedPlacement = animates(clip.transformX) || animates(clip.transformY)
                                       || animates(clip.positionZ) || animates(clip.rotation)
                                       || animates(clip.rotationX) || animates(clip.rotationY);
        if (animatedPlacement)
            warnings.append(tr("%1 moved over time; it stays where it was at the playhead").arg(clip.name));
        if (!clip.effects.isEmpty())
            warnings.append(tr("%1's effects are not carried into the scene").arg(clip.name));
        merged.append(object);
        removeIds.insert(id);
    }
    if (merged.isEmpty()) {
        QVariantMap out = fail(QStringLiteral("nothing to merge"));
        out.insert(QStringLiteral("skipped"), skipped);
        return out;
    }

    const drift::Project before = m_project;
    const QString hostId = host.id;
    for (drift::Track &track : m_project.tracks()) {
        for (int i = int(track.clips.size()) - 1; i >= 0; --i) {
            if (removeIds.contains(track.clips.at(i).id))
                track.clips.removeAt(i);
        }
        for (int i = int(track.transitions.size()) - 1; i >= 0; --i) {
            const drift::Transition &transition = track.transitions.at(i);
            if (removeIds.contains(transition.fromClipId) || removeIds.contains(transition.toClipId))
                track.transitions.removeAt(i);
        }
    }
    const QVariantList where = locateClip(hostId);
    if (where.size() != 2) {
        m_project = before;
        return fail(QStringLiteral("the scene clip moved"));
    }
    m_project.tracks()[where.at(0).toInt()].clips[where.at(1).toInt()].model3d.objects.append(merged);
    pushProjectEdit(before, tr("Merge models into 3D scene"));
    finishEdit(tr("%n model(s) merged into the 3D scene", nullptr, int(merged.size())));
    QVariantMap out{{QStringLiteral("ok"), true}, {QStringLiteral("merged"), int(merged.size())}};
    if (!skipped.isEmpty())
        out.insert(QStringLiteral("skipped"), skipped);
    if (!warnings.isEmpty())
        out.insert(QStringLiteral("warnings"), warnings);
    return out;
}
