#pragma once

#include "core/project/sources/Model3dSource.h"
#include "engine/render3d/models/ModelAsset.h"

#include <QList>
#include <QString>

#include <memory>

// Dafin: Auto-rig. A model that comes without a rig (a scan, a generated character, a statue)
// gets one: a humanoid skeleton fitted to the mesh by looking at where its body, arms and legs
// are, and every vertex bound to the bones nearest it. The joints are kept in the project
// (Model3dSource::autoRig) so the user can move any that landed badly, and the bound copy of the
// model is rebuilt from them. The joints use the common humanoid names (Hips, Spine, LeftArm,
// LeftForeArm, LeftUpLeg, ...), so animations made for such rigs play on it by name.
//
// Expects a character standing upright (+y up, facing +z), arms out (T-pose) or down at an
// angle (A-pose). Anything else still gets a rig, but it needs more hand work.

namespace drift {

// The humanoid rig fitted to `asset`'s mesh. Empty when the mesh has no vertices.
QList<Model3dRigJoint> fitHumanoidRig(const ModelAsset &asset);

// A chain of `count` joints along the mesh's longest side, each at the middle of the slice of the
// mesh around it, so it follows a curve: for what is not a person (a tail, a snake, a plant, a
// rope, a tentacle). Named Chain1 (the root, at the low end) to Chain<count>. Empty when the mesh
// has no vertices.
QList<Model3dRigJoint> fitChainRig(const ModelAsset &asset, int count = 6);

// The joint's partner on the other side ("LeftHand" <-> "RightHand"), or -1.
int mirroredRigJoint(const QList<Model3dRigJoint> &joints, int joint);

// `base` with a rig built from `joints`: the same mesh, now skinned, drawn identically at rest.
// Cached by the base asset and the joints, so a frame asks for it freely. Null when the joints
// are unusable (none, or more than a palette holds) or `base` is null.
std::shared_ptr<const ModelAsset> autoRiggedAsset(const std::shared_ptr<const ModelAsset> &base,
                                                  const QList<Model3dRigJoint> &joints);

// The weights binding vertex positions `points` (normalised model space) to the bones of
// `joints`: four joint indices and four weights per point, the weights summing to one. A point on
// one side of the body never binds to a limb of the other ("Left…" and "Right…" joints, either
// side of the first joint). With the mesh's triangles (`indices`, three per triangle), the
// weights are then smoothed across neighbouring vertices, so a bend folds the surface softly
// instead of creasing it where the nearest bone changes. Exposed for the tests.
struct RigBinding
{
    QVector<int> joints;    // points.size() * 4
    QVector<float> weights; // points.size() * 4
};
RigBinding bindToRig(const QVector<QVector3D> &points, const QList<Model3dRigJoint> &joints,
                     const QVector<uint32_t> *indices = nullptr);

} // namespace drift
