#include "engine/render3d/models/ModelAnimation.h"

#include <QGenericMatrix>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace drift {

namespace {

void normaliseQuat(float *q)
{
    const float len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (len > 1e-8f) {
        for (int i = 0; i < 4; ++i)
            q[i] /= len;
    } else {
        q[0] = q[1] = q[2] = 0.f;
        q[3] = 1.f;
    }
}

QMatrix4x4 localMatrix(const ModelNode &node, const QVector3D &t, const QQuaternion &r,
                       const QVector3D &s)
{
    if (node.hasMatrix)
        return node.matrix;
    QMatrix4x4 m;
    m.translate(t);
    m.rotate(r);
    m.scale(s);
    return m;
}

} // namespace

void sampleModelAnimSampler(const ModelAnimSampler &sampler, double tSec, float *out)
{
    const int n = sampler.components;
    const int keys = sampler.times.size();
    const int perKey = sampler.interp == ModelAnimSampler::Interp::CubicSpline ? 3 * n : n;
    if (keys <= 0 || sampler.values.size() < keys * perKey) {
        for (int i = 0; i < n; ++i)
            out[i] = 0.f;
        if (n == 4)
            out[3] = 1.f;
        return;
    }
    // Value of key k (the middle element for CubicSpline).
    auto value = [&](int k, int c) {
        return sampler.values[k * perKey + (perKey == 3 * n ? n : 0) + c];
    };

    const float t = float(tSec);
    if (keys == 1 || t <= sampler.times.first()) {
        for (int c = 0; c < n; ++c)
            out[c] = value(0, c);
        if (n == 4)
            normaliseQuat(out);
        return;
    }
    if (t >= sampler.times.last()) {
        for (int c = 0; c < n; ++c)
            out[c] = value(keys - 1, c);
        if (n == 4)
            normaliseQuat(out);
        return;
    }

    const auto upper = std::upper_bound(sampler.times.begin(), sampler.times.end(), t);
    const int k1 = int(upper - sampler.times.begin());
    const int k0 = k1 - 1;
    const float t0 = sampler.times[k0];
    const float t1 = sampler.times[k1];
    const float td = std::max(t1 - t0, 1e-6f);
    const float u = std::clamp((t - t0) / td, 0.f, 1.f);

    switch (sampler.interp) {
    case ModelAnimSampler::Interp::Step:
        for (int c = 0; c < n; ++c)
            out[c] = value(k0, c);
        break;
    case ModelAnimSampler::Interp::Linear:
        if (n == 4) {
            // Shortest-arc slerp, as the spec asks for rotations.
            float a[4], b[4];
            for (int c = 0; c < 4; ++c) {
                a[c] = value(k0, c);
                b[c] = value(k1, c);
            }
            float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
            if (d < 0.f) {
                d = -d;
                for (int c = 0; c < 4; ++c)
                    b[c] = -b[c];
            }
            float wa = 1.f - u;
            float wb = u;
            if (d < 0.9995f) {
                const float theta = std::acos(std::clamp(d, -1.f, 1.f));
                const float s = std::sin(theta);
                wa = std::sin((1.f - u) * theta) / s;
                wb = std::sin(u * theta) / s;
            }
            for (int c = 0; c < 4; ++c)
                out[c] = wa * a[c] + wb * b[c];
        } else {
            for (int c = 0; c < n; ++c)
                out[c] = value(k0, c) * (1.f - u) + value(k1, c) * u;
        }
        break;
    case ModelAnimSampler::Interp::CubicSpline: {
        // Hermite with the spec's tangent scaling by the key interval.
        const float u2 = u * u;
        const float u3 = u2 * u;
        const float h00 = 2.f * u3 - 3.f * u2 + 1.f;
        const float h10 = u3 - 2.f * u2 + u;
        const float h01 = -2.f * u3 + 3.f * u2;
        const float h11 = u3 - u2;
        for (int c = 0; c < n; ++c) {
            const float p0 = sampler.values[k0 * perKey + n + c];
            const float m0 = sampler.values[k0 * perKey + 2 * n + c] * td;
            const float p1 = sampler.values[k1 * perKey + n + c];
            const float m1 = sampler.values[k1 * perKey + c] * td;
            out[c] = h00 * p0 + h10 * m0 + h01 * p1 + h11 * m1;
        }
        break;
    }
    }
    if (n == 4)
        normaliseQuat(out);
}

ModelLocalPose sampleModelLocalPose(const ModelRig &rig, const ModelAnimation *anim, double tSec)
{
    const int nodeCount = rig.nodes.size();
    ModelLocalPose local;
    local.translation.resize(nodeCount);
    local.rotation.resize(nodeCount);
    local.scale.resize(nodeCount);
    for (int i = 0; i < nodeCount; ++i) {
        local.translation[i] = rig.nodes[i].translation;
        local.rotation[i] = rig.nodes[i].rotation;
        local.scale[i] = rig.nodes[i].scale;
    }
    if (!anim)
        return local;

    float v[4];
    for (const ModelAnimChannel &ch : anim->channels) {
        if (ch.node < 0 || ch.node >= nodeCount || ch.sampler < 0 || ch.sampler >= anim->samplers.size()
            || rig.nodes[ch.node].hasMatrix)
            continue;
        const ModelAnimSampler &sampler = anim->samplers[ch.sampler];
        switch (ch.path) {
        case ModelAnimChannel::Path::Translation:
            if (sampler.components != 3)
                break;
            sampleModelAnimSampler(sampler, tSec, v);
            local.translation[ch.node] = QVector3D(v[0], v[1], v[2]);
            break;
        case ModelAnimChannel::Path::Rotation:
            if (sampler.components != 4)
                break;
            sampleModelAnimSampler(sampler, tSec, v);
            local.rotation[ch.node] = QQuaternion(v[3], v[0], v[1], v[2]);
            break;
        case ModelAnimChannel::Path::Scale:
            if (sampler.components != 3)
                break;
            sampleModelAnimSampler(sampler, tSec, v);
            local.scale[ch.node] = QVector3D(v[0], v[1], v[2]);
            break;
        case ModelAnimChannel::Path::Weights:
            break;
        }
    }
    return local;
}

void applyModelPoseOffsets(const ModelRig &rig, ModelLocalPose *local, const ModelPoseOffsets &offsets)
{
    for (auto it = offsets.cbegin(); it != offsets.cend(); ++it) {
        const int node = it.key();
        if (node < 0 || node >= local->rotation.size() || rig.nodes[node].hasMatrix)
            continue;
        local->rotation[node] = (local->rotation[node] * it.value()).normalized();
    }
}

QVector<QMatrix4x4> modelNodeWorld(const ModelRig &rig, const ModelLocalPose &local)
{
    // Parents precede children, so one pass resolves the world matrices.
    const int nodeCount = rig.nodes.size();
    QVector<QMatrix4x4> world(nodeCount);
    for (int i = 0; i < nodeCount; ++i) {
        const QMatrix4x4 m =
            localMatrix(rig.nodes[i], local.translation.value(i), local.rotation.value(i), local.scale.value(i));
        const int parent = rig.nodes[i].parent;
        world[i] = (parent >= 0 && parent < i) ? world[parent] * m : m;
    }
    return world;
}

QMatrix4x4 modelRigNormalisation(const ModelRig &rig)
{
    QMatrix4x4 norm;
    norm.scale(rig.restInvScale);
    norm.translate(-rig.restCentre);
    return norm;
}

ModelPose modelPoseFromLocal(const ModelRig &rig, const ModelLocalPose &local)
{
    const QVector<QMatrix4x4> world = modelNodeWorld(rig, local);
    const int nodeCount = rig.nodes.size();
    const QMatrix4x4 norm = modelRigNormalisation(rig);

    ModelPose pose;
    pose.palette.resize(rig.paletteSize);
    for (int i = 0; i < nodeCount && i < rig.paletteSize; ++i)
        pose.palette[i] = norm * world[i];
    for (const ModelSkin &skin : rig.skins) {
        for (int j = 0; j < skin.joints.size(); ++j) {
            const int row = skin.paletteBase + j;
            const int joint = skin.joints[j];
            if (row < 0 || row >= rig.paletteSize || joint < 0 || joint >= nodeCount)
                continue;
            const QMatrix4x4 ibm = j < skin.inverseBind.size() ? skin.inverseBind[j] : QMatrix4x4();
            pose.palette[row] = norm * world[joint] * ibm;
        }
    }
    return pose;
}

ModelPose evaluateModelPose(const ModelRig &rig, const ModelAnimation *anim, double tSec,
                            const ModelPoseOffsets *offsets)
{
    ModelLocalPose local = sampleModelLocalPose(rig, anim, tSec);
    if (offsets && !offsets->isEmpty())
        applyModelPoseOffsets(rig, &local, *offsets);
    return modelPoseFromLocal(rig, local);
}

ModelPose evaluateModelPose(const ModelRig &rig, int animIndex, double tSec, const ModelPoseOffsets *offsets)
{
    const ModelAnimation *anim =
        animIndex >= 0 && animIndex < rig.animations.size() ? &rig.animations[animIndex] : nullptr;
    return evaluateModelPose(rig, anim, tSec, offsets);
}

int64_t modelAnimationDurationUs(const ModelAsset &asset, int animIndex)
{
    if (animIndex < 0 || animIndex >= asset.animations.size())
        return 0;
    return asset.animations.at(animIndex).durationUs;
}

bool modelRigIsPosable(const ModelRig &rig)
{
    for (const ModelSkin &skin : rig.skins) {
        if (!skin.joints.isEmpty())
            return true;
    }
    return false;
}

bool modelRigIsJoint(const ModelRig &rig, int node)
{
    for (const ModelSkin &skin : rig.skins) {
        if (skin.joints.contains(node))
            return true;
    }
    return false;
}

namespace {

int nameCount(const ModelRig &rig, const QString &name)
{
    int n = 0;
    for (const ModelNode &node : rig.nodes)
        n += node.name == name ? 1 : 0;
    return n;
}

QString indexKey(int node)
{
    return QStringLiteral("#%1").arg(node);
}

// The node a key names: "#<index>", else the one node with that name.
int nodeForKey(const ModelRig &rig, const QString &key, const QHash<QString, int> &uniqueNames)
{
    if (key.startsWith(QLatin1Char('#'))) {
        bool ok = false;
        const int index = key.mid(1).toInt(&ok);
        return ok && index >= 0 && index < rig.nodes.size() ? index : -1;
    }
    return uniqueNames.value(key, -1);
}

// Name -> node, for names that occur once in the rig.
QHash<QString, int> uniqueNodeNames(const ModelRig &rig)
{
    QHash<QString, int> first;
    QHash<QString, int> count;
    for (int i = 0; i < rig.nodes.size(); ++i) {
        const QString &name = rig.nodes[i].name;
        if (name.isEmpty())
            continue;
        if (!first.contains(name))
            first.insert(name, i);
        count[name] += 1;
    }
    QHash<QString, int> out;
    for (auto it = first.cbegin(); it != first.cend(); ++it) {
        if (count.value(it.key()) == 1)
            out.insert(it.key(), it.value());
    }
    return out;
}

// Names are compared without case and without a "mixamorig:"-style prefix, which exporters add
// or drop between files of the same character.
QString comparableName(const QString &name)
{
    QString n = name;
    const int colon = n.lastIndexOf(QLatin1Char(':'));
    if (colon >= 0)
        n = n.mid(colon + 1);
    return n.toLower();
}

QHash<QString, int> comparableJointNames(const ModelRig &rig)
{
    QHash<QString, int> out;
    QSet<QString> clashes;
    for (const ModelSkin &skin : rig.skins) {
        for (const int node : skin.joints) {
            if (node < 0 || node >= rig.nodes.size() || rig.nodes[node].name.isEmpty())
                continue;
            const QString key = comparableName(rig.nodes[node].name);
            const auto found = out.constFind(key);
            if (found != out.cend() && found.value() != node)
                clashes.insert(key);
            else
                out.insert(key, node);
        }
    }
    for (const QString &key : std::as_const(clashes))
        out.remove(key);
    return out;
}

} // namespace

QString modelJointKey(const ModelRig &rig, int node)
{
    if (node < 0 || node >= rig.nodes.size())
        return {};
    const QString &name = rig.nodes[node].name;
    if (name.isEmpty() || name.startsWith(QLatin1Char('#')) || nameCount(rig, name) != 1)
        return indexKey(node);
    return name;
}

int modelJointByKey(const ModelRig &rig, const QString &key)
{
    return nodeForKey(rig, key, uniqueNodeNames(rig));
}

ModelPoseOffsets modelPoseOffsets(const ModelRig &rig, const QMap<QString, QQuaternion> &pose)
{
    ModelPoseOffsets out;
    if (pose.isEmpty())
        return out;
    const QHash<QString, int> names = uniqueNodeNames(rig);
    for (auto it = pose.cbegin(); it != pose.cend(); ++it) {
        const int node = nodeForKey(rig, it.key(), names);
        if (node < 0 || rig.nodes[node].hasMatrix)
            continue;
        const QQuaternion q = it.value().normalized();
        if (q.isIdentity())
            continue;
        out.insert(node, q);
    }
    return out;
}

int modelRigSharedJoints(const ModelRig &from, const ModelRig &to, int *fromJoints)
{
    const QHash<QString, int> fromNames = comparableJointNames(from);
    const QHash<QString, int> toNames = comparableJointNames(to);
    if (fromJoints)
        *fromJoints = int(fromNames.size());
    int shared = 0;
    for (auto it = fromNames.cbegin(); it != fromNames.cend(); ++it)
        shared += toNames.contains(it.key()) ? 1 : 0;
    return shared;
}

namespace {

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

// The rig's floor in its own space: the bottom of its rest box, taken back out of the normalisation.
float rigGroundY(const ModelRig &rig)
{
    const float inv = rig.restInvScale > 0.f ? rig.restInvScale : 1.f;
    return rig.restAabbMin.y() / inv + rig.restCentre.y();
}

// The topmost joint of `rig` among `candidates`: none of its ancestors is one.
int topmost(const ModelRig &rig, const QSet<int> &candidates)
{
    for (int i = 0; i < rig.nodes.size(); ++i) {
        if (!candidates.contains(i))
            continue;
        bool above = false;
        for (int p = rig.nodes[i].parent; p >= 0 && p < rig.nodes.size(); p = rig.nodes[p].parent) {
            if (candidates.contains(p)) {
                above = true;
                break;
            }
        }
        if (!above)
            return i;
    }
    return -1;
}

} // namespace

ModelRetarget makeModelRetarget(const ModelRig &from, const ModelRig &to)
{
    ModelRetarget map;
    map.fromNode.fill(-1, to.nodes.size());
    const QHash<QString, int> fromNames = comparableJointNames(from);
    const QHash<QString, int> toNames = comparableJointNames(to);
    QSet<int> fromMatched;
    QSet<int> toMatched;
    for (auto it = toNames.cbegin(); it != toNames.cend(); ++it) {
        const auto found = fromNames.constFind(it.key());
        if (found == fromNames.cend() || to.nodes[it.value()].hasMatrix)
            continue;
        map.fromNode[it.value()] = found.value();
        fromMatched.insert(found.value());
        toMatched.insert(it.value());
    }
    map.matched = int(fromMatched.size());
    map.fromRest = modelNodeWorld(from, sampleModelLocalPose(from, nullptr, 0.0));
    map.toRestLocal = sampleModelLocalPose(to, nullptr, 0.0);
    map.toRest = modelNodeWorld(to, map.toRestLocal);
    map.toRoot = topmost(to, toMatched);
    map.fromRoot = map.toRoot >= 0 ? map.fromNode.value(map.toRoot, -1) : -1;
    if (map.fromRoot >= 0 && map.toRoot >= 0) {
        const float fromHeight = map.fromRest[map.fromRoot].column(3).y() - rigGroundY(from);
        const float toHeight = map.toRest[map.toRoot].column(3).y() - rigGroundY(to);
        if (fromHeight > 1e-6f && toHeight > 1e-6f)
            map.travelScale = toHeight / fromHeight;
    }
    return map;
}

ModelLocalPose retargetModelPose(const ModelRig &from, const ModelAnimation &anim, double tSec, const ModelRig &to,
                                 const ModelRetarget &map)
{
    ModelLocalPose out = map.toRestLocal;
    if (map.fromNode.size() != to.nodes.size() || map.fromRest.size() != from.nodes.size()
        || map.toRest.size() != to.nodes.size())
        return out;
    const QVector<QMatrix4x4> fromNow = modelNodeWorld(from, sampleModelLocalPose(from, &anim, tSec));

    // Each node's rotation in the world as it is now, parents first.
    QVector<QQuaternion> now(to.nodes.size());
    for (int i = 0; i < to.nodes.size(); ++i) {
        const ModelNode &node = to.nodes[i];
        const int parent = node.parent;
        const QQuaternion parentNow = parent >= 0 && parent < i ? now[parent] : QQuaternion();
        if (node.hasMatrix) {
            now[i] = (parentNow * rotationOf(node.matrix)).normalized();
            continue;
        }
        const int f = map.fromNode[i];
        if (f < 0 || f >= fromNow.size()) {
            now[i] = (parentNow * out.rotation[i]).normalized();
            continue;
        }
        const QQuaternion turn = rotationOf(fromNow[f]) * rotationOf(map.fromRest[f]).inverted();
        now[i] = (turn * rotationOf(map.toRest[i])).normalized();
        out.rotation[i] = (parentNow.inverted() * now[i]).normalized();
    }

    if (map.fromRoot >= 0 && map.toRoot >= 0 && map.fromRoot < fromNow.size()) {
        const QVector3D travel = (fromNow[map.fromRoot].column(3).toVector3D()
                                  - map.fromRest[map.fromRoot].column(3).toVector3D())
                                 * map.travelScale;
        const QVector3D at = map.toRest[map.toRoot].column(3).toVector3D() + travel;
        const int parent = to.nodes[map.toRoot].parent;
        out.translation[map.toRoot] = parent >= 0 ? map.toRest[parent].inverted().map(at) : at;
    }
    return out;
}

} // namespace drift
