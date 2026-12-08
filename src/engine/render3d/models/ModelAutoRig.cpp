#include "engine/render3d/models/ModelAutoRig.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QDataStream>
#include <QIODevice>
#include <QMutex>
#include <QMutexLocker>
#include <QVarLengthArray>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <list>
#include <utility>

namespace drift {

namespace {

double median(QVector<double> values, double fallback)
{
    if (values.isEmpty())
        return fallback;
    const auto mid = values.begin() + values.size() / 2;
    std::nth_element(values.begin(), mid, values.end());
    return *mid;
}

double quantile(QVector<double> values, double q, double fallback)
{
    if (values.isEmpty())
        return fallback;
    const int at = std::clamp(int(q * double(values.size() - 1)), 0, int(values.size()) - 1);
    std::nth_element(values.begin(), values.begin() + at, values.end());
    return values.at(at);
}

float segmentDistanceSquared(const QVector3D &p, const QVector3D &a, const QVector3D &b)
{
    const QVector3D ab = b - a;
    const float len2 = ab.lengthSquared();
    float t = len2 > 1e-12f ? QVector3D::dotProduct(p - a, ab) / len2 : 0.f;
    t = std::clamp(t, 0.f, 1.f);
    return (p - (a + ab * t)).lengthSquared();
}

QByteArray jointsKey(const QList<Model3dRigJoint> &joints)
{
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    for (const Model3dRigJoint &joint : joints)
        out << joint.name << qint32(joint.parent) << joint.position.x() << joint.position.y() << joint.position.z();
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex().left(16);
}

struct RiggedEntry
{
    std::shared_ptr<const ModelAsset> base;
    QByteArray key;
    std::shared_ptr<const ModelAsset> rigged;
};

QMutex g_riggedMutex;
std::list<RiggedEntry> g_rigged; // most recent first

} // namespace

QList<Model3dRigJoint> fitHumanoidRig(const ModelAsset &asset)
{
    const int count = asset.vertexCount();
    if (count <= 0)
        return {};
    QVector<QVector3D> points(count);
    float minY = std::numeric_limits<float>::max();
    float maxY = std::numeric_limits<float>::lowest();
    for (int i = 0; i < count; ++i) {
        const float *v = asset.vertices.constData() + i * 8;
        points[i] = QVector3D(v[0], v[1], v[2]);
        minY = std::min(minY, v[1]);
        maxY = std::max(maxY, v[1]);
    }
    const double h = double(maxY - minY);
    if (!(h > 1e-6))
        return {};
    const auto at = [&](double fraction) { return float(double(minY) + fraction * h); };
    const auto inBand = [&](const QVector3D &p, double from, double to) {
        return p.y() >= at(from) && p.y() <= at(to);
    };

    // The body's centre line, from the trunk.
    QVector<double> xs;
    QVector<double> zs;
    for (const QVector3D &p : std::as_const(points)) {
        if (inBand(p, 0.45, 0.75)) {
            xs.append(p.x());
            zs.append(p.z());
        }
    }
    const double cx = median(xs, 0.5 * double(asset.aabbMin.x() + asset.aabbMax.x()));
    const double cz = median(zs, 0.5 * double(asset.aabbMin.z() + asset.aabbMax.z()));

    // How wide the chest is, below where outstretched arms would be.
    QVector<double> widths;
    for (const QVector3D &p : std::as_const(points)) {
        if (inBand(p, 0.62, 0.70))
            widths.append(std::abs(double(p.x()) - cx));
    }
    const double chest = std::clamp(quantile(widths, 0.6, 0.12 * h), 0.05 * h, 0.2 * h);
    const double shoulderX = std::max(chest, 0.08 * h);

    // Each leg's line, from the thighs and shins.
    QVector<double> leftLeg;
    QVector<double> rightLeg;
    for (const QVector3D &p : std::as_const(points)) {
        if (!inBand(p, 0.12, 0.38))
            continue;
        (double(p.x()) > cx ? leftLeg : rightLeg).append(p.x());
    }
    const auto legOffset = [&](const QVector<double> &side, double sign) {
        const double x = median(side, cx + sign * 0.09 * h);
        return sign * std::clamp(std::abs(x - cx), 0.03 * h, 0.2 * h);
    };
    const double leftLegX = cx + legOffset(leftLeg, 1.0);
    const double rightLegX = cx + legOffset(rightLeg, -1.0);

    QList<Model3dRigJoint> joints;
    const auto add = [&](const char *name, int parent, double x, double fraction, double z) {
        joints.append(Model3dRigJoint{QString::fromLatin1(name), parent,
                                      QVector3D(float(x), at(fraction), float(z))});
        return int(joints.size()) - 1;
    };

    const int hips = add("Hips", -1, cx, 0.52, cz);
    const int spine = add("Spine", hips, cx, 0.60, cz);
    const int spine1 = add("Spine1", spine, cx, 0.68, cz);
    const int spine2 = add("Spine2", spine1, cx, 0.75, cz);
    const int neck = add("Neck", spine2, cx, 0.84, cz);
    const int head = add("Head", neck, cx, 0.885, cz);
    add("HeadTop_End", head, cx, 1.0, cz);

    // Arms: the hand is the far end of whatever reaches out from the shoulder, so a T-pose and an
    // A-pose both land; the elbow halfway, a little back, as elbows sit.
    for (const double sign : {1.0, -1.0}) {
        const bool left = sign > 0.0;
        const QVector3D shoulder(float(cx + sign * shoulderX), at(0.80), float(cz));
        // Only what lies outside both the chest and the leg on that side can be the arm: hands
        // hanging in an A-pose sit beside the thighs, never on them.
        const double legOuter = std::abs((left ? leftLegX : rightLegX) - cx) + 0.07 * h;
        const double outside = std::max(shoulderX * 1.1, legOuter);
        const auto onArm = [&](const QVector3D &p) {
            return sign * (double(p.x()) - cx) > outside && p.y() > at(0.3);
        };
        float farthest = 0.f;
        for (const QVector3D &p : std::as_const(points)) {
            if (onArm(p))
                farthest = std::max(farthest, (p - shoulder).length());
        }
        QVector3D tip = shoulder + QVector3D(float(sign * 0.4 * h), 0.f, 0.f);
        if (farthest > float(0.1 * h)) {
            QVector3D sum;
            int n = 0;
            for (const QVector3D &p : std::as_const(points)) {
                if (onArm(p) && (p - shoulder).length() >= farthest * 0.97f) {
                    sum += p;
                    ++n;
                }
            }
            if (n > 0)
                tip = sum / float(n);
        }
        const QVector3D wrist = shoulder + (tip - shoulder) * 0.82f;
        const QVector3D elbow = shoulder + (wrist - shoulder) * 0.5f + QVector3D(0.f, 0.f, float(-0.015 * h));
        const int clavicle = add(left ? "LeftShoulder" : "RightShoulder", spine2, cx + sign * shoulderX * 0.35,
                                 0.80, cz);
        const int arm = add(left ? "LeftArm" : "RightArm", clavicle, shoulder.x(), 0.80, cz);
        const int foreArm = add(left ? "LeftForeArm" : "RightForeArm", arm, elbow.x(), 0.0, elbow.z());
        joints[foreArm].position.setY(elbow.y());
        const int hand = add(left ? "LeftHand" : "RightHand", foreArm, wrist.x(), 0.0, wrist.z());
        joints[hand].position.setY(wrist.y());
    }

    // Legs: hip, knee a little forward, ankle, and the ball of the foot ahead of it.
    for (const double sign : {1.0, -1.0}) {
        const bool left = sign > 0.0;
        const double x = left ? leftLegX : rightLegX;
        const int upLeg = add(left ? "LeftUpLeg" : "RightUpLeg", hips, x, 0.49, cz);
        const int leg = add(left ? "LeftLeg" : "RightLeg", upLeg, x, 0.27, cz + 0.01 * h);
        const int foot = add(left ? "LeftFoot" : "RightFoot", leg, x, 0.045, cz - 0.01 * h);
        add(left ? "LeftToeBase" : "RightToeBase", foot, x, 0.012, cz + 0.08 * h);
    }
    return joints;
}

int mirroredRigJoint(const QList<Model3dRigJoint> &joints, int joint)
{
    if (joint < 0 || joint >= joints.size())
        return -1;
    QString name = joints.at(joint).name;
    if (name.startsWith(QLatin1String("Left")))
        name.replace(0, 4, QStringLiteral("Right"));
    else if (name.startsWith(QLatin1String("Right")))
        name.replace(0, 5, QStringLiteral("Left"));
    else
        return -1;
    for (int i = 0; i < joints.size(); ++i) {
        if (joints.at(i).name == name)
            return i;
    }
    return -1;
}

namespace {

// +1 for a joint of the left side, -1 for the right, 0 for the middle.
int sideOf(const QString &name)
{
    if (name.startsWith(QLatin1String("Left")))
        return 1;
    if (name.startsWith(QLatin1String("Right")))
        return -1;
    return 0;
}

// Up to four (joint, weight) pairs, strongest kept, summing to one.
void keepStrongest(QVarLengthArray<std::pair<int, float>, 32> &pairs, int *joints, float *weights)
{
    // Merge repeats of a joint first.
    QVarLengthArray<std::pair<int, float>, 32> merged;
    for (const auto &pair : pairs) {
        bool found = false;
        for (auto &m : merged) {
            if (m.first == pair.first) {
                m.second += pair.second;
                found = true;
                break;
            }
        }
        if (!found)
            merged.append(pair);
    }
    std::sort(merged.begin(), merged.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
    float total = 0.f;
    const int kept = std::min(4, int(merged.size()));
    for (int k = 0; k < kept; ++k)
        total += merged[k].second;
    for (int k = 0; k < 4; ++k) {
        joints[k] = k < kept ? merged[k].first : 0;
        weights[k] = k < kept && total > 0.f ? merged[k].second / total : 0.f;
    }
}

} // namespace

RigBinding bindToRig(const QVector<QVector3D> &points, const QList<Model3dRigJoint> &joints,
                     const QVector<uint32_t> *indices)
{
    RigBinding out;
    out.joints.fill(0, points.size() * 4);
    out.weights.fill(0.f, points.size() * 4);
    if (joints.isEmpty())
        return out;

    // Each joint owns the bones to its children; a joint with none owns a short stub carrying on
    // from its parent, so a hand or a foot holds what lies past it.
    struct Bone
    {
        QVector3D a;
        QVector3D b;
        int owner;
        int side;
    };
    QList<Bone> bones;
    QVector3D lo = joints.first().position;
    QVector3D hi = lo;
    for (int i = 0; i < joints.size(); ++i) {
        const QVector3D p = joints.at(i).position;
        const int side = sideOf(joints.at(i).name);
        lo = QVector3D(std::min(lo.x(), p.x()), std::min(lo.y(), p.y()), std::min(lo.z(), p.z()));
        hi = QVector3D(std::max(hi.x(), p.x()), std::max(hi.y(), p.y()), std::max(hi.z(), p.z()));
        bool hasChild = false;
        for (int c = 0; c < joints.size(); ++c) {
            if (joints.at(c).parent == i) {
                bones.append({p, joints.at(c).position, i, side});
                hasChild = true;
            }
        }
        if (!hasChild) {
            const int parent = joints.at(i).parent;
            const QVector3D along = parent >= 0 ? (p - joints.at(parent).position) * 0.5f : QVector3D();
            bones.append({p, p + along, i, side});
        }
    }
    const float span = std::max(1e-4f, (hi - lo).length());
    const float soft = (0.01f * span) * (0.01f * span);
    // The body's middle line, and how near it a point still counts as the middle.
    const float centre = joints.first().position.x();
    const float middle = 0.02f * span;

    for (int v = 0; v < points.size(); ++v) {
        const QVector3D &p = points.at(v);
        const int pointSide = p.x() > centre + middle ? 1 : p.x() < centre - middle ? -1 : 0;
        // The four strongest bones: weight falls with the fourth power of the distance.
        std::array<int, 4> best{-1, -1, -1, -1};
        std::array<float, 4> strength{0.f, 0.f, 0.f, 0.f};
        for (const Bone &bone : std::as_const(bones)) {
            if (pointSide != 0 && bone.side != 0 && bone.side != pointSide)
                continue;
            const float d2 = segmentDistanceSquared(p, bone.a, bone.b) + soft;
            const float w = 1.f / (d2 * d2);
            // A joint with two child bones (the hips, the chest) counts its nearest one.
            int slot = -1;
            for (int k = 0; k < 4; ++k) {
                if (best[k] == bone.owner) {
                    slot = k;
                    break;
                }
            }
            if (slot >= 0) {
                strength[slot] = std::max(strength[slot], w);
            } else {
                int weakest = 0;
                for (int k = 1; k < 4; ++k) {
                    if (strength[k] < strength[weakest])
                        weakest = k;
                }
                if (w > strength[weakest]) {
                    best[weakest] = bone.owner;
                    strength[weakest] = w;
                }
            }
        }
        float total = 0.f;
        for (int k = 0; k < 4; ++k)
            total += best[k] >= 0 ? strength[k] : 0.f;
        for (int k = 0; k < 4; ++k) {
            out.joints[v * 4 + k] = std::max(0, best[k]);
            out.weights[v * 4 + k] = best[k] >= 0 && total > 0.f ? strength[k] / total : 0.f;
        }
    }

    if (!indices || indices->size() < 3)
        return out;

    // Smoothing: each vertex takes half its own weights and half its neighbours' average, twice.
    // Neighbours are the vertices it shares a triangle edge with.
    const int n = int(points.size());
    QVector<int> degree(n, 0);
    const int triangles = int(indices->size() / 3);
    const auto valid = [&](uint32_t i) { return i < uint32_t(n); };
    for (int t = 0; t < triangles; ++t) {
        const uint32_t a = indices->at(t * 3);
        const uint32_t b = indices->at(t * 3 + 1);
        const uint32_t c = indices->at(t * 3 + 2);
        if (!valid(a) || !valid(b) || !valid(c))
            continue;
        degree[int(a)] += 2;
        degree[int(b)] += 2;
        degree[int(c)] += 2;
    }
    QVector<int> start(n + 1, 0);
    for (int i = 0; i < n; ++i)
        start[i + 1] = start[i] + degree[i];
    QVector<int> neighbours(start[n]);
    QVector<int> fill = start;
    for (int t = 0; t < triangles; ++t) {
        const uint32_t tri[3] = {indices->at(t * 3), indices->at(t * 3 + 1), indices->at(t * 3 + 2)};
        if (!valid(tri[0]) || !valid(tri[1]) || !valid(tri[2]))
            continue;
        for (int e = 0; e < 3; ++e) {
            const int from = int(tri[e]);
            neighbours[fill[from]++] = int(tri[(e + 1) % 3]);
            neighbours[fill[from]++] = int(tri[(e + 2) % 3]);
        }
    }
    // A point clearly on one side never takes weight from the other side's joints, smoothed or not.
    QVector<int> pointSides(n, 0);
    for (int v = 0; v < n; ++v)
        pointSides[v] = points.at(v).x() > centre + middle ? 1 : points.at(v).x() < centre - middle ? -1 : 0;
    const auto crossesSide = [&](int v, int joint) {
        const int jointSide = sideOf(joints.at(joint).name);
        return pointSides[v] != 0 && jointSide != 0 && jointSide != pointSides[v];
    };
    for (int pass = 0; pass < 2; ++pass) {
        RigBinding next = out;
        for (int v = 0; v < n; ++v) {
            const int count = start[v + 1] - start[v];
            if (count == 0)
                continue;
            QVarLengthArray<std::pair<int, float>, 32> pairs;
            for (int k = 0; k < 4; ++k)
                pairs.append({out.joints[v * 4 + k], 0.5f * out.weights[v * 4 + k]});
            const float share = 0.5f / float(count);
            for (int e = start[v]; e < start[v + 1]; ++e) {
                const int u = neighbours[e];
                for (int k = 0; k < 4; ++k) {
                    if (out.weights[u * 4 + k] > 0.f && crossesSide(v, out.joints[u * 4 + k]))
                        continue;
                    pairs.append({out.joints[u * 4 + k], share * out.weights[u * 4 + k]});
                }
            }
            keepStrongest(pairs, next.joints.data() + v * 4, next.weights.data() + v * 4);
        }
        out = std::move(next);
    }
    return out;
}

QList<Model3dRigJoint> fitChainRig(const ModelAsset &asset, int count)
{
    const int vertices = asset.vertexCount();
    count = std::clamp(count, 2, 32);
    if (vertices <= 0)
        return {};
    // The longest side of the box is the chain's axis.
    QVector3D lo(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                 std::numeric_limits<float>::max());
    QVector3D hi(std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(),
                 std::numeric_limits<float>::lowest());
    for (int i = 0; i < vertices; ++i) {
        const float *v = asset.vertices.constData() + i * 8;
        for (int a = 0; a < 3; ++a) {
            lo[a] = std::min(lo[a], v[a]);
            hi[a] = std::max(hi[a], v[a]);
        }
    }
    const QVector3D size = hi - lo;
    const int axis = size.x() >= size.y() && size.x() >= size.z() ? 0 : size.y() >= size.z() ? 1 : 2;
    const float length = size[axis];
    if (!(length > 1e-6f))
        return {};

    // Each joint at the middle of the vertices in its slice; an empty slice takes the box's middle.
    QVector<QVector3D> sums(count);
    QVector<int> counts(count, 0);
    for (int i = 0; i < vertices; ++i) {
        const float *v = asset.vertices.constData() + i * 8;
        const float t = (v[axis] - lo[axis]) / length;
        const int slot = std::clamp(int(std::round(t * float(count - 1))), 0, count - 1);
        sums[slot] += QVector3D(v[0], v[1], v[2]);
        counts[slot] += 1;
    }
    QList<Model3dRigJoint> joints;
    for (int j = 0; j < count; ++j) {
        QVector3D at = (lo + hi) * 0.5f;
        if (counts[j] > 0)
            at = sums[j] / float(counts[j]);
        // Evenly spaced along the axis whatever the slice's middle says.
        at[axis] = lo[axis] + length * float(j) / float(count - 1);
        joints.append(Model3dRigJoint{QStringLiteral("Chain%1").arg(j + 1), j - 1, at});
    }
    return joints;
}

std::shared_ptr<const ModelAsset> autoRiggedAsset(const std::shared_ptr<const ModelAsset> &base,
                                                  const QList<Model3dRigJoint> &joints)
{
    if (!base)
        return nullptr;
    // A file with a rig of its own keeps it; no joints means no auto-rig.
    if (base->rig || joints.isEmpty() || base->vertexCount() <= 0)
        return base;
    if (joints.size() * 2 > kMaxModelPaletteRows)
        return nullptr;

    const QByteArray key = jointsKey(joints);
    {
        QMutexLocker lock(&g_riggedMutex);
        for (auto it = g_rigged.begin(); it != g_rigged.end(); ++it) {
            if (it->base == base && it->key == key) {
                g_rigged.splice(g_rigged.begin(), g_rigged, it);
                return it->rigged;
            }
        }
    }

    const int n = int(joints.size());
    // The rig works in the file's own units, so a real-size placement reads the same either way.
    const float units = base->unitsPerNormalised > 0.f ? base->unitsPerNormalised : 1.f;
    auto rig = std::make_shared<ModelRig>();
    ModelSkin skin;
    skin.paletteBase = n;
    for (int i = 0; i < n; ++i) {
        const Model3dRigJoint &joint = joints.at(i);
        ModelNode node;
        node.parent = joint.parent >= 0 && joint.parent < i ? joint.parent : -1;
        node.name = joint.name;
        const QVector3D parentAt = node.parent >= 0 ? joints.at(node.parent).position : QVector3D();
        node.translation = (joint.position - parentAt) * units;
        rig->nodes.append(node);
        skin.joints.append(i);
        QMatrix4x4 inverseBind;
        inverseBind.translate(-joint.position * units);
        skin.inverseBind.append(inverseBind);
    }
    rig->skins.append(skin);
    rig->paletteSize = 2 * n;

    const int count = base->vertexCount();
    QVector<QVector3D> points(count);
    for (int i = 0; i < count; ++i) {
        const float *v = base->vertices.constData() + i * 8;
        points[i] = QVector3D(v[0], v[1], v[2]);
    }
    const RigBinding binding = bindToRig(points, joints, &base->indices);
    rig->vertices.reserve(count * kRigVertStride);
    for (int i = 0; i < count; ++i) {
        const float *v = base->vertices.constData() + i * 8;
        rig->vertices << v[0] * units << v[1] * units << v[2] * units << v[3] << v[4] << v[5] << v[6] << v[7];
        for (int k = 0; k < 4; ++k)
            rig->vertices << float(skin.paletteBase + binding.joints[i * 4 + k]);
        for (int k = 0; k < 4; ++k)
            rig->vertices << binding.weights[i * 4 + k];
    }
    rig->indices = base->indices;
    rig->primitives = base->primitives;
    for (ModelPrimitive &primitive : rig->primitives)
        primitive.node = -1;
    rig->restCentre = QVector3D();
    rig->restInvScale = 1.f / units;
    rig->restAabbMin = base->aabbMin;
    rig->restAabbMax = base->aabbMax;

    auto rigged = std::make_shared<ModelAsset>(*base);
    rigged->rig = std::move(rig);
    rigged->variant = QStringLiteral("autorig:") + QString::fromLatin1(key);

    QMutexLocker lock(&g_riggedMutex);
    g_rigged.push_front({base, key, rigged});
    // A rig being adjusted makes a new copy per step; a few are plenty.
    while (g_rigged.size() > 4)
        g_rigged.pop_back();
    return rigged;
}

} // namespace drift
