#include "core/scene/SceneFxEdit.h"

#include "core/scene/SceneTitle.h"

#include <QJsonArray>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace drift::scene::edit {

namespace {

Result failed(const QString &e)
{
    Result r;
    r.error = e;
    return r;
}

Result finish(QJsonObject doc, const QJsonArray &items, const QJsonObject &params, const QString &id = {})
{
    if (items.isEmpty())
        doc.remove(QStringLiteral("motionFx"));
    else
        doc.insert(QStringLiteral("motionFx"), items);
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

int indexOfId(const QJsonArray &items, const QString &id)
{
    for (int i = 0; i < items.size(); ++i)
        if (items.at(i).toObject().value(QStringLiteral("id")).toString() == id)
            return i;
    return -1;
}

QString nextId(const QJsonArray &items, const QString &prefix)
{
    QSet<QString> have;
    for (const QJsonValue &v : items)
        have.insert(v.toObject().value(QStringLiteral("id")).toString());
    for (int n = 1;; ++n) {
        const QString id = n == 1 ? prefix : prefix + QString::number(n);
        if (!have.contains(id))
            return id;
    }
}

QString baseOf(const QString &target)
{
    static const QStringList comps = {QStringLiteral(".x"), QStringLiteral(".y"), QStringLiteral(".z")};
    for (const QString &c : comps)
        if (target.endsWith(c))
            return target.left(target.size() - 2);
    return target;
}

// The number of wiggles already in the list: new seeds are 1 + that, so two wiggles never share a seed by default.
int nextSeed(const QJsonArray &items)
{
    QSet<quint32> used;
    for (const QJsonValue &v : items) {
        const QJsonObject o = v.toObject();
        if (o.value(QStringLiteral("type")).toString() == QLatin1String("wiggle"))
            used.insert(quint32(o.value(QStringLiteral("seed")).toDouble(1)));
    }
    quint32 s = 1;
    while (used.contains(s))
        ++s;
    return int(s);
}

} // namespace

QJsonArray motionItems(const QJsonObject &doc)
{
    return doc.value(QStringLiteral("motionFx")).toArray();
}

Result addWiggle(const QJsonObject &doc, const QString &target, double freqHz, const QJsonValue &amp, int seed, const QJsonObject &params)
{
    QJsonArray items = motionItems(doc);
    const QString id = nextId(items, QStringLiteral("wiggle"));
    items.append(QJsonObject{{QStringLiteral("id"), id},
                             {QStringLiteral("type"), QStringLiteral("wiggle")},
                             {QStringLiteral("target"), target},
                             {QStringLiteral("freqHz"), freqHz},
                             {QStringLiteral("amp"), amp},
                             {QStringLiteral("seed"), seed < 0 ? nextSeed(items) : seed}});
    return finish(doc, items, params, id);
}

Result addLoop(const QJsonObject &doc, const QString &target, const QString &mode, const QJsonObject &params)
{
    QJsonArray items = motionItems(doc);
    for (int i = 0; i < items.size(); ++i) {
        QJsonObject o = items.at(i).toObject();
        if (o.value(QStringLiteral("type")).toString() == QLatin1String("loop") && o.value(QStringLiteral("target")).toString() == target) {
            o.insert(QStringLiteral("mode"), mode);
            o.insert(QStringLiteral("enabled"), true);
            items[i] = o;
            return finish(doc, items, params, o.value(QStringLiteral("id")).toString());
        }
    }
    const QString id = nextId(items, QStringLiteral("loop"));
    items.append(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("type"), QStringLiteral("loop")},
                             {QStringLiteral("target"), target}, {QStringLiteral("mode"), mode}});
    return finish(doc, items, params, id);
}

Result addLink(const QJsonObject &doc, const QString &target, const QString &source, double scale, double offset, const QString &mode,
               const QJsonObject &params)
{
    QJsonArray items = motionItems(doc);
    const QString id = nextId(items, QStringLiteral("link"));
    items.append(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("type"), QStringLiteral("link")}, {QStringLiteral("target"), target},
                             {QStringLiteral("source"), source}, {QStringLiteral("scale"), scale}, {QStringLiteral("offset"), offset},
                             {QStringLiteral("mode"), mode}});
    return finish(doc, items, params, id);
}

Result addExpression(const QJsonObject &doc, const QString &target, const QJsonValue &expr, const QJsonObject &params)
{
    QJsonArray items = motionItems(doc);
    const QString id = nextId(items, QStringLiteral("expr"));
    items.append(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("type"), QStringLiteral("expr")}, {QStringLiteral("target"), target},
                             {QStringLiteral("expr"), expr}});
    return finish(doc, items, params, id);
}

Result setTimeOffset(const QJsonObject &doc, const QString &target, double seconds, const QJsonObject &params)
{
    QJsonArray items = motionItems(doc);
    for (int i = 0; i < items.size(); ++i) {
        QJsonObject o = items.at(i).toObject();
        if (o.value(QStringLiteral("type")).toString() == QLatin1String("timeOffset") && o.value(QStringLiteral("target")).toString() == target) {
            const QString id = o.value(QStringLiteral("id")).toString();
            if (seconds == 0.0) {
                items.removeAt(i);
                return finish(doc, items, params, id);
            }
            o.insert(QStringLiteral("seconds"), seconds);
            o.insert(QStringLiteral("enabled"), true);
            items[i] = o;
            return finish(doc, items, params, id);
        }
    }
    if (seconds == 0.0)
        return finish(doc, items, params);
    const QString id = nextId(items, QStringLiteral("delay"));
    items.append(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("type"), QStringLiteral("timeOffset")},
                             {QStringLiteral("target"), target}, {QStringLiteral("seconds"), seconds}});
    return finish(doc, items, params, id);
}

Result setMotion(const QJsonObject &doc, const QString &id, const QString &field, const QJsonValue &value, const QJsonObject &params)
{
    QJsonArray items = motionItems(doc);
    const int i = indexOfId(items, id);
    if (i < 0)
        return failed(QStringLiteral("no motion '%1' (use list_scene_motion to see them)").arg(id));
    QJsonObject o = items.at(i).toObject();
    static const QStringList fields = {QStringLiteral("enabled"), QStringLiteral("freqHz"), QStringLiteral("amp"), QStringLiteral("seed"),
                                       QStringLiteral("mode"),    QStringLiteral("source"), QStringLiteral("scale"), QStringLiteral("offset"),
                                       QStringLiteral("seconds"), QStringLiteral("expr")};
    if (!fields.contains(field))
        return failed(QStringLiteral("'%1' is not a field of a motion; use one of: %2").arg(field, fields.join(QStringLiteral(", "))));
    o.insert(field, value);
    items[i] = o;
    return finish(doc, items, params, id);
}

Result rerollWiggle(const QJsonObject &doc, const QString &id, const QJsonObject &params)
{
    QJsonArray items = motionItems(doc);
    const int i = indexOfId(items, id);
    if (i < 0)
        return failed(QStringLiteral("no motion '%1' (use list_scene_motion to see them)").arg(id));
    QJsonObject o = items.at(i).toObject();
    if (o.value(QStringLiteral("type")).toString() != QLatin1String("wiggle"))
        return failed(QStringLiteral("'%1' is not a wiggle; only a wiggle has a seed").arg(id));
    const double s = o.value(QStringLiteral("seed")).toDouble(1);
    o.insert(QStringLiteral("seed"), s >= 4294967295.0 ? 1.0 : s + 1.0);
    items[i] = o;
    return finish(doc, items, params, id);
}

Result resetMotion(const QJsonObject &doc, const QString &id, const QJsonObject &params, const QJsonValue &ampDefault)
{
    QJsonArray items = motionItems(doc);
    const int i = indexOfId(items, id);
    if (i < 0)
        return failed(QStringLiteral("no motion '%1' (use list_scene_motion to see them)").arg(id));
    QJsonObject o = items.at(i).toObject();
    const QString type = o.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("wiggle")) {
        // the amount goes back to what the property's first preset gives, the speed to 2 per second, the seed to 1
        o.insert(QStringLiteral("freqHz"), 2.0);
        o.insert(QStringLiteral("seed"), 1);
        if (!ampDefault.isUndefined() && !ampDefault.isNull())
            o.insert(QStringLiteral("amp"), ampDefault);
    } else if (type == QLatin1String("loop")) {
        o.insert(QStringLiteral("mode"), QStringLiteral("cycle"));
    } else if (type == QLatin1String("link")) {
        o.insert(QStringLiteral("scale"), 1.0);
        o.insert(QStringLiteral("offset"), 0.0);
        o.insert(QStringLiteral("mode"), QStringLiteral("replace"));
    } else if (type == QLatin1String("timeOffset")) {
        o.insert(QStringLiteral("seconds"), 0.0);
    } else {
        return failed(QStringLiteral("'%1' is a formula; remove it to start again").arg(id));
    }
    items[i] = o;
    return finish(doc, items, params, id);
}

Result removeMotion(const QJsonObject &doc, const QString &idOrTarget, const QJsonObject &params)
{
    QJsonArray items = motionItems(doc);
    const int i = indexOfId(items, idOrTarget);
    if (i >= 0) {
        items.removeAt(i);
        return finish(doc, items, params, idOrTarget);
    }
    const QString base = baseOf(idOrTarget);
    QJsonArray kept;
    int removed = 0;
    for (const QJsonValue &v : std::as_const(items)) {
        const QString t = v.toObject().value(QStringLiteral("target")).toString();
        if (baseOf(t) == base || t.startsWith(idOrTarget + QLatin1Char('.')))
            ++removed;
        else
            kept.append(v);
    }
    if (!removed)
        return failed(QStringLiteral("nothing to remove: '%1' is neither the id of a motion nor a property or actor that has one").arg(idOrTarget));
    Result r = finish(doc, kept, params, idOrTarget);
    return r;
}

Result setKeyEase(const QJsonObject &doc, const QString &target, double t, const QString &ease, const QJsonObject &params)
{
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    int ai = -1;
    QString rest;
    int bestLen = -1;
    for (int i = 0; i < actors.size(); ++i) {
        const QString id = actors.at(i).toObject().value(QStringLiteral("id")).toString();
        if (target.startsWith(id + QLatin1Char('.')) && id.size() > bestLen) {
            ai = i;
            bestLen = id.size();
            rest = target.mid(id.size() + 1);
        }
    }
    if (ai < 0)
        return failed(QStringLiteral("'%1' must start with the id of an actor and a dot").arg(target));
    QJsonObject actor = actors.at(ai).toObject();
    const bool inTransform = rest.startsWith(QLatin1String("transform."));
    const QString key = inTransform ? rest.mid(10) : rest;
    QJsonObject holder = inTransform ? actor.value(QStringLiteral("transform")).toObject() : actor;
    const QJsonValue v = holder.value(key);
    if (!v.isObject() || !v.toObject().contains(QStringLiteral("keys")))
        return failed(QStringLiteral("%1 has no keyframes; key it first (set_camera_keyframe) and then choose how it moves").arg(target));
    QJsonObject track = v.toObject();
    QJsonArray keys = track.value(QStringLiteral("keys")).toArray();
    int k = -1;
    for (int i = 0; i < keys.size(); ++i)
        if (std::abs(keys.at(i).toObject().value(QStringLiteral("t")).toDouble() - t) < 1e-6)
            k = i;
    if (k < 0)
        return failed(QStringLiteral("%1 has no key at %2 s").arg(target).arg(t));
    if (k == keys.size() - 1)
        return failed(QStringLiteral("the key at %1 s is the last one; how a move feels is set on the key it starts from").arg(t));
    QJsonObject ko = keys.at(k).toObject();
    ko.insert(QStringLiteral("ease"), ease);
    keys[k] = ko;
    track.insert(QStringLiteral("keys"), keys);
    holder.insert(key, track);
    if (inTransform)
        actor.insert(QStringLiteral("transform"), holder);
    else
        actor = holder;
    actors[ai] = actor;
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return finish(out, motionItems(doc), params);
}

} // namespace drift::scene::edit
