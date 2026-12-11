#include "core/scene/SceneShapesEdit.h"

#include "core/scene/SceneTitle.h"

#include <QSet>

#include <cmath>

namespace drift::scene::edit {

namespace {

Result failed(const QString &e)
{
    Result r;
    r.error = e;
    return r;
}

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

QJsonArray pt(double x, double y)
{
    return QJsonArray{x, y};
}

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

// The top-level path actor `id`: its index in `actors`, or an error.
struct Found
{
    QJsonArray actors;
    int index = -1;
    QJsonObject actor;
    QString error;
};

Found findPath(const QJsonObject &doc, const QString &id)
{
    Found f;
    f.actors = doc.value(QStringLiteral("actors")).toArray();
    for (int i = 0; i < f.actors.size(); ++i)
        if (f.actors.at(i).toObject().value(QStringLiteral("id")).toString() == id) {
            f.index = i;
            f.actor = f.actors.at(i).toObject();
            break;
        }
    if (f.index < 0)
        f.error = QStringLiteral("there is no actor '%1'").arg(id);
    else if (f.actor.value(QStringLiteral("type")).toString() != QLatin1String("path"))
        f.error = QStringLiteral("'%1' is not a path actor").arg(id);
    return f;
}

Result store(const QJsonObject &doc, Found f, const QJsonObject &actor, const QJsonObject &params)
{
    f.actors.replace(f.index, actor);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), f.actors);
    return finish(out, params, actor.value(QStringLiteral("id")).toString());
}

// "points" (corner nodes) become "nodes" so a handle can be added; the contour list is not used by
// the pen tool, so these edits address the actor's own nodes.
QJsonArray nodesOf(const QJsonObject &actor)
{
    if (actor.contains(QStringLiteral("nodes")))
        return actor.value(QStringLiteral("nodes")).toArray();
    QJsonArray out;
    for (const QJsonValue &v : actor.value(QStringLiteral("points")).toArray())
        out << QJsonObject{{QStringLiteral("p"), v}};
    return out;
}

QJsonObject withNodes(QJsonObject actor, const QJsonArray &nodes)
{
    actor.remove(QStringLiteral("points"));
    actor.insert(QStringLiteral("nodes"), nodes);
    return actor;
}

bool isZero(const QPointF &p)
{
    return p.x() == 0.0 && p.y() == 0.0;
}

QJsonObject repeater(int count, const QJsonObject &more)
{
    QJsonObject o{{QStringLiteral("type"), QStringLiteral("repeater")}, {QStringLiteral("count"), count}};
    for (auto it = more.begin(); it != more.end(); ++it)
        o.insert(it.key(), it.value());
    return o;
}

QJsonObject keys(double v0, double v1)
{
    return QJsonObject{{QStringLiteral("keys"),
                        QJsonArray{QJsonObject{{QStringLiteral("t"), 0}, {QStringLiteral("v"), v0}},
                                   QJsonObject{{QStringLiteral("t"), 2}, {QStringLiteral("v"), v1},
                                               {QStringLiteral("ease"), QStringLiteral("easeOutCubic")}}}}};
}

// Dafin's white: the scene's own WHITE when its palette has one, else the house white the palette
// usually holds. Golden scenes such as Beyond have no palette, so a bare "WHITE" would not load there.
QJsonValue whiteOf(const QJsonObject &doc)
{
    if (doc.value(QStringLiteral("palette")).toObject().contains(QStringLiteral("WHITE")))
        return QStringLiteral("WHITE");
    return QJsonArray{242, 243, 240};
}

bool repeaterType(const QJsonValue &v)
{
    return v.toObject().value(QStringLiteral("type")).toString() == QLatin1String("repeater");
}

} // namespace

QStringList operatorPresets()
{
    return {QStringLiteral("radialBurst"), QStringLiteral("grid"), QStringLiteral("trail"), QStringLiteral("ripple")};
}

QJsonArray presetOperators(const QString &preset)
{
    if (preset == QLatin1String("radialBurst"))
        return {repeater(12, {{QStringLiteral("rotationStepDeg"), 30}, {QStringLiteral("opacityStep"), -0.04}})};
    if (preset == QLatin1String("grid"))
        return {repeater(6, {{QStringLiteral("positionStep"), pt(160, 0)}, {QStringLiteral("opacityStep"), -0.05}}),
                repeater(4, {{QStringLiteral("positionStep"), pt(0, 160)}, {QStringLiteral("scaleStep"), -0.06}})};
    if (preset == QLatin1String("trail"))
        return {repeater(10, {{QStringLiteral("positionStep"), pt(-110, 40)},
                              {QStringLiteral("scaleStep"), -0.08},
                              {QStringLiteral("opacityStep"), -0.09}})};
    if (preset == QLatin1String("ripple"))
        return {repeater(5, {{QStringLiteral("scaleStep"), keys(0.0, 0.7)}, {QStringLiteral("opacityStep"), -0.2}})};
    return {};
}

Result addPath(const QJsonObject &doc, const QList<QPointF> &points, bool closed, const QString &id, const QJsonObject &params)
{
    if (points.size() < (closed ? 3 : 2))
        return failed(QStringLiteral("a path needs at least %1 points").arg(closed ? 3 : 2));
    const QString nid = id.isEmpty() ? freshId(doc, QStringLiteral("path")) : id;
    if (!id.isEmpty() && freshId(doc, id) != id)
        return failed(QStringLiteral("an actor '%1' already exists").arg(id));
    QJsonArray pts;
    for (const QPointF &p : points)
        pts << pt(p.x(), p.y());
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    actors.append(QJsonObject{{QStringLiteral("id"), nid},
                              {QStringLiteral("type"), QStringLiteral("path")},
                              {QStringLiteral("closed"), closed},
                              {QStringLiteral("points"), pts},
                              {QStringLiteral("stroke"), QJsonObject{{QStringLiteral("color"), whiteOf(doc)},
                                                                      {QStringLiteral("width"), 8},
                                                                      {QStringLiteral("cap"), QStringLiteral("round")},
                                                                      {QStringLiteral("join"), QStringLiteral("round")}}}});
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return finish(out, params, nid);
}

Result setNode(const QJsonObject &doc, const QString &actorId, int index, const QPointF &p, const QPointF &handleIn,
               const QPointF &handleOut, const QJsonObject &params)
{
    const Found f = findPath(doc, actorId);
    if (f.index < 0 || !f.error.isEmpty())
        return failed(f.error);
    QJsonArray nodes = nodesOf(f.actor);
    if (index < -1 || index >= nodes.size())
        return failed(QStringLiteral("node %1 does not exist (0..%2)").arg(index).arg(nodes.size() - 1));
    QJsonObject n = index >= 0 ? nodes.at(index).toObject() : QJsonObject();
    n.insert(QStringLiteral("p"), pt(p.x(), p.y()));
    for (const auto &h : {std::make_pair(QStringLiteral("in"), handleIn), std::make_pair(QStringLiteral("out"), handleOut)}) {
        if (!isZero(h.second))
            n.insert(h.first, pt(h.second.x(), h.second.y()));
        else if (index < 0 || !n.contains(h.first))
            n.remove(h.first);
    }
    if (index < 0)
        nodes.append(n);
    else
        nodes.replace(index, n);
    return store(doc, f, withNodes(f.actor, nodes), params);
}

Result removeNode(const QJsonObject &doc, const QString &actorId, int index, const QJsonObject &params)
{
    const Found f = findPath(doc, actorId);
    if (f.index < 0 || !f.error.isEmpty())
        return failed(f.error);
    QJsonArray nodes = nodesOf(f.actor);
    if (index < 0 || index >= nodes.size())
        return failed(QStringLiteral("node %1 does not exist").arg(index));
    nodes.removeAt(index);
    return store(doc, f, withNodes(f.actor, nodes), params);
}

Result setClosed(const QJsonObject &doc, const QString &actorId, bool closed, const QJsonObject &params)
{
    const Found f = findPath(doc, actorId);
    if (f.index < 0 || !f.error.isEmpty())
        return failed(f.error);
    QJsonObject a = f.actor;
    a.insert(QStringLiteral("closed"), closed);
    return store(doc, f, a, params);
}

Result setStroke(const QJsonObject &doc, const QString &actorId, const QJsonObject &stroke, const QJsonObject &params)
{
    const Found f = findPath(doc, actorId);
    if (f.index < 0 || !f.error.isEmpty())
        return failed(f.error);
    QJsonObject s = f.actor.value(QStringLiteral("stroke")).toObject();
    for (auto it = stroke.begin(); it != stroke.end(); ++it) {
        if (it.value().isNull())
            s.remove(it.key()); // back to the default
        else if (it.key() == QLatin1String("color") && it.value().toString() == QLatin1String("WHITE"))
            s.insert(it.key(), whiteOf(doc)); // "Reset look" asks for WHITE whether or not the palette has it
        else
            s.insert(it.key(), it.value());
    }
    QJsonObject a = f.actor;
    a.insert(QStringLiteral("stroke"), s);
    return store(doc, f, a, params);
}

Result setFill(const QJsonObject &doc, const QString &actorId, const QJsonValue &fill, const QJsonObject &params)
{
    const Found f = findPath(doc, actorId);
    if (f.index < 0 || !f.error.isEmpty())
        return failed(f.error);
    QJsonObject a = f.actor;
    if (fill.isNull() || fill.isUndefined())
        a.remove(QStringLiteral("fill"));
    else
        a.insert(QStringLiteral("fill"), fill);
    return store(doc, f, a, params);
}

Result setTrim(const QJsonObject &doc, const QString &actorId, double start, double end, double offset, const QJsonObject &params)
{
    const Found f = findPath(doc, actorId);
    if (f.index < 0 || !f.error.isEmpty())
        return failed(f.error);
    QJsonObject a = f.actor;
    if (start == 0.0 && end == 1.0 && offset == 0.0)
        a.remove(QStringLiteral("trim"));
    else
        a.insert(QStringLiteral("trim"), QJsonObject{{QStringLiteral("start"), start},
                                                      {QStringLiteral("end"), end},
                                                      {QStringLiteral("offset"), offset}});
    return store(doc, f, a, params);
}

Result setDrawOn(const QJsonObject &doc, const QString &actorId, double start, double duration, const QJsonObject &params)
{
    const Found f = findPath(doc, actorId);
    if (f.index < 0 || !f.error.isEmpty())
        return failed(f.error);
    if (!(duration > 0.0) || start < 0.0)
        return failed(QStringLiteral("a draw-on needs start >= 0 and a duration above 0"));
    QJsonObject a = f.actor;
    QJsonObject in = a.value(QStringLiteral("in")).toObject();
    in.insert(QStringLiteral("start"), start);
    in.insert(QStringLiteral("dur"), duration);
    QJsonObject from = in.value(QStringLiteral("from")).toObject();
    from.insert(QStringLiteral("progress"), 0);
    from.insert(QStringLiteral("opacity"), 1);
    in.insert(QStringLiteral("from"), from);
    a.insert(QStringLiteral("in"), in);
    return store(doc, f, a, params);
}

Result addOperator(const QJsonObject &doc, const QString &actorId, const QString &type, const QJsonObject &values,
                   const QJsonObject &params)
{
    const Found f = findPath(doc, actorId);
    if (f.index < 0 || !f.error.isEmpty())
        return failed(f.error);
    static const QStringList known{QStringLiteral("repeater"), QStringLiteral("offsetPath"), QStringLiteral("mergePaths")};
    if (!known.contains(type))
        return failed(QStringLiteral("unknown operator '%1' (repeater, offsetPath, mergePaths)").arg(type));
    QJsonObject op = values;
    op.insert(QStringLiteral("type"), type);
    if (type == QLatin1String("repeater") && !op.contains(QStringLiteral("count")))
        op.insert(QStringLiteral("count"), 5);
    if (type == QLatin1String("offsetPath") && !op.contains(QStringLiteral("amount")))
        op.insert(QStringLiteral("amount"), 12);
    // Geometry operators go before the repeaters, repeaters after, whatever order they are added in.
    QJsonArray ops = f.actor.value(QStringLiteral("operators")).toArray();
    if (type == QLatin1String("repeater")) {
        ops.append(op);
    } else {
        int at = 0;
        while (at < ops.size() && !repeaterType(ops.at(at)))
            ++at;
        ops.insert(at, op);
    }
    QJsonObject a = f.actor;
    a.insert(QStringLiteral("operators"), ops);
    return store(doc, f, a, params);
}

Result setOperator(const QJsonObject &doc, const QString &actorId, int index, const QJsonObject &values, const QJsonObject &params)
{
    const Found f = findPath(doc, actorId);
    if (f.index < 0 || !f.error.isEmpty())
        return failed(f.error);
    QJsonArray ops = f.actor.value(QStringLiteral("operators")).toArray();
    if (index < 0 || index >= ops.size())
        return failed(QStringLiteral("operator %1 does not exist").arg(index));
    QJsonObject op = ops.at(index).toObject();
    for (auto it = values.begin(); it != values.end(); ++it) {
        if (it.key() == QLatin1String("type"))
            continue; // the kind of an operator does not change; remove and add another
        if (it.value().isNull())
            op.remove(it.key());
        else
            op.insert(it.key(), it.value());
    }
    ops.replace(index, op);
    QJsonObject a = f.actor;
    a.insert(QStringLiteral("operators"), ops);
    return store(doc, f, a, params);
}

Result removeOperator(const QJsonObject &doc, const QString &actorId, int index, const QJsonObject &params)
{
    const Found f = findPath(doc, actorId);
    if (f.index < 0 || !f.error.isEmpty())
        return failed(f.error);
    QJsonArray ops = f.actor.value(QStringLiteral("operators")).toArray();
    if (index < 0 || index >= ops.size())
        return failed(QStringLiteral("operator %1 does not exist").arg(index));
    ops.removeAt(index);
    QJsonObject a = f.actor;
    if (ops.isEmpty())
        a.remove(QStringLiteral("operators"));
    else
        a.insert(QStringLiteral("operators"), ops);
    return store(doc, f, a, params);
}

Result clearOperators(const QJsonObject &doc, const QString &actorId, const QJsonObject &params)
{
    const Found f = findPath(doc, actorId);
    if (f.index < 0 || !f.error.isEmpty())
        return failed(f.error);
    QJsonObject a = f.actor;
    a.remove(QStringLiteral("operators"));
    return store(doc, f, a, params);
}

Result applyOperatorPreset(const QJsonObject &doc, const QString &actorId, const QString &preset, const QJsonObject &params)
{
    const Found f = findPath(doc, actorId);
    if (f.index < 0 || !f.error.isEmpty())
        return failed(f.error);
    const QJsonArray ops = presetOperators(preset);
    if (ops.isEmpty())
        return failed(QStringLiteral("unknown preset '%1' (%2)").arg(preset, operatorPresets().join(QStringLiteral(", "))));
    // A preset replaces the repeaters and keeps Offset Path / Merge Paths the shape already has.
    QJsonArray merged;
    for (const QJsonValue &v : f.actor.value(QStringLiteral("operators")).toArray())
        if (!repeaterType(v))
            merged.append(v);
    for (const QJsonValue &v : ops)
        merged.append(v);
    QJsonObject a = f.actor;
    a.insert(QStringLiteral("operators"), merged);
    return store(doc, f, a, params);
}

} // namespace drift::scene::edit
