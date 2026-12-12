// Dafin: the Pilot keyframe camera (docs/pilot-keyframe-camera.md). The flight maths are Qt-free in
// engine/render3d/scene/PilotFlight.* (tests/tst_pilotflight.cpp); this file holds the pilot's state,
// shows its unkeyed pose through the camera stream (RenderOptions::Pilot), and writes keys.
#include "ui/preview/PreviewController.h"

#include "app/editor/AppController.h"
#include "app/editor/AppControllerDetail.h"
#include "core/edit/TimelineOps.h"
#include "engine/compositor/FrameCompositor.h"
#include "engine/compositor/PreviewStream.h"
#include "engine/render3d/scene/CardBend.h"
#include "engine/render3d/scene/ClipTransform3d.h"
#include "engine/render3d/scene/SceneCamera3d.h"
#include "engine/render3d/scene/SkyFormat.h"

#include <QPolygonF>
#include <QTimer>
#include <QTransform>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <cmath>
#include <cstdlib>

using namespace drift::appdetail;
namespace pl = drift::pilot;

namespace {

// Dafin's 3D scale (the models' default): 100 px is a metre. Only for the HUD's distances.
constexpr double kPxPerMetre = 100.0;
// Nearer than this a VR viewer strains to fuse a title.
constexpr double kComfortMetres = 0.5;

bool findClipById(const QList<drift::Track> &tracks, const QString &id, int *trackIndex, int *clipIndex)
{
    if (id.isEmpty())
        return false;
    for (int t = 0; t < tracks.size(); ++t) {
        const QList<drift::Clip> &clips = tracks.at(t).clips;
        for (int c = 0; c < clips.size(); ++c) {
            if (clips.at(c).id == id) {
                *trackIndex = t;
                *clipIndex = c;
                return true;
            }
        }
    }
    return false;
}

// A clip the pilot can move: anything drawn as a card or a model, not a sky, a camera or an
// adjustment, on a visual track.
bool pilotable(const drift::Track &track, const drift::Clip &clip)
{
    return track.type != drift::TrackType::Audio && clip.type != drift::ClipType::Audio
           && clip.type != drift::ClipType::Adjustment && clip.type != drift::ClipType::Subtitle && !clip.sky;
}

bool changed(double a, double b)
{
    return std::abs(a - b) > 1e-6;
}

QVector3D toQ(const pl::Vec3 &v)
{
    return QVector3D(float(v.x), float(v.y), float(v.z));
}

} // namespace

// ---- State ----------------------------------------------------------------------------------------

bool PreviewController::pilotCameraClip(drift::TimeUs atUs, int *trackIndex, int *clipIndex) const
{
    const QList<drift::Track> &tracks = m_app.m_project.tracks();
    const drift::Clip *camera = drift::cameraClipAt(tracks, atUs);
    return camera && findClipById(tracks, camera->id, trackIndex, clipIndex);
}

pl::CameraPose PreviewController::pilotCameraFromProject() const
{
    const QSizeF canvas = projectSize();
    drift::SceneCamera3d camera = drift::defaultSceneCamera(canvas);
    int t = -1;
    int c = -1;
    if (pilotCameraClip(m_app.m_playheadUs, &t, &c)) {
        camera = drift::sceneCameraFromClip(m_app.m_project.tracks().at(t).clips.at(c), m_app.m_playheadUs, 1.0, canvas,
                                            m_app.m_project.tracks());
    }
    pl::CameraPose pose;
    pose.eye = {camera.positionX, camera.positionY, camera.positionZ};
    if (camera.aimAtTarget) {
        // A camera that aims at its point of interest keeps no heading of its own: read where it looks.
        const QVector3D ahead = drift::sceneCameraRotation(camera).mapVector(QVector3D(0.f, 0.f, 1.f));
        pl::headingOf({ahead.x(), ahead.y(), ahead.z()}, &pose.yaw, &pose.pitch);
    } else {
        pose.yaw = camera.rotationY;
        pose.pitch = std::clamp(camera.rotationX, -pl::kMaxPitch, pl::kMaxPitch);
    }
    pose.roll = camera.rotationZ;
    pose.zoom = std::max(1.0, camera.zoom);
    return pose;
}

bool PreviewController::pilotObjectFromProject(const QString &clipId, pl::ObjectPose *out) const
{
    int t = -1;
    int c = -1;
    const QList<drift::Track> &tracks = m_app.m_project.tracks();
    if (!findClipById(tracks, clipId, &t, &c))
        return false;
    const drift::Clip &clip = tracks.at(t).clips.at(c);
    if (!clip.containsTime(m_app.m_playheadUs) || !pilotable(tracks.at(t), clip))
        return false;
    const QSizeF canvas = projectSize();
    const drift::TimeUs rel = qMax<drift::TimeUs>(0, m_app.m_playheadUs - clip.timelineStart);
    pl::ObjectPose pose;
    pose.x = clipTransformValue(clip.transformX, rel, 0.0);
    pose.y = clipTransformValue(clip.transformY, rel, 0.0);
    pose.width = clipTransformValue(clip.transformW, rel, canvas.width());
    pose.height = clipTransformValue(clip.transformH, rel, canvas.height());
    pose.z = clipTransformValue(clip.positionZ, rel, 0.0);
    pose.rotationX = clipTransformValue(clip.rotationX, rel, 0.0);
    pose.rotationY = clipTransformValue(clip.rotationY, rel, 0.0);
    pose.rotation = clipTransformValue(clip.rotation, rel, 0.0);
    const drift::bend::CardBend bend = drift::clipBendAt(clip, rel);
    pose.bendH = bend.bendH;
    pose.bendV = bend.bendV;
    pose.twist = bend.twist;
    pose.thickness = clip.thickness.isEmpty() ? 0.0 : std::max(0.0, clip.thickness.evaluateAt(rel));
    pose.skewX = clip.skewX.isEmpty() ? 0.0 : std::clamp(clip.skewX.evaluateAt(rel), -pl::kMaxSkew, pl::kMaxSkew);
    pose.skewY = clip.skewY.isEmpty() ? 0.0 : std::clamp(clip.skewY.evaluateAt(rel), -pl::kMaxSkew, pl::kMaxSkew);
    *out = pose;
    return true;
}

drift::SceneCamera3d PreviewController::pilotSceneCamera(const pl::CameraPose &pose) const
{
    drift::SceneCamera3d camera = drift::defaultSceneCamera(projectSize());
    camera.positionX = pose.eye.x;
    camera.positionY = pose.eye.y;
    camera.positionZ = pose.eye.z;
    camera.rotationX = pose.pitch;
    camera.rotationY = pose.yaw;
    camera.rotationZ = pose.roll;
    camera.aimAtTarget = false;
    camera.zoom = std::max(1.0, pose.zoom);
    return camera;
}

void PreviewController::pilotSync()
{
    if (!m_pilot.on)
        return;
    if (!m_pilot.cameraDirty && !m_pilot.recording)
        m_pilot.camera = pilotStartPose();
    if (!m_pilot.targetClipId.isEmpty() && !m_pilot.objectDirty) {
        pl::ObjectPose pose;
        if (pilotObjectFromProject(m_pilot.targetClipId, &pose)) {
            m_pilot.object = pose;
            m_pilot.objectSized = false;
        } else {
            // The clip left the playhead (or was undone away): the pilot flies the camera again.
            m_pilot.targetClipId.clear();
            pushPilot();
        }
    }
    emit pilotChanged();
}

void PreviewController::pushPilot()
{
    FrameCompositor::RenderOptions::Pilot request;
    if (m_pilot.on) {
        if (m_pilot.cameraDirty || m_pilot.recording) {
            request.cameraActive = true;
            request.camera = pilotSceneCamera(m_pilot.camera);
            // Dafin: the pilot started from the 360° view and now carries its look; once it keys or
            // keeps, the camera has it, so the old view must not come back over it.
            m_view.moved = false;
        }
        if (m_pilot.objectDirty && !m_pilot.targetClipId.isEmpty()) {
            request.clipId = m_pilot.targetClipId;
            request.clipPose = m_pilot.object;
            request.clipSized = m_pilot.objectSized;
        }
    }
    // Dafin: Draw path's view (top, side, front, free): the preview shows the scene from there while
    // the shot's camera stays where it is. A camera-move preview flies the shot instead.
    if (m_pilot.on && m_path.viewing && !m_moves.previewing) {
        request.cameraActive = true;
        request.lookOnly = false;
        request.camera = pilotSceneCamera(m_path.viewCamera);
    }
    // Dafin: the 360° navigator's view, wherever the pilot is not showing a camera of its own.
    if (!request.cameraActive && (m_view.moved || m_view.pending)) {
        request.cameraActive = true;
        request.lookOnly = true;
        request.camera = pilotSceneCamera(m_view.pose);
    }
    request.serial = ++m_pilot.serial;
    m_app.m_playback.setStreamPilot(PreviewStream::Camera, request);
}

QString PreviewController::pilotTargetName() const
{
    if (m_pilot.targetClipId.isEmpty())
        return tr("Camera");
    int t = -1;
    int c = -1;
    if (!findClipById(m_app.m_project.tracks(), m_pilot.targetClipId, &t, &c))
        return tr("Clip");
    const drift::Clip &clip = m_app.m_project.tracks().at(t).clips.at(c);
    if (!clip.name.isEmpty())
        return clip.name;
    return clip.type == drift::ClipType::Text ? tr("Title") : tr("Clip");
}

QVariantMap PreviewController::pilotState() const
{
    const double h = projectSize().height();
    const pl::CameraPose &cam = m_pilot.camera;
    QVariantMap state{
        {QStringLiteral("on"), m_pilot.on},
        {QStringLiteral("target"), m_pilot.targetClipId.isEmpty() ? QStringLiteral("camera") : m_pilot.targetClipId},
        {QStringLiteral("targetName"), pilotTargetName()},
        {QStringLiteral("dirty"), m_pilot.cameraDirty || m_pilot.objectDirty},
        {QStringLiteral("cameraDirty"), m_pilot.cameraDirty},
        {QStringLiteral("objectDirty"), m_pilot.objectDirty},
        {QStringLiteral("recording"), m_pilot.recording},
        {QStringLiteral("samples"), int(m_pilot.samples.size())},
        {QStringLiteral("mode"), pilotMode()},
        {QStringLiteral("speed"), m_pilot.speedFactor},
        {QStringLiteral("advance"), m_pilot.advanceSeconds},
        {QStringLiteral("eye"), QVariantMap{{QStringLiteral("x"), cam.eye.x}, {QStringLiteral("y"), cam.eye.y},
                                            {QStringLiteral("z"), cam.eye.z}}},
        {QStringLiteral("yaw"), cam.yaw},
        {QStringLiteral("pitch"), cam.pitch},
        {QStringLiteral("lensMm"), drift::focalLengthFromZoom(cam.zoom, h)},
        {QStringLiteral("fov"), pl::fovFromZoom(cam.zoom, h)},
        {QStringLiteral("panorama"), m_app.m_project.panorama()},
        {QStringLiteral("stereo"), m_app.m_project.panoramaStereo()},
        {QStringLiteral("hasCamera"), drift::cameraTrackIndex(m_app.m_project.tracks()) >= 0},
    };
    bool hasSky = false;
    bool vrSky = false;
    for (const drift::Track &track : m_app.m_project.tracks()) {
        for (const drift::Clip &clip : track.clips) {
            if (clip.sky && clip.containsTime(m_app.m_playheadUs)) {
                hasSky = true;
                vrSky = vrSky || clip.skyStereo != 0;
            }
        }
    }
    state.insert(QStringLiteral("hasSky"), hasSky);
    const bool immersive = m_app.m_project.panoramaStereo() != 0 || vrSky;
    state.insert(QStringLiteral("vr"), immersive);
    if (!m_pilot.targetClipId.isEmpty()) {
        const pl::ObjectPose &o = m_pilot.object;
        const QVector3D centre(float(o.x + o.width * 0.5), float(o.y + o.height * 0.5), float(o.z));
        const double metres = double((centre - toQ(cam.eye)).length()) / kPxPerMetre;
        state.insert(QStringLiteral("distanceM"), metres);
        state.insert(QStringLiteral("tooClose"), immersive && metres < kComfortMetres);
        state.insert(QStringLiteral("bendH"), o.bendH);
        state.insert(QStringLiteral("bendV"), o.bendV);
        state.insert(QStringLiteral("twist"), o.twist);
        state.insert(QStringLiteral("thickness"), o.thickness);
        state.insert(QStringLiteral("skewX"), o.skewX);
        state.insert(QStringLiteral("skewY"), o.skewY);
        state.insert(QStringLiteral("isModel"), pilotTargetIsModel());
        // Dafin: the flown clip's outline as the preview shows it (project px, top-left, top-right,
        // bottom-right, bottom-left), for the element tools; empty when a corner is behind the eye.
        QVariantList quad;
        for (const QPointF &p : pilotObjectQuad(o))
            quad.append(QVariantMap{{QStringLiteral("x"), p.x()}, {QStringLiteral("y"), p.y()}});
        state.insert(QStringLiteral("quad"), quad);
    }
    state.insert(QStringLiteral("selectionCount"), m_app.selectionCount());
    // Dafin: a camera move is flying in the preview (PreviewControllerPilotMoves.cpp).
    state.insert(QStringLiteral("movePreviewing"), m_moves.previewing);
    return state;
}

// ---- Switching on and off -------------------------------------------------------------------------

void PreviewController::setPilot(bool on)
{
    if (on == m_pilot.on)
        return;
    if (!on) {
        // Dafin: a camera-move preview is only a look; it goes before the view is kept. The path
        // editor's view goes back to the shot.
        pilotMoveStopPreview();
        m_path.editing = false;
        m_path.viewing = false;
        m_path.view = QStringLiteral("shot");
        if (m_pilot.recording)
            pilotFinishRecording();
        // The preview freezes where the pilot left it: unkeyed moves are kept as an edit would write
        // them, so the picture stays as it is and the 2D tools take over.
        pilotKeep(tr("Pilot: keep the view"));
        m_pilot.on = false;
        m_pilot.targetClipId.clear();
        m_pilot.samples.clear();
        m_pilot.recording = false;
        pushPilot();
        updateActiveTool();
        emit pilotChanged();
        return;
    }
    // A camera turn still waiting to be written goes in first, as its own step.
    view360Commit();
    m_pilot.on = true;
    m_pilot.cameraDirty = false;
    m_pilot.objectDirty = false;
    m_pilot.objectSized = false;
    m_pilot.targetClipId.clear();
    m_pilot.samples.clear();
    // The pilot starts from what is on screen, the 360° view included.
    m_pilot.camera = pilotStartPose();
    pushPilot();
    updateActiveTool();
    emit pilotChanged();
}

void PreviewController::pilotKeep(const QString &text)
{
    if (!m_pilot.cameraDirty && !m_pilot.objectDirty)
        return;
    const QString selected = selectedClipId();
    const drift::Project before = m_app.m_project;
    bool created = false;
    bool wrote = false;
    if (m_pilot.cameraDirty)
        wrote = pilotWriteCamera(m_app.m_playheadUs, m_pilot.camera, false, &created) || wrote;
    if (m_pilot.objectDirty && !m_pilot.targetClipId.isEmpty())
        wrote = pilotWriteObject(false) || wrote;
    m_pilot.cameraDirty = false;
    m_pilot.objectDirty = false;
    if (!wrote) {
        m_app.m_project = before;
        return;
    }
    m_app.pushProjectEdit(before, text);
    m_app.finishEdit(text);
    if (created && !selected.isEmpty())
        m_app.selectClipById(selected);
}

QString PreviewController::pilotMode() const
{
    return m_pilot.mode == pl::FlightMode::Free ? QStringLiteral("free") : QStringLiteral("helicopter");
}

void PreviewController::setPilotMode(const QString &mode)
{
    const pl::FlightMode next = mode == QLatin1String("free") ? pl::FlightMode::Free : pl::FlightMode::Helicopter;
    if (next == m_pilot.mode)
        return;
    m_pilot.mode = next;
    emit pilotChanged();
}

void PreviewController::setPilotAdvance(double seconds)
{
    const double next = std::isfinite(seconds) ? std::clamp(seconds, 0.0, 60.0) : 0.0;
    if (qFuzzyCompare(next + 1.0, m_pilot.advanceSeconds + 1.0))
        return;
    m_pilot.advanceSeconds = next;
    emit pilotChanged();
}

void PreviewController::setPilotSpeed(double factor)
{
    const double next = std::isfinite(factor) ? std::clamp(factor, 1.0 / 16.0, 16.0) : 1.0;
    if (qFuzzyCompare(next, m_pilot.speedFactor))
        return;
    m_pilot.speedFactor = next;
    emit pilotChanged();
}

void PreviewController::setPilotInvertLook(bool on)
{
    if (on == m_pilot.invertLook)
        return;
    m_pilot.invertLook = on;
    emit pilotChanged();
}

void PreviewController::setPilotRecording(bool on)
{
    if (on == m_pilot.recording)
        return;
    if (on) {
        if (!m_pilot.on)
            setPilot(true);
        // A recording flies the camera.
        if (!m_pilot.targetClipId.isEmpty())
            pilotTarget(QStringLiteral("camera"));
        m_pilot.samples.clear();
        m_pilot.recording = true;
    } else {
        m_pilot.recording = false;
        pilotFinishRecording();
    }
    pushPilot();
    emit pilotChanged();
}

bool PreviewController::panoramaFrame() const
{
    return m_app.m_playback.previewPanoramaFrame();
}

void PreviewController::setPanoramaFrame(bool on)
{
    m_app.m_playback.setPreviewPanoramaFrame(on);
    emit pilotChanged();
}

int PreviewController::stereoPreview() const
{
    return m_app.m_playback.stereoPreview();
}

void PreviewController::setStereoPreview(int view)
{
    m_app.m_playback.setStereoPreview(view);
    emit pilotChanged();
}

// ---- Flying ---------------------------------------------------------------------------------------

void PreviewController::pilotStep(double dtSeconds, double forward, double right, double up, bool fast, bool slow)
{
    if (!m_pilot.on)
        return;
    const double dt = std::isfinite(dtSeconds) ? std::clamp(dtSeconds, 0.0, 0.1) : 0.0;
    const bool moving = (forward != 0.0 || right != 0.0 || up != 0.0) && dt > 0.0;
    // Dafin: in a Draw path view other than the shot, W A S D E Q fly that view (it becomes Free).
    if (moving && m_path.viewing && !m_moves.previewing) {
        pl::Stick stick;
        stick.forward = std::clamp(forward, -1.0, 1.0);
        stick.right = std::clamp(right, -1.0, 1.0);
        stick.up = std::clamp(up, -1.0, 1.0);
        const double speed = pl::cruiseSpeed(projectSize().height()) * m_pilot.speedFactor * (fast ? 4.0 : 1.0)
                             * (slow ? 0.25 : 1.0) * std::max(1.0, m_path.viewDistance / std::max(1.0, m_path.viewCamera.zoom));
        m_path.viewCamera = pl::flyCamera(m_path.viewCamera, stick, speed * dt, pl::FlightMode::Free);
        m_path.view = QStringLiteral("free");
        pushPilot();
        emit pilotChanged();
        return;
    }
    if (moving) {
        const double speed = pl::cruiseSpeed(projectSize().height()) * m_pilot.speedFactor * (fast ? 4.0 : 1.0)
                             * (slow ? 0.25 : 1.0);
        pl::Stick stick;
        stick.forward = std::clamp(forward, -1.0, 1.0);
        stick.right = std::clamp(right, -1.0, 1.0);
        stick.up = std::clamp(up, -1.0, 1.0);
        if (m_pilot.targetClipId.isEmpty()) {
            m_pilot.camera = pl::flyCamera(m_pilot.camera, stick, speed * dt, m_pilot.mode);
            m_pilot.cameraDirty = true;
        } else {
            m_pilot.object = pl::flyObject(m_pilot.object, stick, speed * dt, m_pilot.camera.yaw);
            m_pilot.objectDirty = true;
        }
        pushPilot();
        emit pilotChanged();
    }
    // A recording samples the camera on every frame the timeline plays, moving or not.
    if (m_pilot.recording && m_app.playing() && m_pilot.targetClipId.isEmpty()) {
        if (m_pilot.samples.empty() || m_pilot.samples.back().timeUs != m_app.m_playheadUs)
            m_pilot.samples.push_back({m_app.m_playheadUs, m_pilot.camera});
    }
}

QVariantMap PreviewController::pilotMove(double forwardPx, double rightPx, double upPx, double lookRightDeg,
                                         double lookUpDeg)
{
    if (!m_pilot.on)
        setPilot(true);
    const auto finite = [](double v) { return std::isfinite(v) ? v : 0.0; };
    pl::Stick stick;
    stick.lookRight = finite(lookRightDeg);
    stick.lookUp = finite(lookUpDeg);
    // The stick moves along unit axes, so the step's distance is 1 px and the axes carry the px.
    stick.forward = finite(forwardPx);
    stick.right = finite(rightPx);
    stick.up = finite(upPx);
    if (m_pilot.targetClipId.isEmpty()) {
        m_pilot.camera = pl::flyCamera(m_pilot.camera, stick, 1.0, m_pilot.mode);
        m_pilot.cameraDirty = true;
    } else {
        m_pilot.object = pl::flyObject(m_pilot.object, stick, 1.0, m_pilot.camera.yaw);
        m_pilot.objectDirty = true;
    }
    pushPilot();
    emit pilotChanged();
    return pilotState();
}

void PreviewController::pilotLook(double dxPx, double dyPx, double viewportHeight)
{
    if (!m_pilot.on || (dxPx == 0.0 && dyPx == 0.0))
        return;
    const double h = projectSize().height();
    if (m_pilot.targetClipId.isEmpty()) {
        // A 360° player grabs the picture: drag right and the view turns left.
        const double k = pl::lookDegreesPerPixel(viewportHeight, pl::fovFromZoom(m_pilot.camera.zoom, h))
                         * (m_pilot.invertLook ? -1.0 : 1.0);
        pl::Stick stick;
        stick.lookRight = -dxPx * k;
        stick.lookUp = dyPx * k;
        m_pilot.camera = pl::flyCamera(m_pilot.camera, stick, 0.0, m_pilot.mode);
        m_pilot.cameraDirty = true;
    } else {
        // A clip turns the way it is pushed: half a turn for a drag over the viewport's height.
        const double k = 180.0 / std::max(1.0, viewportHeight);
        pl::Stick stick;
        stick.lookRight = dxPx * k;
        stick.lookUp = -dyPx * k;
        m_pilot.object = pl::flyObject(m_pilot.object, stick, 0.0, m_pilot.camera.yaw);
        m_pilot.objectDirty = true;
    }
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotBend(double dxPx, double dyPx, double viewportHeight, bool twist)
{
    if (!m_pilot.on || m_pilot.targetClipId.isEmpty())
        return;
    int t = -1;
    int c = -1;
    if (findClipById(m_app.m_project.tracks(), m_pilot.targetClipId, &t, &c)
        && m_app.m_project.tracks().at(t).clips.at(c).type == drift::ClipType::Model3d) {
        emit pilotMessage(tr("A 3D model keeps its shape; bend works on titles, pictures and videos"));
        return;
    }
    const double k = 180.0 / std::max(1.0, viewportHeight);
    m_pilot.object = twist ? pl::bendObject(m_pilot.object, 0.0, 0.0, dxPx * k)
                           : pl::bendObject(m_pilot.object, dxPx * k, dyPx * k, 0.0);
    m_pilot.objectDirty = true;
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotZoom(double steps)
{
    // Dafin: in a Draw path view other than the shot, the wheel moves that view nearer or farther.
    if (m_pilot.on && m_path.viewing && !m_moves.previewing) {
        pilotPathZoomView(steps);
        return;
    }
    if (!m_pilot.on || steps == 0.0)
        return;
    m_pilot.camera.zoom = pl::zoomedLens(m_pilot.camera.zoom, steps, projectSize().height());
    m_pilot.cameraDirty = true;
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotScale(double steps)
{
    if (!m_pilot.on || m_pilot.targetClipId.isEmpty() || steps == 0.0)
        return;
    m_pilot.object = pl::scaleObject(m_pilot.object, std::pow(1.1, steps));
    m_pilot.objectSized = true;
    m_pilot.objectDirty = true;
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotThickness(double steps)
{
    if (!m_pilot.on || m_pilot.targetClipId.isEmpty() || steps == 0.0)
        return;
    m_pilot.object.thickness = std::clamp(m_pilot.object.thickness + steps * 4.0, 0.0, 4000.0);
    m_pilot.objectDirty = true;
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotSpeedSteps(double steps)
{
    setPilotSpeed(pl::nextSpeedFactor(m_pilot.speedFactor, steps));
}

// ---- Targets --------------------------------------------------------------------------------------

bool PreviewController::pilotTarget(const QString &target)
{
    if (!m_pilot.on)
        setPilot(true);
    QString id;
    if (target == QLatin1String("selected"))
        id = selectedClipId();
    else if (target != QLatin1String("camera"))
        id = target;
    if (!id.isEmpty()) {
        int t = -1;
        int c = -1;
        const QList<drift::Track> &tracks = m_app.m_project.tracks();
        if (!findClipById(tracks, id, &t, &c) || !pilotable(tracks.at(t), tracks.at(t).clips.at(c))
            || !tracks.at(t).clips.at(c).containsTime(m_app.m_playheadUs)) {
            emit pilotMessage(tr("Pick a title, picture, video or model under the playhead"));
            return false;
        }
    }
    if (id == m_pilot.targetClipId)
        return true;
    // Only one clip is ever unkeyed: the one left behind keeps where it was moved, as one step.
    if (m_pilot.objectDirty && !m_pilot.targetClipId.isEmpty()) {
        const bool cameraWasDirty = m_pilot.cameraDirty;
        m_pilot.cameraDirty = false;
        pilotKeep(tr("Pilot: keep %1 where it was moved").arg(pilotTargetName()));
        m_pilot.cameraDirty = cameraWasDirty;
    }
    m_pilot.objectDirty = false;
    m_pilot.objectSized = false;
    m_pilot.targetClipId = id;
    if (!id.isEmpty()) {
        if (m_pilot.recording) {
            m_pilot.recording = false;
            pilotFinishRecording();
        }
        pilotObjectFromProject(id, &m_pilot.object);
        if (selectedClipId() != id)
            m_app.selectClipById(id);
        // Dafin: say what can be done with it now, once, as it is picked.
        emit pilotMessage(tr("%1 picked: drag it to move it, wheel over it for nearer / farther. "
                             "Click empty space to fly the camera")
                              .arg(pilotTargetName()));
    }
    pushPilot();
    emit pilotChanged();
    return true;
}

void PreviewController::pilotToggleTarget()
{
    if (!m_pilot.targetClipId.isEmpty()) {
        pilotTarget(QStringLiteral("camera"));
        return;
    }
    if (selectedClipId().isEmpty()) {
        emit pilotMessage(tr("Select a title or clip first (or double-click it), then Tab flies it"));
        return;
    }
    pilotTarget(QStringLiteral("selected"));
}

bool PreviewController::pilotTargetAt(double canvasX, double canvasY)
{
    const QVariantMap box = visibleClipAtCanvasPoint(canvasX, canvasY, kCameraViewport);
    if (box.isEmpty())
        return pilotTarget(QStringLiteral("camera"));
    const int t = box.value(QStringLiteral("track")).toInt();
    const int c = box.value(QStringLiteral("clip")).toInt();
    if (!m_app.isValidClipIndex(t, c))
        return pilotTarget(QStringLiteral("camera"));
    return pilotTarget(m_app.m_project.tracks().at(t).clips.at(c).id);
}

bool PreviewController::pilotPinHere()
{
    if (!m_pilot.on)
        return false;
    if (m_pilot.targetClipId.isEmpty() && !pilotTarget(QStringLiteral("selected")))
        return false;
    if (m_pilot.targetClipId.isEmpty())
        return false;
    // In the middle of the view, a lens away: where the canvas itself would fill the frame, so the
    // clip keeps the size it has on the flat canvas. Turned to face the camera.
    const pl::CameraPose &cam = m_pilot.camera;
    const pl::Vec3 dir = pl::lookDirection(cam.yaw, cam.pitch);
    const double distance = std::max(1.0, cam.zoom);
    pl::ObjectPose &o = m_pilot.object;
    o.x = cam.eye.x + dir.x * distance - o.width * 0.5;
    o.y = cam.eye.y + dir.y * distance - o.height * 0.5;
    o.z = cam.eye.z + dir.z * distance;
    o.rotationY = cam.yaw;
    o.rotationX = cam.pitch;
    m_pilot.objectDirty = true;
    pushPilot();
    emit pilotChanged();
    return true;
}

// ---- Element tools --------------------------------------------------------------------------------
// Dafin: what the Pilot does to the element it flies with the mouse: slide it across the view, push
// it away or pull it toward the camera, turn it, skew it by an edge, stick it onto another element,
// and lay several out round the camera. Unkeyed until K, like every other pilot move.

bool PreviewController::pilotTargetIsModel() const
{
    int t = -1;
    int c = -1;
    return findClipById(m_app.m_project.tracks(), m_pilot.targetClipId, &t, &c)
           && m_app.m_project.tracks().at(t).clips.at(c).type == drift::ClipType::Model3d;
}

QMatrix4x4 PreviewController::pilotObjectToCanvas(const pl::ObjectPose &o) const
{
    const QSizeF canvas = projectSize();
    drift::ClipPose3d pose;
    pose.rotationX = o.rotationX;
    pose.rotationY = o.rotationY;
    pose.positionZ = o.z;
    pose.skewX = o.skewX;
    pose.skewY = o.skewY;
    return drift::cameraViewProjection(pilotSceneCamera(m_pilot.camera), canvas)
           * drift::clipQuadToWorld(QRectF(o.x, o.y, std::max(1.0, o.width), std::max(1.0, o.height)), o.rotation,
                                    false, false, pose, canvas);
}

QPolygonF PreviewController::pilotObjectQuad(const pl::ObjectPose &o) const
{
    const QMatrix4x4 m = pilotObjectToCanvas(o);
    QPolygonF quad;
    for (const QPointF corner : {QPointF(-1, -1), QPointF(1, -1), QPointF(1, 1), QPointF(-1, 1)}) {
        const QVector4D p = m.map(QVector4D(float(corner.x()), float(corner.y()), 0.f, 1.f));
        if (p.w() <= 1e-4f)
            return {};
        quad << QPointF(p.x() / p.w(), p.y() / p.w());
    }
    return quad;
}

bool PreviewController::pilotOnTarget(double canvasX, double canvasY) const
{
    if (!m_pilot.on || m_pilot.targetClipId.isEmpty())
        return false;
    const QPolygonF quad = pilotObjectQuad(m_pilot.object);
    return quad.size() == 4 && quad.containsPoint(QPointF(canvasX, canvasY), Qt::OddEvenFill);
}

int PreviewController::pilotEdgeAt(double canvasX, double canvasY, double tolerance) const
{
    if (!m_pilot.on || m_pilot.targetClipId.isEmpty())
        return -1;
    const QPolygonF quad = pilotObjectQuad(m_pilot.object);
    if (quad.size() != 4)
        return -1;
    const QPointF p(canvasX, canvasY);
    int best = -1;
    double bestDistance = std::isfinite(tolerance) && tolerance > 0.0 ? tolerance : 1e18;
    for (int edge = 0; edge < 4; ++edge) {
        // Edges in quad order: top (0-1), right (1-2), bottom (2-3), left (3-0).
        const QPointF a = quad.at(edge);
        const QPointF b = quad.at((edge + 1) % 4);
        const QPointF ab = b - a;
        const double len2 = QPointF::dotProduct(ab, ab);
        const double t = len2 > 1e-9 ? std::clamp(QPointF::dotProduct(p - a, ab) / len2, 0.0, 1.0) : 0.0;
        const QPointF d = p - (a + ab * t);
        const double distance = std::sqrt(QPointF::dotProduct(d, d));
        if (distance <= bestDistance) {
            bestDistance = distance;
            best = edge;
        }
    }
    return best;
}

void PreviewController::pilotLookAround(double dxPx, double dyPx, double viewportHeight)
{
    // Dafin: in a Draw path view other than the shot, the drag turns that view (it becomes Free).
    if (m_pilot.on && m_path.viewing && !m_moves.previewing && (dxPx != 0.0 || dyPx != 0.0)) {
        const double k = pl::lookDegreesPerPixel(viewportHeight, pl::fovFromZoom(m_path.viewCamera.zoom, projectSize().height()))
                         * (m_pilot.invertLook ? -1.0 : 1.0);
        pl::Stick stick;
        stick.lookRight = -dxPx * k;
        stick.lookUp = dyPx * k;
        m_path.viewCamera = pl::flyCamera(m_path.viewCamera, stick, 0.0, pl::FlightMode::Free);
        m_path.view = QStringLiteral("free");
        pushPilot();
        emit pilotChanged();
        return;
    }
    if (!m_pilot.on || (dxPx == 0.0 && dyPx == 0.0))
        return;
    // A 360° player grabs the picture: drag right and the view turns left.
    const double k = pl::lookDegreesPerPixel(viewportHeight, pl::fovFromZoom(m_pilot.camera.zoom, projectSize().height()))
                     * (m_pilot.invertLook ? -1.0 : 1.0);
    pl::Stick stick;
    stick.lookRight = -dxPx * k;
    stick.lookUp = dyPx * k;
    m_pilot.camera = pl::flyCamera(m_pilot.camera, stick, 0.0, m_pilot.mode);
    m_pilot.cameraDirty = true;
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotTurn(double dxPx, double dyPx, double viewportHeight)
{
    if (!m_pilot.on || m_pilot.targetClipId.isEmpty() || (dxPx == 0.0 && dyPx == 0.0))
        return;
    // A clip turns the way it is pushed: half a turn for a drag over the viewport's height.
    const double k = 180.0 / std::max(1.0, viewportHeight);
    pl::Stick stick;
    stick.lookRight = dxPx * k;
    stick.lookUp = -dyPx * k;
    m_pilot.object = pl::flyObject(m_pilot.object, stick, 0.0, m_pilot.camera.yaw);
    m_pilot.objectDirty = true;
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotSlide(double dxCanvas, double dyCanvas)
{
    if (!m_pilot.on || m_pilot.targetClipId.isEmpty() || (dxCanvas == 0.0 && dyCanvas == 0.0))
        return;
    const pl::ObjectPose next = pl::dragObjectAcross(m_pilot.object, m_pilot.camera, dxCanvas, dyCanvas);
    if (next.x == m_pilot.object.x && next.y == m_pilot.object.y && next.z == m_pilot.object.z) {
        emit pilotMessage(tr("It is behind you: pull it in front first (wheel over it, or F)"));
        return;
    }
    m_pilot.object = next;
    m_pilot.objectDirty = true;
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotPush(double steps)
{
    if (!m_pilot.on || m_pilot.targetClipId.isEmpty() || steps == 0.0 || !std::isfinite(steps))
        return;
    // No nearer than a twentieth of the lens: about a hand's breadth on Dafin's 3D scale.
    const double nearest = std::max(10.0, m_pilot.camera.zoom * 0.05);
    m_pilot.object = pl::pushObject(m_pilot.object, m_pilot.camera, steps, nearest);
    m_pilot.objectDirty = true;
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotSkewEdge(int edge, double dxCanvas, double dyCanvas)
{
    if (!m_pilot.on || m_pilot.targetClipId.isEmpty() || edge < 0 || edge > 3)
        return;
    if (pilotTargetIsModel()) {
        emit pilotMessage(tr("A 3D model keeps its shape; skew works on titles, pictures and videos"));
        return;
    }
    const int axis = (edge == 0 || edge == 2) ? 0 : 1;
    const double along = pl::dragAlongAxis(m_pilot.object, m_pilot.camera, axis, dxCanvas, dyCanvas);
    if (along == 0.0)
        return;
    m_pilot.object = pl::skewByEdge(m_pilot.object, edge, along);
    m_pilot.objectDirty = true;
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotSkew(double dSkewXDeg, double dSkewYDeg)
{
    if (!m_pilot.on || m_pilot.targetClipId.isEmpty() || pilotTargetIsModel())
        return;
    m_pilot.object = pl::skewObject(m_pilot.object, dSkewXDeg, dSkewYDeg);
    m_pilot.objectDirty = true;
    pushPilot();
    emit pilotChanged();
}

bool PreviewController::pilotStickAt(double canvasX, double canvasY)
{
    if (!m_pilot.on || m_pilot.targetClipId.isEmpty()) {
        emit pilotMessage(tr("Pick the element to stick first (click it), then Stick onto"));
        return false;
    }
    // The element under the point, the flown one aside: the boxes follow what is on screen.
    QString targetId;
    for (const QVariant &item : clipsAtPlayhead(kCameraViewport)) {
        const QVariantMap box = item.toMap();
        if (box.value(QStringLiteral("kind")).toString() == QLatin1String("transform"))
            continue;
        const int t = box.value(QStringLiteral("track")).toInt();
        const int c = box.value(QStringLiteral("clip")).toInt();
        if (!m_app.isValidClipIndex(t, c))
            continue;
        const drift::Clip &clip = m_app.m_project.tracks().at(t).clips.at(c);
        if (clip.id == m_pilot.targetClipId || clip.type == drift::ClipType::Model3d)
            continue;
        if (!boxContainsCanvasPoint(box, canvasX, canvasY))
            continue;
        targetId = clip.id;
        break;
    }
    pl::ObjectPose target;
    if (targetId.isEmpty() || !pilotObjectFromProject(targetId, &target)) {
        emit pilotMessage(tr("Click on a title, picture or video to stick it onto"));
        return false;
    }
    // Where on the target the point falls: the target's quad is a plane, so its projection is a
    // homography of the unit square; its inverse gives the spot.
    const QMatrix4x4 m = pilotObjectToCanvas(target);
    const QTransform toCanvas(m(0, 0), m(1, 0), m(3, 0), m(0, 1), m(1, 1), m(3, 1), m(0, 3), m(1, 3), m(3, 3));
    bool invertible = false;
    const QTransform fromCanvas = toCanvas.inverted(&invertible);
    double u = 0.0;
    double v = 0.0;
    if (invertible) {
        const QPointF uv = fromCanvas.map(QPointF(canvasX, canvasY));
        if (std::isfinite(uv.x()) && std::isfinite(uv.y())) {
            u = std::clamp(uv.x(), -1.0, 1.0);
            v = std::clamp(uv.y(), -1.0, 1.0);
        }
    }
    // Two px in front of the target's face, so the two never fight over depth.
    m_pilot.object = pl::stickOnto(m_pilot.object, target, pl::objectPoint(target, u, v), 2.0);
    m_pilot.objectDirty = true;
    pushPilot();
    emit pilotChanged();
    int t = -1;
    int c = -1;
    QString name = tr("the element");
    if (findClipById(m_app.m_project.tracks(), targetId, &t, &c) && !m_app.m_project.tracks().at(t).clips.at(c).name.isEmpty())
        name = m_app.m_project.tracks().at(t).clips.at(c).name;
    emit pilotMessage(tr("Stuck onto %1. K keys it there").arg(name));
    return true;
}

QVariantMap PreviewController::pilotArrange(const QString &shape)
{
    QVariantMap out{{QStringLiteral("ok"), false}};
    pl::Arrangement arrangement = pl::Arrangement::Tunnel;
    if (shape == QLatin1String("ring"))
        arrangement = pl::Arrangement::Ring;
    else if (shape == QLatin1String("wall"))
        arrangement = pl::Arrangement::Wall;
    else if (shape == QLatin1String("row"))
        arrangement = pl::Arrangement::Row;
    else if (shape != QLatin1String("tunnel")) {
        out.insert(QStringLiteral("error"), tr("Unknown arrangement: %1").arg(shape));
        return out;
    }
    // The selected visual clips under the playhead, in selection order (3D models keep their shape
    // but can still be placed).
    QStringList ids;
    std::vector<pl::ObjectPose> cards;
    const QList<drift::Track> &tracks = m_app.m_project.tracks();
    for (const QPair<int, int> &pair : m_app.m_selection) {
        if (!m_app.isValidClipIndex(pair.first, pair.second))
            continue;
        const QString id = tracks.at(pair.first).clips.at(pair.second).id;
        pl::ObjectPose pose;
        if (ids.contains(id) || !pilotObjectFromProject(id, &pose))
            continue;
        // The flown clip's unkeyed moves are what the user sees: start from them.
        if (id == m_pilot.targetClipId && m_pilot.objectDirty)
            pose = m_pilot.object;
        ids.append(id);
        cards.push_back(pose);
    }
    if (cards.size() < 2) {
        out.insert(QStringLiteral("error"),
                   tr("Select two or more titles, pictures or videos under the playhead (Ctrl + click on the timeline)"));
        emit pilotMessage(out.value(QStringLiteral("error")).toString());
        return out;
    }
    const QSizeF canvas = projectSize();
    const pl::CameraPose camera = m_pilot.on ? m_pilot.camera : pilotStartPose();
    const std::vector<pl::ObjectPose> placed = pl::arrange(cards, camera, arrangement, canvas.width(), canvas.height());
    const drift::Project before = m_app.m_project;
    int written = 0;
    for (size_t i = 0; i < placed.size(); ++i) {
        if (pilotWritePose(ids.at(int(i)), placed[i], false, false))
            ++written;
    }
    if (written == 0) {
        m_app.m_project = before;
        out.insert(QStringLiteral("error"), tr("Nothing could be moved (auto keyframes are off on keyed values)"));
        emit pilotMessage(out.value(QStringLiteral("error")).toString());
        return out;
    }
    if (ids.contains(m_pilot.targetClipId))
        m_pilot.objectDirty = false;
    const QString text = tr("Pilot: arrange %1 clips").arg(written);
    m_app.pushProjectEdit(before, text);
    m_app.finishEdit(text);
    pushPilot();
    pilotSync();
    out.insert(QStringLiteral("ok"), true);
    out.insert(QStringLiteral("count"), written);
    emit pilotMessage(arrangement == pl::Arrangement::Tunnel
                          ? tr("%1 clips line a tunnel ahead: fly in with W").arg(written)
                          : tr("%1 clips arranged").arg(written));
    return out;
}

bool PreviewController::placeNewClipInView(int trackIndex, int clipIndex, double canvasX, double canvasY)
{
    if (!m_app.isValidClipIndex(trackIndex, clipIndex))
        return false;
    // Only where a camera shows the scene from somewhere else: the Pilot, or a camera clip.
    int ct = -1;
    int cc = -1;
    const bool cameraHere = pilotCameraClip(m_app.m_playheadUs, &ct, &cc);
    if (!m_pilot.on && !cameraHere)
        return false;
    const drift::Clip &clip = m_app.m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (clip.sky || clip.type == drift::ClipType::Audio || clip.type == drift::ClipType::Adjustment)
        return false;
    pl::ObjectPose pose;
    if (!pilotObjectFromProject(clip.id, &pose))
        return false;
    const pl::CameraPose camera = m_pilot.on ? m_pilot.camera : pilotStartPose();
    const QSizeF canvas = projectSize();
    // A lens away: the size it would have on the flat canvas, square to the view.
    const pl::ObjectPose placed =
        pl::placeInView(pose, camera, canvasX, canvasY, canvas.width(), canvas.height(), std::max(1.0, camera.zoom));
    const auto same = [](double a, double b) { return std::abs(a - b) < 0.01; };
    if (same(placed.x, pose.x) && same(placed.y, pose.y) && same(placed.z, pose.z)
        && same(placed.rotationX, pose.rotationX) && same(placed.rotationY, pose.rotationY)
        && same(placed.rotation, pose.rotation))
        return false; // the camera is at rest: the flat placement already is the view's
    return pilotWritePose(clip.id, placed, false, false);
}

// ---- Keys -----------------------------------------------------------------------------------------

bool PreviewController::pilotEnsureCamera(drift::TimeUs atUs, int *trackIndex, int *clipIndex)
{
    if (pilotCameraClip(atUs, trackIndex, clipIndex))
        return true;
    drift::Project &project = m_app.m_project;
    project.ensureTrackIds();
    QList<drift::Track> &tracks = project.tracks();
    const drift::TimeUs whole = qMax(project.durationUs(), drift::imageClipDurationUs());
    int index = drift::cameraTrackIndex(tracks);
    drift::TimeUs start = 0;
    drift::TimeUs end = whole;
    if (index < 0) {
        // The first camera covers the whole sequence, as Add > Camera makes it.
        index = drift::insertCameraTrack(tracks);
        if (m_app.m_selectedTransitionTrack >= 0)
            ++m_app.m_selectedTransitionTrack;
    } else {
        // The gap the time falls in on the camera track.
        end = qMax(whole, atUs + drift::imageClipDurationUs());
        for (const drift::Clip &other : tracks.at(index).clips) {
            if (other.timelineEnd() <= atUs)
                start = qMax(start, other.timelineEnd());
            else if (other.timelineStart > atUs)
                end = qMin(end, other.timelineStart);
        }
    }
    if (end <= start || atUs < start || atUs >= end)
        return false;
    tracks[index].clips.append(drift::makeCameraClip(start, end - start));
    *trackIndex = index;
    *clipIndex = int(tracks.at(index).clips.size()) - 1;
    return true;
}

bool PreviewController::pilotWriteCamera(drift::TimeUs atUs, const pl::CameraPose &pose, bool force,
                                         bool *createdCamera, bool lookOnly)
{
    int t = -1;
    int c = -1;
    if (!pilotCameraClip(atUs, &t, &c)) {
        if (!pilotEnsureCamera(atUs, &t, &c))
            return false;
        if (createdCamera)
            *createdCamera = true;
    }
    const QSizeF canvas = projectSize();
    QList<drift::Track> &tracks = m_app.m_project.tracks();
    const drift::SceneCamera3d now = drift::sceneCameraFromClip(tracks.at(t).clips.at(c), atUs, 1.0, canvas, tracks);
    // Where the eye sits, keyed less the distance a followed clip has carried the camera.
    const QVector3D follow = drift::cameraFollowOffset(tracks.at(t).clips.at(c), tracks, atUs, 1.0, canvas);
    const bool followAim = tracks.at(t).clips.at(c).cameraFollowAim
                           && drift::cameraFollowTarget(tracks.at(t).clips.at(c), tracks);
    drift::Clip &clip = tracks[t].clips[c];
    const drift::TimeUs rel = qMax<drift::TimeUs>(0, atUs - clip.timelineStart);
    bool wrote = false;
    const auto write = [&](drift::KeyframeTrack<double> &track, double value, const char *key) {
        const bool autoKey = force || m_app.autoKeyFor(clip, QLatin1String(key), &track);
        if (writeKeyframeValue(track, rel, value, autoKey, force))
            wrote = true;
    };
    if (!lookOnly) {
        write(clip.transformX, pose.eye.x - follow.x(), "x");
        write(clip.transformY, pose.eye.y - follow.y(), "y");
        write(clip.positionZ, pose.eye.z - follow.z(), "z");
    }
    if (!followAim) {
        if (clip.aimAtTarget) {
            // Keep the camera aiming: its point of interest moves to where the pilot looks, as far
            // ahead as it was, and the turn offsets go to zero so it looks exactly there.
            const QVector3D eyeNow = drift::sceneCameraEye(now);
            const QVector3D targetNow(float(now.targetX), float(now.targetY), float(now.targetZ));
            double distance = double((targetNow - eyeNow).length());
            if (distance < 1.0)
                distance = std::max(1.0, pose.zoom);
            const pl::Vec3 dir = pl::lookDirection(pose.yaw, pose.pitch);
            write(clip.anchorX, pose.eye.x + dir.x * distance, "anchorX");
            write(clip.anchorY, pose.eye.y + dir.y * distance, "anchorY");
            write(clip.anchorZ, pose.eye.z + dir.z * distance, "anchorZ");
            if (changed(now.rotationX, 0.0) || !clip.rotationX.isEmpty())
                write(clip.rotationX, 0.0, "rotationX");
            if (changed(now.rotationY, 0.0) || !clip.rotationY.isEmpty())
                write(clip.rotationY, 0.0, "rotationY");
        } else {
            if (!lookOnly || changed(now.rotationX, pose.pitch))
                write(clip.rotationX, pose.pitch, "rotationX");
            if (!lookOnly || changed(now.rotationY, pose.yaw))
                write(clip.rotationY, pose.yaw, "rotationY");
        }
    }
    // The lens only when the pilot zoomed, so a move never pins a lens nobody touched.
    if (changed(pose.zoom, now.zoom) && std::abs(pose.zoom - now.zoom) > 1e-3)
        write(clip.perspective, pose.zoom, "perspective");
    return wrote;
}

bool PreviewController::pilotWriteObject(bool force)
{
    return pilotWritePose(m_pilot.targetClipId, m_pilot.object, force, m_pilot.objectSized);
}

bool PreviewController::pilotWritePose(const QString &clipId, const pl::ObjectPose &p, bool force, bool sized)
{
    int t = -1;
    int c = -1;
    QList<drift::Track> &tracks = m_app.m_project.tracks();
    if (!findClipById(tracks, clipId, &t, &c))
        return false;
    pl::ObjectPose now;
    if (!pilotObjectFromProject(clipId, &now))
        return false;
    drift::Clip &clip = tracks[t].clips[c];
    const drift::TimeUs rel = qMax<drift::TimeUs>(0, m_app.m_playheadUs - clip.timelineStart);
    bool wrote = false;
    bool pose3d = false;
    // A key writes every channel the pilot flies (so the move keys as one pose); keeping writes
    // only what changed.
    const auto write = [&](drift::KeyframeTrack<double> &track, double value, double before, const char *key,
                           bool always) {
        if (!(force && always) && !changed(value, before))
            return false;
        const bool autoKey = force || m_app.autoKeyFor(clip, QLatin1String(key), &track);
        if (!writeKeyframeValue(track, rel, value, autoKey, force))
            return false;
        wrote = true;
        return true;
    };
    write(clip.transformX, p.x, now.x, "x", true);
    write(clip.transformY, p.y, now.y, "y", true);
    if (sized) {
        write(clip.transformW, p.width, now.width, "width", true);
        write(clip.transformH, p.height, now.height, "height", true);
    }
    pose3d = write(clip.positionZ, p.z, now.z, "z", true) || pose3d;
    pose3d = write(clip.rotationX, p.rotationX, now.rotationX, "rotationX", true) || pose3d;
    pose3d = write(clip.rotationY, p.rotationY, now.rotationY, "rotationY", true) || pose3d;
    write(clip.rotation, p.rotation, now.rotation, "rotation", true);
    // Bend, twist and thickness only once they are in play, so keying a plain move adds no tracks.
    write(clip.bendH, p.bendH, now.bendH, "bendH", !clip.bendH.isEmpty());
    write(clip.bendV, p.bendV, now.bendV, "bendV", !clip.bendV.isEmpty());
    write(clip.twist, p.twist, now.twist, "twist", !clip.twist.isEmpty());
    write(clip.thickness, p.thickness, now.thickness, "thickness", !clip.thickness.isEmpty());
    // Dafin: skew too, once in play (a 3D model keeps its shape).
    if (clip.type != drift::ClipType::Model3d) {
        write(clip.skewX, p.skewX, now.skewX, "skewX", !clip.skewX.isEmpty());
        write(clip.skewY, p.skewY, now.skewY, "skewY", !clip.skewY.isEmpty());
    }
    if (pose3d && clip.type != drift::ClipType::Model3d)
        clip.layer3d = true;
    return wrote;
}

QVariantMap PreviewController::pilotKey()
{
    QVariantMap out{{QStringLiteral("ok"), false}};
    if (!m_pilot.on) {
        out.insert(QStringLiteral("error"), tr("Pilot is off"));
        return out;
    }
    // Dafin: K during a camera-move preview keys where the camera was, not the preview's frame.
    pilotMoveStopPreview();
    if (m_pilot.recording && m_app.playing()) {
        out.insert(QStringLiteral("error"), tr("Recording: the flight is keyed when the playback stops"));
        return out;
    }
    const bool camera = m_pilot.targetClipId.isEmpty();
    const QString selected = selectedClipId();
    const drift::Project before = m_app.m_project;
    const drift::TimeUs at = m_app.m_playheadUs;
    bool created = false;
    const bool wrote = camera ? pilotWriteCamera(at, m_pilot.camera, true, &created) : pilotWriteObject(true);
    if (!wrote) {
        m_app.m_project = before;
        out.insert(QStringLiteral("error"), camera ? tr("No room for a camera at the playhead")
                                                   : tr("The clip is not under the playhead"));
        emit pilotMessage(out.value(QStringLiteral("error")).toString());
        return out;
    }
    if (camera)
        m_pilot.cameraDirty = false;
    else
        m_pilot.objectDirty = false;
    const QString text = camera ? tr("Pilot: key the camera") : tr("Pilot: key %1").arg(pilotTargetName());
    m_app.pushProjectEdit(before, text);
    m_app.finishEdit(text);
    if (created && !selected.isEmpty())
        m_app.selectClipById(selected);
    pushPilot();

    // On to the next key, within the clip that was keyed.
    drift::TimeUs next = at;
    if (m_pilot.advanceSeconds > 0.0) {
        int t = -1;
        int c = -1;
        const bool found = camera ? pilotCameraClip(at, &t, &c)
                                  : findClipById(m_app.m_project.tracks(), m_pilot.targetClipId, &t, &c);
        drift::TimeUs limit = at;
        if (found) {
            const drift::Clip &keyed = m_app.m_project.tracks().at(t).clips.at(c);
            const int fps = std::max(1, m_app.m_project.fps());
            limit = keyed.timelineEnd() - drift::kUsPerSecond / fps;
        }
        next = std::min(at + drift::secondsToUs(m_pilot.advanceSeconds), limit);
        if (next > at)
            m_app.setPlayheadUs(next);
    }
    pilotSync();
    out.insert(QStringLiteral("ok"), true);
    out.insert(QStringLiteral("keyedAt"), double(at) / double(drift::kUsPerSecond));
    out.insert(QStringLiteral("movedTo"), double(next) / double(drift::kUsPerSecond));
    out.insert(QStringLiteral("createdCamera"), created);
    emit pilotMessage(created ? tr("Keyed at %1 s (a camera was added for the scene)").arg(double(at) / 1e6, 0, 'f', 2)
                              : tr("Keyed at %1 s").arg(double(at) / 1e6, 0, 'f', 2));
    return out;
}

void PreviewController::pilotRevert()
{
    if (!m_pilot.on)
        return;
    if (m_pilot.targetClipId.isEmpty())
        m_pilot.cameraDirty = false;
    else
        m_pilot.objectDirty = false;
    m_pilot.objectSized = false;
    pushPilot();
    pilotSync();
}

void PreviewController::pilotFinishRecording()
{
    std::vector<pl::Sample> samples;
    samples.swap(m_pilot.samples);
    m_pilot.recording = false;
    if (samples.size() < 2) {
        pushPilot();
        emit pilotChanged();
        return;
    }
    pl::unwrapYaw(samples);
    // Within a pixel and a quarter of a degree of every recorded frame.
    const std::vector<pl::Sample> keys = pl::reduceFlight(samples, 1.0, 0.25);
    const QString selected = selectedClipId();
    const drift::Project before = m_app.m_project;
    bool created = false;
    int written = 0;
    for (const pl::Sample &key : keys) {
        if (pilotWriteCamera(drift::TimeUs(key.timeUs), key.pose, true, &created))
            ++written;
    }
    m_pilot.cameraDirty = false;
    if (written == 0) {
        m_app.m_project = before;
    } else {
        const QString text = tr("Record flight");
        m_app.pushProjectEdit(before, text);
        m_app.finishEdit(text);
        if (created && !selected.isEmpty())
            m_app.selectClipById(selected);
        emit pilotMessage(tr("Flight recorded: %1 keys from %2 frames").arg(written).arg(int(samples.size())));
    }
    pushPilot();
    pilotSync();
}

QVariantList PreviewController::pilotPathMarkers() const
{
    QVariantList markers;
    if (!m_pilot.on)
        return markers;
    int t = -1;
    int c = -1;
    if (!pilotCameraClip(m_app.m_playheadUs, &t, &c))
        return markers;
    const QList<drift::Track> &tracks = m_app.m_project.tracks();
    const drift::Clip &clip = tracks.at(t).clips.at(c);
    QList<drift::TimeUs> times;
    for (const drift::KeyframeTrack<double> *track : {&clip.transformX, &clip.transformY, &clip.positionZ}) {
        for (auto it = track->keyframes().constBegin(); it != track->keyframes().constEnd(); ++it) {
            if (!times.contains(it.key()))
                times.append(it.key());
        }
    }
    std::sort(times.begin(), times.end());
    const QSizeF canvas = projectSize();
    const QMatrix4x4 view = drift::cameraViewProjection(pilotSceneCamera(m_pilot.camera), canvas);
    for (const drift::TimeUs rel : times) {
        const drift::TimeUs at = clip.timelineStart + rel;
        const drift::SceneCamera3d keyed = drift::sceneCameraFromClip(clip, at, 1.0, canvas, tracks);
        const QVector4D p = view * QVector4D(drift::sceneCameraEye(keyed), 1.f);
        const bool behind = p.w() <= 1e-4f;
        markers.append(QVariantMap{{QStringLiteral("x"), behind ? 0.0 : double(p.x() / p.w())},
                                   {QStringLiteral("y"), behind ? 0.0 : double(p.y() / p.w())},
                                   {QStringLiteral("behind"), behind},
                                   {QStringLiteral("time"), double(at) / double(drift::kUsPerSecond)},
                                   {QStringLiteral("current"), std::abs(at - m_app.m_playheadUs) < drift::kUsPerSecond / 60}});
    }
    return markers;
}

// ---- The 360° navigator ---------------------------------------------------------------------------
// One view, three meanings (docs/pilot-keyframe-camera.md, "Looking around"): in a 360° project the
// export is world-aligned, so where the preview looks is the editor's own business: preview only,
// never saved, no undo. In a flat project with a 360° clip, where the camera looks is the shot, so a
// look turns the scene camera and is written once the gesture settles (one undo step). While the
// Pilot flies, the navigator turns the pilot's camera like its own drag does.

namespace {

// The view's vertical field of view stays between these (degrees): narrower is a telescope, wider
// bends the picture past use.
constexpr double kViewMinFov = 10.0;
constexpr double kViewMaxFov = 140.0;
// A flat project's camera turn is written this long after the last move of a gesture that never
// says it ended (the wheel, the arrows' repeat).
constexpr int kViewCommitMs = 450;

// The view only turns and zooms: the eye is always the scene camera's.
bool sameLook(const pl::CameraPose &a, const pl::CameraPose &b)
{
    return std::abs(pl::angleDelta(a.yaw, b.yaw)) < 1e-6 && !changed(a.pitch, b.pitch) && !changed(a.zoom, b.zoom);
}

} // namespace

int PreviewController::view360Span() const
{
    const int panorama = m_app.m_project.panorama();
    if (panorama == 1)
        return 360;
    if (panorama == 2)
        return 180;
    // A flat project: the 360° clips under the playhead; any full sphere makes the map a full one.
    int span = 0;
    for (const drift::Track &track : m_app.m_project.tracks()) {
        if (track.type == drift::TrackType::Audio)
            continue;
        for (const drift::Clip &clip : track.clips) {
            if (!clip.sky || !clip.containsTime(m_app.m_playheadUs))
                continue;
            span = std::max(span, clip.skyProjection == int(drift::sky::Projection::Equirect180) ? 180 : 360);
        }
    }
    return span;
}

PreviewController::View360Kind PreviewController::view360Kind() const
{
    if (view360Span() == 0)
        return View360Kind::None;
    const bool panoramaProject = m_app.m_project.panorama() != 0;
    if (m_pilot.on) {
        // In a 360° project a pilot that has not moved the camera yet still looks with the view, so
        // looking alone never makes a key.
        if (m_pilot.cameraDirty || m_pilot.recording || !panoramaProject)
            return View360Kind::Pilot;
    }
    return panoramaProject ? View360Kind::View : View360Kind::Camera;
}

pl::CameraPose PreviewController::view360Pose() const
{
    switch (view360Kind()) {
    case View360Kind::Pilot:
        return m_pilot.camera;
    case View360Kind::View:
        return m_view.moved ? m_view.pose : pilotCameraFromProject();
    case View360Kind::Camera:
        return m_view.pending ? m_view.pose : pilotCameraFromProject();
    case View360Kind::None:
        break;
    }
    return pilotCameraFromProject();
}

bool PreviewController::view360LookLocked() const
{
    if (view360Kind() != View360Kind::Camera)
        return false;
    int t = -1;
    int c = -1;
    if (!pilotCameraClip(m_app.m_playheadUs, &t, &c))
        return false;
    const QList<drift::Track> &tracks = m_app.m_project.tracks();
    const drift::Clip &camera = tracks.at(t).clips.at(c);
    return camera.cameraFollowAim && drift::cameraFollowTarget(camera, tracks);
}

pl::CameraPose PreviewController::pilotStartPose() const
{
    pl::CameraPose pose = pilotCameraFromProject();
    if (m_view.moved && m_app.m_project.panorama() != 0) {
        pose.yaw = m_view.pose.yaw;
        pose.pitch = m_view.pose.pitch;
        pose.zoom = m_view.pose.zoom;
    }
    return pose;
}

QVariantMap PreviewController::view360() const
{
    const View360Kind kind = view360Kind();
    const int span = view360Span();
    if (kind == View360Kind::None)
        return {{QStringLiteral("available"), false}};
    const QSizeF canvas = projectSize();
    const pl::CameraPose pose = view360Pose();
    const double fov = pl::fovFromZoom(pose.zoom, canvas.height());
    const double hfov = pl::horizontalFov(fov, canvas.width(), canvas.height());
    const double yaw = pl::wrapYaw(pose.yaw);
    QString kindName;
    switch (kind) {
    case View360Kind::View:
        kindName = QStringLiteral("view");
        break;
    case View360Kind::Camera:
        kindName = QStringLiteral("camera");
        break;
    default:
        kindName = QStringLiteral("pilot");
        break;
    }
    return {
        {QStringLiteral("available"), true},
        {QStringLiteral("kind"), kindName},
        {QStringLiteral("previewOnly"), kind == View360Kind::View},
        {QStringLiteral("yaw"), yaw},
        {QStringLiteral("pitch"), pose.pitch},
        {QStringLiteral("fov"), fov},
        {QStringLiteral("hfov"), hfov},
        {QStringLiteral("minFov"), kViewMinFov},
        {QStringLiteral("maxFov"), kViewMaxFov},
        {QStringLiteral("lensMm"), drift::focalLengthFromZoom(pose.zoom, canvas.height())},
        {QStringLiteral("heading"), QString::fromLatin1(pl::headingName(yaw))},
        {QStringLiteral("span"), span},
        {QStringLiteral("mapX"), pl::mapX(yaw, span)},
        {QStringLiteral("mapY"), pl::mapY(pose.pitch)},
        {QStringLiteral("mapWidth"), std::min(1.0, hfov / double(span))},
        {QStringLiteral("mapHeight"), std::min(1.0, fov / 180.0)},
        {QStringLiteral("moved"), kind == View360Kind::View ? m_view.moved : m_view.pending},
        {QStringLiteral("atFront"), std::abs(yaw) < 0.5 && std::abs(pose.pitch) < 0.5},
        {QStringLiteral("lookLocked"), view360LookLocked()},
        {QStringLiteral("canLook"), !(kind == View360Kind::Camera && m_app.playing())},
    };
}

void PreviewController::view360Apply(pl::CameraPose pose)
{
    const View360Kind kind = view360Kind();
    // A flat project's look is an edit at the playhead: not while it runs (a turn per frame).
    if (kind == View360Kind::None || (kind == View360Kind::Camera && m_app.playing()))
        return;
    const double h = projectSize().height();
    const pl::CameraPose from = view360Pose();
    if (view360LookLocked()) {
        pose.yaw = from.yaw;
        pose.pitch = from.pitch;
    }
    // The heading stays continuous with where the view was (keys between 170° and 190° then turn
    // the short way); a 180° picture has nothing behind it to look at.
    double yaw = pl::wrapYaw(pose.yaw);
    if (view360Span() == 180 && kind != View360Kind::Pilot)
        yaw = std::clamp(yaw, -90.0, 90.0);
    pose.yaw = from.yaw + pl::angleDelta(from.yaw, yaw);
    pose.pitch = std::clamp(pose.pitch, -pl::kMaxPitch, pl::kMaxPitch);
    // The zoom range binds only a zoom: a turn leaves a lens set elsewhere (a long telephoto) as is.
    if (changed(pose.zoom, from.zoom))
        pose.zoom = std::clamp(pose.zoom, pl::zoomFromFov(kViewMaxFov, h), pl::zoomFromFov(kViewMinFov, h));
    switch (kind) {
    case View360Kind::Pilot:
        m_pilot.camera.yaw = pose.yaw;
        m_pilot.camera.pitch = pose.pitch;
        m_pilot.camera.zoom = pose.zoom;
        m_pilot.cameraDirty = true;
        break;
    case View360Kind::View: {
        const pl::CameraPose project = pilotCameraFromProject();
        pose.eye = project.eye;
        pose.roll = project.roll;
        m_view.pose = pose;
        m_view.moved = !sameLook(pose, project);
        if (m_pilot.on) {
            // The pilot, not flying yet, keeps looking where the view does.
            m_pilot.camera.yaw = pose.yaw;
            m_pilot.camera.pitch = pose.pitch;
            m_pilot.camera.zoom = pose.zoom;
        }
        break;
    }
    case View360Kind::Camera: {
        if (!m_view.pending) {
            m_view.pendingAtUs = m_app.m_playheadUs;
            const pl::CameraPose project = pilotCameraFromProject();
            pose.eye = project.eye;
            pose.roll = project.roll;
        } else {
            pose.eye = m_view.pose.eye;
            pose.roll = m_view.pose.roll;
        }
        m_view.pose = pose;
        m_view.pending = true;
        if (!m_view.commit) {
            m_view.commit = new QTimer(this);
            m_view.commit->setSingleShot(true);
            m_view.commit->setInterval(kViewCommitMs);
            connect(m_view.commit, &QTimer::timeout, this, &PreviewController::view360Commit);
        }
        m_view.commit->start();
        break;
    }
    case View360Kind::None:
        return;
    }
    pushPilot();
    ++m_view.revision;
    emit viewChanged();
    if (m_pilot.on)
        emit pilotChanged(); // also tells the navigator
    else
        emit view360Changed();
}

void PreviewController::view360Commit()
{
    if (m_view.commit)
        m_view.commit->stop();
    if (!m_view.pending)
        return;
    // Cleared first: the edit below comes back here through tracksChanged.
    m_view.pending = false;
    const pl::CameraPose pose = m_view.pose;
    const QString selected = selectedClipId();
    const drift::Project before = m_app.m_project;
    const QString text = tr("Look around");
    bool created = false;
    if (pilotWriteCamera(m_view.pendingAtUs, pose, false, &created, true)) {
        m_app.pushProjectEdit(before, text);
        m_app.finishEdit(text);
        if (created && !selected.isEmpty())
            m_app.selectClipById(selected);
    } else {
        m_app.m_project = before;
    }
    pushPilot();
    ++m_view.revision;
    emit viewChanged();
    emit view360Changed();
}

void PreviewController::view360Sync()
{
    if (m_view.pending) {
        view360Commit();
        return;
    }
    // The view keeps its look as the playhead moves; its eye rides with the camera's keys in the
    // compositor itself. It only goes when the project stops being a 360° one.
    if (m_view.moved && m_app.m_project.panorama() == 0) {
        m_view.moved = false;
        pushPilot();
        ++m_view.revision;
        emit viewChanged();
    }
    emit view360Changed();
}

void PreviewController::view360Look(double rightDeg, double upDeg)
{
    if (!std::isfinite(rightDeg) || !std::isfinite(upDeg) || (rightDeg == 0.0 && upDeg == 0.0))
        return;
    pl::CameraPose pose = view360Pose();
    pose.yaw += rightDeg;
    pose.pitch += upDeg;
    view360Apply(pose);
}

void PreviewController::view360Drag(double dxPx, double dyPx, double viewportHeight)
{
    if (dxPx == 0.0 && dyPx == 0.0)
        return;
    const pl::CameraPose pose = view360Pose();
    const double k = pl::lookDegreesPerPixel(viewportHeight, pl::fovFromZoom(pose.zoom, projectSize().height()))
                     * (m_pilot.invertLook ? -1.0 : 1.0);
    view360Look(-dxPx * k, dyPx * k);
}

void PreviewController::view360Pad(double deflectRight, double deflectUp, double dtSeconds)
{
    if (!std::isfinite(deflectRight) || !std::isfinite(deflectUp) || !(dtSeconds > 0.0))
        return;
    // 120°/s at a 60° field of view, in proportion to it: a zoomed-in view aims as finely.
    const double fov = pl::fovFromZoom(view360Pose().zoom, projectSize().height());
    const double maxRate = std::clamp(120.0 * fov / 60.0, 20.0, 180.0);
    const double dt = std::min(dtSeconds, 0.1);
    view360Look(pl::padRate(deflectRight, maxRate) * dt, pl::padRate(deflectUp, maxRate) * dt);
}

void PreviewController::view360Set(double yawDeg, double pitchDeg)
{
    pl::CameraPose pose = view360Pose();
    if (std::isfinite(yawDeg))
        pose.yaw = yawDeg;
    if (std::isfinite(pitchDeg))
        pose.pitch = pitchDeg;
    view360Apply(pose);
}

void PreviewController::view360SetMap(double x, double y)
{
    const int span = view360Span();
    if (span == 0)
        return;
    view360Set(std::isfinite(x) ? pl::yawFromMapX(x, span) : std::nan(""),
               std::isfinite(y) ? pl::pitchFromMapY(y) : std::nan(""));
}

void PreviewController::view360Zoom(double steps)
{
    if (!std::isfinite(steps) || steps == 0.0)
        return;
    pl::CameraPose pose = view360Pose();
    pose.zoom = pl::zoomedLens(pose.zoom, steps, projectSize().height());
    view360Apply(pose);
}

void PreviewController::view360SetFov(double fovDeg)
{
    if (!std::isfinite(fovDeg))
        return;
    pl::CameraPose pose = view360Pose();
    pose.zoom = pl::zoomFromFov(fovDeg, projectSize().height());
    view360Apply(pose);
}

void PreviewController::view360Reset()
{
    pl::CameraPose pose = view360Pose();
    pose.yaw = 0.0;
    pose.pitch = 0.0;
    if (view360Kind() == View360Kind::View)
        pose.zoom = pilotCameraFromProject().zoom;
    view360Apply(pose);
}

void PreviewController::view360GestureEnd()
{
    view360Commit();
}

void PreviewController::view360Learn(const QString &how)
{
    if (how.isEmpty() || m_view360Learned.contains(how))
        return;
    m_view360Learned.append(how);
    emit view360LearnedChanged();
}

QVariantList PreviewController::view360Markers() const
{
    QVariantList out;
    const int span = view360Span();
    if (span == 0)
        return out;
    // Seen from the eye on screen (the pilot's while it flies).
    const QVector3D eye = drift::sceneCameraEye(sceneCamera());
    const QList<drift::Track> &tracks = m_app.m_project.tracks();
    for (int t = 0; t < tracks.size(); ++t) {
        const drift::Track &track = tracks.at(t);
        if (track.hidden)
            continue;
        for (int c = 0; c < track.clips.size(); ++c) {
            const drift::Clip &clip = track.clips.at(c);
            if (!clip.containsTime(m_app.m_playheadUs) || !pilotable(track, clip))
                continue;
            pl::ObjectPose pose;
            if (!pilotObjectFromProject(clip.id, &pose))
                continue;
            const pl::Vec3 d{pose.x + pose.width * 0.5 - eye.x(), pose.y + pose.height * 0.5 - eye.y(),
                             pose.z - eye.z()};
            if (std::abs(d.x) + std::abs(d.y) + std::abs(d.z) < 1e-3)
                continue;
            double yaw = 0.0;
            double pitch = 0.0;
            pl::headingOf(d, &yaw, &pitch);
            QString name = clip.name;
            if (name.isEmpty())
                name = clip.type == drift::ClipType::Text ? tr("Title") : tr("Clip");
            out.append(QVariantMap{
                {QStringLiteral("x"), pl::mapX(yaw, span)},
                {QStringLiteral("y"), pl::mapY(pitch)},
                {QStringLiteral("yaw"), pl::wrapYaw(yaw)},
                {QStringLiteral("pitch"), pitch},
                {QStringLiteral("track"), t},
                {QStringLiteral("clip"), c},
                {QStringLiteral("name"), name},
                {QStringLiteral("selected"), t == m_app.m_selectedTrack && c == m_app.m_selectedClip},
                {QStringLiteral("outside"), span == 180 && std::abs(pl::wrapYaw(yaw)) > 90.0},
            });
        }
    }
    return out;
}
