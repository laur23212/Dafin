#include "engine/render3d/models/ModelPoseSolver.h"

#include <QGenericMatrix>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace drift {

namespace {

constexpr float kRadToDeg = 57.29577951308232f;

QQuaternion rotationOf(const QMatrix4x4 &m)
{
    const QVector3D x = m.column(0).toVector3D().normalized();
    const QVector3D y = m.column(1).toVector3D().normalized();
    const QVector3D z = m.column(2).toVector3D().normalized();
    QMatrix3x3 r;
    r(0, 0) = x.x(); r(1, 0) = x.y(); r(2, 0) = x.z();
    r(0, 1) = y.x(); r(1, 1) = y.y(); r(2, 1) = y.z();
    r(0, 2) = z.x(); r(1, 2) = z.y(); r(2, 2) = z.z();
    return QQuaternion::fromRotationMatrix(r).normalized();
}

QVector3D originOf(const QMatrix4x4 &m)
{
    return m.column(3).toVector3D();
}

float angleBetween(const QVector3D &a, const QVector3D &b)
{
    const float la = a.length();
    const float lb = b.length();
    if (la < 1e-9f || lb < 1e-9f)
        return 0.f;
    return std::acos(std::clamp(QVector3D::dotProduct(a, b) / (la * lb), -1.f, 1.f));
}

// Any unit vector at right angles to `v`.
QVector3D perpendicular(const QVector3D &v)
{
    const QVector3D other = std::abs(v.x()) < 0.9f ? QVector3D(1.f, 0.f, 0.f) : QVector3D(0.f, 1.f, 0.f);
    return QVector3D::crossProduct(v, other).normalized();
}

// The world as it stands with the offsets laid on `base`.
QVector<QMatrix4x4> worldWith(const ModelRig &rig, const ModelLocalPose &base, const ModelPoseOffsets &offsets)
{
    ModelLocalPose local = base;
    applyModelPoseOffsets(rig, &local, offsets);
    return modelNodeWorld(rig, local);
}

// A node can be turned by a pose when it is a real TRS node (a matrix node is kept verbatim).
bool turnable(const ModelRig &rig, int node)
{
    return node >= 0 && node < rig.nodes.size() && !rig.nodes[node].hasMatrix;
}

// Writes the offset that makes `node`'s local rotation `local`, given the rotation it has before
// any offset (`base`).
void setLocal(ModelPoseOffsets *offsets, int node, const QQuaternion &base, const QQuaternion &local)
{
    const QQuaternion offset = (base.inverted() * local).normalized();
    if (offset.isIdentity())
        offsets->remove(node);
    else
        offsets->insert(node, offset);
}

// The local rotation that gives `node` the world rotation `global`, under its parent's world now.
QQuaternion localFor(const ModelRig &rig, const QVector<QMatrix4x4> &world, int node, const QQuaternion &global)
{
    const int parent = rig.nodes[node].parent;
    const QQuaternion parentGlobal = parent >= 0 ? rotationOf(world[parent]) : QQuaternion();
    return (parentGlobal.inverted() * global).normalized();
}

} // namespace

bool modelJointIsFine(const QString &name)
{
    static const QRegularExpression fine(
        QStringLiteral("finger|thumb|index|middle|ring|pinky|little|toe|_end$|end$"),
        QRegularExpression::CaseInsensitiveOption);
    // A foot's single toe joint is a toe too, but a rig of a dozen joints wants it shown.
    return fine.match(name).hasMatch();
}

QList<ModelRigJoint> modelRigJoints(const ModelRig &rig, const QVector<QMatrix4x4> &world)
{
    QList<ModelRigJoint> out;
    if (world.size() != rig.nodes.size())
        return out;
    const QMatrix4x4 norm = modelRigNormalisation(rig);
    QVector<int> indexOf(rig.nodes.size(), -1);
    for (int i = 0; i < rig.nodes.size(); ++i) {
        if (!modelRigIsJoint(rig, i))
            continue;
        ModelRigJoint joint;
        joint.node = i;
        for (int p = rig.nodes[i].parent; p >= 0 && p < rig.nodes.size(); p = rig.nodes[p].parent) {
            if (modelRigIsJoint(rig, p)) {
                joint.parent = p;
                break;
            }
        }
        joint.key = modelJointKey(rig, i);
        joint.name = rig.nodes[i].name;
        joint.position = norm.map(originOf(world[i]));
        joint.fine = modelJointIsFine(joint.name);
        joint.end = true;
        indexOf[i] = int(out.size());
        out.append(joint);
    }
    for (int i = 0; i < out.size(); ++i) {
        const int parent = out.at(i).parent;
        if (parent >= 0 && indexOf[parent] >= 0)
            out[indexOf[parent]].end = false;
    }
    return out;
}

bool solveModelPoseDrag(const ModelRig &rig, const ModelLocalPose &base, ModelPoseOffsets *offsets, int node,
                        const QVector3D &target, bool reach)
{
    if (!offsets || node < 0 || node >= rig.nodes.size() || base.rotation.size() != rig.nodes.size())
        return false;
    const int b = rig.nodes[node].parent;
    if (!turnable(rig, b))
        return false;
    const int a = rig.nodes[b].parent;

    // The target into the rig's own space, where the node matrices live.
    bool invertible = false;
    const QMatrix4x4 unnorm = modelRigNormalisation(rig).inverted(&invertible);
    if (!invertible)
        return false;
    const QVector3D t = unnorm.map(target);

    const QVector<QMatrix4x4> world = worldWith(rig, base, *offsets);
    const QVector3D pb = originOf(world[b]);
    const QVector3D pc = originOf(world[node]);

    if (reach && turnable(rig, a)) {
        const QVector3D pa = originOf(world[a]);
        const float la = (pb - pa).length();
        const float lb = (pc - pb).length();
        if (la > 1e-6f && lb > 1e-6f) {
            // 1. The elbow (or knee) opens or closes until the hand is as far from the shoulder
            //    as the target is, held inside what the two bones can span.
            const float slack = 1e-4f * (la + lb);
            const float want = std::clamp((t - pa).length(), std::abs(la - lb) + slack, la + lb - slack);
            const float current = angleBetween(pa - pb, pc - pb);
            const float wanted =
                std::acos(std::clamp((la * la + lb * lb - want * want) / (2.f * la * lb), -1.f, 1.f));
            QVector3D axis = QVector3D::crossProduct(pa - pb, pc - pb);
            if (axis.length() < 1e-6f * la * lb) {
                // A straight limb has no bend plane yet: bend toward the target.
                axis = QVector3D::crossProduct(pa - pb, t - pb);
                if (axis.length() < 1e-6f * la * lb)
                    axis = perpendicular(pa - pb);
            }
            axis.normalize();
            const QQuaternion bend = QQuaternion::fromAxisAndAngle(axis, (wanted - current) * kRadToDeg);
            const QVector3D bent = pb + bend.rotatedVector(pc - pb);

            // 2. The shoulder (or hip) swings the bent limb round onto the target.
            QQuaternion swing;
            if ((bent - pa).length() > 1e-6f && (t - pa).length() > 1e-6f)
                swing = QQuaternion::rotationTo((bent - pa).normalized(), (t - pa).normalized());

            const QQuaternion ga = rotationOf(world[a]);
            const QQuaternion gb = rotationOf(world[b]);
            // B's parent is A, so B's new local is taken under A's world before the swing, which
            // turns them together and leaves B's local alone.
            const QQuaternion newLocalB = (ga.inverted() * bend * gb).normalized();
            const QQuaternion newLocalA = localFor(rig, world, a, (swing * ga).normalized());
            setLocal(offsets, b, base.rotation[b], newLocalB);
            setLocal(offsets, a, base.rotation[a], newLocalA);
            return true;
        }
    }

    // Aim: the joint above turns so the bone points at the target.
    if ((pc - pb).length() < 1e-6f || (t - pb).length() < 1e-6f)
        return false;
    const QQuaternion turn = QQuaternion::rotationTo((pc - pb).normalized(), (t - pb).normalized());
    const QQuaternion gb = rotationOf(world[b]);
    setLocal(offsets, b, base.rotation[b], localFor(rig, world, b, (turn * gb).normalized()));
    return true;
}

bool twistModelJoint(const ModelRig &rig, const ModelLocalPose &base, ModelPoseOffsets *offsets, int node,
                     double degrees)
{
    if (!offsets || !turnable(rig, node) || base.rotation.size() != rig.nodes.size())
        return false;
    const int parent = rig.nodes[node].parent;
    if (parent < 0)
        return false;
    const QVector<QMatrix4x4> world = worldWith(rig, base, *offsets);
    const QVector3D bone = originOf(world[node]) - originOf(world[parent]);
    if (bone.length() < 1e-6f)
        return false;
    const QQuaternion turn = QQuaternion::fromAxisAndAngle(bone.normalized(), float(degrees));
    const QQuaternion g = rotationOf(world[node]);
    setLocal(offsets, node, base.rotation[node], localFor(rig, world, node, (turn * g).normalized()));
    return true;
}

void plantRetargetedFeet(const ModelRig &from, const ModelAnimation &anim, double tSec, const ModelRig &to,
                         const ModelRetarget &map, ModelLocalPose *local)
{
    if (!local || map.fromRoot < 0 || map.toRoot < 0 || map.fromNode.size() != to.nodes.size()
        || local->rotation.size() != to.nodes.size())
        return;
    const QVector<QMatrix4x4> fromNow = modelNodeWorld(from, sampleModelLocalPose(from, &anim, tSec));
    if (map.fromRoot >= fromNow.size())
        return;
    const QMatrix4x4 norm = modelRigNormalisation(to);
    ModelPoseOffsets offsets;
    for (int i = 0; i < to.nodes.size(); ++i) {
        const int f = map.fromNode.at(i);
        if (f < 0 || f >= fromNow.size())
            continue;
        QString name = to.nodes[i].name.toLower();
        const int colon = int(name.lastIndexOf(QLatin1Char(':')));
        if (colon >= 0)
            name = name.mid(colon + 1);
        if (!name.contains(QLatin1String("foot")) || name.contains(QLatin1String("toe")))
            continue;
        // Where the hips are now on this rig, and where the source's foot is from its hips.
        const QVector<QMatrix4x4> toNow = worldWith(to, *local, offsets);
        const QVector3D hips = originOf(toNow.at(map.toRoot));
        const QVector3D reach = (originOf(fromNow.at(f)) - originOf(fromNow.at(map.fromRoot))) * map.travelScale;
        solveModelPoseDrag(to, *local, &offsets, i, norm.map(hips + reach), true);
    }
    applyModelPoseOffsets(to, local, offsets);
}

} // namespace drift
