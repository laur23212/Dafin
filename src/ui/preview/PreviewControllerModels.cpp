// Dafin: editing 3D models in the preview like a decorating game, and posing them by their rig.
// Floor drags and keyboard nudges for any 3D layer; the pose dots of a model's rig (its own, or
// one Auto-rig made) and the joints of an auto-rig while they are adjusted by hand.

#include "ui/preview/PreviewController.h"

#include "app/editor/AppController.h"
#include "app/editor/AppControllerDetail.h"
#include "core/project/clip/Clip.h"
#include "engine/compositor/layers/TransformLayer.h"
#include "engine/render3d/editor/FloorDrag.h"
#include "engine/render3d/models/ModelAnimation.h"
#include "engine/render3d/models/ModelAsset.h"
#include "engine/render3d/models/ModelAutoRig.h"
#include "engine/render3d/models/ModelClipRenderer.h"
#include "engine/render3d/models/ModelClipTransform.h"
#include "engine/render3d/models/ModelPoseSolver.h"
#include "engine/render3d/scene/ClipTransform3d.h"
#include "engine/render3d/scene/SceneCamera3d.h"

#include <QVector4D>

#include <algorithm>
#include <cmath>

using namespace drift::appdetail;

namespace {

bool isPoseMode(const QString &mode)
{
    return mode.isEmpty() || mode == QLatin1String("pose") || mode == QLatin1String("rig");
}

bool project(const QMatrix4x4 &m, const QVector3D &p, QPointF *out)
{
    const QVector4D h = m.map(QVector4D(p, 1.f));
    if (h.w() <= 1e-6f)
        return false;
    *out = QPointF(h.x() / h.w(), h.y() / h.w());
    return true;
}

// The point at `p`'s depth that `m` draws at canvas (x, y).
bool unprojectAt(const QMatrix4x4 &m, const QVector3D &p, double x, double y, QVector3D *out)
{
    const QVector4D h = m.map(QVector4D(p, 1.f));
    bool invertible = false;
    const QMatrix4x4 inverse = m.inverted(&invertible);
    if (h.w() <= 1e-6f || !invertible)
        return false;
    const QVector4D back = inverse.map(QVector4D(float(x) * h.w(), float(y) * h.w(), h.z(), h.w()));
    if (std::abs(back.w()) < 1e-9f)
        return false;
    *out = back.toVector3DAffine();
    return true;
}

// Half a frame, for "the key at the playhead".
drift::TimeUs halfFrameUs(int fps)
{
    return drift::secondsToUs(0.5 / double(std::max(1, fps)));
}

drift::ClipPose3d boxPose(const QVariantMap &box)
{
    drift::ClipPose3d pose;
    pose.rotationX = box.value(QStringLiteral("rotationX")).toDouble();
    pose.rotationY = box.value(QStringLiteral("rotationY")).toDouble();
    pose.positionZ = box.value(QStringLiteral("z")).toDouble();
    pose.perspective = box.value(QStringLiteral("perspective"), drift::kDefaultClipPerspective).toDouble();
    pose.hasAnchorX = box.value(QStringLiteral("anchorX")).isValid();
    pose.hasAnchorY = box.value(QStringLiteral("anchorY")).isValid();
    pose.anchorX = box.value(QStringLiteral("anchorX")).toDouble();
    pose.anchorY = box.value(QStringLiteral("anchorY")).toDouble();
    pose.anchorZ = box.value(QStringLiteral("anchorZ")).toDouble();
    return pose;
}

} // namespace

struct PreviewController::SelectedModel
{
    int track = -1;
    int clip = -1;
    drift::TimeUs relative = 0;
    drift::TimeUs animUs = 0;
    drift::Model3dSource source; // resolved at the playhead
    std::shared_ptr<const drift::ModelAsset> asset;
    // Normalised model space (the space rig joints and auto-rig joints are in) -> homogeneous
    // canvas px, through the clip's placement, its transform layers and the viewpoint.
    QMatrix4x4 modelToCanvas;
};

// ---- Settings -----------------------------------------------------------------------------------

void PreviewController::setObjectTools(bool on)
{
    if (m_objectTools == on)
        return;
    m_objectTools = on;
    emit objectToolsChanged();
}

QString PreviewController::selectedClipId() const
{
    if (!m_app.isValidClipIndex(m_app.m_selectedTrack, m_app.m_selectedClip))
        return {};
    return m_app.m_project.tracks().at(m_app.m_selectedTrack).clips.at(m_app.m_selectedClip).id;
}

void PreviewController::setPoseMode(const QString &mode)
{
    const QString next = isPoseMode(mode) ? mode : QString();
    if (!next.isEmpty())
        m_poseClipId = selectedClipId();
    if (m_poseMode == next)
        return;
    m_poseMode = next;
    emit poseChanged();
}

void PreviewController::setPoseReach(bool on)
{
    if (m_poseReach == on)
        return;
    m_poseReach = on;
    emit poseChanged();
}

void PreviewController::setPoseShowFine(bool on)
{
    if (m_poseShowFine == on)
        return;
    m_poseShowFine = on;
    emit poseChanged();
}

void PreviewController::setRigMirror(bool on)
{
    if (m_rigMirror == on)
        return;
    m_rigMirror = on;
    emit poseChanged();
}

// ---- Shared ------------------------------------------------------------------------------------

QMatrix4x4 PreviewController::clipViewProjection(double perspective, int viewport) const
{
    QMatrix4x4 view;
    if (viewProjection(&view, viewport))
        return view;
    return drift::clipEyeView(perspective, projectSize());
}

bool PreviewController::selectedModel(SelectedModel *out, int viewport) const
{
    const int trackIndex = m_app.m_selectedTrack;
    const int clipIndex = m_app.m_selectedClip;
    if (!m_app.isValidClipIndex(trackIndex, clipIndex))
        return false;
    const drift::Clip &clip = m_app.m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (clip.type != drift::ClipType::Model3d || !clip.containsTime(m_app.m_playheadUs))
        return false;
    const QSizeF canvas = projectSize();
    const drift::TimeUs relative = m_app.m_playheadUs - clip.timelineStart;
    const QRectF rect(clipTransformValue(clip.transformX, relative, 0.0),
                      clipTransformValue(clip.transformY, relative, 0.0),
                      clipTransformValue(clip.transformW, relative, canvas.width()),
                      clipTransformValue(clip.transformH, relative, canvas.height()));
    if (rect.width() < 1.0 || rect.height() < 1.0)
        return false;
    const double spin = clipTransformValue(clip.rotation, relative, 0.0);
    const drift::ClipPose3d pose = drift::clipPoseAt(clip, relative, 1.0, canvas.height());

    out->track = trackIndex;
    out->clip = clipIndex;
    out->relative = relative;
    out->animUs = clip.timelineToSourceUs(m_app.m_playheadUs) - clip.srcIn;
    out->source = clip.model3d.isAnimated() ? clip.model3d.resolvedAt(relative) : clip.model3d;
    out->asset = drift::model3d::modelClipAsset(clip.path.isEmpty() ? clip.model3d.path : clip.path, out->source);
    if (!out->asset)
        return false;

    QVector3D aabbMin;
    QVector3D aabbMax;
    drift::modelClipBounds(*out->asset, &aabbMin, &aabbMax);
    const QMatrix4x4 world = drift::modelClipWorld(rect, spin, pose, aabbMin, aabbMax, canvas,
                                                   out->source.modelScale, out->source.modelScaleZ);
    QMatrix4x4 parent;
    const QList<drift::TransformParent> parents = drift::transformParentsAt(m_app.m_project, m_app.m_playheadUs, 1.0);
    if (!parents.isEmpty() && parents.value(trackIndex).hasParent) {
        const QTransform &matrix = parents.at(trackIndex).matrix;
        if (!matrix.isAffine())
            return false;
        parent = drift::worldParentFromAffine(matrix, canvas);
    }
    out->modelToCanvas = clipViewProjection(pose.perspective, viewport) * parent * world;
    return true;
}

bool PreviewController::writeClip3d(int trackIndex, int clipIndex, const QVariantMap &values, const QString &undoText)
{
    if (!m_app.isValidClipIndex(trackIndex, clipIndex))
        return false;
    drift::Clip &clip = m_app.m_project.tracks()[trackIndex].clips[clipIndex];
    m_app.beginImplicitPreviewDrag(undoText);
    const drift::TimeUs relative = qMax<drift::TimeUs>(0, m_app.m_playheadUs - clip.timelineStart);
    bool wrote = false;
    QStringList keys;
    const auto write = [&](drift::KeyframeTrack<double> &track, const char *name) {
        const QString key = QLatin1String(name);
        if (!values.contains(key))
            return;
        if (writeKeyframeValue(track, relative, values.value(key).toDouble(), m_app.autoKeyFor(clip, key, &track),
                               false)) {
            wrote = true;
            keys << key;
        }
    };
    write(clip.transformX, "x");
    write(clip.transformY, "y");
    write(clip.positionZ, "z");
    write(clip.transformW, "width");
    write(clip.transformH, "height");
    write(clip.rotationY, "rotationY");
    if (!wrote) {
        emit m_app.transformBlocked(AppController::tr("Turn on Auto keyframes to change this"));
        return false;
    }
    clip.layer3d = true;
    m_app.emitPreviewEdit(trackIndex, clipIndex, keys);
    return true;
}

// ---- Moving like a decorating game -------------------------------------------------------------

QVariantMap PreviewController::applyFloorDrag(const QVariantMap &start, double pressX, double pressY, double nowX,
                                              double nowY, bool shift, bool snap, int viewport)
{
    namespace fd = drift::floordrag;
    const QVariantMap refused{{QStringLiteral("valid"), false}};
    // Inside a transform layer the box's x/y are not world units; the flat move handles it.
    if (start.value(QStringLiteral("parentActive")).toBool())
        return refused;
    const int trackIndex = start.value(QStringLiteral("track")).toInt();
    const int clipIndex = start.value(QStringLiteral("clip")).toInt();
    if (!m_app.isValidClipIndex(trackIndex, clipIndex))
        return refused;

    const QRectF rect(start.value(QStringLiteral("x")).toDouble(), start.value(QStringLiteral("y")).toDouble(),
                      start.value(QStringLiteral("width")).toDouble(), start.value(QStringLiteral("height")).toDouble());
    const drift::ClipPose3d pose = boxPose(start);
    const QVector3D anchor = pose.pivot(rect);
    const QMatrix4x4 view = clipViewProjection(pose.perspective, viewport);
    const fd::Mode mode = fd::modeFor(view, anchor, shift);
    const std::optional<QVector3D> moved = fd::dragDelta(view, anchor, QPointF(pressX, pressY), QPointF(nowX, nowY), mode);
    if (!moved)
        return refused;
    const QVector3D delta = snap ? fd::snapDelta(anchor, *moved, m_translateSnap, mode) : *moved;

    const double x = rect.x() + delta.x();
    const double y = rect.y() + delta.y();
    const double z = pose.positionZ + delta.z();
    if (!writeClip3d(trackIndex, clipIndex,
                     {{QStringLiteral("x"), x}, {QStringLiteral("y"), y}, {QStringLiteral("z"), z}},
                     AppController::tr("Move in 3D")))
        return refused;
    static const char *modes[] = {"floor", "lift", "screen", "depth"};
    QVariantMap out = start;
    out.insert(QStringLiteral("valid"), true);
    out.insert(QStringLiteral("x"), x);
    out.insert(QStringLiteral("y"), y);
    out.insert(QStringLiteral("z"), z);
    out.insert(QStringLiteral("mode"), QString::fromLatin1(modes[int(mode)]));
    return out;
}

bool PreviewController::nudgeSelected3d(const QString &action, bool fine, int viewport)
{
    const int trackIndex = m_app.m_selectedTrack;
    const int clipIndex = m_app.m_selectedClip;
    if (!m_app.isValidClipIndex(trackIndex, clipIndex))
        return false;
    const drift::Clip &clip = m_app.m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (!clip.containsTime(m_app.m_playheadUs) || (!clip.layer3d && clip.type != drift::ClipType::Model3d))
        return false;
    const QSizeF canvas = projectSize();
    const drift::TimeUs relative = m_app.m_playheadUs - clip.timelineStart;
    const double x = clipTransformValue(clip.transformX, relative, 0.0);
    const double y = clipTransformValue(clip.transformY, relative, 0.0);
    const double w = clipTransformValue(clip.transformW, relative, canvas.width());
    const double h = clipTransformValue(clip.transformH, relative, canvas.height());
    const drift::ClipPose3d pose = drift::clipPoseAt(clip, relative, 1.0, canvas.height());

    QVariantMap values;
    QString undo;
    if (action == QLatin1String("turnLeft") || action == QLatin1String("turnRight")) {
        const double step = (fine ? 15.0 : 45.0) * (action == QLatin1String("turnLeft") ? -1.0 : 1.0);
        // Lands on whole steps, as a game's rotate key does, so a few presses square it up again.
        const double turned = std::round((pose.rotationY + step) / std::abs(step)) * std::abs(step);
        values.insert(QStringLiteral("rotationY"), turned);
        undo = AppController::tr("Turn");
    } else if (action == QLatin1String("bigger") || action == QLatin1String("smaller")) {
        const double factor = action == QLatin1String("bigger") ? (fine ? 1.02 : 1.1) : 1.0 / (fine ? 1.02 : 1.1);
        const double nw = std::max(1.0, w * factor);
        const double nh = std::max(1.0, h * factor);
        // About the box's centre, so the model grows where it stands.
        values.insert(QStringLiteral("x"), x + (w - nw) * 0.5);
        values.insert(QStringLiteral("y"), y + (h - nh) * 0.5);
        values.insert(QStringLiteral("width"), nw);
        values.insert(QStringLiteral("height"), nh);
        undo = AppController::tr("Resize");
    } else {
        const double step = fine ? 1.0 : (m_translateSnap > 0.0 ? m_translateSnap : 10.0);
        QVector3D move;
        if (action == QLatin1String("up"))
            move = QVector3D(0.f, float(-step), 0.f);
        else if (action == QLatin1String("down"))
            move = QVector3D(0.f, float(step), 0.f);
        else {
            // Across the floor, along the view's own left-right and forward, squared to the world
            // axis nearest each, as a grid game steps a piece one tile at a time.
            QVector3D right(1.f, 0.f, 0.f);
            QVector3D forward(0.f, 0.f, 1.f);
            const QMatrix4x4 view = clipViewProjection(pose.perspective, viewport);
            const QRectF rect(x, y, w, h);
            const QVector3D anchor = pose.pivot(rect);
            QPointF at;
            if (project(view, anchor, &at)) {
                QVector3D beside;
                if (unprojectAt(view, anchor, at.x() + 10.0, at.y(), &beside)) {
                    QVector3D r = beside - anchor;
                    r.setY(0.f);
                    if (r.length() > 1e-4f) {
                        right = std::abs(r.x()) >= std::abs(r.z()) ? QVector3D(r.x() > 0 ? 1.f : -1.f, 0.f, 0.f)
                                                                   : QVector3D(0.f, 0.f, r.z() > 0 ? 1.f : -1.f);
                        // Forward is a quarter turn from right, away from the viewer (+z is away).
                        forward = QVector3D(-right.z(), 0.f, right.x());
                    }
                }
            }
            if (action == QLatin1String("left"))
                move = -right * float(step);
            else if (action == QLatin1String("right"))
                move = right * float(step);
            else if (action == QLatin1String("forward"))
                move = forward * float(step);
            else if (action == QLatin1String("back"))
                move = -forward * float(step);
            else
                return false;
        }
        values.insert(QStringLiteral("x"), x + move.x());
        values.insert(QStringLiteral("y"), y + move.y());
        values.insert(QStringLiteral("z"), pose.positionZ + move.z());
        undo = AppController::tr("Move in 3D");
    }
    return writeClip3d(trackIndex, clipIndex, values, undo);
}

// ---- Posing ------------------------------------------------------------------------------------

QVariantMap PreviewController::poseJoints(int viewport) const
{
    SelectedModel m;
    if (!selectedModel(&m, viewport))
        return {{QStringLiteral("ok"), false}, {QStringLiteral("reason"), QStringLiteral("none")}};
    QVariantList list;
    const auto add = [&](const QString &key, const QString &parent, const QString &name, const QVector3D &at, bool fine,
                         bool end, const QString &mirror) {
        QPointF p;
        if (!project(m.modelToCanvas, at, &p))
            return;
        list.append(QVariantMap{
            {QStringLiteral("key"), key},
            {QStringLiteral("parent"), parent},
            {QStringLiteral("name"), name},
            {QStringLiteral("x"), p.x()},
            {QStringLiteral("y"), p.y()},
            {QStringLiteral("fine"), fine},
            {QStringLiteral("end"), end},
            {QStringLiteral("mirror"), mirror},
        });
    };

    if (m_poseMode == QLatin1String("rig")) {
        const QList<drift::Model3dRigJoint> &rig = m.source.autoRig;
        if (rig.isEmpty())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("reason"), QStringLiteral("noautorig")}};
        for (int i = 0; i < rig.size(); ++i) {
            bool end = true;
            for (const drift::Model3dRigJoint &other : rig)
                end = end && other.parent != i;
            const int partner = drift::mirroredRigJoint(rig, i);
            add(QString::number(i), rig.at(i).parent >= 0 ? QString::number(rig.at(i).parent) : QString(),
                rig.at(i).name, rig.at(i).position, false, end, partner >= 0 ? QString::number(partner) : QString());
        }
    } else {
        const drift::ModelRig *rig = m.asset->rig.get();
        if (!rig || !drift::modelRigIsPosable(*rig))
            return {{QStringLiteral("ok"), false},
                    {QStringLiteral("reason"), QStringLiteral("norig")},
                    {QStringLiteral("canAutoRig"), !rig}};
        drift::ModelLocalPose local;
        bool hidden = false;
        drift::model3d::modelClipBasePose(m.asset, m.source, m.animUs, &local, &hidden);
        if (hidden)
            return {{QStringLiteral("ok"), false}, {QStringLiteral("reason"), QStringLiteral("hidden")}};
        drift::applyModelPoseOffsets(*rig, &local, drift::modelPoseOffsets(*rig, m.source.pose));
        const QList<drift::ModelRigJoint> joints = drift::modelRigJoints(*rig, drift::modelNodeWorld(*rig, local));
        for (const drift::ModelRigJoint &joint : joints) {
            add(joint.key, joint.parent >= 0 ? drift::modelJointKey(*rig, joint.parent) : QString(),
                joint.name, joint.position, joint.fine, joint.end, QString());
        }
    }
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("track"), m.track},
        {QStringLiteral("clip"), m.clip},
        {QStringLiteral("mode"), m_poseMode},
        {QStringLiteral("joints"), list},
    };
}

bool PreviewController::dragPoseJoint(const QString &key, double canvasX, double canvasY, int viewport)
{
    SelectedModel m;
    if (!selectedModel(&m, viewport) || !m.asset->rig)
        return false;
    const drift::ModelRig &rig = *m.asset->rig;
    const int node = drift::modelJointByKey(rig, key);
    if (node < 0)
        return false;
    drift::ModelLocalPose base;
    bool hidden = false;
    if (!drift::model3d::modelClipBasePose(m.asset, m.source, m.animUs, &base, &hidden) || hidden)
        return false;
    drift::ModelPoseOffsets offsets = drift::modelPoseOffsets(rig, m.source.pose);

    drift::ModelLocalPose now = base;
    drift::applyModelPoseOffsets(rig, &now, offsets);
    const QVector<QMatrix4x4> world = drift::modelNodeWorld(rig, now);
    const QVector3D at = drift::modelRigNormalisation(rig).map(world.at(node).column(3).toVector3D());
    QVector3D target;
    if (!unprojectAt(m.modelToCanvas, at, canvasX, canvasY, &target))
        return false;
    if (!drift::solveModelPoseDrag(rig, base, &offsets, node, target, m_poseReach))
        return false;

    drift::Model3dPose pose;
    for (auto it = offsets.cbegin(); it != offsets.cend(); ++it)
        pose.insert(drift::modelJointKey(rig, it.key()), it.value());
    drift::Clip &clip = m_app.m_project.tracks()[m.track].clips[m.clip];
    m_app.beginImplicitPreviewDrag(AppController::tr("Pose model"));
    clip.model3d.setPoseAt(m.relative, pose, halfFrameUs(m_app.m_project.fps()));
    m_app.emitPreviewEdit(m.track, m.clip, {QStringLiteral("model3d.pose")});
    return true;
}

bool PreviewController::twistPoseJoint(const QString &key, double degrees, int viewport)
{
    SelectedModel m;
    if (!selectedModel(&m, viewport) || !m.asset->rig)
        return false;
    const drift::ModelRig &rig = *m.asset->rig;
    const int node = drift::modelJointByKey(rig, key);
    drift::ModelLocalPose base;
    bool hidden = false;
    if (node < 0 || !drift::model3d::modelClipBasePose(m.asset, m.source, m.animUs, &base, &hidden) || hidden)
        return false;
    drift::ModelPoseOffsets offsets = drift::modelPoseOffsets(rig, m.source.pose);
    if (!drift::twistModelJoint(rig, base, &offsets, node, degrees))
        return false;
    drift::Model3dPose pose;
    for (auto it = offsets.cbegin(); it != offsets.cend(); ++it)
        pose.insert(drift::modelJointKey(rig, it.key()), it.value());
    drift::Clip &clip = m_app.m_project.tracks()[m.track].clips[m.clip];
    m_app.beginImplicitPreviewDrag(AppController::tr("Pose model"));
    clip.model3d.setPoseAt(m.relative, pose, halfFrameUs(m_app.m_project.fps()));
    m_app.emitPreviewEdit(m.track, m.clip, {QStringLiteral("model3d.pose")});
    return true;
}

bool PreviewController::dragRigJoint(const QString &key, double canvasX, double canvasY, int viewport)
{
    SelectedModel m;
    if (!selectedModel(&m, viewport))
        return false;
    bool ok = false;
    const int joint = key.toInt(&ok);
    drift::Clip &clip = m_app.m_project.tracks()[m.track].clips[m.clip];
    QList<drift::Model3dRigJoint> rig = clip.model3d.autoRig;
    if (!ok || joint < 0 || joint >= rig.size())
        return false;
    QVector3D target;
    if (!unprojectAt(m.modelToCanvas, rig.at(joint).position, canvasX, canvasY, &target))
        return false;
    rig[joint].position = target;
    const int partner = m_rigMirror ? drift::mirroredRigJoint(rig, joint) : -1;
    if (partner >= 0) {
        // Mirrored across the body's centre line, which the hips stand on.
        const float centre = rig.first().position.x();
        rig[partner].position = QVector3D(2.f * centre - target.x(), target.y(), target.z());
    }
    m_app.beginImplicitPreviewDrag(AppController::tr("Adjust rig"));
    clip.model3d.autoRig = rig;
    m_app.emitPreviewEdit(m.track, m.clip, {QStringLiteral("model3d.autoRig")});
    return true;
}
