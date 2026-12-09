#include "core/scene/SceneMotion.h"

// Binary64 without FMA contraction or fast-math (spec M4, M6). GCC takes -ffp-contract=off from
// CMakeLists.txt (set on this file only); clang and MSVC also get it from here.
#if defined(__clang__)
#pragma clang fp contract(off)
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#pragma float_control(precise, on)
#endif

#include <QJsonDocument>
#include <QSet>

#include <cmath>
#include <functional>
#include <limits>

namespace drift::scene {

namespace motion {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kIdentityTol = 1e-12;

double radians(double deg)
{
    return deg * (kPi / 180.0); // math.radians
}

using V3 = std::array<double, 3>;
using M3 = std::array<double, 9>;

M3 mul3(const M3 &a, const M3 &b)
{
    M3 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            r[i * 3 + j] = a[i * 3 + 0] * b[0 * 3 + j] + a[i * 3 + 1] * b[1 * 3 + j] + a[i * 3 + 2] * b[2 * 3 + j];
    return r;
}

V3 mulv3(const M3 &a, const V3 &v)
{
    return {a[0] * v[0] + a[1] * v[1] + a[2] * v[2], a[3] * v[0] + a[4] * v[1] + a[5] * v[2],
            a[6] * v[0] + a[7] * v[1] + a[8] * v[2]};
}

Mat4 mul4(const Mat4 &a, const Mat4 &b)
{
    Mat4 r{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            r[i * 4 + j] = a[i * 4 + 0] * b[0 * 4 + j] + a[i * 4 + 1] * b[1 * 4 + j] + a[i * 4 + 2] * b[2 * 4 + j]
                         + a[i * 4 + 3] * b[3 * 4 + j];
    return r;
}

Mat4 identity4()
{
    return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
}

Mat4 translate4(const V3 &v)
{
    Mat4 m = identity4();
    m[3] = v[0];
    m[7] = v[1];
    m[11] = v[2];
    return m;
}

M3 rx(double deg)
{
    const double c = std::cos(radians(deg)), s = std::sin(radians(deg));
    return {1, 0, 0, 0, c, -s, 0, s, c};
}

M3 ry(double deg)
{
    const double c = std::cos(radians(deg)), s = std::sin(radians(deg));
    return {c, 0, s, 0, 1, 0, -s, 0, c};
}

M3 rz(double deg)
{
    const double c = std::cos(radians(deg)), s = std::sin(radians(deg));
    return {c, -s, 0, s, c, 0, 0, 0, 1};
}

double dot3(const V3 &a, const V3 &b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

V3 cross3(const V3 &a, const V3 &b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

struct Bad
{
    QString message;
};

[[noreturn]] void bad(const QString &m)
{
    throw Bad{m};
}

Vec valueOf(const QJsonValue &v, const QString &where, bool *scalar)
{
    if (v.isDouble()) {
        *scalar = true;
        return {v.toDouble()};
    }
    if (v.isArray()) {
        Vec out;
        for (const QJsonValue &x : v.toArray()) {
            if (!x.isDouble())
                bad(QStringLiteral("%1: expected numbers, got %2")
                        .arg(where, QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact))));
            out << x.toDouble();
        }
        *scalar = false;
        return out;
    }
    bad(QStringLiteral("%1: expected a number, an array or {\"keys\": [...]}").arg(where));
}

Track trackOf(const QJsonValue &v, const QString &where)
{
    Track tr;
    if (v.isObject() && v.toObject().contains(QStringLiteral("keys"))) {
        const QJsonValue keys = v.toObject().value(QStringLiteral("keys"));
        if (!keys.isArray() || keys.toArray().isEmpty())
            bad(QStringLiteral("%1: \"keys\" must be a non-empty list").arg(where));
        double last = -std::numeric_limits<double>::infinity();
        bool first = true;
        for (const QJsonValue &kv : keys.toArray()) {
            const QJsonObject k = kv.toObject();
            if (!k.contains(QStringLiteral("t")) || !k.contains(QStringLiteral("v")))
                bad(QStringLiteral("%1: every key needs \"t\" and \"v\"").arg(where));
            Key key;
            key.t = k.value(QStringLiteral("t")).toDouble();
            if (!(key.t > last))
                bad(QStringLiteral("%1: key times must increase strictly").arg(where));
            last = key.t;
            bool scalar = true;
            key.v = valueOf(k.value(QStringLiteral("v")), where, &scalar);
            if (first)
                tr.scalar = scalar;
            else if (scalar != tr.scalar)
                bad(QStringLiteral("%1: keys mix numbers and arrays").arg(where));
            first = false;
            QString err;
            if (!easeFromJson(k.value(QStringLiteral("ease")), &key.ease, &err))
                bad(QStringLiteral("%1: %2").arg(where, err));
            tr.keys << key;
        }
        return tr;
    }
    bool scalar = true;
    tr.constant = valueOf(v, where, &scalar);
    tr.scalar = scalar;
    return tr;
}

// The track at `key` of `obj` (or `fallback` when absent), with its shape checked.
Track field(const QJsonObject &obj, const char *key, const Track &fallback, const QString &where, int minLen,
            int maxLen, bool allowScalar, bool allowArray)
{
    if (!obj.contains(QLatin1String(key)))
        return fallback;
    Track tr = trackOf(obj.value(QLatin1String(key)), where);
    const auto check = [&](const Vec &v) {
        if (tr.scalar && !allowScalar)
            bad(QStringLiteral("expected [x, y] or [x, y, z], got %1 (%2)").arg(v.value(0)).arg(where));
        if (!tr.scalar && !allowArray)
            bad(QStringLiteral("%1: expected a number").arg(where));
        if (!tr.scalar && (v.size() < minLen || v.size() > maxLen))
            bad(QStringLiteral("%1: expected %2 to %3 numbers").arg(where).arg(minLen).arg(maxLen));
    };
    if (tr.isKeyed())
        for (const Key &k : std::as_const(tr.keys))
            check(k.v);
    else
        check(tr.constant);
    return tr;
}

QList<double> keyTimes(const Track &t)
{
    QList<double> out;
    for (const Key &k : t.keys)
        out << k.t;
    return out;
}

bool truthy(const QJsonValue &v)
{
    if (v.isBool())
        return v.toBool();
    if (v.isDouble())
        return v.toDouble() != 0.0;
    if (v.isObject())
        return !v.toObject().isEmpty();
    if (v.isArray())
        return !v.toArray().isEmpty();
    if (v.isString())
        return !v.toString().isEmpty();
    return false;
}

} // namespace

// ---- Track --------------------------------------------------------------------------------------

bool Track::moves() const
{
    for (int i = 1; i < keys.size(); ++i)
        if (keys.at(i).v != keys.at(0).v)
            return true;
    return false;
}

Vec Track::at(double t) const
{
    if (keys.isEmpty())
        return constant;
    if (t <= keys.first().t)
        return keys.first().v;
    for (int i = 0; i + 1 < keys.size(); ++i) {
        const Key &a = keys.at(i), &b = keys.at(i + 1);
        if (t < b.t) {
            const double e = a.ease((t - a.t) / (b.t - a.t));
            const int n = int(qMin(a.v.size(), b.v.size()));
            Vec out(n);
            for (int c = 0; c < n; ++c)
                out[c] = a.v.at(c) + (b.v.at(c) - a.v.at(c)) * e;
            return out;
        }
    }
    return keys.last().v;
}

std::array<double, 3> Track::vec3(double t, double z) const
{
    const Vec v = at(t);
    if (v.size() == 2)
        return {v[0], v[1], z};
    if (v.size() >= 3)
        return {v[0], v[1], v[2]};
    return {v.value(0), v.value(0), z};
}

bool Shake::active() const
{
    for (int c = 0; c < 3; ++c)
        if (positionAmp[c] != 0.0 || rotationAmpDeg[c] != 0.0)
            return true;
    return false;
}

// ---- noise --------------------------------------------------------------------------------------

double hash01(quint32 seed, int channel, qint64 k)
{
    quint32 x = seed ^ (quint32(channel + 1) * 0x9E3779B9u) ^ (quint32(quint64(k)) * 0x85EBCA6Bu);
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return double(x) / 4294967295.0;
}

double noise(double tSeconds, double rateHz, quint32 seed, int channel)
{
    const double q = tSeconds * rateHz;
    const double kf = std::floor(q);
    const qint64 k = qint64(kf);
    const double u = q - kf;
    const double s = u * u * (3.0 - 2.0 * u);
    return 2.0 * (hash01(seed, channel, k) * (1.0 - s) + hash01(seed, channel, k + 1) * s) - 1.0;
}

// ---- loading --------------------------------------------------------------------------------------

bool hasMotionKeys(const QJsonObject &actor)
{
    for (const char *k : {"transform", "parent", "parentTimeOffsetFrames", "depthPx", "motionBlur", "masks", "matte"})
        if (actor.contains(QLatin1String(k)))
            return true;
    return false;
}

std::optional<Track> parseTrack(const QJsonValue &v, const QString &where, QString *error)
{
    try {
        return trackOf(v, where);
    } catch (const Bad &b) {
        if (error)
            *error = b.message;
        return std::nullopt;
    }
}

// ---- masks and mattes (spec M7; mirror of scene_masks.check_mask / check_matte) -----------------------

namespace {

// A path outline as one flat track [x0, y0, x1, y1, ...]; every key must have the same point count.
Track pointsTrack(const QJsonValue &v, const QString &where)
{
    const auto flat = [&](const QJsonValue &arr) {
        const QJsonArray a = arr.toArray();
        if (!arr.isArray() || a.size() < 3 || a.size() > maskkernel::kMaxPoints)
            bad(QStringLiteral("%1: 3 to %2 points are needed").arg(where).arg(maskkernel::kMaxPoints));
        Vec out;
        for (const QJsonValue &p : a) {
            const QJsonArray q = p.toArray();
            if (!p.isArray() || q.size() != 2 || !q.at(0).isDouble() || !q.at(1).isDouble())
                bad(QStringLiteral("%1: must be 2 numbers").arg(where));
            out << q.at(0).toDouble() << q.at(1).toDouble();
        }
        return out;
    };
    Track tr;
    tr.scalar = false;
    if (v.isObject() && v.toObject().contains(QStringLiteral("keys"))) {
        const QJsonArray keys = v.toObject().value(QStringLiteral("keys")).toArray();
        if (keys.isEmpty())
            bad(QStringLiteral("%1: \"keys\" must be a non-empty list").arg(where));
        double last = -std::numeric_limits<double>::infinity();
        for (const QJsonValue &kv : keys) {
            const QJsonObject k = kv.toObject();
            if (!k.contains(QStringLiteral("t")) || !k.contains(QStringLiteral("v")))
                bad(QStringLiteral("%1: every key needs \"t\" and \"v\"").arg(where));
            Key key;
            key.t = k.value(QStringLiteral("t")).toDouble();
            if (!(key.t > last))
                bad(QStringLiteral("%1: key times must increase strictly").arg(where));
            last = key.t;
            key.v = flat(k.value(QStringLiteral("v")));
            if (!tr.keys.isEmpty() && tr.keys.first().v.size() != key.v.size())
                bad(QStringLiteral("%1: every key needs the same number of points").arg(where));
            QString err;
            if (!easeFromJson(k.value(QStringLiteral("ease")), &key.ease, &err))
                bad(QStringLiteral("%1: %2").arg(where, err));
            tr.keys << key;
        }
        return tr;
    }
    tr.constant = flat(v);
    return tr;
}

void checkRange(const Track &t, const QString &where, double lo, double hi)
{
    const auto one = [&](const Vec &v) {
        if (v.isEmpty() || v.first() < lo || v.first() > hi)
            bad(QStringLiteral("%1: must be in [%2, %3]").arg(where).arg(lo).arg(hi));
    };
    if (t.isKeyed())
        for (const Key &k : t.keys)
            one(k.v);
    else
        one(t.constant);
}

QList<MaskDef> parseMasks(const QJsonObject &j, const QString &actorId)
{
    QList<MaskDef> out;
    if (!j.contains(QStringLiteral("masks")))
        return out;
    const QJsonValue mv = j.value(QStringLiteral("masks"));
    if (!mv.isArray() || mv.toArray().size() > maskkernel::kMaxMasks)
        bad(QStringLiteral("%1.masks: a list of at most %2 masks").arg(actorId).arg(maskkernel::kMaxMasks));
    static const QSet<QString> known{QStringLiteral("id"),     QStringLiteral("shape"),      QStringLiteral("mode"),
                                     QStringLiteral("box"),    QStringLiteral("center"),     QStringLiteral("radii"),
                                     QStringLiteral("rotationDeg"), QStringLiteral("points"), QStringLiteral("feather"),
                                     QStringLiteral("expansion"),   QStringLiteral("opacity"), QStringLiteral("invert"),
                                     QStringLiteral("enabled")};
    QSet<QString> ids;
    int i = 0;
    for (const QJsonValue &v : mv.toArray()) {
        const QString where = QStringLiteral("%1.masks[%2]").arg(actorId).arg(i++);
        if (!v.isObject())
            bad(QStringLiteral("%1: a mask is an object").arg(where));
        const QJsonObject m = v.toObject();
        QStringList extra;
        for (const QString &k : m.keys())
            if (!known.contains(k))
                extra << k;
        if (!extra.isEmpty()) {
            extra.sort();
            bad(QStringLiteral("%1: unknown mask key '%2'").arg(where, extra.first()));
        }
        MaskDef d;
        d.id = m.value(QStringLiteral("id")).toString();
        if (!m.value(QStringLiteral("id")).isString() || d.id.isEmpty())
            bad(QStringLiteral("%1: a mask needs a non-empty \"id\"").arg(where));
        const QString shape = m.value(QStringLiteral("shape")).toString();
        if (shape == QLatin1String("rect"))
            d.shape = maskkernel::Shape::Rect;
        else if (shape == QLatin1String("ellipse"))
            d.shape = maskkernel::Shape::Ellipse;
        else if (shape == QLatin1String("path"))
            d.shape = maskkernel::Shape::Path;
        else
            bad(QStringLiteral("%1: shape must be one of rect, ellipse, path").arg(where));
        const QString mode = m.value(QStringLiteral("mode")).toString(QStringLiteral("add"));
        if (mode == QLatin1String("add"))
            d.mode = maskkernel::Mode::Add;
        else if (mode == QLatin1String("subtract"))
            d.mode = maskkernel::Mode::Subtract;
        else if (mode == QLatin1String("intersect"))
            d.mode = maskkernel::Mode::Intersect;
        else
            bad(QStringLiteral("%1: mode must be one of add, subtract, intersect").arg(where));
        for (const char *k : {"invert", "enabled"})
            if (m.contains(QLatin1String(k)) && !m.value(QLatin1String(k)).isBool())
                bad(QStringLiteral("%1.%2: must be true or false").arg(where, QLatin1String(k)));
        d.invert = m.value(QStringLiteral("invert")).toBool(false);
        d.enabled = m.value(QStringLiteral("enabled")).toBool(true);
        const auto w = [&](const char *k) { return QStringLiteral("%1.%2").arg(where, QLatin1String(k)); };
        d.feather = field(m, "feather", d.feather, w("feather"), 1, 1, true, false);
        d.expansion = field(m, "expansion", d.expansion, w("expansion"), 1, 1, true, false);
        d.opacity = field(m, "opacity", d.opacity, w("opacity"), 1, 1, true, false);
        checkRange(d.feather, w("feather"), 0.0, maskkernel::kMaxFeather);
        checkRange(d.expansion, w("expansion"), -maskkernel::kMaxExpansion, maskkernel::kMaxExpansion);
        checkRange(d.opacity, w("opacity"), 0.0, 1.0);
        const char *need[3] = {nullptr, nullptr, nullptr};
        if (d.shape == maskkernel::Shape::Rect)
            need[0] = "box";
        else if (d.shape == maskkernel::Shape::Ellipse) {
            need[0] = "center";
            need[1] = "radii";
        } else
            need[0] = "points";
        for (const char *k : {"box", "center", "radii", "points"}) {
            bool wanted = false;
            for (const char *n : need)
                wanted = wanted || (n && qstrcmp(n, k) == 0);
            if (m.contains(QLatin1String(k)) && !wanted)
                bad(QStringLiteral("%1: a %2 mask has no \"%3\"").arg(where, shape, QLatin1String(k)));
        }
        for (const char *n : need)
            if (n && !m.contains(QLatin1String(n)))
                bad(QStringLiteral("%1: a %2 mask needs \"%3\"").arg(where, shape, QLatin1String(n)));
        if (d.shape == maskkernel::Shape::Path && m.contains(QStringLiteral("rotationDeg")))
            bad(QStringLiteral("%1: a path mask has no \"rotationDeg\"; move its points").arg(where));
        if (d.shape != maskkernel::Shape::Path)
            d.rotationDeg = field(m, "rotationDeg", d.rotationDeg, w("rotationDeg"), 1, 1, true, false);
        const auto each = [&](const Track &t, const std::function<void(const Vec &)> &f) {
            if (t.isKeyed())
                for (const Key &k : t.keys)
                    f(k.v);
            else
                f(t.constant);
        };
        if (d.shape == maskkernel::Shape::Rect) {
            d.box = field(m, "box", {}, w("box"), 4, 4, false, true);
            each(d.box, [&](const Vec &v) {
                if (v.size() != 4)
                    bad(QStringLiteral("%1: must be 4 numbers").arg(w("box")));
                if (!(v[2] > v[0] && v[3] > v[1]))
                    bad(QStringLiteral("%1: x1 > x0 and y1 > y0 are needed").arg(w("box")));
            });
        } else if (d.shape == maskkernel::Shape::Ellipse) {
            d.center = field(m, "center", {}, w("center"), 2, 2, false, true);
            d.radii = field(m, "radii", {}, w("radii"), 2, 2, false, true);
            each(d.center, [&](const Vec &v) {
                if (v.size() != 2)
                    bad(QStringLiteral("%1: must be 2 numbers").arg(w("center")));
            });
            each(d.radii, [&](const Vec &v) {
                if (v.size() != 2)
                    bad(QStringLiteral("%1: must be 2 numbers").arg(w("radii")));
                if (!(v[0] > 0 && v[1] > 0))
                    bad(QStringLiteral("%1: both radii must be above 0").arg(w("radii")));
            });
        } else {
            d.points = pointsTrack(m.value(QStringLiteral("points")), w("points"));
        }
        if (ids.contains(d.id))
            bad(QStringLiteral("%1: duplicate mask id '%2'").arg(where, d.id));
        ids.insert(d.id);
        out << d;
    }
    if (!out.isEmpty() && out.first().mode != maskkernel::Mode::Add)
        bad(QStringLiteral("%1.masks[0]: the first mask must be \"add\"").arg(actorId));
    return out;
}

std::optional<MatteDef> parseMatte(const QJsonObject &j, const QString &actorId)
{
    if (!j.contains(QStringLiteral("matte")))
        return std::nullopt;
    const QString where = QStringLiteral("%1.matte").arg(actorId);
    if (!j.value(QStringLiteral("matte")).isObject())
        bad(QStringLiteral("%1: a matte is an object").arg(where));
    const QJsonObject m = j.value(QStringLiteral("matte")).toObject();
    static const QSet<QString> known{QStringLiteral("source"), QStringLiteral("mode"), QStringLiteral("invert"),
                                     QStringLiteral("hideSource"), QStringLiteral("enabled")};
    QStringList extra;
    for (const QString &k : m.keys())
        if (!known.contains(k))
            extra << k;
    if (!extra.isEmpty()) {
        extra.sort();
        bad(QStringLiteral("%1: unknown matte key '%2'").arg(where, extra.first()));
    }
    MatteDef d;
    d.source = m.value(QStringLiteral("source")).toString();
    const QString mode = m.value(QStringLiteral("mode")).toString(QStringLiteral("alpha"));
    if (mode == QLatin1String("alpha"))
        d.mode = maskkernel::MatteMode::Alpha;
    else if (mode == QLatin1String("luma"))
        d.mode = maskkernel::MatteMode::Luma;
    else
        bad(QStringLiteral("%1: mode must be one of alpha, luma").arg(where));
    for (const char *k : {"invert", "hideSource", "enabled"})
        if (m.contains(QLatin1String(k)) && !m.value(QLatin1String(k)).isBool())
            bad(QStringLiteral("%1.%2: must be true or false").arg(where, QLatin1String(k)));
    d.invert = m.value(QStringLiteral("invert")).toBool(false);
    d.hideSource = m.value(QStringLiteral("hideSource")).toBool(true);
    d.enabled = m.value(QStringLiteral("enabled")).toBool(true);
    return d;
}

} // namespace

maskkernel::Mask maskAt(const MaskDef &d, double t)
{
    maskkernel::Mask m;
    m.shape = d.shape;
    m.mode = d.mode;
    m.invert = d.invert;
    m.feather = d.feather.num(t);
    m.expansion = d.expansion.num(t);
    m.opacity = d.opacity.num(t);
    if (d.shape == maskkernel::Shape::Rect) {
        const Vec v = d.box.at(t);
        for (int i = 0; i < 4; ++i)
            m.box[size_t(i)] = v.value(i);
        m.rotationDeg = d.rotationDeg.num(t);
    } else if (d.shape == maskkernel::Shape::Ellipse) {
        const Vec c = d.center.at(t), r = d.radii.at(t);
        m.center = {c.value(0), c.value(1)};
        m.radii = {r.value(0), r.value(1)};
        m.rotationDeg = d.rotationDeg.num(t);
    } else {
        const Vec p = d.points.at(t);
        for (int i = 0; i + 1 < p.size(); i += 2)
            m.points.push_back({p[i], p[i + 1]});
    }
    return m;
}

QList<double> maskKeyTimes(const Node &n)
{
    QList<double> out;
    for (const MaskDef &m : n.masks)
        for (const Track *t : {&m.box, &m.center, &m.radii, &m.points, &m.rotationDeg, &m.feather, &m.expansion, &m.opacity})
            out << keyTimes(*t);
    return out;
}

bool isCutRoot(const MotionRig &rig, const QString &id)
{
    const auto self = rig.nodes.constFind(id);
    if (self != rig.nodes.constEnd() && (!self->masks.isEmpty() || self->matte))
        return true;
    for (const Node &n : rig.nodes)
        if (n.matte && n.matte->enabled && n.matte->source == id)
            return true;
    return false;
}

bool isHiddenMatteSource(const MotionRig &rig, const QString &id)
{
    for (const Node &n : rig.nodes)
        if (n.matte && n.matte->enabled && n.matte->hideSource && n.matte->source == id)
            return true;
    return false;
}

bool buildRig(Scene &sc, const QHash<QString, QJsonObject> &actorJson, QString *error)
{
    try {
        const QJsonValue version = sc.raw.value(QStringLiteral("version"));
        bool uses = truthy(sc.raw.value(QStringLiteral("motionBlur")));
        for (const Actor &a : std::as_const(sc.actors))
            if (a.type == QLatin1String("camera") || a.type == QLatin1String("null")
                || hasMotionKeys(actorJson.value(a.id)))
                uses = true;
        if (version.toInt() == 1 && uses)
            bad(QStringLiteral("camera, null, transform, parent, depthPx, motionBlur, masks and matte need \"version\": 2"));
        sc.motion.reset();
        if (!uses)
            return true;
        if (sc.profile != Profile::Sprite2x) {
            static const char *names[] = {"sprite2x", "mask1x", "pil1x", "cov1x", "fx1x", "gold1x", "draft1x"};
            bad(QStringLiteral("the v2 motion layer is only defined for the sprite2x profile, not %1")
                    .arg(QLatin1String(names[int(sc.profile)])));
        }
        auto rig = std::make_shared<MotionRig>();
        rig->designFps = sc.fps;
        int cameras = 0;
        for (const Actor &a : std::as_const(sc.actors))
            if (a.type == QLatin1String("camera"))
                ++cameras;
        if (cameras > 1)
            bad(QStringLiteral("v2 allows at most one camera per scene"));

        for (const Actor &a : std::as_const(sc.actors)) {
            const QJsonObject j = actorJson.value(a.id);
            const bool top = a.parent.isEmpty();
            const bool isMotionType = a.type == QLatin1String("camera") || a.type == QLatin1String("null");
            if (!top && hasMotionKeys(j))
                bad(QStringLiteral("%1: transform/parent/depthPx/motionBlur/masks/matte belong on top-level actors only "
                                   "(children of a group follow their group)")
                        .arg(a.id));
            if (isMotionType) {
                if (!top)
                    bad(QStringLiteral("%1: a %2 cannot sit inside a group").arg(a.id, a.type));
                if (j.contains(QStringLiteral("in")) || j.contains(QStringLiteral("out")))
                    bad(QStringLiteral("%1: a %2 has no in/out; animate it with keys").arg(a.id, a.type));
            }
            if (!top)
                continue;
            if (a.type == QLatin1String("camera")) {
                if (j.contains(QStringLiteral("masks")) || j.contains(QStringLiteral("matte")))
                    bad(QStringLiteral("%1: a camera draws nothing; masks and mattes need a drawing actor").arg(a.id));
                if (j.contains(QStringLiteral("parent")))
                    bad(QStringLiteral("%1: the camera cannot have a parent in v2").arg(a.id));
                Camera cam;
                cam.id = a.id;
                const auto w = [&](const char *k) { return QStringLiteral("%1.%2").arg(a.id, QLatin1String(k)); };
                cam.position = field(j, "position", cam.position, w("position"), 2, 3, false, true);
                cam.anchorWorld = field(j, "anchorWorld", cam.anchorWorld, w("anchorWorld"), 2, 3, false, true);
                cam.rotationDeg = field(j, "rotationDeg", cam.rotationDeg, w("rotationDeg"), 2, 3, false, true);
                cam.focalLengthPx = field(j, "focalLengthPx", cam.focalLengthPx, w("focalLengthPx"), 1, 1, true, false);
                cam.zoom = field(j, "zoom", cam.zoom, w("zoom"), 1, 1, true, false);
                cam.principalPointPx = field(j, "principalPointPx", cam.principalPointPx, w("principalPointPx"), 2, 2, false, true);
                cam.nearPlanePx = field(j, "nearPlanePx", cam.nearPlanePx, w("nearPlanePx"), 1, 1, true, false);
                cam.nearFadePx = field(j, "nearFadePx", cam.nearFadePx, w("nearFadePx"), 1, 1, true, false);
                const QJsonObject sh = j.value(QStringLiteral("shake")).toObject();
                if (sh.contains(QStringLiteral("seed"))) {
                    const double s = sh.value(QStringLiteral("seed")).toDouble();
                    if (s != std::floor(s))
                        bad(QStringLiteral("%1: shake.seed must be an integer").arg(a.id));
                    cam.shake.seed = quint32(quint64(qint64(s))); // int(seed) & 0xFFFFFFFF
                }
                cam.shake.rateHz = sh.value(QStringLiteral("rateHz")).toDouble(7.0);
                for (const char *k : {"positionAmp", "rotationAmpDeg"}) {
                    if (!sh.contains(QLatin1String(k)))
                        continue;
                    const QJsonArray arr = sh.value(QLatin1String(k)).toArray();
                    if (arr.size() != 3)
                        bad(QStringLiteral("%1: shake.%2 must be [x, y, z]").arg(a.id, QLatin1String(k)));
                    double *dst = qstrcmp(k, "positionAmp") == 0 ? cam.shake.positionAmp : cam.shake.rotationAmpDeg;
                    for (int c = 0; c < 3; ++c)
                        dst[c] = arr.at(c).toDouble();
                }
                const QJsonValue active = j.value(QStringLiteral("active"));
                if (!active.isUndefined() && !(active.isBool() && active.toBool()))
                    bad(QStringLiteral("%1: the scene camera must be active (v2 has exactly one camera or none)").arg(a.id));
                QList<double> times{0.0};
                for (const Track *t : {&cam.position, &cam.anchorWorld, &cam.rotationDeg, &cam.focalLengthPx, &cam.zoom,
                                       &cam.principalPointPx, &cam.nearPlanePx, &cam.nearFadePx})
                    times << keyTimes(*t);
                for (double t : std::as_const(times)) {
                    QString err;
                    if (!cameraAt(cam, t, std::nullopt, &err))
                        bad(err);
                }
                rig->camera = cam;
                continue;
            }
            Node n;
            n.id = a.id;
            n.type = a.type;
            if (j.contains(QStringLiteral("transform"))) {
                n.hasTransform = true;
                const QJsonObject tr = j.value(QStringLiteral("transform")).toObject();
                const auto w = [&](const char *k) { return QStringLiteral("%1.transform.%2").arg(a.id, QLatin1String(k)); };
                n.transform.anchor = field(tr, "anchor", n.transform.anchor, w("anchor"), 2, 3, false, true);
                if (tr.contains(QStringLiteral("position"))) {
                    n.transform.hasPosition = true;
                    n.transform.position = field(tr, "position", {}, w("position"), 2, 3, false, true);
                }
                if (tr.contains(QStringLiteral("rotationDeg"))) {
                    const Track r = trackOf(tr.value(QStringLiteral("rotationDeg")), w("rotationDeg"));
                    if (!r.scalar)
                        bad(QStringLiteral("%1: v2 actors rotate only around Z; rotationDeg is one number").arg(a.id));
                    n.transform.rotationDeg = r;
                }
                n.transform.scale = field(tr, "scale", n.transform.scale, w("scale"), 2, 3, true, true);
                n.transform.opacity = field(tr, "opacity", n.transform.opacity, w("opacity"), 1, 1, true, false);
            }
            n.depthPx = field(j, "depthPx", n.depthPx, QStringLiteral("%1.depthPx").arg(a.id), 1, 1, true, false);
            n.parent = j.value(QStringLiteral("parent")).toString();
            n.parentTimeOffsetFrames = j.value(QStringLiteral("parentTimeOffsetFrames")).toDouble(0.0);
            n.motionBlur = !(j.value(QStringLiteral("motionBlur")).isBool() && !j.value(QStringLiteral("motionBlur")).toBool());
            if (isMotionType && (j.contains(QStringLiteral("masks")) || j.contains(QStringLiteral("matte"))))
                bad(QStringLiteral("%1: a %2 draws nothing; masks and mattes need a drawing actor").arg(a.id, a.type));
            n.masks = parseMasks(j, a.id);
            n.matte = parseMatte(j, a.id);
            rig->nodes.insert(n.id, n);
            if (a.type == QLatin1String("null"))
                rig->nullIds << a.id;
        }
        // Parents (the camera and group children cannot be parents; missing ids are errors), then cycles.
        for (auto it = rig->nodes.cbegin(); it != rig->nodes.cend(); ++it) {
            const QString &p = it->parent;
            if (p.isEmpty())
                continue;
            const Actor *tgt = sc.actor(p);
            if (!tgt)
                bad(QStringLiteral("%1: parent '%2' does not exist").arg(it->id, p));
            if (tgt->type == QLatin1String("camera"))
                bad(QStringLiteral("%1: the camera cannot be a parent").arg(it->id));
            if (!tgt->parent.isEmpty())
                bad(QStringLiteral("%1: parent '%2' sits inside a group; parent to the group instead").arg(it->id, p));
        }
        for (const Actor &a : std::as_const(sc.actors)) {
            const auto it = rig->nodes.constFind(a.id);
            if (it == rig->nodes.constEnd() || !it->matte)
                continue;
            const QString &src = it->matte->source;
            const QString where = QStringLiteral("%1.matte").arg(a.id);
            const Actor *tgt = sc.actor(src);
            if (src.isEmpty() || !tgt)
                bad(QStringLiteral("%1: source '%2' does not exist").arg(where, src));
            if (src == a.id)
                bad(QStringLiteral("%1: an actor cannot be its own matte").arg(where));
            if (tgt->type == QLatin1String("camera") || tgt->type == QLatin1String("null"))
                bad(QStringLiteral("%1: a %2 draws nothing and cannot be a matte").arg(where, tgt->type));
            if (!tgt->parent.isEmpty())
                bad(QStringLiteral("%1: source '%2' sits inside a group; use the group as the matte").arg(where, src));
        }
        for (const Actor &a : std::as_const(sc.actors)) { // matte cycles
            QStringList seen;
            QString cur = a.id;
            while (rig->nodes.contains(cur) && rig->nodes.value(cur).matte) {
                if (seen.contains(cur))
                    bad(QStringLiteral("%1: matte cycle (%2): each layer would be cut by the next, so use a different matte layer")
                            .arg(a.id, (seen + QStringList{cur}).join(QStringLiteral(" -> "))));
                seen << cur;
                cur = rig->nodes.value(cur).matte->source;
            }
        }
        for (const Actor &a : std::as_const(sc.actors)) {
            if (!rig->nodes.contains(a.id))
                continue;
            QSet<QString> seen;
            QString cur = a.id;
            while (!rig->nodes.value(cur).parent.isEmpty()) {
                if (seen.contains(cur))
                    bad(QStringLiteral("%1: parent cycle").arg(a.id));
                seen.insert(cur);
                cur = rig->nodes.value(cur).parent;
            }
        }
        const QJsonValue mb = sc.raw.value(QStringLiteral("motionBlur"));
        if (truthy(mb)) {
            if (!mb.isObject())
                bad(QStringLiteral("motionBlur must be an object"));
            const QJsonObject b = mb.toObject();
            rig->blur.enabled = b.value(QStringLiteral("enabled")).toBool(false);
            rig->blur.shutterAngleDeg = b.value(QStringLiteral("shutterAngleDeg")).toDouble(180.0);
            rig->blur.shutterPhaseDeg = b.value(QStringLiteral("shutterPhaseDeg")).toDouble(0.0);
            const double samples = b.value(QStringLiteral("samples")).toDouble(8.0);
            if (!(rig->blur.shutterAngleDeg >= 0.0 && rig->blur.shutterAngleDeg <= 360.0))
                bad(QStringLiteral("motionBlur.shutterAngleDeg must be in [0, 360]"));
            if (!(rig->blur.shutterPhaseDeg >= -180.0 && rig->blur.shutterPhaseDeg <= 180.0))
                bad(QStringLiteral("motionBlur.shutterPhaseDeg must be in [-180, 180]"));
            if (samples != std::floor(samples) || samples < 1.0 || samples > 64.0)
                bad(QStringLiteral("motionBlur.samples must be an integer 1..64"));
            rig->blur.samples = int(samples);
        }
        sc.motion = std::move(rig);
        return true;
    } catch (const Bad &b) {
        if (error)
            *error = b.message;
        return false;
    }
}

// ---- transforms ---------------------------------------------------------------------------------

Mat4 localMatrix(const Node &n, double t)
{
    const Transform &tr = n.transform;
    const V3 anchor = tr.anchor.vec3(t);
    const V3 position = tr.hasPosition ? tr.position.vec3(t) : anchor;
    const double rot = tr.rotationDeg.num(t);
    V3 s;
    if (tr.scale.scalar) {
        const double v = tr.scale.num(t);
        s = {v, v, 1.0};
    } else {
        s = tr.scale.vec3(t, 1.0);
    }
    Mat4 r4 = identity4();
    const M3 r = rz(rot);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            r4[i * 4 + j] = r[i * 3 + j];
    Mat4 sc = identity4();
    sc[0] = s[0];
    sc[5] = s[1];
    sc[10] = s[2];
    return mul4(mul4(mul4(translate4(position), r4), sc), translate4({-anchor[0], -anchor[1], -anchor[2]}));
}

double localOpacity(const Node &n, double t)
{
    return n.transform.opacity.num(t);
}

World world(const MotionRig &rig, const QString &id, double t)
{
    const auto it = rig.nodes.constFind(id);
    if (it == rig.nodes.constEnd())
        return {identity4(), 1.0};
    Mat4 m = localMatrix(*it, t);
    double op = localOpacity(*it, t);
    const Node *cur = &*it;
    double tc = t;
    while (!cur->parent.isEmpty()) {
        tc = tc + cur->parentTimeOffsetFrames / rig.designFps;
        const auto p = rig.nodes.constFind(cur->parent);
        if (p == rig.nodes.constEnd())
            break;
        cur = &*p;
        m = mul4(localMatrix(*cur, tc), m);
        op *= localOpacity(*cur, tc);
    }
    return {m, qBound(0.0, op, 1.0)};
}

std::optional<CameraState> cameraAt(const Camera &cam, double t, std::optional<double> tShake, QString *error)
{
    const V3 pos = cam.position.vec3(t);
    const V3 aim = cam.anchorWorld.vec3(t);
    const V3 rot = cam.rotationDeg.vec3(t);
    const double pitch = rot[0], yaw = rot[1], roll = rot[2];
    const double f = cam.focalLengthPx.num(t), zoom = cam.zoom.num(t);
    if (!(f > 0.0) || !(zoom > 0.0)) {
        if (error)
            *error = QStringLiteral("%1: focalLengthPx and zoom must be > 0").arg(cam.id);
        return std::nullopt;
    }
    const V3 d{aim[0] - pos[0], aim[1] - pos[1], aim[2] - pos[2]};
    const double n = std::sqrt(dot3(d, d));
    if (n < 1e-9) {
        if (error)
            *error = QStringLiteral("%1: position and anchorWorld coincide").arg(cam.id);
        return std::nullopt;
    }
    const V3 F{d[0] / n, d[1] / n, d[2] / n};
    V3 up{0.0, 1.0, 0.0};
    if (std::abs(std::abs(dot3(F, up)) - 1.0) < 1e-12)
        up = {0.0, 0.0, 1.0};
    V3 R = cross3(up, F);
    const double rn = std::sqrt(dot3(R, R));
    R = {R[0] / rn, R[1] / rn, R[2] / rn};
    const V3 D = cross3(F, R);
    const M3 rlook{R[0], D[0], F[0], R[1], D[1], F[1], R[2], D[2], F[2]};
    const M3 rcam = mul3(mul3(mul3(rlook, rz(roll)), ry(yaw)), rx(pitch));
    CameraState st;
    st.center = pos;
    st.rot = rcam;
    if (tShake && cam.shake.active()) {
        const Shake &sh = cam.shake;
        V3 sp;
        double sr[3];
        for (int c = 0; c < 3; ++c)
            sp[c] = sh.positionAmp[c] * noise(*tShake, sh.rateHz, sh.seed, c);
        for (int c = 0; c < 3; ++c)
            sr[c] = sh.rotationAmpDeg[c] * noise(*tShake, sh.rateHz, sh.seed, 3 + c);
        const V3 off = mulv3(rcam, sp);
        st.center = {pos[0] + off[0], pos[1] + off[1], pos[2] + off[2]};
        st.rot = mul3(mul3(mul3(rcam, rz(sr[2])), ry(sr[1])), rx(sr[0]));
    }
    st.focalZoom = f * zoom;
    const Vec pp = cam.principalPointPx.at(t);
    st.principal[0] = pp.value(0);
    st.principal[1] = pp.value(1);
    st.nearPlane = cam.nearPlanePx.num(t);
    st.nearFade = cam.nearFadePx.num(t);
    return st;
}

Projection project(const Scene &scene, const QString &rootId, double tDesign, double tShake, const QRectF &box)
{
    Projection p;
    const MotionRig *rig = scene.motion.get();
    if (!rig) {
        p.H = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        return p;
    }
    const World w = world(*rig, rootId, tDesign);
    const auto node = rig->nodes.constFind(rootId);
    const double depth = node == rig->nodes.constEnd() ? 0.0 : node->depthPx.num(tDesign);
    // W = Mworld · E, E = [[1,0,0],[0,1,0],[0,0,depth],[0,0,1]] (4×3)
    double W[4][3];
    for (int i = 0; i < 4; ++i) {
        W[i][0] = w.m[i * 4 + 0];
        W[i][1] = w.m[i * 4 + 1];
        W[i][2] = w.m[i * 4 + 2] * depth + w.m[i * 4 + 3];
    }
    p.opacity = w.opacity;
    if (!rig->camera) { // orthographic: z is ignored
        p.H = {W[0][0], W[0][1], W[0][2], W[1][0], W[1][1], W[1][2], 0.0, 0.0, 1.0};
        return p;
    }
    const std::optional<CameraState> cs = cameraAt(*rig->camera, tDesign, tShake);
    if (!cs) { // refused at load for key times; between keys it cannot happen for linear tracks
        p.visible = false;
        p.opacity = 0.0;
        return p;
    }
    // Q = Rᵀ (W[0..2] − C ⊗ W[3])
    double A[3][3], Q[3][3];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            A[i][j] = W[i][j] - cs->center[i] * W[3][j];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            Q[i][j] = cs->rot[0 * 3 + i] * A[0][j] + cs->rot[1 * 3 + i] * A[1][j] + cs->rot[2 * 3 + i] * A[2][j];
    const double fz = cs->focalZoom, px = cs->principal[0], py = cs->principal[1];
    for (int j = 0; j < 3; ++j) {
        p.H[0 * 3 + j] = fz * Q[0][j] + 0.0 * Q[1][j] + px * Q[2][j];
        p.H[1 * 3 + j] = 0.0 * Q[0][j] + fz * Q[1][j] + py * Q[2][j];
        p.H[2 * 3 + j] = 0.0 * Q[0][j] + 0.0 * Q[1][j] + 1.0 * Q[2][j];
    }
    const double x0 = box.left(), y0 = box.top(), x1 = box.right(), y1 = box.bottom();
    double zmin = std::numeric_limits<double>::infinity();
    for (const auto &c : {std::array<double, 2>{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}})
        zmin = std::min(zmin, Q[2][0] * c[0] + Q[2][1] * c[1] + Q[2][2] * 1.0);
    if (zmin <= cs->nearPlane) {
        p.visible = false;
        p.opacity = 0.0;
        return p;
    }
    if (cs->nearFade > 0.0)
        p.opacity *= std::min(1.0, (zmin - cs->nearPlane) / cs->nearFade);
    return p;
}

bool isIdentity(const Mat3 &H)
{
    if (std::abs(H[8]) < 1e-300)
        return false;
    for (int i = 0; i < 9; ++i)
        if (std::abs(H[i] / H[8] - ((i % 4 == 0) ? 1.0 : 0.0)) > kIdentityTol)
            return false;
    return true;
}

// ---- blur timing ----------------------------------------------------------------------------------

bool previewHalfResolution(const MotionRig &rig)
{
    return rig.blur.enabled && rig.blur.samples >= kPreviewSamples;
}

QVector<double> sampleOffsets(const MotionRig &rig, double fps, BlurMode mode)
{
    const Blur &b = rig.blur;
    if (mode == BlurMode::Off || !b.enabled)
        return {0.0};
    const int n = mode == BlurMode::Preview && b.samples >= kPreviewSamples ? kPreviewSamples : b.samples;
    const double exposure = (b.shutterAngleDeg / 360.0) / fps;
    const double phase = b.shutterPhaseDeg / (360.0 * fps);
    if (n <= 1)
        return {phase};
    QVector<double> out;
    out.reserve(n);
    for (int i = 0; i < n; ++i)
        out << phase + (((i + 0.5) / n) - 0.5) * exposure;
    return out;
}

FrameSamples sampleTimes(const Scene &scene, double clipT, double clipDuration, double fps, BlurMode mode)
{
    FrameSamples out;
    const double tc = cadenceTime(scene, clipT, fps);
    const QVector<double> offs = scene.motion ? sampleOffsets(*scene.motion, fps, mode) : QVector<double>{0.0};
    for (double off : offs) {
        const double s = std::min(clipDuration, std::max(0.0, tc + off));
        out.samples << SampleTime{timeMap(scene, clipDuration, s), s};
    }
    out.center = {timeMap(scene, clipDuration, tc), tc};
    return out;
}

// ---- plan -----------------------------------------------------------------------------------------

namespace {

QString rootOf(const Scene &sc, const Actor &a)
{
    const Actor *cur = &a;
    while (!cur->parent.isEmpty()) {
        const Actor *p = sc.actor(cur->parent);
        if (!p)
            break;
        cur = p;
    }
    return cur->id;
}

bool drawn(const Scene &sc, const Actor &a, double t)
{
    if (a.hidden || a.type == QLatin1String("camera") || a.type == QLatin1String("null"))
        return false;
    bool skip = false;
    scene::drawChannels(sc, a, t, &skip);
    if (skip)
        return false;
    return !(a.type == QLatin1String("group") && !a.flatten);
}

} // namespace

QList<ActorPlan> plan(const Scene &sc, const SampleTime &sample, const SampleTime &center,
                      const QHash<QString, QRectF> &restBoxes)
{
    QList<ActorPlan> out;
    QHash<QString, Projection> cache[2]; // [blurred, centre]
    QHash<QString, QRectF> groupBoxes;
    for (int i = 0; i < sc.actors.size(); ++i) {
        const Actor &a = sc.actors.at(i);
        if (!drawn(sc, a, center.tDesign))
            continue;
        ActorPlan p;
        p.index = i;
        p.root = rootOf(sc, a);
        bool blur = true;
        if (sc.motion) {
            const auto node = sc.motion->nodes.constFind(p.root);
            if (node != sc.motion->nodes.constEnd())
                blur = node->motionBlur;
        }
        const SampleTime &st = blur ? sample : center;
        p.channels = scene::drawChannels(sc, a, st.tDesign, &p.skip);
        auto &c = cache[blur ? 0 : 1];
        if (!c.contains(p.root)) {
            QRectF box;
            if (p.root == a.id) {
                box = restBoxes.value(a.id);
            } else {
                if (!groupBoxes.contains(p.root)) {
                    QRectF u;
                    bool any = false;
                    for (const Actor &x : sc.actors) {
                        if (!restBoxes.contains(x.id) || rootOf(sc, x) != p.root)
                            continue;
                        u = any ? u.united(restBoxes.value(x.id)) : restBoxes.value(x.id);
                        any = true;
                    }
                    groupBoxes.insert(p.root, any ? u : QRectF(0, 0, 1, 1));
                }
                box = groupBoxes.value(p.root);
            }
            c.insert(p.root, project(sc, p.root, st.tDesign, st.tShake, box));
        }
        p.proj = c.value(p.root);
        p.identity = p.proj.visible && isIdentity(p.proj.H);
        out << p;
    }
    return out;
}

QJsonArray frameMatrices(const Scene &sc, double clipT, double clipDuration, double fps,
                         const QHash<QString, QRectF> &restBoxes, BlurMode mode)
{
    QJsonArray out;
    const FrameSamples fs = sampleTimes(sc, clipT, clipDuration, fps, mode);
    for (const SampleTime &s : fs.samples) {
        QJsonObject actors, nulls;
        for (const ActorPlan &p : plan(sc, s, fs.center, restBoxes)) {
            QJsonValue H = QJsonValue::Null;
            if (p.proj.visible) {
                QJsonArray h;
                for (double v : p.proj.H)
                    h << v;
                H = h;
            }
            actors.insert(sc.actors.at(p.index).id, QJsonObject{{QStringLiteral("H"), H}, {QStringLiteral("opacity"), p.proj.opacity}});
        }
        if (sc.motion) {
            for (const QString &id : sc.motion->nullIds) {
                const World w = world(*sc.motion, id, s.tDesign);
                QJsonArray m;
                for (double v : w.m)
                    m << v;
                nulls.insert(id, QJsonObject{{QStringLiteral("M"), m}, {QStringLiteral("opacity"), w.opacity}});
            }
        }
        out << QJsonObject{{QStringLiteral("tDesign"), s.tDesign},
                           {QStringLiteral("tShake"), s.tShake},
                           {QStringLiteral("actors"), actors},
                           {QStringLiteral("nulls"), nulls}};
    }
    return out;
}

} // namespace motion

} // namespace drift::scene
