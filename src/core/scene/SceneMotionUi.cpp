#include "core/scene/SceneMotionUi.h"

#include "core/scene/SceneMotion.h"
#include "core/scene/SceneTitle.h"

#include <QJsonValue>
#include <QSet>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <optional>
#include <tuple>

namespace drift::scene::ui {

namespace {

using motion::CameraState;
using motion::Track;
using V3 = std::array<double, 3>;

const QString kCamera = QStringLiteral("camera");
const QString kNull = QStringLiteral("null");

Outcome fail(const QString &e)
{
    Outcome o;
    o.error = e;
    return o;
}

Outcome fromEdit(const edit::Result &r)
{
    Outcome o;
    o.ok = r.ok;
    o.doc = r.doc;
    o.error = r.error;
    if (!r.id.isEmpty())
        o.info.insert(QStringLiteral("id"), r.id);
    return o;
}

QJsonArray arr3(double x, double y, double z)
{
    return QJsonArray{x, y, z};
}

QJsonArray toArr(const V3 &v)
{
    return arr3(v[0], v[1], v[2]);
}

QJsonObject keyed2(double t0, const QJsonValue &a, double t1, const QJsonValue &b)
{
    return {{QStringLiteral("keys"),
             QJsonArray{QJsonObject{{QStringLiteral("t"), t0}, {QStringLiteral("v"), a}, {QStringLiteral("ease"), QStringLiteral("smoothstep")}},
                        QJsonObject{{QStringLiteral("t"), t1}, {QStringLiteral("v"), b}}}}};
}

double round2(double v)
{
    return std::round(v * 100.0) / 100.0;
}

int topIndex(const QJsonArray &actors, const QString &id)
{
    for (int i = 0; i < actors.size(); ++i)
        if (actors.at(i).toObject().value(QStringLiteral("id")).toString() == id)
            return i;
    return -1;
}

QString typeOf(const QJsonObject &a)
{
    return a.value(QStringLiteral("type")).toString();
}

bool isDrawn(const QJsonObject &a)
{
    const QString t = typeOf(a);
    return t != kCamera && t != kNull;
}

// Raises the version to 2 and checks the result loads (as edit::finish does, which is private).
Outcome validated(QJsonObject doc, const QJsonObject &params, const QJsonObject &info = {})
{
    if (doc.value(QStringLiteral("version")).toInt() < 2)
        doc.insert(QStringLiteral("version"), 2);
    QString error;
    if (!loadScene(doc, params, &error))
        return fail(error);
    Outcome o;
    o.ok = true;
    o.doc = doc;
    o.info = info;
    return o;
}

QJsonValue trackJson(const Track &tr, double t)
{
    const motion::Vec v = tr.at(t);
    if (tr.scalar)
        return v.isEmpty() ? 0.0 : v.first();
    QJsonArray a;
    for (double x : v)
        a << x;
    return a;
}

const Track *cameraTrack(const motion::Camera &c, const QString &property)
{
    if (property == QLatin1String("position"))
        return &c.position;
    if (property == QLatin1String("anchorWorld"))
        return &c.anchorWorld;
    if (property == QLatin1String("rotationDeg"))
        return &c.rotationDeg;
    if (property == QLatin1String("focalLengthPx"))
        return &c.focalLengthPx;
    if (property == QLatin1String("zoom"))
        return &c.zoom;
    if (property == QLatin1String("principalPointPx"))
        return &c.principalPointPx;
    if (property == QLatin1String("nearPlanePx"))
        return &c.nearPlanePx;
    if (property == QLatin1String("nearFadePx"))
        return &c.nearFadePx;
    return nullptr;
}

const QStringList &cameraProps()
{
    static const QStringList p{QStringLiteral("position"),     QStringLiteral("anchorWorld"),
                               QStringLiteral("rotationDeg"),  QStringLiteral("focalLengthPx"),
                               QStringLiteral("zoom"),         QStringLiteral("principalPointPx"),
                               QStringLiteral("nearPlanePx"),  QStringLiteral("nearFadePx")};
    return p;
}

// The camera moves that make "recording" turn on when they have keys.
const QStringList &moveProps()
{
    static const QStringList p{QStringLiteral("position"), QStringLiteral("anchorWorld"), QStringLiteral("rotationDeg"),
                               QStringLiteral("zoom")};
    return p;
}

struct Loaded
{
    std::optional<Scene> scene;
    QString error;
    const motion::Camera *camera() const
    {
        return scene && scene->motion && scene->motion->camera ? &*scene->motion->camera : nullptr;
    }
};

Loaded load(const QJsonObject &doc, const QJsonObject &params)
{
    Loaded l;
    l.scene = loadScene(doc, params, &l.error);
    return l;
}

// Where the ray through screen point (sx, sy) meets the z = 0 plane.
std::optional<QPointF> planePoint(const CameraState &cs, double sx, double sy)
{
    const double d0 = (sx - cs.principal[0]) / cs.focalZoom;
    const double d1 = (sy - cs.principal[1]) / cs.focalZoom;
    const double d2 = 1.0;
    double wd[3];
    for (int i = 0; i < 3; ++i)
        wd[i] = cs.rot[i * 3 + 0] * d0 + cs.rot[i * 3 + 1] * d1 + cs.rot[i * 3 + 2] * d2;
    if (std::abs(wd[2]) < 1e-12)
        return std::nullopt;
    const double lambda = -cs.center[2] / wd[2];
    if (!(lambda > 0.0))
        return std::nullopt;
    return QPointF(cs.center[0] + lambda * wd[0], cs.center[1] + lambda * wd[1]);
}

QJsonObject ptJson(const QPointF &p)
{
    return {{QStringLiteral("x"), p.x()}, {QStringLiteral("y"), p.y()}};
}

QJsonArray canvasRegion(const Scene &sc)
{
    return QJsonArray{ptJson({0, 0}), ptJson({double(sc.width), 0}), ptJson({double(sc.width), double(sc.height)}),
                      ptJson({0, double(sc.height)})};
}

QJsonArray regionAt(const Scene &sc, const motion::Camera *cam, double t)
{
    if (!cam)
        return canvasRegion(sc);
    const std::optional<CameraState> cs = motion::cameraAt(*cam, t, std::nullopt);
    if (!cs)
        return canvasRegion(sc);
    QJsonArray out;
    const double w = sc.width, h = sc.height;
    for (const QPointF c : {QPointF(0, 0), QPointF(w, 0), QPointF(w, h), QPointF(0, h)}) {
        // The screen is the canvas rectangle in the output, whose corners the principal point
        // (default: the canvas centre) frames.
        const std::optional<QPointF> p = planePoint(*cs, c.x(), c.y());
        if (!p)
            return canvasRegion(sc);
        out << ptJson(*p);
    }
    return out;
}

QPointF ptOf(const QJsonValue &v)
{
    const QJsonObject o = v.toObject();
    return {o.value(QStringLiteral("x")).toDouble(), o.value(QStringLiteral("y")).toDouble()};
}

QPointF regionCenter(const QJsonArray &r)
{
    QPointF c(0, 0);
    for (const QJsonValue &v : r)
        c += ptOf(v);
    return r.isEmpty() ? c : c / double(r.size());
}

double regionWidth(const QJsonArray &r)
{
    if (r.size() < 2)
        return 0.0;
    const QPointF a = ptOf(r.at(0)), b = ptOf(r.at(1));
    return std::hypot(b.x() - a.x(), b.y() - a.y());
}

QRectF regionBounds(const QJsonArray &r)
{
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for (const QJsonValue &v : r) {
        const QPointF p = ptOf(v);
        x0 = std::min(x0, p.x());
        y0 = std::min(y0, p.y());
        x1 = std::max(x1, p.x());
        y1 = std::max(y1, p.y());
    }
    return QRectF(QPointF(x0, y0), QPointF(x1, y1));
}

} // namespace

// ================================================================================================
// presets
// ================================================================================================

QJsonArray presetInfos()
{
    const auto row = [](const char *id, const char *label, bool parallax, const char *summary, bool loops) {
        return QJsonObject{{QStringLiteral("id"), QLatin1String(id)},
                           {QStringLiteral("label"), QString::fromUtf8(label)},
                           {QStringLiteral("parallax"), parallax},
                           {QStringLiteral("parallaxLabel"), parallax ? QStringLiteral("parallax changes") : QStringLiteral("no parallax")},
                           {QStringLiteral("summary"), QString::fromUtf8(summary)},
                           {QStringLiteral("loops"), loops}};
    };
    return QJsonArray{
        row("static", "Static", false, "The camera stays where it is.", false),
        row("zoomIn", "Zoom in (no parallax)", false,
            "Gets about 12% closer by changing the lens. Everything grows together.", false),
        row("dollyIn", "Dolly in", true,
            "The camera moves forward. Things near it grow faster than things far away.", false),
        row("panRight", "Pan right", false,
            "The camera turns to the right without moving. Subjects slide to the left.", false),
        row("handheld", "Handheld", true, "A small steady shake, like a camera held in the hand.", true),
    };
}

bool hasCamera(const QJsonObject &doc)
{
    return !cameraId(doc).isEmpty();
}

QString cameraId(const QJsonObject &doc)
{
    for (const QJsonValue &v : doc.value(QStringLiteral("actors")).toArray())
        if (typeOf(v.toObject()) == kCamera)
            return v.toObject().value(QStringLiteral("id")).toString();
    return {};
}

Outcome applyCameraPreset(const QJsonObject &doc, const QString &preset, double start, double duration,
                          double intensity, const QJsonObject &params)
{
    if (!edit::cameraPresets().contains(preset))
        return fail(QStringLiteral("unknown camera preset '%1' (%2)").arg(preset, edit::cameraPresets().join(QStringLiteral(", "))));
    if (!(duration > 0.0))
        return fail(QStringLiteral("the move needs a duration longer than 0 s"));
    if (!(start >= 0.0))
        return fail(QStringLiteral("the move cannot start before 0 s"));
    if (!(intensity > 0.0 && intensity <= 3.0))
        return fail(QStringLiteral("intensity must be above 0 and at most 3 (1 is the standard move)"));
    if (!hasCamera(doc))
        return fail(QStringLiteral("this scene has no camera; add one first"));
    const Loaded l = load(doc, params);
    if (!l.scene)
        return fail(l.error);
    const motion::Camera *cam = l.camera();
    if (!cam)
        return fail(QStringLiteral("the scene's camera could not be read"));

    const double w = l.scene->width, h = l.scene->height;
    const double cx = w / 2.0, cy = h / 2.0;
    const QString id = cam->id;
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const int ci = topIndex(actors, id);
    QJsonObject c = actors.at(ci).toObject();
    const double end = start + duration;
    QJsonObject info{{QStringLiteral("preset"), preset}, {QStringLiteral("start"), start}, {QStringLiteral("end"), end}};
    QJsonArray warnings;

    if (preset == QLatin1String("static")) {
        c.insert(QStringLiteral("position"), arr3(cx, cy, -w));
        c.insert(QStringLiteral("anchorWorld"), arr3(cx, cy, 0.0));
        c.insert(QStringLiteral("rotationDeg"), arr3(0, 0, 0));
        c.insert(QStringLiteral("zoom"), 1.0);
        c.remove(QStringLiteral("shake"));
    } else if (preset == QLatin1String("zoomIn")) {
        const double z0 = cam->zoom.num(start);
        c.insert(QStringLiteral("zoom"), keyed2(start, z0, end, z0 * (1.0 + 0.12 * intensity)));
    } else if (preset == QLatin1String("dollyIn")) {
        const V3 p = cam->position.vec3(start), a = cam->anchorWorld.vec3(start);
        const double f = 1.0 + 0.1 * intensity;
        // The lens ends 1/f of the distance from the look-at point: the z = 0 plane grows by f.
        const V3 p1{round2(a[0] - (a[0] - p[0]) / f), round2(a[1] - (a[1] - p[1]) / f), round2(a[2] - (a[2] - p[2]) / f)};
        c.insert(QStringLiteral("position"), keyed2(start, toArr(p), end, toArr(p1)));
    } else if (preset == QLatin1String("panRight")) {
        const V3 a = cam->anchorWorld.vec3(start);
        const V3 a1{a[0] + w * 100.0 / 1920.0 * intensity, a[1], a[2]};
        c.insert(QStringLiteral("anchorWorld"), keyed2(start, toArr(a), end, toArr(a1)));
    } else if (preset == QLatin1String("handheld")) {
        c.insert(QStringLiteral("shake"),
                 QJsonObject{{QStringLiteral("seed"), int(cam->shake.seed)},
                             {QStringLiteral("rateHz"), 7.0},
                             {QStringLiteral("positionAmp"), arr3(2.0 * intensity, 1.5 * intensity, 0.0)},
                             {QStringLiteral("rotationAmpDeg"), arr3(0.0, 0.0, 0.12 * intensity)}});
    }
    if (preset != QLatin1String("handheld") && preset != QLatin1String("static") && end > l.scene->duration + 1e-9)
        warnings << QStringLiteral("The move ends at %1 s, after the title ends at %2 s, so it will be cut short.")
                        .arg(end, 0, 'f', 2).arg(l.scene->duration, 0, 'f', 2);
    if (!warnings.isEmpty())
        info.insert(QStringLiteral("warnings"), warnings);
    actors.replace(ci, c);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return validated(out, params, info);
}

Outcome removeCamera(const QJsonObject &doc, const QJsonObject &params)
{
    const QString id = cameraId(doc);
    if (id.isEmpty())
        return fail(QStringLiteral("this scene has no camera"));
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    actors.removeAt(topIndex(actors, id));
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return validated(out, params, {{QStringLiteral("removed"), id}});
}

Outcome setCameraShake(const QJsonObject &doc, int seed, double positionPx, double rollDeg, double rateHz,
                       const QJsonObject &params)
{
    const QString id = cameraId(doc);
    if (id.isEmpty())
        return fail(QStringLiteral("this scene has no camera"));
    if (!(positionPx >= 0.0) || !(rollDeg >= 0.0) || positionPx > 200.0 || rollDeg > 20.0)
        return fail(QStringLiteral("shake amplitudes must be between 0 and 200 px (sideways) and 0 and 20 degrees (roll)"));
    if (!(rateHz >= 0.1) || rateHz > 30.0)
        return fail(QStringLiteral("shake rate must be between 0.1 and 30 per second"));
    if (seed < 0)
        return fail(QStringLiteral("shake seed must be 0 or more"));
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const int i = topIndex(actors, id);
    QJsonObject cam = actors.at(i).toObject();
    if (positionPx == 0.0 && rollDeg == 0.0)
        cam.remove(QStringLiteral("shake"));
    else
        cam.insert(QStringLiteral("shake"),
                   QJsonObject{{QStringLiteral("seed"), seed},
                               {QStringLiteral("rateHz"), rateHz},
                               {QStringLiteral("positionAmp"), QJsonArray{positionPx, positionPx * 0.75, 0.0}},
                               {QStringLiteral("rotationAmpDeg"), QJsonArray{0.0, 0.0, rollDeg}}});
    actors.replace(i, cam);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return validated(out, params, {{QStringLiteral("shake"), positionPx > 0.0 || rollDeg > 0.0}});
}

// (retimeCameraKeys is below retimeKeyframe)

// ================================================================================================
// camera values, keys, recording
// ================================================================================================

QJsonObject cameraSummary(const QJsonObject &doc, double t, const QJsonObject &params)
{
    const Loaded l = load(doc, params);
    if (!l.scene)
        return {{QStringLiteral("exists"), false}, {QStringLiteral("error"), l.error}};
    const motion::Camera *cam = l.camera();
    if (!cam)
        return {{QStringLiteral("exists"), false}};
    QJsonObject out{{QStringLiteral("exists"), true}, {QStringLiteral("id"), cam->id}, {QStringLiteral("t"), t}};
    QJsonArray animated;
    QJsonObject keys;
    for (const QString &p : cameraProps()) {
        const Track *tr = cameraTrack(*cam, p);
        out.insert(p, trackJson(*tr, t));
        if (tr->isKeyed()) {
            animated << p;
            QJsonArray ks;
            for (const motion::Key &k : tr->keys)
                ks << k.t;
            keys.insert(p, ks);
        }
    }
    out.insert(QStringLiteral("animated"), animated);
    out.insert(QStringLiteral("keyTimes"), keys);
    bool recording = false;
    for (const QString &p : moveProps())
        recording = recording || cameraTrack(*cam, p)->isKeyed();
    out.insert(QStringLiteral("recording"), recording);
    out.insert(QStringLiteral("shake"),
               QJsonObject{{QStringLiteral("seed"), int(cam->shake.seed)},
                           {QStringLiteral("rateHz"), cam->shake.rateHz},
                           {QStringLiteral("positionAmp"), arr3(cam->shake.positionAmp[0], cam->shake.positionAmp[1], cam->shake.positionAmp[2])},
                           {QStringLiteral("rotationAmpDeg"), arr3(cam->shake.rotationAmpDeg[0], cam->shake.rotationAmpDeg[1], cam->shake.rotationAmpDeg[2])},
                           {QStringLiteral("active"), cam->shake.active()}});
    return out;
}

Outcome setCameraProperty(const QJsonObject &doc, const QString &property, double t, const QJsonValue &value, bool key,
                          const QString &ease, const QJsonObject &params)
{
    const QString id = cameraId(doc);
    if (id.isEmpty())
        return fail(QStringLiteral("this scene has no camera; add one first"));
    if (!cameraProps().contains(property))
        return fail(QStringLiteral("'%1' is not a camera property (%2)").arg(property, cameraProps().join(QStringLiteral(", "))));
    if (!std::isfinite(t) || t < 0.0)
        return fail(QStringLiteral("time must be 0 s or later"));
    const Loaded l = load(doc, params);
    if (!l.scene)
        return fail(l.error);
    const motion::Camera *cam = l.camera();
    if (!cam)
        return fail(QStringLiteral("the scene's camera could not be read"));
    const Track *tr = cameraTrack(*cam, property);
    if (!key) {
        if (tr->isKeyed())
            return fail(QStringLiteral("%1 is animated: set a key at this time (key true), or reset the camera, instead of replacing it with one value")
                            .arg(property));
        return fromEdit(edit::setValue(doc, id, property, value, params));
    }
    QJsonObject cur = doc;
    int made = 0;
    if (!tr->isKeyed() && t > 1e-6) {
        // The first key of a still property: keep what it was at 0 s, so the frames before the
        // key do not change ("keyframes are made when you move at a different time").
        const QJsonValue old = trackJson(*tr, 0.0);
        if (old != value) {
            const edit::Result r0 = edit::setKeyframe(cur, id, property, 0.0, old, QStringLiteral("smoothstep"), params);
            if (!r0.ok)
                return fromEdit(r0);
            cur = r0.doc;
            ++made;
        } else {
            return Outcome{true, doc, {}, {{QStringLiteral("keys"), 0}, {QStringLiteral("unchanged"), true}}};
        }
    }
    const edit::Result r = edit::setKeyframe(cur, id, property, t, value, ease, params);
    Outcome o = fromEdit(r);
    if (o.ok)
        o.info.insert(QStringLiteral("keys"), made + 1);
    return o;
}

Outcome retimeKeyframe(const QJsonObject &doc, const QString &actorId, const QString &property, double from, double to,
                       const QJsonObject &params)
{
    if (!std::isfinite(to) || to < 0.0)
        return fail(QStringLiteral("a key cannot move before 0 s"));
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const int ai = topIndex(actors, actorId);
    if (ai < 0)
        return fail(QStringLiteral("no top-level actor '%1'").arg(actorId));
    QJsonObject a = actors.at(ai).toObject();
    const bool inTransform = property.startsWith(QLatin1String("transform."));
    const QString key = inTransform ? property.mid(10) : property;
    QJsonObject holder = inTransform ? a.value(QStringLiteral("transform")).toObject() : a;
    const QJsonValue cur = holder.value(key);
    QJsonArray keys = cur.toObject().value(QStringLiteral("keys")).toArray();
    int found = -1;
    for (int i = 0; i < keys.size(); ++i) {
        const double kt = keys.at(i).toObject().value(QStringLiteral("t")).toDouble();
        if (std::abs(kt - from) < 1e-6)
            found = i;
        else if (std::abs(kt - to) < 1e-6 && std::abs(from - to) >= 1e-6)
            return fail(QStringLiteral("%1.%2 already has a key at %3 s").arg(actorId, property).arg(to, 0, 'f', 2));
    }
    if (found < 0)
        return fail(QStringLiteral("%1.%2 has no key at %3 s").arg(actorId, property).arg(from, 0, 'f', 2));
    QJsonObject k = keys.at(found).toObject();
    k.insert(QStringLiteral("t"), to);
    keys.replace(found, k);
    QList<QJsonObject> sorted;
    for (const QJsonValue &v : keys)
        sorted << v.toObject();
    std::stable_sort(sorted.begin(), sorted.end(), [](const QJsonObject &x, const QJsonObject &y) {
        return x.value(QStringLiteral("t")).toDouble() < y.value(QStringLiteral("t")).toDouble();
    });
    QJsonArray ordered;
    for (const QJsonObject &o : std::as_const(sorted))
        ordered << o;
    holder.insert(key, QJsonObject{{QStringLiteral("keys"), ordered}});
    if (inTransform)
        a.insert(QStringLiteral("transform"), holder);
    else
        a = holder;
    actors.replace(ai, a);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return validated(out, params, {{QStringLiteral("from"), from}, {QStringLiteral("to"), to}});
}

Outcome reframeCamera(const QJsonObject &doc, double t, const QString &subjectId, const QPointF &subjectCenter, double dx,
                      double dy, bool key, const QJsonObject &params)
{
    const Loaded l = load(doc, params);
    if (!l.scene)
        return fail(l.error);
    const motion::Camera *cam = l.camera();
    if (!cam)
        return fail(QStringLiteral("this scene has no camera; add one first"));
    const MotionRig &rig = *l.scene->motion;
    const auto node = rig.nodes.constFind(subjectId);
    if (node == rig.nodes.constEnd())
        return fail(QStringLiteral("'%1' is not a top-level actor (children of a group follow their group)").arg(subjectId));
    QString camError;
    const std::optional<CameraState> cs = motion::cameraAt(*cam, t, std::nullopt, &camError);
    if (!cs)
        return fail(camError);
    // The subject's rest-box centre in the world: its own design px on its plane, depthPx in front.
    const motion::World world = motion::world(rig, subjectId, t);
    const double depth = node->depthPx.num(t);
    const double px = subjectCenter.x(), py = subjectCenter.y();
    V3 p;
    for (int r = 0; r < 3; ++r)
        p[r] = world.m[r * 4 + 0] * px + world.m[r * 4 + 1] * py + world.m[r * 4 + 2] * depth + world.m[r * 4 + 3];
    double q[3];
    for (int i = 0; i < 3; ++i) {
        q[i] = 0.0;
        for (int j = 0; j < 3; ++j)
            q[i] += cs->rot[j * 3 + i] * (p[j] - cs->center[j]);
    }
    const double Z = q[2];
    if (!(Z > std::max(cs->nearPlane, 1.0)))
        return fail(QStringLiteral("'%1' is behind or too close to the camera to follow the pointer").arg(subjectId));
    const double k = Z / cs->focalZoom;
    V3 shift{};
    for (int i = 0; i < 3; ++i) {
        const double right = cs->rot[i * 3 + 0], down = cs->rot[i * 3 + 1];
        shift[i] = -dx * k * right - dy * k * down;
    }
    const V3 pos = cam->position.vec3(t), anc = cam->anchorWorld.vec3(t);
    const V3 pos1{pos[0] + shift[0], pos[1] + shift[1], pos[2] + shift[2]};
    const V3 anc1{anc[0] + shift[0], anc[1] + shift[1], anc[2] + shift[2]};
    Outcome a = setCameraProperty(doc, QStringLiteral("position"), t, toArr(pos1), key, QStringLiteral("smoothstep"), params);
    if (!a.ok)
        return a;
    Outcome b = setCameraProperty(a.doc, QStringLiteral("anchorWorld"), t, toArr(anc1), key, QStringLiteral("smoothstep"), params);
    if (!b.ok)
        return b;
    b.info.insert(QStringLiteral("shift"), toArr(shift));
    b.info.insert(QStringLiteral("depth"), Z);
    b.info.insert(QStringLiteral("recorded"), key);
    return b;
}

Outcome zoomCameraBy(const QJsonObject &doc, double t, double factor, bool key, const QJsonObject &params)
{
    if (!(factor > 0.0) || !std::isfinite(factor))
        return fail(QStringLiteral("the zoom factor must be above 0"));
    const Loaded l = load(doc, params);
    if (!l.scene)
        return fail(l.error);
    const motion::Camera *cam = l.camera();
    if (!cam)
        return fail(QStringLiteral("this scene has no camera; add one first"));
    const double z = std::clamp(cam->zoom.num(t) * factor, 0.1, 20.0);
    return setCameraProperty(doc, QStringLiteral("zoom"), t, z, key, QStringLiteral("smoothstep"), params);
}

Outcome setCameraRoll(const QJsonObject &doc, double t, double degrees, bool key, const QJsonObject &params)
{
    if (!std::isfinite(degrees))
        return fail(QStringLiteral("roll must be a number of degrees"));
    const Loaded l = load(doc, params);
    if (!l.scene)
        return fail(l.error);
    const motion::Camera *cam = l.camera();
    if (!cam)
        return fail(QStringLiteral("this scene has no camera; add one first"));
    V3 r = cam->rotationDeg.vec3(t);
    r[2] = degrees;
    return setCameraProperty(doc, QStringLiteral("rotationDeg"), t, toArr(r), key, QStringLiteral("smoothstep"), params);
}

Outcome dollyCameraBy(const QJsonObject &doc, double t, double deltaPx, bool key, const QJsonObject &params)
{
    if (!std::isfinite(deltaPx))
        return fail(QStringLiteral("the dolly distance must be a number"));
    const Loaded l = load(doc, params);
    if (!l.scene)
        return fail(l.error);
    const motion::Camera *cam = l.camera();
    if (!cam)
        return fail(QStringLiteral("this scene has no camera; add one first"));
    const V3 p = cam->position.vec3(t), a = cam->anchorWorld.vec3(t);
    const V3 d{a[0] - p[0], a[1] - p[1], a[2] - p[2]};
    const double dist = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(dist > 1e-9))
        return fail(QStringLiteral("the camera and its look-at point are in the same place"));
    const double limit = std::max(1.0, cam->nearPlanePx.num(t)) + 1.0;
    double move = deltaPx;
    bool clamped = false;
    if (move > dist - limit) {
        move = dist - limit;
        clamped = true;
    }
    const V3 p1{p[0] + d[0] / dist * move, p[1] + d[1] / dist * move, p[2] + d[2] / dist * move};
    Outcome o = setCameraProperty(doc, QStringLiteral("position"), t, toArr(p1), key, QStringLiteral("smoothstep"), params);
    if (o.ok) {
        o.info.insert(QStringLiteral("moved"), move);
        if (clamped)
            o.info.insert(QStringLiteral("clamped"), QStringLiteral("The camera stops before it reaches the point it looks at."));
    }
    return o;
}

// ================================================================================================
// overlays
// ================================================================================================

QJsonArray visibleRegion(const QJsonObject &doc, double t, const QJsonObject &params)
{
    const Loaded l = load(doc, params);
    if (!l.scene)
        return {};
    return regionAt(*l.scene, l.camera(), t);
}

QJsonObject cameraPath(const QJsonObject &doc, double t0, double t1, int samples, const QJsonObject &params)
{
    const Loaded l = load(doc, params);
    if (!l.scene)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), l.error}};
    const motion::Camera *cam = l.camera();
    QJsonObject out{{QStringLiteral("ok"), true}};
    if (!cam) {
        out.insert(QStringLiteral("points"), QJsonArray());
        out.insert(QStringLiteral("direction"), QStringLiteral("none"));
        out.insert(QStringLiteral("parallax"), false);
        out.insert(QStringLiteral("parallaxLabel"), QStringLiteral("no parallax"));
        out.insert(QStringLiteral("text"), QStringLiteral("There is no camera yet."));
        return out;
    }
    const int n = std::clamp(samples, 2, 200);
    QJsonArray pts;
    std::optional<QPointF> first, last;
    for (int i = 0; i < n; ++i) {
        const double t = t0 + (t1 - t0) * double(i) / double(n - 1);
        const std::optional<CameraState> cs = motion::cameraAt(*cam, t, std::nullopt);
        if (!cs)
            continue;
        const std::optional<QPointF> p = planePoint(*cs, cs->principal[0], cs->principal[1]);
        if (!p)
            continue;
        QJsonObject o = ptJson(*p);
        o.insert(QStringLiteral("t"), t);
        pts << o;
        if (!first)
            first = *p;
        last = *p;
    }
    out.insert(QStringLiteral("points"), pts);

    // Travel: what changed between the two times.
    const V3 p0 = cam->position.vec3(t0), p1 = cam->position.vec3(t1);
    const V3 a0 = cam->anchorWorld.vec3(t0), a1 = cam->anchorWorld.vec3(t1);
    const double z0 = cam->zoom.num(t0), z1 = cam->zoom.num(t1);
    const auto dist = [](const V3 &p, const V3 &a) {
        return std::sqrt((a[0] - p[0]) * (a[0] - p[0]) + (a[1] - p[1]) * (a[1] - p[1]) + (a[2] - p[2]) * (a[2] - p[2]));
    };
    const double d0 = dist(p0, a0), d1 = dist(p1, a1);
    const double lateral = std::hypot(p1[0] - p0[0], p1[1] - p0[1]);
    const double dxv = first && last ? last->x() - first->x() : 0.0;
    const double dyv = first && last ? last->y() - first->y() : 0.0;
    const bool moved = std::hypot(dxv, dyv) >= 1.0;
    const bool truck = lateral >= 1.0;
    QString direction = QStringLiteral("none"), text;
    bool parallax = false;
    if (moved) {
        const bool horizontal = std::abs(dxv) >= std::abs(dyv);
        direction = horizontal ? (dxv > 0 ? QStringLiteral("right") : QStringLiteral("left"))
                               : (dyv > 0 ? QStringLiteral("down") : QStringLiteral("up"));
        const QString slide = horizontal ? (dxv > 0 ? QStringLiteral("left") : QStringLiteral("right"))
                                         : (dyv > 0 ? QStringLiteral("up") : QStringLiteral("down"));
        parallax = truck;
        text = (truck ? QStringLiteral("Trucks %1 %2 px (parallax changes).") : QStringLiteral("Pans %1 %2 px (no parallax)."))
                   .arg(direction).arg(std::hypot(dxv, dyv), 0, 'f', 0);
        text += QStringLiteral(" Subjects slide %1 on the screen.").arg(slide);
    } else if (std::abs(d1 - d0) >= 1.0) {
        direction = d1 < d0 ? QStringLiteral("in") : QStringLiteral("out");
        parallax = true;
        text = QStringLiteral("Dolly %1 %2 px (parallax changes): things near the camera change faster than far ones.")
                   .arg(direction).arg(std::abs(d1 - d0), 0, 'f', 0);
    } else if (std::abs(z1 / z0 - 1.0) >= 0.005) {
        direction = z1 > z0 ? QStringLiteral("in") : QStringLiteral("out");
        text = QStringLiteral("Zooms %1 %2% (no parallax): everything scales together.")
                   .arg(direction).arg(std::abs(z1 / z0 - 1.0) * 100.0, 0, 'f', 0);
    } else if (cam->shake.active()) {
        text = QStringLiteral("The camera shakes a little, like a handheld one (parallax changes slightly).");
        parallax = true;
    } else {
        text = QStringLiteral("The camera does not move.");
    }
    out.insert(QStringLiteral("direction"), direction);
    out.insert(QStringLiteral("parallax"), parallax);
    out.insert(QStringLiteral("parallaxLabel"), parallax ? QStringLiteral("parallax changes") : QStringLiteral("no parallax"));
    out.insert(QStringLiteral("text"), text);
    out.insert(QStringLiteral("zoomRatio"), z1 / z0);
    out.insert(QStringLiteral("lensTravel"), d1 - d0);
    return out;
}

QJsonObject cameraLane(const QJsonObject &doc, const QJsonObject &params)
{
    QJsonObject out{{QStringLiteral("keys"), QJsonArray()}, {QStringLiteral("segments"), QJsonArray()}, {QStringLiteral("times"), QJsonArray()}};
    const Loaded l = load(doc, params);
    if (!l.scene)
        return out;
    out.insert(QStringLiteral("duration"), l.scene->duration);
    const motion::Camera *cam = l.camera();
    if (!cam)
        return out;
    out.insert(QStringLiteral("camera"), cam->id);
    QJsonArray keys, segments;
    QList<double> times;
    for (const QString &p : cameraProps()) {
        const Track *tr = cameraTrack(*cam, p);
        for (int i = 0; i < tr->keys.size(); ++i) {
            const motion::Key &k = tr->keys.at(i);
            keys << QJsonObject{{QStringLiteral("property"), p}, {QStringLiteral("t"), k.t}};
            times << k.t;
            if (i + 1 < tr->keys.size())
                segments << QJsonObject{{QStringLiteral("property"), p}, {QStringLiteral("t0"), k.t},
                                        {QStringLiteral("t1"), tr->keys.at(i + 1).t}};
        }
    }
    std::sort(times.begin(), times.end());
    QJsonArray distinct;
    double prev = -1e9;
    for (double t : std::as_const(times))
        if (t - prev > 1e-6) {
            distinct << t;
            prev = t;
        }
    out.insert(QStringLiteral("keys"), keys);
    out.insert(QStringLiteral("segments"), segments);
    out.insert(QStringLiteral("times"), distinct);
    return out;
}

QJsonObject presetPreview(const QJsonObject &doc, const QString &preset, double start, double duration, double intensity,
                          const QJsonObject &params)
{
    const Outcome applied = applyCameraPreset(doc, preset, start, duration, intensity, params);
    if (!applied.ok)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), applied.error}};
    const Loaded l = load(applied.doc, params);
    if (!l.scene)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), l.error}};
    const double end = start + duration;
    const bool loops = preset == QLatin1String("handheld");
    const double tEnd = loops ? start : end;
    const QJsonArray r0 = regionAt(*l.scene, l.camera(), start), r1 = regionAt(*l.scene, l.camera(), tEnd);
    const QJsonObject path = cameraPath(applied.doc, start, tEnd, 24, params);
    QJsonArray warnings;
    const double cw = l.scene->width;
    const double w0 = regionWidth(r0), w1 = regionWidth(r1);
    const double closer = w1 > 1e-9 ? w0 / w1 : 1.0; // > 1: the end frame is closer
    if (closer > 1.5 || closer < 1.0 / 1.5)
        warnings << QStringLiteral("This ends %1 times %2 than it starts: quite far for one move.")
                        .arg(closer > 1.0 ? closer : 1.0 / closer, 0, 'f', 1).arg(closer > 1.0 ? QStringLiteral("closer") : QStringLiteral("farther away"));
    const QRectF canvas(0, 0, cw, l.scene->height), b = regionBounds(r1);
    const double over = std::max({canvas.left() - b.left(), b.right() - canvas.right(), canvas.top() - b.top(), b.bottom() - canvas.bottom(), 0.0});
    if (over > 0.02 * cw)
        warnings << QStringLiteral("The end frame looks %1 px past the edge of the title, so empty space may show.").arg(over, 0, 'f', 0);
    const QPointF c0 = regionCenter(r0), c1 = regionCenter(r1);
    const double speed = std::hypot(c1.x() - c0.x(), c1.y() - c0.y()) / cw / duration; // canvas widths per second
    const double zoomRate = std::abs(std::log(std::max(closer, 1e-9))) / duration;
    if (!loops && (speed > 0.25 || zoomRate > 0.35))
        warnings << QStringLiteral("This is fast: lengthen the duration or lower the intensity.");
    if (!loops && duration < 0.5)
        warnings << QStringLiteral("A move shorter than half a second looks like a jump.");
    QJsonObject info;
    for (const QJsonValue &v : presetInfos())
        if (v.toObject().value(QStringLiteral("id")).toString() == preset)
            info = v.toObject();
    return {{QStringLiteral("ok"), true},
            {QStringLiteral("preset"), preset},
            {QStringLiteral("label"), info.value(QStringLiteral("label"))},
            {QStringLiteral("parallaxLabel"), info.value(QStringLiteral("parallaxLabel"))},
            {QStringLiteral("start"), start},
            {QStringLiteral("end"), end},
            {QStringLiteral("startFrame"), QJsonObject{{QStringLiteral("region"), r0}}},
            {QStringLiteral("endFrame"), QJsonObject{{QStringLiteral("region"), r1}}},
            {QStringLiteral("path"), path},
            {QStringLiteral("closer"), closer},
            {QStringLiteral("warnings"), warnings},
            {QStringLiteral("summary"), path.value(QStringLiteral("text"))}};
}

// ================================================================================================
// layers, nulls and parents
// ================================================================================================

namespace {

QJsonArray xy(const Track &tr, double t)
{
    const V3 v = tr.vec3(t);
    return QJsonArray{v[0], v[1]};
}

QString framesText(double frames)
{
    const double n = std::abs(frames);
    const QString unit = std::abs(n - 1.0) < 1e-9 ? QStringLiteral("frame") : QStringLiteral("frames");
    return QStringLiteral("follows %1 %2 %3")
        .arg(n, 0, 'f', n == std::floor(n) ? 0 : 1).arg(unit, frames > 0 ? QStringLiteral("early") : QStringLiteral("late"));
}

// Every actor id inside a group (not top level) mapped to its top-level group.
void collectNested(const QJsonArray &kids, const QString &group, QHash<QString, QString> &out)
{
    for (const QJsonValue &v : kids) {
        const QJsonObject a = v.toObject();
        out.insert(a.value(QStringLiteral("id")).toString(), group);
        collectNested(a.value(QStringLiteral("children")).toArray(), group, out);
    }
}

QHash<QString, QString> nestedActors(const QJsonObject &doc)
{
    QHash<QString, QString> out;
    for (const QJsonValue &v : doc.value(QStringLiteral("actors")).toArray()) {
        const QJsonObject a = v.toObject();
        collectNested(a.value(QStringLiteral("children")).toArray(), a.value(QStringLiteral("id")).toString(), out);
    }
    return out;
}

QString parentIdOf(const QJsonArray &actors, const QString &id)
{
    const int i = topIndex(actors, id);
    return i < 0 ? QString() : actors.at(i).toObject().value(QStringLiteral("parent")).toString();
}

// Why `parentId` cannot be the parent of `childId` (empty: nothing the UI knows of; the loader has the last word).
QString refusalReason(const QJsonObject &doc, const QString &childId, const QString &parentId, QString *suggest = nullptr)
{
    const QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const QHash<QString, QString> nested = nestedActors(doc);
    if (nested.contains(childId)) {
        if (suggest)
            *suggest = nested.value(childId);
        return QStringLiteral("'%1' is inside the group '%2'. Only whole groups can be parented, so use '%2'.")
            .arg(childId, nested.value(childId));
    }
    if (nested.contains(parentId)) {
        if (suggest)
            *suggest = nested.value(parentId);
        return QStringLiteral("'%1' is inside the group '%2'. Parent to the group '%2' instead.").arg(parentId, nested.value(parentId));
    }
    const int ci = topIndex(actors, childId), pi = topIndex(actors, parentId);
    if (ci < 0)
        return QStringLiteral("There is no actor called '%1'.").arg(childId);
    if (pi < 0)
        return QStringLiteral("There is no actor called '%1'.").arg(parentId);
    if (childId == parentId)
        return QStringLiteral("An actor cannot be its own parent.");
    if (typeOf(actors.at(pi).toObject()) == kCamera)
        return QStringLiteral("The camera cannot be a parent. Parent things to a null instead.");
    if (typeOf(actors.at(ci).toObject()) == kCamera)
        return QStringLiteral("The camera cannot have a parent.");
    // A loop: walk up from the new parent.
    QString cur = parentId;
    QSet<QString> seen;
    while (!cur.isEmpty() && !seen.contains(cur)) {
        if (cur == childId)
            return QStringLiteral("That would make a loop: '%1' is already inside '%2'.").arg(parentId, childId);
        seen.insert(cur);
        cur = parentIdOf(actors, cur);
    }
    return {};
}

} // namespace

QJsonArray layerRows(const QJsonObject &doc, double t, const QHash<QString, QRectF> &restBoxes, const QJsonObject &params)
{
    const QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const Loaded l = load(doc, params);
    const MotionRig *rig = l.scene && l.scene->motion ? l.scene->motion.get() : nullptr;
    QHash<QString, int> index;
    for (int i = 0; i < actors.size(); ++i)
        index.insert(actors.at(i).toObject().value(QStringLiteral("id")).toString(), i);

    // Front to back: the last drawn actor is on top of the list, children under their parent.
    QHash<QString, QList<int>> kids;
    QList<int> roots;
    for (int i = actors.size() - 1; i >= 0; --i) {
        const QJsonObject a = actors.at(i).toObject();
        const QString p = a.value(QStringLiteral("parent")).toString();
        if (!p.isEmpty() && index.contains(p) && p != a.value(QStringLiteral("id")).toString())
            kids[p] << i;
        else
            roots << i;
    }
    std::stable_sort(roots.begin(), roots.end(), [&](int a, int b) {
        return (typeOf(actors.at(a).toObject()) == kCamera) > (typeOf(actors.at(b).toObject()) == kCamera);
    });

    QJsonArray rows;
    QSet<int> seen;
    std::function<void(int, int)> emitRow = [&](int i, int indent) {
        if (seen.contains(i))
            return;
        seen.insert(i);
        const QJsonObject a = actors.at(i).toObject();
        const QString id = a.value(QStringLiteral("id")).toString(), type = typeOf(a);
        const QString parent = a.value(QStringLiteral("parent")).toString();
        QJsonObject row{{QStringLiteral("id"), id},
                        {QStringLiteral("kind"), type == kCamera ? kCamera : type == kNull ? kNull : QStringLiteral("actor")},
                        {QStringLiteral("actorType"), type},
                        {QStringLiteral("index"), i},
                        {QStringLiteral("indent"), indent},
                        {QStringLiteral("parent"), parent},
                        {QStringLiteral("linkIcon"), !parent.isEmpty()},
                        {QStringLiteral("parentLabel"), parent},
                        {QStringLiteral("offsetFrames"), a.value(QStringLiteral("parentTimeOffsetFrames")).toDouble(0.0)},
                        {QStringLiteral("motionBlur"), a.value(QStringLiteral("motionBlur")).toBool(true)}};
        const double off = row.value(QStringLiteral("offsetFrames")).toDouble();
        if (off != 0.0)
            row.insert(QStringLiteral("followsText"), framesText(off));
        QJsonArray badges, warnings;
        QHash<QString, motion::Node>::const_iterator node;
        if (rig)
            node = rig->nodes.constFind(id);
        if (rig && node != rig->nodes.constEnd()) {
            const motion::Transform &tr = node->transform;
            const V3 anchor = tr.anchor.vec3(t);
            const V3 pos = tr.hasPosition ? tr.position.vec3(t) : anchor;
            V3 sc;
            if (tr.scale.scalar) {
                const double s = tr.scale.num(t);
                sc = {s, s, 1.0};
            } else {
                sc = tr.scale.vec3(t, 1.0);
            }
            row.insert(QStringLiteral("local"),
                       QJsonObject{{QStringLiteral("anchor"), QJsonArray{anchor[0], anchor[1]}},
                                   {QStringLiteral("position"), QJsonArray{pos[0], pos[1]}},
                                   {QStringLiteral("rotationDeg"), tr.rotationDeg.num(t)},
                                   {QStringLiteral("scale"), QJsonArray{sc[0], sc[1]}},
                                   {QStringLiteral("opacity"), tr.opacity.num(t)},
                                   {QStringLiteral("depthPx"), node->depthPx.num(t)}});
            row.insert(QStringLiteral("depthPx"), node->depthPx.num(t));
            // Inherited-transform badges: what an ancestor passes down.
            bool inheritsScale = false, inheritsOpacity = false, hiddenByParent = false;
            QSet<QString> walked;
            QString cur = node->parent;
            while (!cur.isEmpty() && !walked.contains(cur)) {
                walked.insert(cur);
                const auto p = rig->nodes.constFind(cur);
                if (p == rig->nodes.constEnd())
                    break;
                const motion::Transform &pt = p->transform;
                double sx, sy;
                if (pt.scale.scalar) {
                    sx = sy = pt.scale.num(t);
                } else {
                    const V3 s = pt.scale.vec3(t, 1.0);
                    sx = s[0];
                    sy = s[1];
                }
                if (std::abs(sx - 1.0) > 1e-9 || std::abs(sy - 1.0) > 1e-9)
                    inheritsScale = true;
                const double po = pt.opacity.num(t);
                if (po < 1.0 - 1e-9)
                    inheritsOpacity = true;
                if (po <= 0.0)
                    hiddenByParent = true;
                cur = p->parent;
            }
            if (inheritsScale)
                badges << QStringLiteral("inherits scale");
            if (inheritsOpacity)
                badges << QStringLiteral("inherits opacity");
            if (hiddenByParent)
                warnings << QStringLiteral("Hidden by its parent: a parent has opacity 0.");
            if (type == kNull) {
                if (tr.opacity.num(t) <= 0.0)
                    warnings << QStringLiteral("This null has opacity 0, so everything parented to it is invisible.");
                for (double s : {sc[0], sc[1]})
                    if (std::abs(s) < 0.05 || std::abs(s) > 20.0) {
                        warnings << QStringLiteral("This null's scale (%1) is extreme: what is parented to it will be %2.")
                                        .arg(s, 0, 'g', 3).arg(std::abs(s) < 0.05 ? QStringLiteral("tiny") : QStringLiteral("huge"));
                        break;
                    }
            }
            // Near plane: only drawn actors, and only when the caller knows their rest boxes.
            if (type != kNull && type != kCamera && restBoxes.contains(id)) {
                const motion::Projection pr = motion::project(*l.scene, id, t, t, restBoxes.value(id));
                if (!pr.visible) {
                    row.insert(QStringLiteral("hidden"), true);
                    row.insert(QStringLiteral("hiddenText"), QStringLiteral("too close to the camera"));
                }
            }
        }
        if (rig && node != rig->nodes.constEnd()) {
            // Masks and mattes (docs/scene-titles.md, "Masks and mattes"): how many masks the layer has
            // and where its matte comes from, so the layer list can show the small badges.
            if (!node->masks.isEmpty()) {
                row.insert(QStringLiteral("maskCount"), int(node->masks.size()));
                badges << (node->masks.size() == 1 ? QStringLiteral("1 mask") : QStringLiteral("%1 masks").arg(node->masks.size()));
            }
            if (node->matte) {
                row.insert(QStringLiteral("matteSource"), node->matte->source);
                badges << QStringLiteral("matte: %1").arg(node->matte->source);
            }
            if (motion::isHiddenMatteSource(*rig, id)) {
                row.insert(QStringLiteral("isMatteSource"), true);
                badges << QStringLiteral("used as a matte");
            }
        }
        row.insert(QStringLiteral("badges"), badges);
        row.insert(QStringLiteral("warnings"), warnings);
        rows << row;
        for (int k : kids.value(id))
            emitRow(k, indent + 1);
    };
    for (int r : std::as_const(roots))
        emitRow(r, 0);
    for (int i = actors.size() - 1; i >= 0; --i) // anything a bad document left out of the tree
        emitRow(i, 0);
    return rows;
}

QJsonArray parentChoices(const QJsonObject &doc, const QString &childId, const QJsonObject &params)
{
    QJsonArray out;
    const QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const auto add = [&](const QString &id) {
        QString suggest;
        QString reason = refusalReason(doc, childId, id, &suggest);
        if (reason.isEmpty()) {
            const edit::Result r = edit::setParent(doc, childId, id, 0.0, params);
            if (!r.ok)
                reason = r.error;
        }
        QJsonObject o{{QStringLiteral("id"), id}, {QStringLiteral("ok"), reason.isEmpty()}};
        if (!reason.isEmpty())
            o.insert(QStringLiteral("reason"), reason);
        if (!suggest.isEmpty())
            o.insert(QStringLiteral("suggest"), suggest);
        out << o;
    };
    for (int i = actors.size() - 1; i >= 0; --i)
        add(actors.at(i).toObject().value(QStringLiteral("id")).toString());
    const QHash<QString, QString> nested = nestedActors(doc);
    QStringList nestedIds = nested.keys();
    std::sort(nestedIds.begin(), nestedIds.end());
    for (const QString &n : std::as_const(nestedIds))
        add(n);
    return out;
}

Outcome setParentChecked(const QJsonObject &doc, const QString &childId, const QString &parentId, double offsetFrames,
                         const QJsonObject &params)
{
    if (!parentId.isEmpty()) {
        const QString reason = refusalReason(doc, childId, parentId);
        if (!reason.isEmpty())
            return fail(reason);
    } else if (topIndex(doc.value(QStringLiteral("actors")).toArray(), childId) < 0) {
        return fail(QStringLiteral("There is no actor called '%1'.").arg(childId));
    }
    return fromEdit(edit::setParent(doc, childId, parentId, offsetFrames, params));
}

Outcome unparentAndBake(const QJsonObject &doc, const QString &childId, const QJsonObject &params)
{
    const Loaded l = load(doc, params);
    if (!l.scene)
        return fail(l.error);
    if (!l.scene->motion)
        return fail(QStringLiteral("'%1' has no parent: nothing to bake").arg(childId));
    const MotionRig &rig = *l.scene->motion;
    const auto node = rig.nodes.constFind(childId);
    if (node == rig.nodes.constEnd())
        return fail(QStringLiteral("no top-level actor '%1'").arg(childId));
    if (node->parent.isEmpty())
        return fail(QStringLiteral("'%1' has no parent: nothing to bake").arg(childId));

    const double fps = rig.designFps > 0 ? rig.designFps : l.scene->fps;
    const int n = std::max(1, int(std::lround(l.scene->duration * fps)));
    QList<double> times;
    QList<V3> pos, scale;
    QList<double> rot, opa;
    double prevRot = 0.0, shear = 0.0;
    for (int i = 0; i <= n; ++i) {
        const double t = std::min(double(i) / fps, l.scene->duration);
        const motion::World w = motion::world(rig, childId, t);
        const V3 a = node->transform.anchor.vec3(t);
        V3 p;
        for (int r = 0; r < 3; ++r)
            p[r] = w.m[r * 4 + 0] * a[0] + w.m[r * 4 + 1] * a[1] + w.m[r * 4 + 2] * a[2] + w.m[r * 4 + 3];
        const double m00 = w.m[0], m01 = w.m[1], m10 = w.m[4], m11 = w.m[5];
        double theta = std::atan2(m10, m00);
        const double sx = std::hypot(m00, m10);
        const double sy = -std::sin(theta) * m01 + std::cos(theta) * m11;
        // What a rotation and a scale cannot hold (a rotated child under a stretched parent).
        const double r00 = std::cos(theta) * sx, r01 = -std::sin(theta) * sy, r10 = std::sin(theta) * sx, r11 = std::cos(theta) * sy;
        shear = std::max({shear, std::abs(r00 - m00), std::abs(r01 - m01), std::abs(r10 - m10), std::abs(r11 - m11)});
        double deg = theta * 180.0 / M_PI;
        if (i > 0) { // keep the angle continuous across +-180
            while (deg - prevRot > 180.0)
                deg -= 360.0;
            while (deg - prevRot < -180.0)
                deg += 360.0;
        }
        prevRot = deg;
        times << t;
        pos << p;
        scale << V3{sx, sy, w.m[10]};
        rot << deg;
        opa << w.opacity;
    }

    const auto build = [&](const QList<double> &vals, bool *moves) -> QJsonValue {
        bool constant = true;
        for (double v : vals)
            constant = constant && std::abs(v - vals.first()) < 1e-9;
        *moves = !constant;
        if (constant)
            return vals.first();
        QJsonArray keys;
        for (int i = 0; i < times.size(); ++i)
            keys << QJsonObject{{QStringLiteral("t"), times.at(i)}, {QStringLiteral("v"), vals.at(i)}, {QStringLiteral("ease"), QStringLiteral("linear")}};
        return QJsonObject{{QStringLiteral("keys"), keys}};
    };
    const auto buildVec = [&](const QList<V3> &vals, bool *moves) -> QJsonValue {
        bool constant = true;
        for (const V3 &v : vals)
            for (int c = 0; c < 3; ++c)
                constant = constant && std::abs(v[c] - vals.first()[c]) < 1e-9;
        *moves = !constant;
        if (constant)
            return toArr(vals.first());
        QJsonArray keys;
        for (int i = 0; i < times.size(); ++i)
            keys << QJsonObject{{QStringLiteral("t"), times.at(i)}, {QStringLiteral("v"), toArr(vals.at(i))}, {QStringLiteral("ease"), QStringLiteral("linear")}};
        return QJsonObject{{QStringLiteral("keys"), keys}};
    };

    bool mp = false, mr = false, ms = false, mo = false;
    const QJsonValue vp = buildVec(pos, &mp), vr = build(rot, &mr), vs = buildVec(scale, &ms), vo = build(opa, &mo);

    edit::Result r = edit::setParent(doc, childId, QString(), 0.0, params);
    if (!r.ok)
        return fromEdit(r);
    QJsonObject cur = r.doc;
    QJsonArray baked;
    const auto write = [&](const QString &prop, const QJsonValue &v, bool moves, const QString &label) -> QString {
        const edit::Result w = edit::setValue(cur, childId, prop, v, params);
        if (!w.ok)
            return w.error;
        cur = w.doc;
        if (moves)
            baked << label;
        return {};
    };
    for (const auto &pr : {std::make_tuple(QStringLiteral("transform.position"), vp, mp, QStringLiteral("position")),
                           std::make_tuple(QStringLiteral("transform.rotationDeg"), vr, mr, QStringLiteral("rotation")),
                           std::make_tuple(QStringLiteral("transform.scale"), vs, ms, QStringLiteral("scale")),
                           std::make_tuple(QStringLiteral("transform.opacity"), vo, mo, QStringLiteral("opacity"))}) {
        const QString e = write(std::get<0>(pr), std::get<1>(pr), std::get<2>(pr), std::get<3>(pr));
        if (!e.isEmpty())
            return fail(e);
    }
    Outcome o = validated(cur, params);
    o.info = {{QStringLiteral("frames"), int(times.size())},
              {QStringLiteral("baked"), baked},
              {QStringLiteral("shear"), shear},
              {QStringLiteral("duration"), l.scene->duration}};
    if (shear > 1e-6)
        o.info.insert(QStringLiteral("warning"),
                      QStringLiteral("Part of the pose (a rotated child under a stretched parent) cannot be held by a position, rotation and scale, so it looks slightly different."));
    return o;
}

Outcome deleteActor(const QJsonObject &doc, const QString &actorId, const QString &children, const QJsonObject &params)
{
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const int i = topIndex(actors, actorId);
    if (i < 0)
        return fail(QStringLiteral("There is no top-level actor called '%1'.").arg(actorId));
    if (typeOf(actors.at(i).toObject()) == kCamera)
        return removeCamera(doc, params);
    QStringList kidIds;
    for (const QJsonValue &v : std::as_const(actors))
        if (v.toObject().value(QStringLiteral("parent")).toString() == actorId)
            kidIds << v.toObject().value(QStringLiteral("id")).toString();
    if (kidIds.isEmpty()) {
        actors.removeAt(i);
        QJsonObject out = doc;
        out.insert(QStringLiteral("actors"), actors);
        return validated(out, params, {{QStringLiteral("removed"), actorId}});
    }
    if (children == QLatin1String("unparent")) {
        QJsonObject cur = doc;
        for (const QString &k : std::as_const(kidIds)) {
            const Outcome b = unparentAndBake(cur, k, params);
            if (!b.ok)
                return b;
            cur = b.doc;
        }
        QJsonArray as = cur.value(QStringLiteral("actors")).toArray();
        as.removeAt(topIndex(as, actorId));
        cur.insert(QStringLiteral("actors"), as);
        Outcome o = validated(cur, params);
        o.info = {{QStringLiteral("removed"), actorId}, {QStringLiteral("baked"), QJsonArray::fromStringList(kidIds)}};
        return o;
    }
    if (children != QLatin1String("convert"))
        return fail(QStringLiteral("children must be \"convert\" (keep them linked to a null) or \"unparent\" (bake, then release them)"));
    if (typeOf(actors.at(i).toObject()) == kNull)
        return Outcome{true, doc, {}, {{QStringLiteral("kept"), true},
                                      {QStringLiteral("text"), QStringLiteral("'%1' still has %2 linked, so it stays as a null. Use \"Unparent and bake\" to release them.")
                                                                   .arg(actorId, kidIds.join(QStringLiteral(", ")))}}};
    Outcome o = fromEdit(edit::convertToNull(doc, actorId, params));
    if (o.ok)
        o.info = {{QStringLiteral("converted"), true}, {QStringLiteral("children"), QJsonArray::fromStringList(kidIds)}};
    return o;
}

// ================================================================================================
// depth
// ================================================================================================

QJsonObject defaultDepths()
{
    return {{QStringLiteral("foreground"), -300.0}, {QStringLiteral("subject"), 0.0}, {QStringLiteral("background"), 900.0}};
}

namespace {

QString roleOf(double depth, const QJsonObject &depths)
{
    for (const QString &r : {QStringLiteral("foreground"), QStringLiteral("subject"), QStringLiteral("background")})
        if (std::abs(depth - depths.value(r).toDouble()) < 0.5)
            return r;
    return QStringLiteral("custom");
}

} // namespace

QJsonArray depthRuler(const QJsonObject &doc, const QJsonObject &params)
{
    const Loaded l = load(doc, params);
    const QJsonObject depths = defaultDepths();
    QList<QJsonObject> rows;
    for (const QJsonValue &v : doc.value(QStringLiteral("actors")).toArray()) {
        const QJsonObject a = v.toObject();
        if (!isDrawn(a))
            continue;
        const QString id = a.value(QStringLiteral("id")).toString();
        double d = 0.0;
        if (l.scene && l.scene->motion) {
            const auto n = l.scene->motion->nodes.constFind(id);
            if (n != l.scene->motion->nodes.constEnd())
                d = n->depthPx.num(0.0);
        }
        rows << QJsonObject{{QStringLiteral("id"), id},
                            {QStringLiteral("depthPx"), d},
                            {QStringLiteral("role"), roleOf(d, depths)},
                            {QStringLiteral("pos"), std::clamp((d + 600.0) / 1800.0, 0.0, 1.0)}};
    }
    std::stable_sort(rows.begin(), rows.end(), [](const QJsonObject &a, const QJsonObject &b) {
        return a.value(QStringLiteral("depthPx")).toDouble() < b.value(QStringLiteral("depthPx")).toDouble();
    });
    QJsonArray out;
    for (const QJsonObject &r : std::as_const(rows))
        out << r;
    return out;
}

Outcome stageDepth(const QJsonObject &doc, const QJsonObject &roles, const QJsonObject &depthOverrides, const QJsonObject &params)
{
    QJsonObject depths = defaultDepths();
    for (auto it = depthOverrides.begin(); it != depthOverrides.end(); ++it)
        if (depths.contains(it.key())) {
            if (!it.value().isDouble() || !std::isfinite(it.value().toDouble()))
                return fail(QStringLiteral("the %1 depth must be a number").arg(it.key()));
            depths.insert(it.key(), it.value());
        }
    QStringList drawn;
    for (const QJsonValue &v : doc.value(QStringLiteral("actors")).toArray())
        if (isDrawn(v.toObject()))
            drawn << v.toObject().value(QStringLiteral("id")).toString();
    if (drawn.isEmpty())
        return fail(QStringLiteral("there is nothing to place in depth: the scene has no drawn actors"));
    QJsonObject assign;
    if (roles.isEmpty()) {
        // Bottom of the stack is the background, the top the foreground (three or more), the rest the subject.
        for (int i = 0; i < drawn.size(); ++i) {
            QString role = QStringLiteral("subject");
            if (drawn.size() >= 2 && i == 0)
                role = QStringLiteral("background");
            else if (drawn.size() >= 3 && i == drawn.size() - 1)
                role = QStringLiteral("foreground");
            assign.insert(drawn.at(i), role);
        }
    } else {
        for (auto it = roles.begin(); it != roles.end(); ++it) {
            if (!drawn.contains(it.key()))
                return fail(QStringLiteral("'%1' is not a drawn top-level actor").arg(it.key()));
            if (!depths.contains(it.value().toString()))
                return fail(QStringLiteral("role for '%1' must be foreground, subject or background").arg(it.key()));
            assign.insert(it.key(), it.value());
        }
    }
    QJsonObject cur = doc;
    for (auto it = assign.begin(); it != assign.end(); ++it) {
        const edit::Result r = edit::setDepth(cur, it.key(), depths.value(it.value().toString()).toDouble(), params);
        if (!r.ok)
            return fromEdit(r);
        cur = r.doc;
    }
    Outcome o = validated(cur, params);
    o.info = {{QStringLiteral("roles"), assign}, {QStringLiteral("depths"), depths}};
    return o;
}

// ================================================================================================
// motion blur
// ================================================================================================

QJsonArray blurPresets()
{
    const auto row = [](const char *id, const char *label, double angle, const char *text) {
        return QJsonObject{{QStringLiteral("id"), QLatin1String(id)}, {QStringLiteral("label"), QString::fromUtf8(label)},
                           {QStringLiteral("shutterAngleDeg"), angle}, {QStringLiteral("text"), QString::fromUtf8(text)}};
    };
    return QJsonArray{row("off", "Off", 0.0, "No blur: every frame is sharp."),
                      row("crisp", "Crisp 90°", 90.0, "A short shutter: fast moves stay fairly sharp."),
                      row("natural", "Natural 180°", 180.0, "The classic film look: half of each frame is exposed."),
                      row("long", "Long 270°", 270.0, "A long shutter: more, smoother blur.")};
}

QJsonArray blurQualities()
{
    const auto row = [](const char *id, const char *label, int samples, const char *text) {
        return QJsonObject{{QStringLiteral("id"), QLatin1String(id)}, {QStringLiteral("label"), QString::fromUtf8(label)},
                           {QStringLiteral("samples"), samples}, {QStringLiteral("text"), QString::fromUtf8(text)}};
    };
    return QJsonArray{row("preview", "Preview", 4, "4 samples. The fastest; the paused preview uses it at half size."),
                      row("normal", "Normal", 8, "8 samples. Smooth blur; moving parts take about 8 times longer."),
                      row("high", "High", 16, "16 samples. The smoothest; moving parts take about 16 times longer.")};
}

QJsonObject blurState(const QJsonObject &doc)
{
    const QJsonObject mb = doc.value(QStringLiteral("motionBlur")).toObject();
    const bool enabled = mb.value(QStringLiteral("enabled")).toBool(false);
    const double angle = mb.value(QStringLiteral("shutterAngleDeg")).toDouble(180.0);
    const double phase = mb.value(QStringLiteral("shutterPhaseDeg")).toDouble(0.0);
    const int samples = mb.value(QStringLiteral("samples")).toInt(8);
    QString preset = QStringLiteral("custom");
    if (!enabled)
        preset = QStringLiteral("off");
    else
        for (const QJsonValue &v : blurPresets())
            if (std::abs(v.toObject().value(QStringLiteral("shutterAngleDeg")).toDouble() - angle) < 1e-9 && v.toObject().value(QStringLiteral("id")).toString() != QLatin1String("off"))
                preset = v.toObject().value(QStringLiteral("id")).toString();
    QString quality = QStringLiteral("custom");
    for (const QJsonValue &v : blurQualities())
        if (v.toObject().value(QStringLiteral("samples")).toInt() == samples)
            quality = v.toObject().value(QStringLiteral("id")).toString();
    QJsonArray sharp;
    for (const QJsonValue &v : doc.value(QStringLiteral("actors")).toArray()) {
        const QJsonObject a = v.toObject();
        if (isDrawn(a) && a.contains(QStringLiteral("motionBlur")) && !a.value(QStringLiteral("motionBlur")).toBool(true))
            sharp << a.value(QStringLiteral("id")).toString();
    }
    return {{QStringLiteral("enabled"), enabled}, {QStringLiteral("preset"), preset},
            {QStringLiteral("shutterAngleDeg"), angle}, {QStringLiteral("shutterPhaseDeg"), phase},
            {QStringLiteral("samples"), samples}, {QStringLiteral("quality"), quality}, {QStringLiteral("sharpActors"), sharp}};
}

Outcome setBlurPreset(const QJsonObject &doc, const QString &preset, const QString &quality, double phaseDeg,
                      const QJsonObject &params)
{
    if (!(phaseDeg >= -180.0 && phaseDeg <= 180.0))
        return fail(QStringLiteral("the shutter phase must be between -180 and 180 degrees"));
    const QJsonObject cur = blurState(doc);
    double angle = -1.0;
    for (const QJsonValue &v : blurPresets())
        if (v.toObject().value(QStringLiteral("id")).toString() == preset)
            angle = v.toObject().value(QStringLiteral("shutterAngleDeg")).toDouble();
    if (angle < 0.0)
        return fail(QStringLiteral("unknown blur preset '%1' (off, crisp, natural, long)").arg(preset));
    int samples = cur.value(QStringLiteral("samples")).toInt(8);
    if (!quality.isEmpty()) {
        samples = 0;
        for (const QJsonValue &v : blurQualities())
            if (v.toObject().value(QStringLiteral("id")).toString() == quality)
                samples = v.toObject().value(QStringLiteral("samples")).toInt();
        if (samples == 0)
            return fail(QStringLiteral("unknown blur quality '%1' (preview, normal, high)").arg(quality));
    } else if (samples != 4 && samples != 8 && samples != 16) {
        samples = 8;
    }
    if (preset == QLatin1String("off"))
        return fromEdit(edit::setShutter(doc, false, 180.0, 0.0, samples, params));
    return fromEdit(edit::setShutter(doc, true, angle, phaseDeg, samples, params));
}

QString blurCostText(int samples)
{
    if (samples <= 1)
        return QStringLiteral("Blur is off: each frame is drawn once.");
    return QStringLiteral("Each frame is drawn %1 times and averaged, so the moving parts take about %1 times longer. "
                          "Parts that stand still are drawn once.").arg(samples);
}

QString blurCompatibilityWarning(int samples, bool compatibilityMode)
{
    if (!compatibilityMode || samples < 8)
        return {};
    return QStringLiteral("This PC is running in compatibility mode, so %1 samples can be slow. "
                          "The final render still uses the number you chose.").arg(samples);
}

// ================================================================================================
// the whole scene
// ================================================================================================

QJsonObject describeScene(const QJsonObject &doc, double t, const QHash<QString, QRectF> &restBoxes, const QJsonObject &params)
{
    const Loaded l = load(doc, params);
    if (!l.scene)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), l.error}};
    const Scene &sc = *l.scene;
    QJsonObject out{{QStringLiteral("ok"), true},
                    {QStringLiteral("id"), sc.id},
                    {QStringLiteral("label"), sc.label},
                    {QStringLiteral("width"), sc.width},
                    {QStringLiteral("height"), sc.height},
                    {QStringLiteral("duration"), sc.duration},
                    {QStringLiteral("fps"), sc.fps},
                    {QStringLiteral("version"), doc.value(QStringLiteral("version")).toInt(1)},
                    {QStringLiteral("usesMotion"), bool(sc.motion)},
                    {QStringLiteral("t"), t}};
    out.insert(QStringLiteral("camera"), cameraSummary(doc, t, params));
    const QJsonArray rows = layerRows(doc, t, restBoxes, params);
    out.insert(QStringLiteral("actors"), rows);
    out.insert(QStringLiteral("blur"), blurState(doc));
    out.insert(QStringLiteral("depth"), depthRuler(doc, params));
    QJsonArray warnings;
    for (const QJsonValue &r : rows) {
        const QJsonObject o = r.toObject();
        for (const QJsonValue &w : o.value(QStringLiteral("warnings")).toArray())
            warnings << QStringLiteral("%1: %2").arg(o.value(QStringLiteral("id")).toString(), w.toString());
        if (o.value(QStringLiteral("hidden")).toBool())
            warnings << QStringLiteral("%1: too close to the camera, so it is not drawn.").arg(o.value(QStringLiteral("id")).toString());
    }
    out.insert(QStringLiteral("warnings"), warnings);
    if (sc.motion && !restBoxes.isEmpty())
        out.insert(QStringLiteral("matrices"),
                   motion::frameMatrices(sc, t, sc.duration, sc.fps, restBoxes, motion::BlurMode::Off));
    return out;
}

Outcome retimeCameraKeys(const QJsonObject &doc, double from, double to, const QJsonObject &params)
{
    const QString id = cameraId(doc);
    if (id.isEmpty())
        return fail(QStringLiteral("this scene has no camera"));
    const QJsonObject lane = cameraLane(doc, params);
    QStringList props;
    for (const QJsonValue &k : lane.value(QStringLiteral("keys")).toArray()) {
        const QJsonObject o = k.toObject();
        if (std::abs(o.value(QStringLiteral("t")).toDouble() - from) < 1e-6)
            props << o.value(QStringLiteral("property")).toString();
    }
    if (props.isEmpty())
        return fail(QStringLiteral("no camera key at %1 s").arg(from, 0, 'f', 2));
    QJsonObject cur = doc;
    for (const QString &p : std::as_const(props)) {
        const Outcome o = retimeKeyframe(cur, id, p, from, to, params);
        if (!o.ok)
            return o;
        cur = o.doc;
    }
    Outcome out;
    out.ok = true;
    out.doc = cur;
    out.info = {{QStringLiteral("moved"), int(props.size())}};
    return out;
}

} // namespace drift::scene::ui
