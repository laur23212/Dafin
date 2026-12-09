#include "core/scene/SceneMaskEdit.h"

#include "core/scene/SceneMaskKernel.h"
#include "core/scene/SceneMotion.h"
#include "core/scene/SceneTitle.h"

#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>

namespace drift::scene::edit {

namespace {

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

bool isDrawnType(const QString &type)
{
    return type != QLatin1String("camera") && type != QLatin1String("null");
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

struct Slot
{
    QJsonArray actors;
    int ai = -1;
    QJsonObject actor;
    QJsonArray masks;
    int mi = -1; // -1: not asked for
    QJsonObject mask;
};

bool locate(const QJsonObject &doc, const QString &actorId, const QString &maskId, Slot *s, QString *error)
{
    s->actors = doc.value(QStringLiteral("actors")).toArray();
    s->ai = topIndex(s->actors, actorId);
    if (s->ai < 0) {
        *error = QStringLiteral("no top-level actor '%1' (children of a group follow their group)").arg(actorId);
        return false;
    }
    s->actor = s->actors.at(s->ai).toObject();
    if (!isDrawnType(s->actor.value(QStringLiteral("type")).toString())) {
        *error = QStringLiteral("'%1' draws nothing; masks and mattes need a drawing actor").arg(actorId);
        return false;
    }
    s->masks = s->actor.value(QStringLiteral("masks")).toArray();
    if (maskId.isEmpty())
        return true;
    for (int i = 0; i < s->masks.size(); ++i) {
        if (s->masks.at(i).toObject().value(QStringLiteral("id")).toString() == maskId) {
            s->mi = i;
            s->mask = s->masks.at(i).toObject();
            return true;
        }
    }
    *error = QStringLiteral("no mask '%1' on %2").arg(maskId, actorId);
    return false;
}

QJsonObject write(const QJsonObject &doc, Slot s)
{
    if (s.mi >= 0 && s.mi < s.masks.size())
        s.masks.replace(s.mi, s.mask);
    if (s.masks.isEmpty())
        s.actor.remove(QStringLiteral("masks"));
    else
        s.actor.insert(QStringLiteral("masks"), s.masks);
    s.actors.replace(s.ai, s.actor);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), s.actors);
    return out;
}

QString freshMaskId(const QJsonArray &masks, const QString &base = QString())
{
    QSet<QString> ids;
    for (const QJsonValue &m : masks)
        ids.insert(m.toObject().value(QStringLiteral("id")).toString());
    if (!base.isEmpty()) {
        if (!ids.contains(base))
            return base;
        for (int n = 2;; ++n)
            if (!ids.contains(base + QString::number(n)))
                return base + QString::number(n);
    }
    for (int n = 1;; ++n)
        if (!ids.contains(QStringLiteral("mask%1").arg(n)))
            return QStringLiteral("mask%1").arg(n);
}

bool isKeyed(const QJsonValue &v)
{
    return v.isObject() && v.toObject().contains(QStringLiteral("keys"));
}

QJsonValue defaultFor(const QString &property)
{
    if (property == QLatin1String("opacity"))
        return 1.0;
    return 0.0; // feather, expansion, rotationDeg
}

bool isShapeProperty(const QString &p)
{
    return p == QLatin1String("box") || p == QLatin1String("center") || p == QLatin1String("radii") || p == QLatin1String("points");
}

QJsonValue point(double x, double y)
{
    return QJsonArray{x, y};
}

// ---- Ramer-Douglas-Peucker ---------------------------------------------------------------------------
struct P2
{
    double x, y;
};

double segDistance(const P2 &p, const P2 &a, const P2 &b)
{
    const double dx = b.x - a.x, dy = b.y - a.y;
    const double len2 = dx * dx + dy * dy;
    if (len2 == 0.0)
        return std::hypot(p.x - a.x, p.y - a.y);
    double u = ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2;
    u = std::min(1.0, std::max(0.0, u));
    return std::hypot(p.x - (a.x + u * dx), p.y - (a.y + u * dy));
}

std::vector<P2> rdp(const std::vector<P2> &pts, double tol)
{
    const int n = int(pts.size());
    if (n < 3)
        return pts;
    std::vector<char> keep(size_t(n), 0);
    keep[0] = keep[size_t(n - 1)] = 1;
    std::vector<std::pair<int, int>> stack{{0, n - 1}};
    while (!stack.empty()) {
        const auto [a, b] = stack.back();
        stack.pop_back();
        double worst = -1.0;
        int at = -1;
        for (int i = a + 1; i < b; ++i) {
            const double d = segDistance(pts[size_t(i)], pts[size_t(a)], pts[size_t(b)]);
            if (d > worst) {
                worst = d;
                at = i;
            }
        }
        if (at >= 0 && worst > tol) {
            keep[size_t(at)] = 1;
            stack.push_back({a, at});
            stack.push_back({at, b});
        }
    }
    std::vector<P2> out;
    for (int i = 0; i < n; ++i)
        if (keep[size_t(i)])
            out.push_back(pts[size_t(i)]);
    return out;
}

} // namespace

QStringList maskShapes()
{
    return {QStringLiteral("rect"), QStringLiteral("ellipse"), QStringLiteral("path")};
}

QStringList maskModes()
{
    return {QStringLiteral("add"), QStringLiteral("subtract"), QStringLiteral("intersect")};
}

QStringList matteModes()
{
    return {QStringLiteral("alpha"), QStringLiteral("luma")};
}

QStringList maskKeyedProperties()
{
    return {QStringLiteral("box"),     QStringLiteral("center"),  QStringLiteral("radii"),   QStringLiteral("points"),
            QStringLiteral("rotationDeg"), QStringLiteral("feather"), QStringLiteral("expansion"), QStringLiteral("opacity")};
}

QStringList maskPlainProperties()
{
    return {QStringLiteral("mode"), QStringLiteral("enabled"), QStringLiteral("invert")};
}

QJsonArray simplifyStroke(const QJsonArray &points, double tolerancePx)
{
    std::vector<P2> pts;
    for (const QJsonValue &v : points) {
        const QJsonArray p = v.toArray();
        if (p.size() != 2 || !p.at(0).isDouble() || !p.at(1).isDouble())
            continue;
        const P2 q{p.at(0).toDouble(), p.at(1).toDouble()};
        if (!pts.empty() && std::hypot(q.x - pts.back().x, q.y - pts.back().y) < 1e-9)
            continue; // a repeated sample
        pts.push_back(q);
    }
    if (pts.size() > 1 && std::hypot(pts.front().x - pts.back().x, pts.front().y - pts.back().y) < 1e-9)
        pts.pop_back(); // the stroke closed itself: the outline closes anyway
    if (pts.size() < 3)
        return {};
    double tol = std::max(0.0, tolerancePx);
    std::vector<P2> out = rdp(pts, tol);
    for (int guard = 0; int(out.size()) > maskkernel::kMaxPoints && guard < 40; ++guard) {
        tol = tol * 1.5 + 0.5;
        out = rdp(pts, tol);
    }
    if (out.size() < 3) // a straight scribble: keep the stroke's extremes and its middle
        out = {pts.front(), pts[pts.size() / 2], pts.back()};
    if (int(out.size()) > maskkernel::kMaxPoints)
        out.resize(size_t(maskkernel::kMaxPoints));
    QJsonArray a;
    for (const P2 &p : out)
        a.append(point(p.x, p.y));
    return a;
}

QJsonObject defaultMaskGeometry(const QJsonObject &doc, const QString &actorId, const QString &shape)
{
    const QJsonObject canvas = doc.value(QStringLiteral("canvas")).toObject();
    const double cw = canvas.value(QStringLiteral("width")).toDouble(1920), ch = canvas.value(QStringLiteral("height")).toDouble(1080);
    double x0 = cw * 0.25, y0 = ch * 0.25, x1 = cw * 0.75, y1 = ch * 0.75;
    const QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const int i = topIndex(actors, actorId);
    if (i >= 0) {
        const QJsonArray box = actors.at(i).toObject().value(QStringLiteral("box")).toArray();
        if (box.size() == 4 && box.at(2).toDouble() > box.at(0).toDouble() && box.at(3).toDouble() > box.at(1).toDouble()) {
            x0 = box.at(0).toDouble();
            y0 = box.at(1).toDouble();
            x1 = box.at(2).toDouble();
            y1 = box.at(3).toDouble();
        }
    }
    const double ix = (x1 - x0) * 0.08, iy = (y1 - y0) * 0.08;
    x0 += ix;
    x1 -= ix;
    y0 += iy;
    y1 -= iy;
    const auto r1 = [](double v) { return std::round(v * 10.0) / 10.0; };
    if (shape == QLatin1String("ellipse"))
        return {{QStringLiteral("center"), QJsonArray{r1((x0 + x1) / 2.0), r1((y0 + y1) / 2.0)}},
                {QStringLiteral("radii"), QJsonArray{r1((x1 - x0) / 2.0), r1((y1 - y0) / 2.0)}}};
    if (shape == QLatin1String("path"))
        return {{QStringLiteral("points"), QJsonArray{point(r1(x0), r1(y0)), point(r1(x1), r1(y0)), point(r1(x1), r1(y1)), point(r1(x0), r1(y1))}}};
    return {{QStringLiteral("box"), QJsonArray{r1(x0), r1(y0), r1(x1), r1(y1)}}};
}

Result addMask(const QJsonObject &doc, const QString &actorId, const QString &shape, const QJsonObject &geometry,
               const QJsonObject &props, const QString &id, const QJsonObject &params)
{
    if (!maskShapes().contains(shape))
        return failed(QStringLiteral("unknown mask shape '%1' (%2)").arg(shape, maskShapes().join(QStringLiteral(", "))));
    Slot s;
    QString error;
    if (!locate(doc, actorId, {}, &s, &error))
        return failed(error);
    if (!id.isEmpty()) {
        for (const QJsonValue &m : std::as_const(s.masks))
            if (m.toObject().value(QStringLiteral("id")).toString() == id)
                return failed(QStringLiteral("%1 already has a mask '%2'").arg(actorId, id));
    }
    QJsonObject mask{{QStringLiteral("id"), id.isEmpty() ? freshMaskId(s.masks) : id}, {QStringLiteral("shape"), shape}};
    const QJsonObject geo = geometry.isEmpty() ? defaultMaskGeometry(doc, actorId, shape) : geometry;
    for (auto it = geo.begin(); it != geo.end(); ++it)
        mask.insert(it.key(), it.value());
    for (const char *k : {"mode", "feather", "expansion", "opacity", "invert", "enabled"})
        if (props.contains(QLatin1String(k)))
            mask.insert(QLatin1String(k), props.value(QLatin1String(k)));
    if (s.masks.isEmpty()) {
        const QString mode = mask.value(QStringLiteral("mode")).toString(QStringLiteral("add"));
        if (mode != QLatin1String("add"))
            return failed(QStringLiteral("the first mask must be \"add\"; add a mask in add mode first"));
    }
    if (mask.value(QStringLiteral("mode")).toString() == QLatin1String("add"))
        mask.remove(QStringLiteral("mode")); // the default stays out of the file
    s.masks.append(mask);
    return finish(write(doc, s), params, mask.value(QStringLiteral("id")).toString());
}

Result setMaskProperty(const QJsonObject &doc, const QString &actorId, const QString &maskId, const QString &property,
                       const QJsonValue &value, double t, bool key, const QString &ease, const QJsonObject &params)
{
    Slot s;
    QString error;
    if (!locate(doc, actorId, maskId, &s, &error))
        return failed(error);
    if (maskPlainProperties().contains(property)) {
        if (property == QLatin1String("mode")) {
            if (!value.isString() || !maskModes().contains(value.toString()))
                return failed(QStringLiteral("mode must be one of %1").arg(maskModes().join(QStringLiteral(", "))));
            if (value.toString() == QLatin1String("add"))
                s.mask.remove(QStringLiteral("mode"));
            else
                s.mask.insert(QStringLiteral("mode"), value);
        } else {
            if (!value.isBool())
                return failed(QStringLiteral("%1 must be true or false").arg(property));
            if (value.toBool() == (property == QLatin1String("enabled")))
                s.mask.remove(property); // the default stays out of the file
            else
                s.mask.insert(property, value);
        }
        return finish(write(doc, s), params);
    }
    if (!maskKeyedProperties().contains(property))
        return failed(QStringLiteral("'%1' is not a mask property (%2)")
                          .arg(property, (maskPlainProperties() + maskKeyedProperties()).join(QStringLiteral(", "))));
    if (value.isUndefined() || value.isNull())
        return failed(QStringLiteral("'value' is required"));
    const QJsonValue cur = s.mask.contains(property) ? s.mask.value(property) : defaultFor(property);
    if (!key) {
        if (isKeyed(cur))
            return failed(QStringLiteral("%1 is animated; record a key with key=true, or remove its keys first").arg(property));
        s.mask.insert(property, value);
        return finish(write(doc, s), params);
    }
    if (!std::isfinite(t) || t < 0.0)
        return failed(QStringLiteral("key time must be >= 0"));
    QJsonArray keys;
    if (isKeyed(cur)) {
        keys = cur.toObject().value(QStringLiteral("keys")).toArray();
    } else if (t > 1e-6) {
        keys.append(QJsonObject{{QStringLiteral("t"), 0.0}, {QStringLiteral("v"), cur}, {QStringLiteral("ease"), ease}});
    }
    QJsonObject k{{QStringLiteral("t"), t}, {QStringLiteral("v"), value}};
    if (!ease.isEmpty())
        k.insert(QStringLiteral("ease"), ease);
    int at = 0;
    bool replaced = false;
    for (; at < keys.size(); ++at) {
        const double kt = keys.at(at).toObject().value(QStringLiteral("t")).toDouble();
        if (std::abs(kt - t) < 1e-6) {
            keys.replace(at, k);
            replaced = true;
            break;
        }
        if (kt > t)
            break;
    }
    if (!replaced)
        keys.insert(at, k);
    s.mask.insert(property, QJsonObject{{QStringLiteral("keys"), keys}});
    return finish(write(doc, s), params);
}

Result removeMaskKeyframe(const QJsonObject &doc, const QString &actorId, const QString &maskId, const QString &property,
                          double t, const QJsonObject &params)
{
    Slot s;
    QString error;
    if (!locate(doc, actorId, maskId, &s, &error))
        return failed(error);
    if (!maskKeyedProperties().contains(property))
        return failed(QStringLiteral("'%1' is not an animatable mask property (%2)")
                          .arg(property, maskKeyedProperties().join(QStringLiteral(", "))));
    QJsonArray keys = s.mask.value(property).toObject().value(QStringLiteral("keys")).toArray();
    for (int i = 0; i < keys.size(); ++i) {
        const QJsonObject k = keys.at(i).toObject();
        if (std::abs(k.value(QStringLiteral("t")).toDouble() - t) >= 1e-6)
            continue;
        keys.removeAt(i);
        // One key left means nothing moves any more: the property becomes that constant.
        s.mask.insert(property, keys.isEmpty() ? k.value(QStringLiteral("v"))
                                : keys.size() == 1 ? keys.at(0).toObject().value(QStringLiteral("v"))
                                                   : QJsonValue(QJsonObject{{QStringLiteral("keys"), keys}}));
        return finish(write(doc, s), params);
    }
    return failed(QStringLiteral("%1 of %2 has no key at %3 s").arg(property, maskId).arg(t));
}

Result editMaskPoint(const QJsonObject &doc, const QString &actorId, const QString &maskId, const QString &op, int index,
                     double x, double y, double t, bool key, const QJsonObject &params)
{
    Slot s;
    QString error;
    if (!locate(doc, actorId, maskId, &s, &error))
        return failed(error);
    if (s.mask.value(QStringLiteral("shape")).toString() != QLatin1String("path"))
        return failed(QStringLiteral("only a path mask has points; %1 is a %2").arg(maskId, s.mask.value(QStringLiteral("shape")).toString()));
    const QJsonValue cur = s.mask.value(QStringLiteral("points"));
    const bool keyed = isKeyed(cur);
    const QJsonArray constant = keyed ? QJsonArray() : cur.toArray();
    const int n = keyed ? cur.toObject().value(QStringLiteral("keys")).toArray().first().toObject().value(QStringLiteral("v")).toArray().size()
                        : constant.size();
    if (op != QLatin1String("move") && op != QLatin1String("insert") && op != QLatin1String("delete"))
        return failed(QStringLiteral("op must be move, insert or delete"));
    if (index < 0 || index >= n)
        return failed(QStringLiteral("point %1 does not exist (the path has %2 points)").arg(index).arg(n));
    const auto mid = [](const QJsonArray &p, int i) {
        const QJsonArray a = p.at(i).toArray(), b = p.at((i + 1) % p.size()).toArray();
        return point((a.at(0).toDouble() + b.at(0).toDouble()) / 2.0, (a.at(1).toDouble() + b.at(1).toDouble()) / 2.0);
    };
    if (op == QLatin1String("move")) {
        if (!std::isfinite(x) || !std::isfinite(y))
            return failed(QStringLiteral("move needs x and y"));
        // The path as drawn at time t (the keys' own interpolation), with the point moved.
        QString err;
        const std::optional<Scene> sc = loadScene(doc, params, &err);
        if (!sc)
            return failed(err);
        QJsonArray now;
        if (sc->motion && sc->motion->nodes.contains(actorId)) {
            for (const motion::MaskDef &d : sc->motion->nodes.value(actorId).masks) {
                if (d.id != maskId)
                    continue;
                const maskkernel::Mask at = motion::maskAt(d, t);
                for (const maskkernel::Pt &p : at.points)
                    now.append(point(p[0], p[1]));
            }
        }
        if (now.size() != n)
            return failed(QStringLiteral("could not read the path of %1").arg(maskId));
        now.replace(index, point(x, y));
        return setMaskProperty(doc, actorId, maskId, QStringLiteral("points"), now, t, keyed || key, QStringLiteral("smoothstep"), params);
    }
    const auto edit = [&](const QJsonArray &pts) {
        QJsonArray out;
        for (int i = 0; i < pts.size(); ++i) {
            if (op == QLatin1String("delete") && i == index)
                continue;
            out.append(pts.at(i));
            if (op == QLatin1String("insert") && i == index)
                out.append(!keyed && std::isfinite(x) && std::isfinite(y) ? point(x, y) : mid(pts, i));
        }
        return out;
    };
    if (op == QLatin1String("delete") && n <= 3)
        return failed(QStringLiteral("a path needs at least 3 points"));
    if (op == QLatin1String("insert") && n >= maskkernel::kMaxPoints)
        return failed(QStringLiteral("a path has at most %1 points").arg(maskkernel::kMaxPoints));
    if (keyed) {
        QJsonArray keys = cur.toObject().value(QStringLiteral("keys")).toArray();
        for (int i = 0; i < keys.size(); ++i) {
            QJsonObject k = keys.at(i).toObject();
            k.insert(QStringLiteral("v"), edit(k.value(QStringLiteral("v")).toArray()));
            keys.replace(i, k);
        }
        s.mask.insert(QStringLiteral("points"), QJsonObject{{QStringLiteral("keys"), keys}});
    } else {
        s.mask.insert(QStringLiteral("points"), edit(constant));
    }
    return finish(write(doc, s), params);
}

Result removeMask(const QJsonObject &doc, const QString &actorId, const QString &maskId, const QJsonObject &params)
{
    Slot s;
    QString error;
    if (!locate(doc, actorId, maskId, &s, &error))
        return failed(error);
    s.masks.removeAt(s.mi);
    s.mi = -1;
    // The new first mask seeds the others: it must be "add" (the file's rule), so it is made one.
    if (!s.masks.isEmpty()) {
        QJsonObject first = s.masks.at(0).toObject();
        if (first.contains(QStringLiteral("mode"))) {
            first.remove(QStringLiteral("mode"));
            s.masks.replace(0, first);
        }
    }
    return finish(write(doc, s), params);
}

Result duplicateMask(const QJsonObject &doc, const QString &actorId, const QString &maskId, const QJsonObject &params)
{
    Slot s;
    QString error;
    if (!locate(doc, actorId, maskId, &s, &error))
        return failed(error);
    if (s.masks.size() >= maskkernel::kMaxMasks)
        return failed(QStringLiteral("an actor has at most %1 masks").arg(maskkernel::kMaxMasks));
    QJsonObject copy = s.mask;
    const QString id = freshMaskId(s.masks, maskId);
    copy.insert(QStringLiteral("id"), id);
    s.masks.insert(s.mi + 1, copy);
    s.mi = -1;
    return finish(write(doc, s), params, id);
}

Result moveMask(const QJsonObject &doc, const QString &actorId, const QString &maskId, int toIndex, const QJsonObject &params)
{
    Slot s;
    QString error;
    if (!locate(doc, actorId, maskId, &s, &error))
        return failed(error);
    const int to = std::min(std::max(toIndex, 0), int(s.masks.size()) - 1);
    if (to == s.mi)
        return finish(doc, params);
    s.masks.removeAt(s.mi);
    s.masks.insert(to, s.mask);
    s.mi = -1;
    const QJsonObject first = s.masks.at(0).toObject();
    if (first.value(QStringLiteral("mode")).toString(QStringLiteral("add")) != QLatin1String("add"))
        return failed(QStringLiteral("the first mask must be \"add\": set '%1' to add first, or move another mask there")
                          .arg(first.value(QStringLiteral("id")).toString()));
    return finish(write(doc, s), params);
}

Result resetMask(const QJsonObject &doc, const QString &actorId, const QString &maskId, const QString &group,
                 const QJsonObject &params)
{
    Slot s;
    QString error;
    if (!locate(doc, actorId, maskId, &s, &error))
        return failed(error);
    if (group == QLatin1String("edge")) {
        s.mask.remove(QStringLiteral("feather"));
        s.mask.remove(QStringLiteral("expansion"));
    } else if (group == QLatin1String("blend")) {
        for (const char *k : {"mode", "opacity", "invert", "enabled"})
            s.mask.remove(QLatin1String(k));
    } else if (group == QLatin1String("shape")) {
        const QString shape = s.mask.value(QStringLiteral("shape")).toString();
        for (const char *k : {"box", "center", "radii", "points", "rotationDeg"})
            s.mask.remove(QLatin1String(k));
        const QJsonObject geo = defaultMaskGeometry(doc, actorId, shape);
        for (auto it = geo.begin(); it != geo.end(); ++it)
            s.mask.insert(it.key(), it.value());
    } else {
        return failed(QStringLiteral("group must be edge, blend or shape"));
    }
    if (s.mi == 0)
        s.mask.remove(QStringLiteral("mode"));
    return finish(write(doc, s), params);
}

QString layerAbove(const QJsonObject &doc, const QString &actorId)
{
    const QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const int i = topIndex(actors, actorId);
    if (i < 0)
        return {};
    for (int j = i + 1; j < actors.size(); ++j) {
        const QJsonObject a = actors.at(j).toObject();
        if (isDrawnType(a.value(QStringLiteral("type")).toString()))
            return a.value(QStringLiteral("id")).toString();
    }
    return {};
}

Result setMatte(const QJsonObject &doc, const QString &actorId, const QString &sourceIn, const QString &mode, bool invert,
                bool hideSource, bool enabled, const QJsonObject &params)
{
    Slot s;
    QString error;
    if (!locate(doc, actorId, {}, &s, &error))
        return failed(error);
    if (!matteModes().contains(mode))
        return failed(QStringLiteral("matte mode must be one of %1").arg(matteModes().join(QStringLiteral(", "))));
    QString source = sourceIn;
    if (source == QLatin1String("above")) {
        source = layerAbove(doc, actorId);
        if (source.isEmpty())
            return failed(QStringLiteral("there is no layer above %1 to use as a matte").arg(actorId));
    }
    if (topIndex(s.actors, source) < 0)
        return failed(QStringLiteral("no top-level actor '%1' to use as a matte").arg(source));
    QJsonObject m{{QStringLiteral("source"), source}, {QStringLiteral("mode"), mode}};
    if (invert)
        m.insert(QStringLiteral("invert"), true);
    if (!hideSource)
        m.insert(QStringLiteral("hideSource"), false);
    if (!enabled)
        m.insert(QStringLiteral("enabled"), false);
    s.actor.insert(QStringLiteral("matte"), m);
    s.actors.replace(s.ai, s.actor);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), s.actors);
    return finish(out, params, source);
}

Result clearMatte(const QJsonObject &doc, const QString &actorId, const QJsonObject &params)
{
    Slot s;
    QString error;
    if (!locate(doc, actorId, {}, &s, &error))
        return failed(error);
    if (!s.actor.contains(QStringLiteral("matte")))
        return failed(QStringLiteral("%1 has no matte").arg(actorId));
    s.actor.remove(QStringLiteral("matte"));
    s.actors.replace(s.ai, s.actor);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), s.actors);
    return finish(out, params);
}

} // namespace drift::scene::edit
