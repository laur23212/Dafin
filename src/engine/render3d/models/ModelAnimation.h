#pragma once

#include "engine/render3d/models/ModelAsset.h"

#include <QHash>
#include <QMap>
#include <QMatrix4x4>
#include <QQuaternion>
#include <QString>
#include <QVector>
#include <QVector3D>

#include <cstdint>

// Pure CPU animation for a ModelRig: sample the file's channels at a time, walk the node tree,
// and produce the palette the skinning shader reads. No GL, so it runs on the compositor worker
// and is unit-testable.

namespace drift {

struct ModelPose
{
    QVector<QMatrix4x4> palette; // rig.paletteSize rows, rest normalisation already applied
};

// Dafin: every node's local translation, rotation and scale at one instant (the rest values
// where nothing animates them). Parallel to ModelRig::nodes.
struct ModelLocalPose
{
    QVector<QVector3D> translation;
    QVector<QQuaternion> rotation;
    QVector<QVector3D> scale;
};

// Dafin: a hand-made pose laid over the animation: node index -> a local rotation applied after
// the node's own (animated or rest) rotation, so a posed arm still swings with a walk cycle.
using ModelPoseOffsets = QHash<int, QQuaternion>;

// Value of one sampler at `tSec`, clamped to the sampler's own range. `out` takes
// sampler.components floats. Quaternions come out normalised.
void sampleModelAnimSampler(const ModelAnimSampler &sampler, double tSec, float *out);

// Pose for animation `animIndex` at `tSec`; a negative or out-of-range index is the rest pose.
// Dafin: `offsets` (when given) bends nodes on top of it (see ModelPoseOffsets).
ModelPose evaluateModelPose(const ModelRig &rig, int animIndex, double tSec,
                            const ModelPoseOffsets *offsets = nullptr);
// Dafin: the same for an animation that is not the rig's own (one taken from another file and
// retargeted onto this rig); null is the rest pose.
ModelPose evaluateModelPose(const ModelRig &rig, const ModelAnimation *anim, double tSec,
                            const ModelPoseOffsets *offsets = nullptr);

// Dafin: the steps evaluateModelPose is made of, for the pose editor. Local values for `anim`
// (null: rest) at `tSec`; the offsets laid on them; every node's matrix in rig space (the file's
// own units, before the rest normalisation); and that normalisation.
ModelLocalPose sampleModelLocalPose(const ModelRig &rig, const ModelAnimation *anim, double tSec);
void applyModelPoseOffsets(const ModelRig &rig, ModelLocalPose *local, const ModelPoseOffsets &offsets);
QVector<QMatrix4x4> modelNodeWorld(const ModelRig &rig, const ModelLocalPose &local);
QMatrix4x4 modelRigNormalisation(const ModelRig &rig);

// Length of animation `animIndex` in microseconds, 0 when the asset has none at that index.
int64_t modelAnimationDurationUs(const ModelAsset &asset, int animIndex);

// Dafin: the rig's joints are the nodes its skins bind the mesh to; a file without a skin has no
// rig to pose. A joint is named in a saved pose by its node name when that name is unique in the
// file, else by "#<node index>".
bool modelRigIsPosable(const ModelRig &rig);
bool modelRigIsJoint(const ModelRig &rig, int node);
QString modelJointKey(const ModelRig &rig, int node);
int modelJointByKey(const ModelRig &rig, const QString &key);
// A saved pose (joint key -> rotation offset) as node offsets; keys the rig does not have are
// left out, so a pose made on another version of the file still applies where it can.
ModelPoseOffsets modelPoseOffsets(const ModelRig &rig, const QMap<QString, QQuaternion> &pose);

// Dafin: an animation from another file (`from`, a character exported with an animation, such as
// Meshy's) played on `to`, joint by joint by name. Each matched joint turns in the world by as
// much as its namesake turns away from its own rest pose, so two rigs whose bones point different
// ways at rest still move alike; the topmost matched joint (the hips) also travels, scaled by the
// two rigs' hip heights. Joints `to` has and `from` lacks keep their rest pose.
struct ModelRetarget
{
    QVector<int> fromNode;          // per node of `to`: the matched node of `from`, or -1
    int fromRoot = -1;
    int toRoot = -1;
    float travelScale = 1.f;        // to's hip height over from's
    int matched = 0;                // joints of `from` found in `to`
    QVector<QMatrix4x4> fromRest;   // modelNodeWorld of `from` at rest
    QVector<QMatrix4x4> toRest;     // modelNodeWorld of `to` at rest
    ModelLocalPose toRestLocal;
};
ModelRetarget makeModelRetarget(const ModelRig &from, const ModelRig &to);
// `to`'s local pose while `from` plays `anim` at `tSec`.
ModelLocalPose retargetModelPose(const ModelRig &from, const ModelAnimation &anim, double tSec, const ModelRig &to,
                                 const ModelRetarget &map);
// The palette for a local pose (with any offsets already applied).
ModelPose modelPoseFromLocal(const ModelRig &rig, const ModelLocalPose &local);
// How many joints of `from` have a namesake in `to`, and how many named joints `from` has.
int modelRigSharedJoints(const ModelRig &from, const ModelRig &to, int *fromJoints = nullptr);

} // namespace drift
