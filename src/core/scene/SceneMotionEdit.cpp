#include "core/scene/SceneMotionEdit.h"

#include "core/scene/SceneTitle.h"

#include <QJsonArray>
#include <QSet>

#include <cmath>

namespace drift::scene::edit {

namespace {

const QStringList &cameraProps()
{
    static const QStringList p{QStringLiteral("position"),     QStringLiteral("anchorWorld"),
                               QStringLiteral("rotationDeg"),  QStringLiteral("focalLengthPx"),
                               QStringLiteral("zoom"),         QStringLiteral("principalPointPx"),
                               QStringLiteral("nearPlanePx"),  QStringLiteral("nearFadePx")};
    return p;
}

const QStringList &actorProps()
{
    static const QStringList p{QStringLiteral("transform.anchor"),      QStringLiteral("transform.position"),
                               QStringLiteral("transform.rotationDeg"), QStringLiteral("transform.scale"),
                               QStringLiteral("transform.opacity"),     QStringLiteral("depthPx")};
    return p;
}

Result failed(const QString &e)
{
    Result r;
    r.error = e;
    return r;
}

int topIndex(const QJsonArray &actors, const QString &id)
{
    for (int i = 0; i < actors.size(); ++i)
        if (actors.at(i).toObject().value(QStringLiteral("id")).toString() == id)
            return i;
    return -1;
}

// Every actor id in the document, children of groups included (ids must stay unique).
void collectIds(const QJsonArray &actors, QSet<QString> &ids)
{
    for (const QJsonValue &v : actors) {
        const QJsonObject a = v.toObject();
        ids.insert(a.value(QStringLiteral("id")).toString());
        collectIds(a.value(QStringLiteral("children")).toArray(), ids);
    }
}

QString freshId(const QJsonObject &doc, const QString &base)
{
    QSet<QString> ids;
    collectIds(doc.value(QStringLiteral("actors")).toArray(), ids);
    if (!ids.contains(base))
        return base;
    for (int n = 2;; ++n)
        if (!ids.contains(base + QString::number(n)))
            return base + QString::number(n);
}

// Raises the version to 2 and checks the result loads.
Result finish(QJsonObject doc, const QJsonObject &params, const QString &id = {})
{
    if (doc.value(QStringLiteral("version")).toInt() < 2)
        doc.insert(QStringLiteral("version"), 2);
    QString error;
    if (!loadScene(doc, params, &error))
        return failed(error);
    Result r;
    r.ok = true;
    r.doc = doc;
    r.id = id;
    return r;
}

// The actor `id` (top level) and where its property lives: obj[key] (obj = the actor or its
// "transform"). Returns false with an error when the actor or the property is not one of the motion
// layer's.
struct Slot
{
    QJsonArray actors;
    int index = -1;
    QJsonObject actor;
    QString key;     // the last path part
    bool inTransform = false;
};

bool locate(const QJsonObject &doc, const QString &actorId, const QString &property, Slot *s, QString *error)
{
    s->actors = doc.value(QStringLiteral("actors")).toArray();
    s->index = topIndex(s->actors, actorId);
    if (s->index < 0) {
        *error = QStringLiteral("no top-level actor '%1' (children of a group follow their group)").arg(actorId);
        return false;
    }
    s->actor = s->actors.at(s->index).toObject();
    const bool camera = s->actor.value(QStringLiteral("type")).toString() == QLatin1String("camera");
    if (camera ? !cameraProps().contains(property) : !actorProps().contains(property)) {
        *error = QStringLiteral("'%1' is not an animatable property of %2 (%3)")
                     .arg(property, actorId, (camera ? cameraProps() : actorProps()).join(QStringLiteral(", ")));
        return false;
    }
    s->inTransform = property.startsWith(QLatin1String("transform."));
    s->key = s->inTransform ? property.mid(10) : property;
    return true;
}

QJsonValue readSlot(const Slot &s)
{
    return s.inTransform ? s.actor.value(QStringLiteral("transform")).toObject().value(s.key) : s.actor.value(s.key);
}

QJsonObject writeSlot(const QJsonObject &doc, Slot s, const QJsonValue &v)
{
    if (s.inTransform) {
        QJsonObject tr = s.actor.value(QStringLiteral("transform")).toObject();
        if (v.isUndefined())
            tr.remove(s.key);
        else
            tr.insert(s.key, v);
        s.actor.insert(QStringLiteral("transform"), tr);
    } else if (v.isUndefined()) {
        s.actor.remove(s.key);
    } else {
        s.actor.insert(s.key, v);
    }
    s.actors.replace(s.index, s.actor);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), s.actors);
    return out;
}

QJsonArray vec(std::initializer_list<double> v)
{
    QJsonArray a;
    for (double x : v)
        a << x;
    return a;
}

QJsonObject keys2(double t0, const QJsonValue &a, double t1, const QJsonValue &b)
{
    return {{QStringLiteral("keys"),
             QJsonArray{QJsonObject{{QStringLiteral("t"), t0}, {QStringLiteral("v"), a}, {QStringLiteral("ease"), QStringLiteral("smoothstep")}},
                        QJsonObject{{QStringLiteral("t"), t1}, {QStringLiteral("v"), b}}}}};
}

} // namespace

QStringList cameraPresets()
{
    return {QStringLiteral("static"), QStringLiteral("zoomIn"), QStringLiteral("dollyIn"), QStringLiteral("panRight"),
            QStringLiteral("handheld")};
}

Result addCamera(const QJsonObject &doc, const QString &preset, double start, double duration, const QJsonObject &params)
{
    if (!cameraPresets().contains(preset))
        return failed(QStringLiteral("unknown camera preset '%1' (%2)").arg(preset, cameraPresets().join(QStringLiteral(", "))));
    if (!(duration > 0.0))
        return failed(QStringLiteral("the move needs a duration > 0"));
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    for (const QJsonValue &v : std::as_const(actors))
        if (v.toObject().value(QStringLiteral("type")).toString() == QLatin1String("camera"))
            return failed(QStringLiteral("the scene already has a camera"));
    // The default camera sees the z = 0 plane exactly as the flat canvas (spec M4): the lens one
    // canvas width in front of the centre, with that width as the focal length.
    const QJsonObject canvas = doc.value(QStringLiteral("canvas")).toObject();
    const double w = canvas.value(QStringLiteral("width")).toDouble(1920), h = canvas.value(QStringLiteral("height")).toDouble(1080);
    const double cx = w / 2.0, cy = h / 2.0;
    QJsonObject cam{{QStringLiteral("id"), freshId(doc, QStringLiteral("camera"))},
                    {QStringLiteral("type"), QStringLiteral("camera")},
                    {QStringLiteral("active"), true},
                    {QStringLiteral("position"), vec({cx, cy, -w})},
                    {QStringLiteral("anchorWorld"), vec({cx, cy, 0.0})},
                    {QStringLiteral("rotationDeg"), vec({0.0, 0.0, 0.0})},
                    {QStringLiteral("focalLengthPx"), w},
                    {QStringLiteral("zoom"), 1.0},
                    {QStringLiteral("principalPointPx"), vec({cx, cy})},
                    {QStringLiteral("nearPlanePx"), 1.0}};
    const double t1 = start + duration;
    if (preset == QLatin1String("zoomIn")) {
        cam.insert(QStringLiteral("zoom"), keys2(start, 1.0, t1, 1.12));
    } else if (preset == QLatin1String("dollyIn")) {
        // z = 0 grows by 1.1: the lens ends at w / 1.1 (−1745.45 on a 1920 canvas, the spec's value)
        const double z1 = -std::round(w / 1.1 * 100.0) / 100.0;
        cam.insert(QStringLiteral("position"), keys2(start, vec({cx, cy, -w}), t1, vec({cx, cy, z1})));
    } else if (preset == QLatin1String("panRight")) {
        cam.insert(QStringLiteral("anchorWorld"), keys2(start, vec({cx, cy, 0.0}), t1, vec({cx + w * 100.0 / 1920.0, cy, 0.0})));
    } else if (preset == QLatin1String("handheld")) {
        cam.insert(QStringLiteral("shake"), QJsonObject{{QStringLiteral("seed"), 1},
                                                        {QStringLiteral("rateHz"), 7.0},
                                                        {QStringLiteral("positionAmp"), vec({2.0, 1.5, 0.0})},
                                                        {QStringLiteral("rotationAmpDeg"), vec({0.0, 0.0, 0.12})}});
    }
    actors.prepend(cam);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return finish(out, params, cam.value(QStringLiteral("id")).toString());
}

Result addNull(const QJsonObject &doc, const QPointF &anchor, const QString &id, const QJsonObject &params)
{
    const QString nid = id.isEmpty() ? freshId(doc, QStringLiteral("null")) : id;
    if (!id.isEmpty() && freshId(doc, id) != id)
        return failed(QStringLiteral("an actor '%1' already exists").arg(id));
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    // Before the first drawn actor: nulls draw nothing, so their place only keeps the list tidy.
    int at = 0;
    while (at < actors.size()) {
        const QString t = actors.at(at).toObject().value(QStringLiteral("type")).toString();
        if (t != QLatin1String("camera") && t != QLatin1String("null"))
            break;
        ++at;
    }
    actors.insert(at, QJsonObject{{QStringLiteral("id"), nid},
                                  {QStringLiteral("type"), QStringLiteral("null")},
                                  {QStringLiteral("transform"), QJsonObject{{QStringLiteral("anchor"), vec({anchor.x(), anchor.y()})}}}});
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return finish(out, params, nid);
}

Result setKeyframe(const QJsonObject &doc, const QString &actorId, const QString &property, double t,
                   const QJsonValue &value, const QString &ease, const QJsonObject &params)
{
    Slot s;
    QString error;
    if (!locate(doc, actorId, property, &s, &error))
        return failed(error);
    if (!std::isfinite(t) || t < 0.0)
        return failed(QStringLiteral("key time must be >= 0"));
    const QJsonValue cur = readSlot(s);
    QJsonArray keys = cur.isObject() ? cur.toObject().value(QStringLiteral("keys")).toArray() : QJsonArray();
    QJsonObject key{{QStringLiteral("t"), t}, {QStringLiteral("v"), value}};
    if (!ease.isEmpty())
        key.insert(QStringLiteral("ease"), ease);
    int at = 0;
    bool replaced = false;
    for (; at < keys.size(); ++at) {
        const double kt = keys.at(at).toObject().value(QStringLiteral("t")).toDouble();
        if (std::abs(kt - t) < 1e-6) {
            keys.replace(at, key);
            replaced = true;
            break;
        }
        if (kt > t)
            break;
    }
    if (!replaced)
        keys.insert(at, key);
    return finish(writeSlot(doc, s, QJsonObject{{QStringLiteral("keys"), keys}}), params);
}

Result removeKeyframe(const QJsonObject &doc, const QString &actorId, const QString &property, double t,
                      const QJsonObject &params)
{
    Slot s;
    QString error;
    if (!locate(doc, actorId, property, &s, &error))
        return failed(error);
    const QJsonValue cur = readSlot(s);
    QJsonArray keys = cur.toObject().value(QStringLiteral("keys")).toArray();
    for (int i = 0; i < keys.size(); ++i) {
        const QJsonObject k = keys.at(i).toObject();
        if (std::abs(k.value(QStringLiteral("t")).toDouble() - t) >= 1e-6)
            continue;
        keys.removeAt(i);
        const QJsonValue next = keys.isEmpty() ? k.value(QStringLiteral("v")) : QJsonValue(QJsonObject{{QStringLiteral("keys"), keys}});
        return finish(writeSlot(doc, s, next), params);
    }
    return failed(QStringLiteral("%1.%2 has no key at %3 s").arg(actorId, property).arg(t));
}

Result setValue(const QJsonObject &doc, const QString &actorId, const QString &property, const QJsonValue &value,
                const QJsonObject &params)
{
    Slot s;
    QString error;
    if (!locate(doc, actorId, property, &s, &error))
        return failed(error);
    return finish(writeSlot(doc, s, value), params);
}

Result setParent(const QJsonObject &doc, const QString &childId, const QString &parentId, double offsetFrames,
                 const QJsonObject &params)
{
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const int i = topIndex(actors, childId);
    if (i < 0)
        return failed(QStringLiteral("no top-level actor '%1' (children of a group follow their group)").arg(childId));
    QJsonObject a = actors.at(i).toObject();
    if (parentId.isEmpty()) {
        a.remove(QStringLiteral("parent"));
        a.remove(QStringLiteral("parentTimeOffsetFrames"));
    } else {
        if (parentId == childId)
            return failed(QStringLiteral("%1 cannot be its own parent").arg(childId));
        a.insert(QStringLiteral("parent"), parentId);
        if (offsetFrames != 0.0)
            a.insert(QStringLiteral("parentTimeOffsetFrames"), offsetFrames);
        else
            a.remove(QStringLiteral("parentTimeOffsetFrames"));
    }
    actors.replace(i, a);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return finish(out, params); // a missing parent, a cycle or the camera is refused by the loader
}

Result setShutter(const QJsonObject &doc, bool enabled, double angleDeg, double phaseDeg, int samples, const QJsonObject &params)
{
    QJsonObject out = doc;
    out.insert(QStringLiteral("motionBlur"), QJsonObject{{QStringLiteral("enabled"), enabled},
                                                         {QStringLiteral("shutterAngleDeg"), angleDeg},
                                                         {QStringLiteral("shutterPhaseDeg"), phaseDeg},
                                                         {QStringLiteral("samples"), samples}});
    return finish(out, params);
}

Result setActorMotionBlur(const QJsonObject &doc, const QString &actorId, bool on, const QJsonObject &params)
{
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const int i = topIndex(actors, actorId);
    if (i < 0)
        return failed(QStringLiteral("no top-level actor '%1'").arg(actorId));
    QJsonObject a = actors.at(i).toObject();
    if (on)
        a.remove(QStringLiteral("motionBlur"));
    else
        a.insert(QStringLiteral("motionBlur"), false);
    actors.replace(i, a);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return finish(out, params);
}

Result setDepth(const QJsonObject &doc, const QString &actorId, double depthPx, const QJsonObject &params)
{
    if (!std::isfinite(depthPx))
        return failed(QStringLiteral("depthPx must be a number"));
    return setValue(doc, actorId, QStringLiteral("depthPx"), depthPx, params);
}

Result convertToNull(const QJsonObject &doc, const QString &actorId, const QJsonObject &params)
{
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const int i = topIndex(actors, actorId);
    if (i < 0)
        return failed(QStringLiteral("no top-level actor '%1'").arg(actorId));
    const QJsonObject a = actors.at(i).toObject();
    const QString type = a.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("camera"))
        return failed(QStringLiteral("the camera cannot become a null"));
    QJsonObject n{{QStringLiteral("id"), actorId}, {QStringLiteral("type"), QStringLiteral("null")}};
    for (const char *k : {"transform", "parent", "parentTimeOffsetFrames"})
        if (a.contains(QLatin1String(k)))
            n.insert(QLatin1String(k), a.value(QLatin1String(k)));
    actors.replace(i, n);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return finish(out, params);
}

} // namespace drift::scene::edit
