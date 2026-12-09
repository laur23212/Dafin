// Dafin: building a 3D scene in the preview: real-size models, camera follow, the project sun and
// model shadows, 360° skies, and 3D scene clips that hold many models (Model3dObject).

#include "app/editor/AppController.h"
#include "app/editor/AppControllerDetail.h"
#include "app/editor/appcontroller/AppControllerInternal.h"
#include "app/bin/AssetLibrary.h"
#include "engine/render3d/models/ModelAnimation.h"
#include "engine/render3d/models/ModelAsset.h"
#include "engine/render3d/models/ModelAutoRig.h"
#include "engine/render3d/models/ModelClipRenderer.h"
#include "engine/render3d/models/ModelClipTransform.h"
#include "engine/render3d/scene/ClipTransform3d.h"
#include "engine/render3d/scene/SceneCamera3d.h"
#include "engine/render3d/scene/SkyFormat.h"
#include "engine/decode/probe/MediaProbe.h"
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
    if (enabled) {
        clip.depthOcclude = false;
        // Dafin: take the format from the file when it says (Spherical Video V2 / VR180 tags), else
        // from its size, the first time it becomes a sky.
        if (clip.skyProjection == 0 && clip.skyStereo == 0 && !clip.skyStereoSwap) {
            namespace sk = drift::sky;
            sk::Projection projection = sk::Projection::Equirect360;
            sk::Stereo stereo = sk::Stereo::Mono;
            bool swapped = false;
            const MediaInfo info = MediaProbe::probe(clip.path);
            for (const StreamInfo &stream : info.streams) {
                if (stream.type != StreamInfo::Type::Video || stream.attachedPicture)
                    continue;
                if (!sk::formatFromTags(stream.sphericalCoverage, stream.stereoType.toStdString(), &projection, &stereo))
                    sk::guessFormat(stream.width, stream.height, &projection, &stereo);
                swapped = stream.stereoSwapped;
                break;
            }
            clip.skyProjection = int(projection);
            clip.skyStereo = int(stereo);
            clip.skyStereoSwap = swapped;
        }
    }
    pushProjectEdit(before, enabled ? tr("360° sky") : tr("Flat picture"));
    finishEdit(enabled ? tr("The picture is a 360° sky around the scene") : tr("The picture is flat again"));
    return true;
}

// Dafin: the sky's panorama format (docs/pilot-keyframe-camera.md, "360°, 180° and VR video").
QVariantMap AppController::clipSkyFormat(int trackIndex, int clipIndex) const
{
    namespace sk = drift::sky;
    if (!isValidClipIndex(trackIndex, clipIndex))
        return {{QStringLiteral("ok"), false}};
    const drift::Clip &clip = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    QVariantMap out{{QStringLiteral("ok"), true},
                    {QStringLiteral("sky"), clip.sky},
                    {QStringLiteral("projection"), QString::fromLatin1(sk::projectionName(sk::projectionFromInt(clip.skyProjection)))},
                    {QStringLiteral("stereo"), QString::fromLatin1(sk::stereoName(sk::stereoFromInt(clip.skyStereo)))},
                    {QStringLiteral("swap"), clip.skyStereoSwap},
                    {QStringLiteral("view"), QString::fromLatin1(sk::viewName(sk::viewFromInt(clip.skyView)))}};
    return out;
}

QVariantMap AppController::setClipSkyFormat(int trackIndex, int clipIndex, const QVariantMap &patch)
{
    namespace sk = drift::sky;
    if (!isValidClipIndex(trackIndex, clipIndex))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("No such clip")}};
    const drift::Clip &current = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (current.type != drift::ClipType::Image && current.type != drift::ClipType::Video)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("Only a picture or video can be a 360° sky")}};
    int projection = current.skyProjection;
    int stereo = current.skyStereo;
    bool swap = current.skyStereoSwap;
    int view = current.skyView;
    if (patch.contains(QStringLiteral("projection"))) {
        sk::Projection p;
        if (!sk::projectionFromName(patch.value(QStringLiteral("projection")).toString().toStdString(), &p))
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("projection is 360 or 180")}};
        projection = int(p);
    }
    if (patch.contains(QStringLiteral("stereo"))) {
        sk::Stereo st;
        if (!sk::stereoFromName(patch.value(QStringLiteral("stereo")).toString().toStdString(), &st))
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("stereo is mono, top-bottom or side-by-side")}};
        stereo = int(st);
    }
    if (patch.contains(QStringLiteral("swap")))
        swap = patch.value(QStringLiteral("swap")).toBool();
    if (patch.contains(QStringLiteral("view"))) {
        sk::View v;
        if (!sk::viewFromName(patch.value(QStringLiteral("view")).toString().toStdString(), &v))
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), tr("view is merged, left, right, both or anaglyph")}};
        view = int(v);
    }
    if (projection != current.skyProjection || stereo != current.skyStereo || swap != current.skyStereoSwap
        || view != current.skyView || !current.sky) {
        const drift::Project before = m_project;
        drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
        clip.sky = true;
        clip.depthOcclude = false;
        clip.skyProjection = projection;
        clip.skyStereo = stereo;
        clip.skyStereoSwap = swap;
        clip.skyView = view;
        pushProjectEdit(before, tr("360° format"));
        finishEdit(tr("360° format changed"));
    }
    return clipSkyFormat(trackIndex, clipIndex);
}

// Dafin: a 360° / 180° / VR project (Project::panorama; docs/pilot-keyframe-camera.md, "360° output").
QVariantMap AppController::projectPanorama() const
{
    namespace sk = drift::sky;
    const int mode = m_project.panorama();
    const int stereo = m_project.panoramaStereo();
    // The frame's height for its width: each eye is 2:1 for 360°, 1:1 for 180°, stacked (top-bottom)
    // or side by side.
    const int w = std::max(2, m_project.width());
    double eyeAspect = mode == 2 ? 1.0 : 2.0; // eye width / eye height
    double h = w / eyeAspect;
    if (stereo == 1)
        h *= 2.0;
    else if (stereo == 2)
        h /= 2.0;
    const int ph = std::max(2, int(std::lround(h / 2.0)) * 2);
    return {{QStringLiteral("mode"), mode == 1 ? QStringLiteral("360") : mode == 2 ? QStringLiteral("180") : QStringLiteral("flat")},
            {QStringLiteral("stereo"), QString::fromLatin1(sk::stereoName(sk::stereoFromInt(stereo)))},
            {QStringLiteral("eyeDistance"), m_project.eyeDistance()},
            {QStringLiteral("suggestedSize"), QVariantMap{{QStringLiteral("width"), w}, {QStringLiteral("height"), ph}}}};
}

bool AppController::setProjectPanorama(const QVariantMap &patch)
{
    namespace sk = drift::sky;
    int mode = m_project.panorama();
    int stereo = m_project.panoramaStereo();
    double eyeDistance = m_project.eyeDistance();
    if (patch.contains(QStringLiteral("mode"))) {
        const QString m = patch.value(QStringLiteral("mode")).toString();
        if (m == QLatin1String("flat") || m == QLatin1String("off"))
            mode = 0;
        else if (m == QLatin1String("360"))
            mode = 1;
        else if (m == QLatin1String("180"))
            mode = 2;
        else
            return false;
    }
    if (patch.contains(QStringLiteral("stereo"))) {
        sk::Stereo st;
        if (!sk::stereoFromName(patch.value(QStringLiteral("stereo")).toString().toStdString(), &st))
            return false;
        stereo = int(st);
    }
    if (patch.contains(QStringLiteral("eyeDistance"))) {
        bool ok = false;
        const double d = patch.value(QStringLiteral("eyeDistance")).toDouble(&ok);
        if (!ok || d <= 0.0 || d >= 1000.0)
            return false;
        eyeDistance = d;
    }
    if (mode == m_project.panorama() && stereo == m_project.panoramaStereo() && eyeDistance == m_project.eyeDistance())
        return true;
    const drift::Project before = m_project;
    m_project.setPanorama(mode);
    m_project.setPanoramaStereo(stereo);
    m_project.setEyeDistance(eyeDistance);
    pushProjectEdit(before, tr("360° output"));
    finishEdit(mode == 0 ? tr("The project exports a flat video") : tr("The project exports a 360° video"));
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

// ---- Posing by the rig, Auto-rig and animations from other files -------------------------------

namespace {

drift::TimeUs poseKeyTolerance(const drift::Project &project)
{
    return drift::secondsToUs(0.5 / double(std::max(1, project.fps())));
}

// A path or file:// URL as a local path.
QString localPath(const QString &pathOrUrl)
{
    const QUrl url(pathOrUrl);
    return url.isLocalFile() ? url.toLocalFile() : pathOrUrl;
}

// What a model clip draws: its file, or the auto-rigged copy.
std::shared_ptr<const drift::ModelAsset> drawnAsset(const drift::Clip &clip)
{
    return drift::model3d::modelClipAsset(clip.path.isEmpty() ? clip.model3d.path : clip.path, clip.model3d);
}

} // namespace

QVariantMap AppController::model3dRigState(int trackIndex, int clipIndex) const
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return fail(QStringLiteral("no such clip"));
    const drift::Clip &clip = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (!isMeshModelClip(clip))
        return fail(QStringLiteral("not a 3D model clip"));
    const auto file = drift::loadModelAssetCached(clip.model3d.path);
    const bool fileRig = file && file->rig && drift::modelRigIsPosable(*file->rig);
    const bool autoRig = !fileRig && !clip.model3d.autoRig.isEmpty();
    const drift::TimeUs relative = m_playheadUs - clip.timelineStart;
    QVariantList keys;
    for (const drift::Model3dPoseKey &key : clip.model3d.poseKeys)
        keys.append(drift::usToSeconds(clip.timelineStart + key.timeUs));
    QVariantList animations;
    for (const drift::Model3dAnimationRef &ref : clip.model3d.animations)
        animations.append(QVariantMap{{QStringLiteral("name"), ref.name}, {QStringLiteral("imported"), ref.isImported()}});
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("rig"), fileRig ? QStringLiteral("file") : autoRig ? QStringLiteral("auto") : QString()},
        // Auto-rig only builds on a file without a rig of any kind (it would replace a rigid one's
        // animations otherwise).
        {QStringLiteral("canAutoRig"), file && !file->rig},
        {QStringLiteral("posed"), !clip.model3d.pose.isEmpty() || !clip.model3d.poseKeys.isEmpty()},
        {QStringLiteral("keyed"), !clip.model3d.poseKeys.isEmpty()},
        {QStringLiteral("keyAtPlayhead"), clip.model3d.poseKeyAt(relative, poseKeyTolerance(m_project)) >= 0},
        {QStringLiteral("poseKeys"), keys},
        {QStringLiteral("animations"), animations},
        {QStringLiteral("animation"), clip.model3d.animation},
    };
}

QVariantMap AppController::autoRigModel3d(int trackIndex, int clipIndex, const QString &kind)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return fail(QStringLiteral("no such clip"));
    const drift::Clip &current = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (!isMeshModelClip(current))
        return fail(QStringLiteral("not a 3D model clip"));
    const auto file = drift::loadModelAssetCached(current.model3d.path);
    if (!file)
        return fail(loadError(current.model3d.path));
    if (file->rig)
        return fail(tr("This model already has a rig of its own."));
    const QList<drift::Model3dRigJoint> joints =
        kind == QLatin1String("chain") ? drift::fitChainRig(*file) : drift::fitHumanoidRig(*file);
    if (joints.isEmpty())
        return fail(tr("This model has no mesh to rig."));
    const drift::Project before = m_project;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    clip.model3d.autoRig = joints;
    // A pose made on an earlier rig named other joints.
    clip.model3d.pose.clear();
    clip.model3d.poseKeys.clear();
    pushProjectEdit(before, tr("Auto-rig"));
    finishEdit(tr("Rig added: %n joints. Drag the joints to pose the model, or Adjust rig to move them.", "",
                  int(joints.size())));
    return {{QStringLiteral("ok"), true}, {QStringLiteral("joints"), int(joints.size())}};
}

bool AppController::removeModel3dAutoRig(int trackIndex, int clipIndex)
{
    if (!isValidClipIndex(trackIndex, clipIndex)
        || m_project.tracks().at(trackIndex).clips.at(clipIndex).model3d.autoRig.isEmpty())
        return false;
    const drift::Project before = m_project;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    clip.model3d.autoRig.clear();
    clip.model3d.pose.clear();
    clip.model3d.poseKeys.clear();
    pushProjectEdit(before, tr("Remove rig"));
    finishEdit(tr("Rig removed"));
    return true;
}

bool AppController::keyModel3dPose(int trackIndex, int clipIndex)
{
    if (!isValidClipIndex(trackIndex, clipIndex)
        || m_project.tracks().at(trackIndex).clips.at(clipIndex).type != drift::ClipType::Model3d)
        return false;
    const drift::Project before = m_project;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    const drift::TimeUs relative = std::clamp<drift::TimeUs>(m_playheadUs - clip.timelineStart, 0, clip.timelineDuration);
    const drift::Model3dPose pose = clip.model3d.poseAt(relative);
    if (clip.model3d.poseKeys.isEmpty()) {
        // The first key: the pose so far becomes it.
        clip.model3d.poseKeys.append(drift::Model3dPoseKey{relative, pose});
        clip.model3d.pose.clear();
    } else {
        const int existing = clip.model3d.poseKeyAt(relative, poseKeyTolerance(m_project));
        if (existing >= 0) {
            m_project = before;
            return false;
        }
        clip.model3d.setPoseAt(relative, pose, 0);
    }
    pushProjectEdit(before, tr("Key pose"));
    finishEdit(tr("Pose keyed. Move the playhead and pose again: Dafin blends between the keys."));
    return true;
}

bool AppController::removeModel3dPoseKey(int trackIndex, int clipIndex)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return false;
    const drift::Clip &current = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    const int at = current.model3d.poseKeyAt(m_playheadUs - current.timelineStart, poseKeyTolerance(m_project));
    if (at < 0)
        return false;
    const drift::Project before = m_project;
    drift::Model3dSource &m = m_project.tracks()[trackIndex].clips[clipIndex].model3d;
    const drift::Model3dPose kept = m.poseKeys.at(at).joints;
    m.poseKeys.removeAt(at);
    // The last key gone: its pose stays, unkeyed, rather than snapping back to rest.
    if (m.poseKeys.isEmpty())
        m.pose = kept;
    pushProjectEdit(before, tr("Delete pose key"));
    finishEdit(tr("Pose key deleted"));
    return true;
}

bool AppController::resetModel3dPose(int trackIndex, int clipIndex, bool everywhere)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return false;
    const drift::Project before = m_project;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    drift::Model3dSource &m = clip.model3d;
    if (m.pose.isEmpty() && m.poseKeys.isEmpty()) {
        m_project = before;
        return false;
    }
    if (everywhere || m.poseKeys.isEmpty()) {
        m.pose.clear();
        m.poseKeys.clear();
    } else {
        m.setPoseAt(m_playheadUs - clip.timelineStart, {}, poseKeyTolerance(m_project));
    }
    pushProjectEdit(before, tr("Reset pose"));
    finishEdit(everywhere ? tr("Pose cleared") : tr("Pose reset here"));
    return true;
}

double AppController::stepModel3dPoseKey(int trackIndex, int clipIndex, int direction)
{
    if (!isValidClipIndex(trackIndex, clipIndex) || direction == 0)
        return -1.0;
    const drift::Clip &clip = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    const drift::TimeUs relative = m_playheadUs - clip.timelineStart;
    const drift::TimeUs tolerance = poseKeyTolerance(m_project);
    const drift::Model3dPoseKey *found = nullptr;
    for (const drift::Model3dPoseKey &key : clip.model3d.poseKeys) {
        if (direction > 0 && key.timeUs > relative + tolerance) {
            found = &key;
            break;
        }
        if (direction < 0 && key.timeUs < relative - tolerance)
            found = &key;
    }
    if (!found)
        return -1.0;
    const double seconds = drift::usToSeconds(clip.timelineStart + found->timeUs);
    setPlayheadSeconds(seconds);
    return seconds;
}

bool AppController::model3dPoseKeyAt(int trackIndex, int clipIndex, double atSeconds) const
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return false;
    const drift::Clip &clip = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    return clip.type == drift::ClipType::Model3d
           && clip.model3d.poseKeyAt(drift::secondsToUs(atSeconds) - clip.timelineStart, poseKeyTolerance(m_project))
                  >= 0;
}

bool AppController::moveModel3dPoseKey(int trackIndex, int clipIndex, double fromSeconds, double toSeconds)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return false;
    const drift::Clip &current = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    const drift::TimeUs tolerance = poseKeyTolerance(m_project);
    const int from = current.model3d.poseKeyAt(drift::secondsToUs(fromSeconds) - current.timelineStart, tolerance);
    if (current.type != drift::ClipType::Model3d || from < 0)
        return false;
    const drift::TimeUs to = std::clamp<drift::TimeUs>(drift::secondsToUs(toSeconds) - current.timelineStart, 0,
                                                       current.timelineDuration);
    if (std::abs(to - current.model3d.poseKeys.at(from).timeUs) <= tolerance / 2)
        return false;
    const drift::Project before = m_project;
    drift::Model3dSource &m = m_project.tracks()[trackIndex].clips[clipIndex].model3d;
    const drift::Model3dPose joints = m.poseKeys.takeAt(from).joints;
    const int there = m.poseKeyAt(to, tolerance);
    if (there >= 0)
        m.poseKeys.removeAt(there);
    int insertAt = 0;
    while (insertAt < m.poseKeys.size() && m.poseKeys.at(insertAt).timeUs < to)
        ++insertAt;
    m.poseKeys.insert(insertAt, drift::Model3dPoseKey{to, joints});
    pushProjectEdit(before, tr("Move pose key"));
    finishEdit(tr("Pose key moved"));
    return true;
}

QVariantMap AppController::model3dAnimationFileFit(int trackIndex, int clipIndex, const QString &pathOrUrl) const
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return fail(QStringLiteral("no such clip"));
    const drift::Clip &clip = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (!isMeshModelClip(clip))
        return fail(QStringLiteral("not a 3D model clip"));
    const QString path = localPath(pathOrUrl);
    // A .gltf package or a zip is only read once it is packed (add does that); a .glb reads as is.
    if (!AssetLibrary::isModelPath(path))
        return {{QStringLiteral("ok"), true}, {QStringLiteral("fits"), false}};
    const auto target = drawnAsset(clip);
    const auto from = drift::loadModelAssetCached(path);
    if (!target || !from)
        return fail(loadError(path));
    if (!from->rig || from->rig->animations.isEmpty() || !target->rig || !drift::modelRigIsPosable(*target->rig))
        return {{QStringLiteral("ok"), true}, {QStringLiteral("fits"), false},
                {QStringLiteral("animations"), from->rig ? int(from->rig->animations.size()) : 0}};
    int joints = 0;
    const int matched = drift::modelRigSharedJoints(*from->rig, *target->rig, &joints);
    // Half the joints named alike is the same skeleton or a close cousin; fewer would flail.
    const bool fits = joints > 0 && matched * 2 >= joints;
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("fits"), fits},
        {QStringLiteral("matched"), matched},
        {QStringLiteral("joints"), joints},
        {QStringLiteral("animations"), int(from->rig->animations.size())},
    };
}

QVariantMap AppController::addModel3dAnimationFile(int trackIndex, int clipIndex, const QString &pathOrUrl)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return fail(QStringLiteral("no such clip"));
    if (!isMeshModelClip(m_project.tracks().at(trackIndex).clips.at(clipIndex)))
        return fail(QStringLiteral("not a 3D model clip"));
    QString error;
    const QString path = packedGltfModelPath(localPath(pathOrUrl), &error);
    if (path.isEmpty())
        return fail(error.isEmpty() ? tr("That file could not be read.") : error);
    if (QFileInfo(path).suffix().compare(QLatin1String("fbx"), Qt::CaseInsensitive) == 0)
        return fail(tr("FBX animations are not read yet. Download the animation as GLB instead."));
    const QVariantMap fit = model3dAnimationFileFit(trackIndex, clipIndex, path);
    if (!fit.value(QStringLiteral("ok")).toBool())
        return fit;
    if (!fit.value(QStringLiteral("fits")).toBool()) {
        if (fit.value(QStringLiteral("animations")).toInt() == 0)
            return fail(tr("That file has no animation in it."));
        return fail(tr("That animation was made for a different skeleton: too few of its joints match this "
                       "model's rig. Auto-rig the model, or use an animation exported for this character."));
    }
    const auto from = drift::loadModelAssetCached(path);
    if (!from || !from->rig)
        return fail(loadError(path));

    const drift::Project before = m_project;
    drift::Model3dSource &m = m_project.tracks()[trackIndex].clips[clipIndex].model3d;
    const QString base = QFileInfo(path).completeBaseName();
    int firstAdded = -1;
    for (int i = 0; i < from->rig->animations.size(); ++i) {
        drift::Model3dAnimationRef ref;
        const QString own = from->rig->animations.at(i).name;
        ref.name = own.isEmpty() || own.startsWith(QLatin1String("Armature")) ? base
                   : from->rig->animations.size() == 1 ? base
                                                      : base + QStringLiteral(" · ") + own;
        ref.durationUs = drift::modelAnimationDurationUs(*from, i);
        ref.file = path;
        ref.fileAnimation = i;
        // The same animation twice is picked, not added again.
        const int existing = int(m.animations.indexOf(ref));
        if (existing >= 0) {
            if (firstAdded < 0)
                firstAdded = existing;
            continue;
        }
        m.animations.append(ref);
        if (firstAdded < 0)
            firstAdded = int(m.animations.size()) - 1;
    }
    if (firstAdded < 0) {
        m_project = before;
        return fail(tr("That file has no animation in it."));
    }
    m.animation = firstAdded;
    m.loop = drift::VectorLoop::Loop;
    const QString name = m.animations.at(firstAdded).name;
    pushProjectEdit(before, tr("Add animation"));
    finishEdit(tr("Animation “%1” added: press Play to see it move").arg(name));
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("added"), int(from->rig->animations.size())},
        {QStringLiteral("name"), name},
        {QStringLiteral("matched"), fit.value(QStringLiteral("matched"))},
    };
}
