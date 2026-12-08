#include "core/project/sources/Model3dSource.h"

#include "core/effects/Effect.h"

#include <QCoreApplication>
#include <QJsonArray>

#include <algorithm>
#include <cmath>

namespace drift {

namespace {

// A light's keyframeable scalars, in the order model3dKeyframeProperties lists them.
const QStringList &lightScalarNames()
{
    static const QStringList names{QStringLiteral("x"),      QStringLiteral("y"),
                                   QStringLiteral("z"),      QStringLiteral("intensity"),
                                   QStringLiteral("radius"), QStringLiteral("cone"),
                                   QStringLiteral("aimX"),   QStringLiteral("aimY")};
    return names;
}

// "light<n>_<name>" -> the light's index and the name. False for anything else.
bool parseLightKey(const QString &key, int *index, QString *name)
{
    if (!key.startsWith(QLatin1String("light")) || key.size() < 8 || key.at(6) != QLatin1Char('_'))
        return false;
    const int n = key.at(5).digitValue();
    if (n < 1 || n > kModelLightCount)
        return false;
    *index = n - 1;
    *name = key.mid(7);
    return true;
}

double *lightScalar(ModelLight &light, const QString &name)
{
    if (name == QLatin1String("x"))
        return &light.x;
    if (name == QLatin1String("y"))
        return &light.y;
    if (name == QLatin1String("z"))
        return &light.z;
    if (name == QLatin1String("intensity"))
        return &light.intensity;
    if (name == QLatin1String("radius"))
        return &light.radius;
    if (name == QLatin1String("cone"))
        return &light.cone;
    if (name == QLatin1String("aimX"))
        return &light.aimX;
    if (name == QLatin1String("aimY"))
        return &light.aimY;
    return nullptr;
}

double clampLightScalar(const QString &name, double value)
{
    if (name == QLatin1String("x") || name == QLatin1String("y"))
        return std::clamp(value, -1.0, 2.0);
    if (name == QLatin1String("z"))
        return std::clamp(value, -3.0, 3.0);
    if (name == QLatin1String("intensity"))
        return std::clamp(value, 0.0, 4.0);
    if (name == QLatin1String("radius"))
        return std::clamp(value, 0.05, 5.0);
    if (name == QLatin1String("cone"))
        return std::clamp(value, 10.0, 180.0);
    return std::clamp(value, 0.0, 1.0); // aimX, aimY
}

// How far out, in clip heights, an old directional light is stood, and the reach it is given.
// Brightness is raised by the falloff at that distance, so the model's centre is lit as before.
constexpr double kSunDistance = 2.5;
constexpr double kSunReach = 5.0;
constexpr double kSunGain = 1.0 + (kSunDistance * kSunDistance) / (kSunReach * kSunReach);

// The point kSunDistance out along an old key light's direction, as light x, y, z. That light was
// screen-space (+x right, +y up, +z toward the viewer); this frame runs y down and z away.
QVector3D sunPosition(double yawDeg, double pitchDeg, double aspect)
{
    const double yaw = yawDeg * M_PI / 180.0;
    const double pitch = pitchDeg * M_PI / 180.0;
    const double dx = std::sin(yaw) * std::cos(pitch);
    const double dy = std::sin(pitch);
    const double dz = std::cos(yaw) * std::cos(pitch);
    return QVector3D(float(0.5 + kSunDistance * dx / std::max(1e-3, aspect)), float(0.5 - kSunDistance * dy),
                     float(-kSunDistance * dz));
}

// Before format 15 a model had one directional key light (lightYaw, lightPitch, lightIntensity).
// It becomes light 1, stood out along that direction; keys on any of the three are resampled onto
// the light's position and brightness at the same times.
void migrateKeyLight(Model3dSource &m, const QJsonObject &o, double aspect)
{
    const double yaw = o.value(QStringLiteral("lightYaw")).toDouble(30.0);
    const double pitch = o.value(QStringLiteral("lightPitch")).toDouble(20.0);
    const double intensity = std::max(0.0, o.value(QStringLiteral("lightIntensity")).toDouble(1.0));
    const auto take = [&m](const char *key) {
        KeyframeTrack<double> track = m.keyframes.take(QLatin1String(key));
        return !track.isEmpty() && track.enabled() ? track : KeyframeTrack<double>();
    };
    const KeyframeTrack<double> yawTrack = take("lightYaw");
    const KeyframeTrack<double> pitchTrack = take("lightPitch");
    const KeyframeTrack<double> intensityTrack = take("lightIntensity");

    m.lights = defaultModelLights();
    ModelLight &light = m.lights[0];
    light.enabled = true;
    light.color = QColor(Qt::white);
    light.radius = kSunReach;
    const QVector3D at = sunPosition(yaw, pitch, aspect);
    setModel3dScalar(m, QStringLiteral("light1_x"), at.x());
    setModel3dScalar(m, QStringLiteral("light1_y"), at.y());
    setModel3dScalar(m, QStringLiteral("light1_z"), at.z());
    setModel3dScalar(m, QStringLiteral("light1_intensity"), intensity * kSunGain);
    for (int n = 1; n < kModelLightCount; ++n)
        m.lights[n].enabled = false;

    QList<TimeUs> times = yawTrack.keyframes().keys();
    times.append(pitchTrack.keyframes().keys());
    std::sort(times.begin(), times.end());
    times.erase(std::unique(times.begin(), times.end()), times.end());
    if (!times.isEmpty()) {
        KeyframeTrack<double> x;
        KeyframeTrack<double> y;
        KeyframeTrack<double> z;
        for (const TimeUs t : times) {
            const QVector3D p = sunPosition(yawTrack.isEmpty() ? yaw : yawTrack.evaluateAt(t),
                                            pitchTrack.isEmpty() ? pitch : pitchTrack.evaluateAt(t), aspect);
            x.setKeyframe(t, clampLightScalar(QStringLiteral("x"), p.x()));
            y.setKeyframe(t, clampLightScalar(QStringLiteral("y"), p.y()));
            z.setKeyframe(t, clampLightScalar(QStringLiteral("z"), p.z()));
        }
        m.keyframes.insert(QStringLiteral("light1_x"), x);
        m.keyframes.insert(QStringLiteral("light1_y"), y);
        m.keyframes.insert(QStringLiteral("light1_z"), z);
    }
    if (!intensityTrack.isEmpty()) {
        KeyframeTrack<double> gained;
        for (auto it = intensityTrack.keyframes().cbegin(); it != intensityTrack.keyframes().cend(); ++it)
            gained.setKeyframe(it.key(), clampLightScalar(QStringLiteral("intensity"),
                                                          std::max(0.0, intensityTrack.evaluateAt(it.key())) * kSunGain));
        m.keyframes.insert(QStringLiteral("light1_intensity"), gained);
    }
}

} // namespace

std::array<ModelLight, kModelLightCount> defaultModelLights()
{
    std::array<ModelLight, kModelLightCount> lights;
    // A warm key up and to the right, standing where the old default key light pointed from.
    lights[0].enabled = true;
    lights[0].x = 1.6;
    lights[0].y = -0.35;
    lights[0].z = -2.0;
    lights[0].color = QColor(QStringLiteral("#fff1e0"));
    lights[0].intensity = 1.25;
    lights[0].radius = 5.0;
    // A cool fill from the left, a top light and a rim behind: off until wanted.
    lights[1].x = -0.6;
    lights[1].y = 0.3;
    lights[1].z = -1.5;
    lights[1].color = QColor(QStringLiteral("#9fc4ff"));
    lights[1].intensity = 0.6;
    lights[2].x = 0.5;
    lights[2].y = -0.8;
    lights[2].z = -0.5;
    lights[3].x = 0.5;
    lights[3].y = 0.2;
    lights[3].z = 2.0;
    lights[3].color = QColor(QStringLiteral("#ff6fb0"));
    return lights;
}

TimeUs Model3dSource::animationDurationUs() const
{
    if (animation < 0 || animation >= animations.size())
        return 0;
    return animations.at(animation).durationUs;
}

bool Model3dSource::isAnimated() const
{
    // Dafin: a keyed pose changes with time too.
    if (!poseKeys.isEmpty())
        return true;
    for (auto it = keyframes.constBegin(); it != keyframes.constEnd(); ++it) {
        if (!it->isEmpty() && it->enabled())
            return true;
    }
    return false;
}

Model3dSource Model3dSource::resolvedAt(TimeUs clipTimeUs) const
{
    Model3dSource out = *this;
    for (auto it = keyframes.constBegin(); it != keyframes.constEnd(); ++it) {
        if (!it->isEmpty() && it->enabled())
            setModel3dScalar(out, it.key(), it->evaluateAt(clipTimeUs));
    }
    out.keyframes.clear();
    if (!poseKeys.isEmpty()) {
        out.pose = poseAt(clipTimeUs);
        out.poseKeys.clear();
    }
    return out;
}

namespace {

// Each joint turned `u` of the way from `a` to `b`; a joint only one side has turns from or to
// no turn at all.
Model3dPose blendPoses(const Model3dPose &a, const Model3dPose &b, float u)
{
    Model3dPose out;
    QStringList keys = a.keys();
    for (const QString &key : b.keys()) {
        if (!a.contains(key))
            keys.append(key);
    }
    for (const QString &key : std::as_const(keys)) {
        const QQuaternion from = a.value(key, QQuaternion());
        const QQuaternion to = b.value(key, QQuaternion());
        out.insert(key, QQuaternion::slerp(from, to, u).normalized());
    }
    return out;
}

} // namespace

Model3dPose Model3dSource::poseAt(TimeUs clipTimeUs) const
{
    if (poseKeys.isEmpty())
        return pose;
    if (clipTimeUs <= poseKeys.first().timeUs)
        return poseKeys.first().joints;
    if (clipTimeUs >= poseKeys.last().timeUs)
        return poseKeys.last().joints;
    for (int i = 1; i < poseKeys.size(); ++i) {
        const Model3dPoseKey &next = poseKeys.at(i);
        if (clipTimeUs > next.timeUs)
            continue;
        const Model3dPoseKey &prev = poseKeys.at(i - 1);
        const double span = double(next.timeUs - prev.timeUs);
        const float u = span > 0.0 ? float(double(clipTimeUs - prev.timeUs) / span) : 1.f;
        // Eased in and out, as a pose-to-pose animator would time it.
        const float eased = u * u * (3.f - 2.f * u);
        return blendPoses(prev.joints, next.joints, eased);
    }
    return poseKeys.last().joints;
}

int Model3dSource::poseKeyAt(TimeUs clipTimeUs, TimeUs toleranceUs) const
{
    int best = -1;
    TimeUs bestGap = 0;
    for (int i = 0; i < poseKeys.size(); ++i) {
        const TimeUs gap = std::abs(poseKeys.at(i).timeUs - clipTimeUs);
        if (gap <= toleranceUs && (best < 0 || gap < bestGap)) {
            best = i;
            bestGap = gap;
        }
    }
    return best;
}

void Model3dSource::setPoseAt(TimeUs clipTimeUs, const Model3dPose &joints, TimeUs toleranceUs)
{
    if (poseKeys.isEmpty()) {
        pose = joints;
        return;
    }
    const int at = poseKeyAt(clipTimeUs, toleranceUs);
    if (at >= 0) {
        poseKeys[at].joints = joints;
        return;
    }
    int insertAt = 0;
    while (insertAt < poseKeys.size() && poseKeys.at(insertAt).timeUs < clipTimeUs)
        ++insertAt;
    poseKeys.insert(insertAt, Model3dPoseKey{clipTimeUs, joints});
}

namespace {

QJsonObject poseToJson(const Model3dPose &pose)
{
    QJsonObject o;
    for (auto it = pose.cbegin(); it != pose.cend(); ++it) {
        const QQuaternion q = it.value().normalized();
        o.insert(it.key(), QJsonArray{double(q.x()), double(q.y()), double(q.z()), double(q.scalar())});
    }
    return o;
}

Model3dPose poseFromJson(const QJsonObject &o)
{
    Model3dPose pose;
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        const QJsonArray a = it.value().toArray();
        if (a.size() != 4)
            continue;
        const QQuaternion q(float(a.at(3).toDouble(1.0)), float(a.at(0).toDouble()), float(a.at(1).toDouble()),
                            float(a.at(2).toDouble()));
        if (!std::isfinite(q.length()) || q.length() < 1e-6f)
            continue;
        pose.insert(it.key(), q.normalized());
    }
    return pose;
}

} // namespace

QJsonObject Model3dSource::toJson() const
{
    QJsonArray animsJson;
    for (const Model3dAnimationRef &a : animations) {
        QJsonObject anim{
            {QStringLiteral("name"), a.name},
            {QStringLiteral("durationUs"), static_cast<double>(a.durationUs)},
        };
        if (a.isImported()) {
            anim.insert(QStringLiteral("file"), a.file);
            anim.insert(QStringLiteral("fileAnimation"), a.fileAnimation);
        }
        animsJson.append(anim);
    }
    QJsonObject o{
        {QStringLiteral("path"), path},
        {QStringLiteral("animations"), animsJson},
        {QStringLiteral("aabbMin"),
         QJsonArray{double(aabbMin.x()), double(aabbMin.y()), double(aabbMin.z())}},
        {QStringLiteral("aabbMax"),
         QJsonArray{double(aabbMax.x()), double(aabbMax.y()), double(aabbMax.z())}},
        {QStringLiteral("animation"), animation},
        {QStringLiteral("loop"), vectorLoopToString(loop)},
        {QStringLiteral("startOffsetUs"), static_cast<double>(startOffsetUs)},
    };
    for (const QString &key : model3dKeyframeProperties()) {
        double v = 0.0;
        model3dScalar(*this, key, &v);
        o.insert(key, v);
    }
    for (int n = 0; n < kModelLightCount; ++n) {
        const QString prefix = QStringLiteral("light%1_").arg(n + 1);
        o.insert(prefix + QLatin1String("enabled"), lights[n].enabled);
        o.insert(prefix + QLatin1String("color"), lights[n].color.name());
    }
    QJsonObject keyframesJson;
    for (auto it = keyframes.cbegin(); it != keyframes.cend(); ++it) {
        if (!it->isEmpty())
            keyframesJson.insert(it.key(), keyframesToJson(it.value()));
    }
    if (!keyframesJson.isEmpty())
        o.insert(QStringLiteral("keyframes"), keyframesJson);
    if (!realExtent.isNull())
        o.insert(QStringLiteral("realExtent"),
                 QJsonArray{double(realExtent.x()), double(realExtent.y()), double(realExtent.z())});
    if (!objects.isEmpty()) {
        QJsonArray objectsJson;
        for (const Model3dObject &object : objects)
            objectsJson.append(object.toJson());
        o.insert(QStringLiteral("objects"), objectsJson);
    }
    if (pxPerMetre != kDefaultModelPxPerMetre)
        o.insert(QStringLiteral("pxPerMetre"), pxPerMetre);
    // Dafin: written only when used, so a project without them saves as before.
    if (!pose.isEmpty())
        o.insert(QStringLiteral("pose"), poseToJson(pose));
    if (!poseKeys.isEmpty()) {
        QJsonArray keys;
        for (const Model3dPoseKey &key : poseKeys)
            keys.append(QJsonObject{{QStringLiteral("t"), static_cast<double>(key.timeUs)},
                                    {QStringLiteral("joints"), poseToJson(key.joints)}});
        o.insert(QStringLiteral("poseKeys"), keys);
    }
    if (!autoRig.isEmpty()) {
        QJsonArray joints;
        for (const Model3dRigJoint &joint : autoRig)
            joints.append(QJsonObject{
                {QStringLiteral("name"), joint.name},
                {QStringLiteral("parent"), joint.parent},
                {QStringLiteral("p"), QJsonArray{double(joint.position.x()), double(joint.position.y()),
                                                 double(joint.position.z())}},
            });
        o.insert(QStringLiteral("autoRig"), joints);
    }
    return o;
}

namespace {

QVector3D vec3FromJson(const QJsonValue &v)
{
    const QJsonArray a = v.toArray();
    if (a.size() != 3)
        return {};
    return QVector3D(float(a.at(0).toDouble()), float(a.at(1).toDouble()),
                     float(a.at(2).toDouble()));
}

} // namespace

QJsonObject Model3dObject::toJson() const
{
    QJsonArray animsJson;
    for (const Model3dAnimationRef &a : animations)
        animsJson.append(QJsonObject{{QStringLiteral("name"), a.name},
                                     {QStringLiteral("durationUs"), static_cast<double>(a.durationUs)}});
    QJsonObject o{
        {QStringLiteral("path"), path},
        {QStringLiteral("animations"), animsJson},
        {QStringLiteral("aabbMin"), QJsonArray{double(aabbMin.x()), double(aabbMin.y()), double(aabbMin.z())}},
        {QStringLiteral("aabbMax"), QJsonArray{double(aabbMax.x()), double(aabbMax.y()), double(aabbMax.z())}},
        {QStringLiteral("realExtent"),
         QJsonArray{double(realExtent.x()), double(realExtent.y()), double(realExtent.z())}},
        {QStringLiteral("animation"), animation},
        {QStringLiteral("loop"), vectorLoopToString(loop)},
        {QStringLiteral("startOffsetUs"), static_cast<double>(startOffsetUs)},
        {QStringLiteral("x"), x},
        {QStringLiteral("y"), y},
        {QStringLiteral("z"), z},
        {QStringLiteral("rotationX"), rotationX},
        {QStringLiteral("rotationY"), rotationY},
        {QStringLiteral("rotationZ"), rotationZ},
        {QStringLiteral("scale"), scale},
    };
    if (!name.isEmpty())
        o.insert(QStringLiteral("name"), name);
    if (hidden)
        o.insert(QStringLiteral("hidden"), true);
    return o;
}

Model3dObject Model3dObject::fromJson(const QJsonObject &o)
{
    Model3dObject m;
    m.path = o.value(QStringLiteral("path")).toString();
    m.name = o.value(QStringLiteral("name")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("animations")).toArray()) {
        const QJsonObject a = v.toObject();
        m.animations.append({a.value(QStringLiteral("name")).toString(),
                             static_cast<TimeUs>(a.value(QStringLiteral("durationUs")).toDouble())});
    }
    m.aabbMin = vec3FromJson(o.value(QStringLiteral("aabbMin")));
    m.aabbMax = vec3FromJson(o.value(QStringLiteral("aabbMax")));
    m.realExtent = vec3FromJson(o.value(QStringLiteral("realExtent")));
    m.animation = qBound(0, o.value(QStringLiteral("animation")).toInt(), qMax(0, int(m.animations.size()) - 1));
    m.loop = vectorLoopFromString(o.value(QStringLiteral("loop")).toString());
    m.startOffsetUs = static_cast<TimeUs>(o.value(QStringLiteral("startOffsetUs")).toDouble());
    const auto finite = [&](const char *key, double fallback) {
        const double v = o.value(QLatin1String(key)).toDouble(fallback);
        return std::isfinite(v) ? v : fallback;
    };
    m.x = finite("x", 0.0);
    m.y = finite("y", 0.0);
    m.z = finite("z", 0.0);
    m.rotationX = finite("rotationX", 0.0);
    m.rotationY = finite("rotationY", 0.0);
    m.rotationZ = finite("rotationZ", 0.0);
    m.scale = std::clamp(finite("scale", 1.0), 1e-4, 1e4);
    m.hidden = o.value(QStringLiteral("hidden")).toBool(false);
    return m;
}

Model3dSource Model3dSource::fromJson(const QJsonObject &o)
{
    Model3dSource m;
    if (o.isEmpty())
        return m;
    m.path = o.value(QStringLiteral("path")).toString();
    const QJsonArray animsJson = o.value(QStringLiteral("animations")).toArray();
    for (const QJsonValue &v : animsJson) {
        const QJsonObject a = v.toObject();
        Model3dAnimationRef ref;
        ref.name = a.value(QStringLiteral("name")).toString();
        ref.durationUs = static_cast<TimeUs>(a.value(QStringLiteral("durationUs")).toDouble());
        ref.file = a.value(QStringLiteral("file")).toString();
        ref.fileAnimation = ref.file.isEmpty() ? -1 : std::max(0, a.value(QStringLiteral("fileAnimation")).toInt());
        m.animations.append(ref);
    }
    m.aabbMin = vec3FromJson(o.value(QStringLiteral("aabbMin")));
    m.aabbMax = vec3FromJson(o.value(QStringLiteral("aabbMax")));
    m.animation = o.value(QStringLiteral("animation")).toInt();
    m.loop = vectorLoopFromString(o.value(QStringLiteral("loop")).toString());
    m.startOffsetUs = static_cast<TimeUs>(o.value(QStringLiteral("startOffsetUs")).toDouble());
    m.realExtent = vec3FromJson(o.value(QStringLiteral("realExtent")));
    for (const QJsonValue &v : o.value(QStringLiteral("objects")).toArray()) {
        const Model3dObject object = Model3dObject::fromJson(v.toObject());
        if (!object.path.isEmpty())
            m.objects.append(object);
    }
    m.pxPerMetre = std::clamp(o.value(QStringLiteral("pxPerMetre")).toDouble(kDefaultModelPxPerMetre), 0.01, 1.0e6);
    m.pose = poseFromJson(o.value(QStringLiteral("pose")).toObject());
    for (const QJsonValue &v : o.value(QStringLiteral("poseKeys")).toArray()) {
        const QJsonObject key = v.toObject();
        m.poseKeys.append(Model3dPoseKey{static_cast<TimeUs>(key.value(QStringLiteral("t")).toDouble()),
                                         poseFromJson(key.value(QStringLiteral("joints")).toObject())});
    }
    std::stable_sort(m.poseKeys.begin(), m.poseKeys.end(),
                     [](const Model3dPoseKey &a, const Model3dPoseKey &b) { return a.timeUs < b.timeUs; });
    const QJsonArray rigJson = o.value(QStringLiteral("autoRig")).toArray();
    for (int i = 0; i < rigJson.size(); ++i) {
        const QJsonObject joint = rigJson.at(i).toObject();
        Model3dRigJoint out;
        out.name = joint.value(QStringLiteral("name")).toString();
        const int parent = joint.value(QStringLiteral("parent")).toInt(-1);
        out.parent = parent >= 0 && parent < i ? parent : -1; // parents first, or it is a root
        out.position = vec3FromJson(joint.value(QStringLiteral("p")));
        m.autoRig.append(out);
    }
    for (const QString &key : model3dKeyframeProperties()) {
        if (o.contains(key))
            setModel3dScalar(m, key, o.value(key).toDouble());
    }
    for (int n = 1; n <= kModelLightCount; ++n) {
        for (const char *option : {"enabled", "color"}) {
            const QString key = QStringLiteral("light%1_%2").arg(n).arg(QLatin1String(option));
            if (o.contains(key))
                setModel3dLightOption(m, key, o.value(key).toVariant());
        }
    }
    static const QStringList legacyKeys{QStringLiteral("scale"), QStringLiteral("depth"),
                                        QStringLiteral("rotX"), QStringLiteral("rotY"),
                                        QStringLiteral("rotZ")};
    LegacyPose &legacy = m.legacyPose;
    for (const QString &key : legacyKeys) {
        if (!o.contains(key))
            continue;
        legacy.present = true;
        const double v = o.value(key).toDouble();
        if (key == legacyKeys.at(0))
            legacy.scale = std::max(0.01, v);
        else if (key == legacyKeys.at(1))
            legacy.depth = std::clamp(v, 0.0, 1.0);
        else if (key == legacyKeys.at(2))
            legacy.rotX = v;
        else if (key == legacyKeys.at(3))
            legacy.rotY = v;
        else
            legacy.rotZ = v;
    }
    const QJsonObject keyframesJson = o.value(QStringLiteral("keyframes")).toObject();
    for (auto it = keyframesJson.constBegin(); it != keyframesJson.constEnd(); ++it) {
        if (legacyKeys.contains(it.key())) {
            legacy.present = true;
            legacy.keyframes.insert(it.key(), keyframesFromJson(it.value().toObject()));
        } else {
            m.keyframes.insert(it.key(), keyframesFromJson(it.value().toObject()));
        }
    }
    if (o.contains(QStringLiteral("lightYaw")) && !o.contains(QStringLiteral("light1_enabled"))) {
        // The clip's rect is the box's front face, so the box gives the light frame's aspect.
        const QVector3D extent = m.aabbMax - m.aabbMin;
        const double aspect = extent.x() > 1e-6f && extent.y() > 1e-6f ? double(extent.x()) / extent.y() : 1.0;
        migrateKeyLight(m, o, aspect);
    }
    return m;
}

const QStringList &model3dKeyframeProperties()
{
    static const QStringList keys = [] {
        QStringList out{QStringLiteral("ambient"), QStringLiteral("modelScale"), QStringLiteral("modelScaleZ")};
        for (int n = 1; n <= kModelLightCount; ++n) {
            for (const QString &name : lightScalarNames())
                out.append(QStringLiteral("light%1_%2").arg(n).arg(name));
        }
        return out;
    }();
    return keys;
}

bool model3dScalar(const Model3dSource &source, const QString &key, double *out)
{
    double v = 0.0;
    int index = 0;
    QString name;
    if (key == QLatin1String("ambient")) {
        v = source.ambient;
    } else if (key == QLatin1String("modelScale")) {
        v = source.modelScale;
    } else if (key == QLatin1String("modelScaleZ")) {
        v = source.modelScaleZ;
    } else if (parseLightKey(key, &index, &name)) {
        ModelLight light = source.lights[size_t(index)];
        const double *field = lightScalar(light, name);
        if (!field)
            return false;
        v = *field;
    } else {
        return false;
    }
    if (out)
        *out = v;
    return true;
}

bool setModel3dScalar(Model3dSource &source, const QString &key, double value)
{
    int index = 0;
    QString name;
    if (key == QLatin1String("ambient")) {
        source.ambient = std::clamp(value, 0.0, 1.0);
        return true;
    }
    if (key == QLatin1String("modelScale")) {
        source.modelScale = std::clamp(value, 0.01, 100.0);
        return true;
    }
    if (key == QLatin1String("modelScaleZ")) {
        source.modelScaleZ = std::clamp(value, 0.01, 100.0);
        return true;
    }
    if (!parseLightKey(key, &index, &name))
        return false;
    double *field = lightScalar(source.lights[size_t(index)], name);
    if (!field)
        return false;
    *field = clampLightScalar(name, value);
    return true;
}

bool setModel3dLightOption(Model3dSource &source, const QString &key, const QVariant &value)
{
    int index = 0;
    QString name;
    if (!parseLightKey(key, &index, &name))
        return false;
    ModelLight &light = source.lights[size_t(index)];
    if (name == QLatin1String("enabled")) {
        light.enabled = value.toBool();
        return true;
    }
    if (name == QLatin1String("color")) {
        const QColor c = value.typeId() == QMetaType::QColor ? value.value<QColor>() : QColor(value.toString());
        if (!c.isValid())
            return false;
        light.color = c;
        return true;
    }
    return false;
}

QString model3dKeyframeLabel(const QString &key)
{
    if (key == QLatin1String("ambient"))
        return QCoreApplication::translate("Model3dSource", "Ambient light");
    if (key == QLatin1String("modelScale"))
        return QCoreApplication::translate("Model3dSource", "Model scale");
    if (key == QLatin1String("modelScaleZ"))
        return QCoreApplication::translate("Model3dSource", "Model depth scale");
    int index = 0;
    QString name;
    if (!parseLightKey(key, &index, &name))
        return key;
    QString what;
    if (name == QLatin1String("x"))
        what = QCoreApplication::translate("Model3dSource", "left / right");
    else if (name == QLatin1String("y"))
        what = QCoreApplication::translate("Model3dSource", "up / down");
    else if (name == QLatin1String("z"))
        what = QCoreApplication::translate("Model3dSource", "near / far");
    else if (name == QLatin1String("intensity"))
        what = QCoreApplication::translate("Model3dSource", "brightness");
    else if (name == QLatin1String("radius"))
        what = QCoreApplication::translate("Model3dSource", "reach");
    else if (name == QLatin1String("cone"))
        what = QCoreApplication::translate("Model3dSource", "spot angle");
    else if (name == QLatin1String("aimX"))
        what = QCoreApplication::translate("Model3dSource", "aim left / right");
    else if (name == QLatin1String("aimY"))
        what = QCoreApplication::translate("Model3dSource", "aim up / down");
    else
        return key;
    return QCoreApplication::translate("Model3dSource", "Light %1 %2").arg(index + 1).arg(what);
}

} // namespace drift
