#pragma once

#include "engine/render3d/models/ModelAnimation.h"

#include <QList>
#include <QString>
#include <QVector3D>

// Dafin: posing a model by its rig, the way a pose editor in a game does: every joint is a dot,
// and dragging a dot bends the limb above it so the joint follows the pointer. Pure CPU maths on
// a ModelRig, so it is unit-testable and shared by the preview and the tests.
//
// `base` is the rig's local pose before any hand-made pose: the rest pose, the file's animation
// at some instant, or an animation from another file (retargetModelPose). Offsets are laid on it.

namespace drift {

struct ModelRigJoint
{
    int node = -1;
    int parent = -1;    // nearest ancestor that is also a joint, -1 for the top of the rig
    QString key;        // modelJointKey: how a saved pose names it
    QString name;       // the file's node name (may be empty)
    QVector3D position; // in the normalised model space modelClipWorld places (see ModelAsset.h)
    bool fine = false;  // a finger or toe: hidden unless asked for, they crowd the hands
    bool end = false;   // no joint below it (a hand, foot or the head's tip)
};

// The rig's joints at the pose given by every node's matrix (modelNodeWorld), in node order.
QList<ModelRigJoint> modelRigJoints(const ModelRig &rig, const QVector<QMatrix4x4> &world);

// Whether a joint's name reads as a finger or a toe.
bool modelJointIsFine(const QString &name);

// Bends the rig so joint `node` reaches `target` (normalised model space), on top of `base` and
// the offsets already in *offsets, which get the result. With `reach`, the two joints above it
// bend together (shoulder and elbow for a hand, hip and knee for a foot) so the joint lands on the
// target when it can and points at it when it is out of reach; without, only the joint above
// turns to point at the target. False when nothing above the joint can turn.
bool solveModelPoseDrag(const ModelRig &rig, const ModelLocalPose &base, ModelPoseOffsets *offsets, int node,
                        const QVector3D &target, bool reach);

// Turns joint `node` about its own bone (from its parent to it) by `degrees`: the twist a pose
// needs for a wrist or a head, which no drag of a dot can give. False when the joint has no bone.
bool twistModelJoint(const ModelRig &rig, const ModelLocalPose &base, ModelPoseOffsets *offsets, int node,
                     double degrees);

// Dafin: after retargetModelPose, each leg of `to` (a foot joint, the knee and hip above it) is
// bent so the foot stands where `from`'s foot does relative to its hips, scaled as the hips'
// travel is (ModelRetarget::travelScale). The hips and feet then move by the same measure, so a
// walk taken from a longer- or shorter-legged character plants its feet instead of sliding them.
void plantRetargetedFeet(const ModelRig &from, const ModelAnimation &anim, double tSec, const ModelRig &to,
                         const ModelRetarget &map, ModelLocalPose *local);

} // namespace drift
