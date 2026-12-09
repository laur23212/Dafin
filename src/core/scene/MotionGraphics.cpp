#include "core/scene/MotionGraphics.h"

#include "core/scene/SceneFxEdit.h"
#include "core/scene/SceneMaskEdit.h"
#include "core/scene/SceneMotionEdit.h"
#include "core/scene/SceneShapesEdit.h"
#include "core/scene/SceneTitle.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUuid>

#include <algorithm>
#include <functional>
#include <optional>
#include <cmath>

namespace drift::scene::mg {

namespace {

const QString kMg = QStringLiteral("dafinMg");

Outcome failed(const QString &why)
{
    Outcome o;
    o.error = why;
    return o;
}

Outcome done(const QJsonObject &doc, const QJsonObject &info = {})
{
    Outcome o;
    o.ok = true;
    o.doc = doc;
    o.info = info;
    return o;
}

// The document must still load: every edit here is checked the way the K3-K7 edits are.
Outcome checked(const QJsonObject &doc, const QJsonObject &info = {}, const QJsonObject &params = {})
{
    QString err;
    if (!loadScene(doc, params, &err))
        return failed(err);
    return done(doc, info);
}

QJsonObject mgBlock(const QJsonObject &doc)
{
    return doc.value(kMg).toObject();
}

QJsonObject withMg(QJsonObject doc, const QJsonObject &mg)
{
    doc.insert(kMg, mg);
    return doc;
}

int actorIndex(const QJsonObject &doc, const QString &id)
{
    const QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    for (int i = 0; i < actors.size(); ++i)
        if (actors.at(i).toObject().value(QStringLiteral("id")).toString() == id)
            return i;
    return -1;
}

// Walks `segs` from `node`: object keys, or array indexes written as numbers.
std::optional<QJsonValue> getAt(const QJsonValue &node, const QStringList &segs, int from = 0)
{
    if (from >= segs.size())
        return node;
    const QString &s = segs.at(from);
    if (node.isObject()) {
        const QJsonObject o = node.toObject();
        if (!o.contains(s))
            return std::nullopt;
        return getAt(o.value(s), segs, from + 1);
    }
    if (node.isArray()) {
        bool ok = false;
        const int i = s.toInt(&ok);
        const QJsonArray a = node.toArray();
        if (!ok || i < 0 || i >= a.size())
            return std::nullopt;
        return getAt(a.at(i), segs, from + 1);
    }
    return std::nullopt;
}

QJsonValue setAt(const QJsonValue &node, const QStringList &segs, const QJsonValue &value, int from = 0)
{
    if (from >= segs.size())
        return value;
    const QString &s = segs.at(from);
    if (node.isArray()) {
        QJsonArray a = node.toArray();
        const int i = s.toInt();
        if (i >= 0 && i < a.size())
            a[i] = setAt(a.at(i), segs, value, from + 1);
        return a;
    }
    QJsonObject o = node.toObject();
    o.insert(s, setAt(o.value(s), segs, value, from + 1));
    return o;
}

// A control path split into its actor and the rest; false for "scene.*" or an unknown actor.
bool splitPath(const QJsonObject &doc, const QString &path, int *actor, QStringList *rest)
{
    const QStringList segs = path.split(QLatin1Char('.'));
    if (segs.size() < 2)
        return false;
    *actor = actorIndex(doc, segs.first());
    *rest = segs.mid(1);
    return *actor >= 0;
}

std::optional<QJsonValue> valueAt(const QJsonObject &doc, const QString &path)
{
    int a = -1;
    QStringList rest;
    if (!splitPath(doc, path, &a, &rest))
        return std::nullopt;
    return getAt(doc.value(QStringLiteral("actors")).toArray().at(a), rest);
}

QJsonObject setValueAt(QJsonObject doc, const QString &path, const QJsonValue &value)
{
    int a = -1;
    QStringList rest;
    if (!splitPath(doc, path, &a, &rest))
        return doc;
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    actors[a] = setAt(actors.at(a), rest, value);
    doc.insert(QStringLiteral("actors"), actors);
    return doc;
}

QString pretty(const QString &id)
{
    if (id.isEmpty())
        return id;
    QString s = id;
    s.replace(QLatin1Char('_'), QLatin1Char(' ')).replace(QLatin1Char('-'), QLatin1Char(' '));
    return s.at(0).toUpper() + s.mid(1);
}

QString controlId(const QString &path)
{
    QString id = QStringLiteral("mg_") + path;
    for (QChar &c : id)
        if (!c.isLetterOrNumber() && c != QLatin1Char('_'))
            c = QLatin1Char('_');
    return id;
}

bool isColorValue(const QJsonValue &v)
{
    if (v.isString())
        return !v.toString().isEmpty();
    if (!v.isArray())
        return false;
    const QJsonArray a = v.toArray();
    if (a.size() < 3 || a.size() > 4)
        return false;
    return std::all_of(a.begin(), a.end(), [](const QJsonValue &x) { return x.isDouble(); });
}

bool hasKeys(const QJsonValue &v)
{
    if (v.isObject()) {
        const QJsonObject o = v.toObject();
        if (o.value(QStringLiteral("keys")).isArray())
            return true;
        for (auto it = o.begin(); it != o.end(); ++it)
            if (it.key() != QLatin1String("masks") && hasKeys(it.value()))
                return true;
    } else if (v.isArray()) {
        for (const QJsonValue &x : v.toArray())
            if (hasKeys(x))
                return true;
    }
    return false;
}

// Every keyed property of an actor with scalar key values: (property path below the actor, keys).
void keyedScalars(const QJsonValue &node, const QString &prefix, QList<QPair<QString, QJsonArray>> *out)
{
    if (!node.isObject())
        return;
    const QJsonObject o = node.toObject();
    const QJsonArray keys = o.value(QStringLiteral("keys")).toArray();
    if (!keys.isEmpty()) {
        const bool scalar = std::all_of(keys.begin(), keys.end(),
                                        [](const QJsonValue &k) { return k.toObject().value(QStringLiteral("v")).isDouble(); });
        if (scalar)
            out->append({prefix, keys});
        return;
    }
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (it.key() == QLatin1String("masks") || it.key() == QLatin1String("operators"))
            continue;
        keyedScalars(it.value(), prefix.isEmpty() ? it.key() : prefix + QLatin1Char('.') + it.key(), out);
    }
}

QJsonObject row(const QString &path, const QString &label, const QString &group, const QString &type,
                const QJsonValue &value)
{
    return {{QStringLiteral("path"), path}, {QStringLiteral("label"), label}, {QStringLiteral("group"), group},
            {QStringLiteral("type"), type}, {QStringLiteral("value"), value}};
}

QList<QJsonObject> pinnableRows(const QJsonObject &doc)
{
    QList<QJsonObject> rows;
    const QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    const QJsonObject fonts = doc.value(QStringLiteral("fonts")).toObject();
    bool anyKeys = false;
    for (const QJsonValue &av : actors) {
        const QJsonObject a = av.toObject();
        const QString id = a.value(QStringLiteral("id")).toString();
        const QString type = a.value(QStringLiteral("type")).toString();
        const QString name = type == QLatin1String("camera") ? QStringLiteral("Camera") : pretty(id);
        if (id.isEmpty())
            continue;
        if (type == QLatin1String("text")) {
            const QJsonValue text = a.value(QStringLiteral("text"));
            if (text.isString() && !text.toString().contains(QLatin1Char('{')))
                rows.append(row(id + QStringLiteral(".text"), name + QStringLiteral(" text"), name, QStringLiteral("text"), text));
            if (fonts.contains(a.value(QStringLiteral("font")).toString()))
                rows.append(row(id + QStringLiteral(".font"), name + QStringLiteral(" font"), name, QStringLiteral("font"),
                                a.value(QStringLiteral("font"))));
            if (a.value(QStringLiteral("size")).isDouble())
                rows.append(row(id + QStringLiteral(".size"), name + QStringLiteral(" size"), name, QStringLiteral("number"),
                                a.value(QStringLiteral("size"))));
        }
        if (isColorValue(a.value(QStringLiteral("color"))))
            rows.append(row(id + QStringLiteral(".color"), name + QStringLiteral(" color"), name, QStringLiteral("color"),
                            a.value(QStringLiteral("color"))));
        const QJsonObject stroke = a.value(QStringLiteral("stroke")).toObject();
        if (isColorValue(stroke.value(QStringLiteral("color"))))
            rows.append(row(id + QStringLiteral(".stroke.color"), name + QStringLiteral(" outline color"), name,
                            QStringLiteral("color"), stroke.value(QStringLiteral("color"))));
        if (isColorValue(a.value(QStringLiteral("fill"))))
            rows.append(row(id + QStringLiteral(".fill"), name + QStringLiteral(" fill color"), name, QStringLiteral("color"),
                            a.value(QStringLiteral("fill"))));
        QList<QPair<QString, QJsonArray>> keyed;
        keyedScalars(a, {}, &keyed);
        for (const auto &k : keyed) {
            const int last = int(k.second.size()) - 1;
            QString prop = k.first;
            prop.replace(QStringLiteral("transform."), QString());
            if (prop == QLatin1String("zoom") && type == QLatin1String("camera"))
                prop = QStringLiteral("move intensity (end zoom)");
            rows.append(row(QStringLiteral("%1.%2.keys.%3.v").arg(id, k.first).arg(last),
                            QStringLiteral("%1 %2").arg(name, prop.endsWith(QLatin1Char(')')) ? prop : prop + QStringLiteral(" at the end")),
                            name, QStringLiteral("number"), k.second.at(last).toObject().value(QStringLiteral("v"))));
        }
        anyKeys = anyKeys || hasKeys(a) || a.contains(QStringLiteral("in")) || a.contains(QStringLiteral("out"));
    }
    if (anyKeys || !doc.value(QStringLiteral("motionFx")).toArray().isEmpty())
        rows.append(row(QStringLiteral("scene.speed"), QStringLiteral("Speed"), QStringLiteral("Scene"), QStringLiteral("speed"), 1.0));
    return rows;
}

std::optional<QJsonObject> pinnableRow(const QJsonObject &doc, const QString &path)
{
    for (const QJsonObject &r : pinnableRows(doc))
        if (r.value(QStringLiteral("path")).toString() == path)
            return r;
    return std::nullopt;
}

QString fmt(double v)
{
    return QString::number(v, 'g', 17);
}

QJsonValue mapKeyTimes(const QJsonValue &node, const std::function<QJsonValue(const QJsonValue &)> &fn)
{
    if (node.isArray()) {
        QJsonArray a = node.toArray();
        for (int i = 0; i < a.size(); ++i)
            a[i] = mapKeyTimes(a.at(i), fn);
        return a;
    }
    if (!node.isObject())
        return node;
    QJsonObject o = node.toObject();
    if (o.value(QStringLiteral("keys")).isArray()) {
        QJsonArray keys = o.value(QStringLiteral("keys")).toArray();
        for (int i = 0; i < keys.size(); ++i) {
            QJsonObject k = keys.at(i).toObject();
            k.insert(QStringLiteral("t"), fn(k.value(QStringLiteral("t"))));
            keys[i] = k;
        }
        o.insert(QStringLiteral("keys"), keys);
        return o;
    }
    for (auto it = o.begin(); it != o.end(); ++it)
        it.value() = mapKeyTimes(it.value(), fn);
    return o;
}

// The document's palette and fonts, shared by the presets: the motion goldens' (tools/scene-ref/motion).
QJsonObject baseDocument(int w, int h, double dur, const QString &name)
{
    const auto font = [](int weight, const char *file) {
        return QJsonObject{{QStringLiteral("family"), QStringLiteral("Noto Sans Display")},
                           {QStringLiteral("weight"), weight},
                           {QStringLiteral("file"), QString::fromLatin1(file)}};
    };
    const QString id = QStringLiteral("dafin.mg.") + QUuid::createUuid().toString(QUuid::Id128).left(12);
    return {{QStringLiteral("format"), QStringLiteral("dafin.scene-title")},
            {QStringLiteral("version"), 2},
            {QStringLiteral("id"), id},
            {QStringLiteral("label"), name},
            {QStringLiteral("category"), QStringLiteral("Motion Graphics")},
            {QStringLiteral("canvas"), QJsonObject{{QStringLiteral("width"), w}, {QStringLiteral("height"), h}}},
            {QStringLiteral("timing"), QJsonObject{{QStringLiteral("duration"), dur}, {QStringLiteral("fps"), 25},
                                                   {QStringLiteral("cadence"), QStringLiteral("match")}}},
            {QStringLiteral("render"), QJsonObject{{QStringLiteral("profile"), QStringLiteral("sprite2x")},
                                                   {QStringLiteral("mixColor"), QStringLiteral("DARK")}}},
            {QStringLiteral("palette"), QJsonObject{{QStringLiteral("DARK"), QJsonArray{9, 12, 17}},
                                                    {QStringLiteral("WHITE"), QJsonArray{242, 243, 240}},
                                                    {QStringLiteral("SOFT"), QJsonArray{165, 177, 187}},
                                                    {QStringLiteral("AQUA"), QJsonArray{123, 209, 192}},
                                                    {QStringLiteral("PLATE"), QJsonArray{20, 38, 48, 230}}}},
            {QStringLiteral("fonts"), QJsonObject{{QStringLiteral("semi"), font(600, "NotoSansDisplay-SemiBold.ttf")},
                                                  {QStringLiteral("regular"), font(400, "NotoSansDisplay-Regular.ttf")}}},
            {QStringLiteral("actors"), QJsonArray{}},
            {kMg, QJsonObject{{QStringLiteral("format"), 1}, {QStringLiteral("controls"), QJsonArray{}}}}};
}

// A title card scaled to the canvas: plate, title, subtitle, accent bar. Entrance at the start and
// exit at the end (fades), so the existing stretch rule anchors them to the clip's ends.
QJsonArray titleCard(int w, int h, double dur, bool lowerThird)
{
    const double s = std::min(w, h) / 1080.0;
    const double cx = w / 2.0;
    const double cy = lowerThird ? h * 0.78 : h / 2.0;
    const double pw = std::min(w * 0.6, 1120.0 * s), ph = 300.0 * s;
    const double x0 = lowerThird ? w * 0.06 : cx - pw / 2.0;
    const double y0 = cy - ph / 2.0;
    const double inStart = 0.15, inDur = std::min(0.5, dur * 0.2);
    const double outDur = std::min(0.4, dur * 0.15);
    const double outStart = dur - outDur - 0.05;
    const auto r = [](double v) { return std::round(v); };
    const auto inOut = [&](QJsonObject a, double delay) {
        a.insert(QStringLiteral("in"), QJsonObject{{QStringLiteral("start"), inStart + delay}, {QStringLiteral("dur"), inDur},
                                                   {QStringLiteral("ease"), QStringLiteral("easeOutCubic")}});
        a.insert(QStringLiteral("out"), QJsonObject{{QStringLiteral("start"), outStart}, {QStringLiteral("dur"), outDur},
                                                    {QStringLiteral("ease"), QStringLiteral("smoothstep")}});
        return a;
    };
    QJsonArray actors;
    actors.append(inOut({{QStringLiteral("id"), QStringLiteral("plate")}, {QStringLiteral("role"), QStringLiteral("carrier")},
                         {QStringLiteral("type"), QStringLiteral("rect")},
                         {QStringLiteral("box"), QJsonArray{r(x0), r(y0), r(x0 + pw) - 1, r(y0 + ph) - 1}},
                         {QStringLiteral("color"), QStringLiteral("PLATE")}},
                        0.0));
    actors.append(inOut({{QStringLiteral("id"), QStringLiteral("title")}, {QStringLiteral("role"), QStringLiteral("title")},
                         {QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), QStringLiteral("Your Title")},
                         {QStringLiteral("font"), QStringLiteral("semi")}, {QStringLiteral("size"), r(96 * s)},
                         {QStringLiteral("color"), QStringLiteral("WHITE")},
                         {QStringLiteral("at"), QJsonObject{{QStringLiteral("baseline"), QJsonArray{r(x0 + 80 * s), r(y0 + 140 * s)}}}}},
                        0.1));
    actors.append(inOut({{QStringLiteral("id"), QStringLiteral("subtitle")}, {QStringLiteral("role"), QStringLiteral("subtitle")},
                         {QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), QStringLiteral("A short subtitle")},
                         {QStringLiteral("font"), QStringLiteral("regular")}, {QStringLiteral("size"), r(36 * s)},
                         {QStringLiteral("color"), QStringLiteral("SOFT")},
                         {QStringLiteral("at"), QJsonObject{{QStringLiteral("baseline"), QJsonArray{r(x0 + 84 * s), r(y0 + 208 * s)}}}}},
                        0.2));
    actors.append(inOut({{QStringLiteral("id"), QStringLiteral("accent")}, {QStringLiteral("role"), QStringLiteral("accent")},
                         {QStringLiteral("type"), QStringLiteral("rect")},
                         {QStringLiteral("box"), QJsonArray{r(x0 + 80 * s), r(y0 + 244 * s), r(x0 + 500 * s), r(y0 + 251 * s)}},
                         {QStringLiteral("color"), QStringLiteral("AQUA")}},
                        0.25));
    return actors;
}

// ---- Speed -------------------------------------------------------------------------------------------
// Speed plays every timed thing of the graphic faster or slower: key times, the entrances (start, length,
// delay), the exits (kept anchored to the end), wiggle rates and time offsets. compile() writes them as v1
// param expressions on the speed param; unspeedify() evaluates them back with the clip's value.

QJsonValue speedExpr(const QJsonValue &v, const QString &fmtStr)
{
    if (!v.isDouble())
        return v;
    return QJsonObject{{QStringLiteral("expr"), fmtStr.arg(fmt(v.toDouble()))}};
}

QJsonValue speedBlocks(const QJsonValue &v, bool isIn, const QString &id, double D)
{
    const auto one = [&](const QJsonObject &b) {
        QJsonObject o = b;
        if (isIn) {
            if (o.value(QStringLiteral("start")).toDouble() > 0)
                o.insert(QStringLiteral("start"), speedExpr(o.value(QStringLiteral("start")), QStringLiteral("%1 / ") + id));
        } else {
            o.insert(QStringLiteral("start"),
                     speedExpr(o.value(QStringLiteral("start")), QStringLiteral("%1 - (%1 - %2) / %3").arg(fmt(D), QStringLiteral("%1"), id)));
        }
        if (o.contains(QStringLiteral("dur")))
            o.insert(QStringLiteral("dur"), speedExpr(o.value(QStringLiteral("dur")), QStringLiteral("%1 / ") + id));
        if (o.value(QStringLiteral("delay")).toDouble() != 0)
            o.insert(QStringLiteral("delay"), speedExpr(o.value(QStringLiteral("delay")), QStringLiteral("%1 / ") + id));
        return o;
    };
    if (v.isArray()) {
        QJsonArray a;
        for (const QJsonValue &b : v.toArray())
            a.append(b.isObject() ? QJsonValue(one(b.toObject())) : b);
        return a;
    }
    return v.isObject() ? QJsonValue(one(v.toObject())) : v;
}

QJsonObject speedify(QJsonObject doc, const QString &id, double D)
{
    const auto keyFn = [&](const QJsonValue &t) -> QJsonValue {
        if (!t.isDouble() || t.toDouble() <= 0.0)
            return t;
        return QJsonObject{{QStringLiteral("expr"), QStringLiteral("min(%1 / %2, %3)").arg(fmt(t.toDouble()), id, fmt(D))}};
    };
    QJsonArray actors = mapKeyTimes(doc.value(QStringLiteral("actors")), keyFn).toArray();
    for (int i = 0; i < actors.size(); ++i) {
        QJsonObject a = actors.at(i).toObject();
        if (a.contains(QStringLiteral("in")))
            a.insert(QStringLiteral("in"), speedBlocks(a.value(QStringLiteral("in")), true, id, D));
        if (a.contains(QStringLiteral("out")))
            a.insert(QStringLiteral("out"), speedBlocks(a.value(QStringLiteral("out")), false, id, D));
        actors[i] = a;
    }
    doc.insert(QStringLiteral("actors"), actors);
    if (doc.contains(QStringLiteral("motionFx"))) {
        QJsonArray fx = doc.value(QStringLiteral("motionFx")).toArray();
        for (int i = 0; i < fx.size(); ++i) {
            QJsonObject m = fx.at(i).toObject();
            if (m.value(QStringLiteral("type")).toString() == QLatin1String("wiggle"))
                m.insert(QStringLiteral("freqHz"), speedExpr(m.contains(QStringLiteral("freqHz")) ? m.value(QStringLiteral("freqHz")) : QJsonValue(2.0),
                                                             QStringLiteral("%1 * ") + id));
            if (m.value(QStringLiteral("type")).toString() == QLatin1String("timeOffset"))
                m.insert(QStringLiteral("seconds"), speedExpr(m.value(QStringLiteral("seconds")), QStringLiteral("%1 / ") + id));
            fx[i] = m;
        }
        doc.insert(QStringLiteral("motionFx"), fx);
    }
    return doc;
}

QJsonValue evalSpeed(const QJsonValue &node, const QString &id, double speed)
{
    if (node.isArray()) {
        QJsonArray a = node.toArray();
        for (int i = 0; i < a.size(); ++i)
            a[i] = evalSpeed(a.at(i), id, speed);
        return a;
    }
    if (!node.isObject())
        return node;
    QJsonObject o = node.toObject();
    if (o.size() == 1 && o.contains(QStringLiteral("expr"))) {
        const QString e = o.value(QStringLiteral("expr")).toString();
        if (!QRegularExpression(QStringLiteral("\\b%1\\b").arg(id)).match(e).hasMatch())
            return node;
        QString err;
        const QVariant v = evalExpression(e, {{id, speed}}, &err);
        return err.isEmpty() ? QJsonValue(std::round(v.toDouble() * 1e6) / 1e6) : node;
    }
    for (auto it = o.begin(); it != o.end(); ++it)
        it.value() = evalSpeed(it.value(), id, speed);
    return o;
}

QJsonObject unspeedify(QJsonObject doc, const QString &id, double speed)
{
    doc.insert(QStringLiteral("actors"), evalSpeed(doc.value(QStringLiteral("actors")), id, speed));
    if (doc.contains(QStringLiteral("motionFx")))
        doc.insert(QStringLiteral("motionFx"), evalSpeed(doc.value(QStringLiteral("motionFx")), id, speed));
    return doc;
}

// The slowest speed that keeps every entrance before every exit (the stretch rule needs hold start <= hold end).
double minSpeed(const QJsonObject &doc)
{
    const double D = doc.value(QStringLiteral("timing")).toObject().value(QStringLiteral("duration")).toDouble();
    double hs = 0.0, he = D;
    const auto blocks = [](const QJsonValue &v) {
        QJsonArray a;
        if (v.isArray())
            a = v.toArray();
        else if (v.isObject())
            a.append(v);
        return a;
    };
    for (const QJsonValue &av : doc.value(QStringLiteral("actors")).toArray()) {
        const QJsonObject a = av.toObject();
        for (const QJsonValue &b : blocks(a.value(QStringLiteral("in"))))
            hs = std::max(hs, b.toObject().value(QStringLiteral("start")).toDouble() + b.toObject().value(QStringLiteral("dur")).toDouble()
                                  + b.toObject().value(QStringLiteral("delay")).toDouble());
        for (const QJsonValue &b : blocks(a.value(QStringLiteral("out"))))
            he = std::min(he, b.toObject().value(QStringLiteral("start")).toDouble());
    }
    if (D <= 0)
        return 0.5;
    const double need = (hs + D - he) / D;
    return std::clamp(std::ceil(std::max(0.5, need) * 20.0) / 20.0, 0.5, 1.0);
}

using edit::Result;

std::optional<QJsonObject> step(const Result &r, QString *error)
{
    if (!r.ok) {
        *error = r.error;
        return std::nullopt;
    }
    return r.doc;
}

} // namespace

// ---- new graphic ---------------------------------------------------------------------------------

QJsonArray starterPresets()
{
    const auto p = [](const char *id, const QString &label, const QString &summary, const QStringList &features) {
        return QJsonObject{{QStringLiteral("id"), QString::fromLatin1(id)}, {QStringLiteral("label"), label},
                           {QStringLiteral("summary"), summary}, {QStringLiteral("features"), QJsonArray::fromStringList(features)}};
    };
    return {p("title-zoom", QStringLiteral("Title, slow zoom"), QStringLiteral("A title card with a gentle camera zoom (no parallax)."),
              {QStringLiteral("camera")}),
            p("title-dolly", QStringLiteral("Title, dolly in"),
              QStringLiteral("The camera moves toward a title on three depths, so near things move faster (parallax)."),
              {QStringLiteral("camera"), QStringLiteral("depth")}),
            p("lower-third-wipe", QStringLiteral("Lower third, wipe"),
              QStringLiteral("A name strap that a mask wipes open from the middle."), {QStringLiteral("mask")}),
            p("badge-wiggle", QStringLiteral("Badge, wiggle"),
              QStringLiteral("A title whose accent bar wiggles a little, like it is alive."), {QStringLiteral("motion")}),
            p("burst-lines", QStringLiteral("Burst lines"),
              QStringLiteral("A drawn line repeated around the title into a burst."), {QStringLiteral("shapes")}),
            p("blank", QStringLiteral("Blank"), QStringLiteral("An empty graphic with a still camera. Add layers with + Add."),
              {})};
}

QJsonArray aspectChoices()
{
    const auto a = [](const char *id, const QString &label, int w, int h) {
        return QJsonObject{{QStringLiteral("id"), QString::fromLatin1(id)}, {QStringLiteral("label"), label},
                           {QStringLiteral("width"), w}, {QStringLiteral("height"), h}};
    };
    return {a("16:9", QStringLiteral("Landscape 16:9"), 1920, 1080), a("9:16", QStringLiteral("Vertical 9:16"), 1080, 1920),
            a("1:1", QStringLiteral("Square 1:1"), 1080, 1080), a("4:5", QStringLiteral("Portrait 4:5"), 1080, 1350)};
}

bool aspectSize(const QString &aspect, int *width, int *height)
{
    for (const QJsonValue &v : aspectChoices()) {
        const QJsonObject o = v.toObject();
        if (o.value(QStringLiteral("id")).toString() == aspect) {
            *width = o.value(QStringLiteral("width")).toInt();
            *height = o.value(QStringLiteral("height")).toInt();
            return true;
        }
    }
    return false;
}

Outcome newGraphic(const QString &presetIdIn, double durationSec, const QString &aspectIn, const QString &nameIn)
{
    const QString presetId = presetIdIn.isEmpty() ? QStringLiteral("title-zoom") : presetIdIn;
    QJsonObject preset;
    for (const QJsonValue &v : starterPresets())
        if (v.toObject().value(QStringLiteral("id")).toString() == presetId)
            preset = v.toObject();
    if (preset.isEmpty())
        return failed(QStringLiteral("There is no starter preset called '%1'.").arg(presetId));
    if (!std::isfinite(durationSec) || durationSec < 0.5 || durationSec > 60.0)
        return failed(QStringLiteral("The length must be between 0.5 and 60 seconds."));
    int w = 0, h = 0;
    const QString aspect = aspectIn.isEmpty() ? QStringLiteral("16:9") : aspectIn;
    if (!aspectSize(aspect, &w, &h))
        return failed(QStringLiteral("The aspect ratio must be one of 16:9, 9:16, 1:1 or 4:5."));
    const QString name = nameIn.trimmed().isEmpty() ? preset.value(QStringLiteral("label")).toString() : nameIn.trimmed();
    const double dur = std::round(durationSec * 1000.0) / 1000.0;

    QJsonObject doc = baseDocument(w, h, dur, name);
    QString err;
    std::optional<QJsonObject> d = doc;
    const double s = std::min(w, h) / 1080.0;
    if (presetId != QLatin1String("blank"))
        doc.insert(QStringLiteral("actors"), titleCard(w, h, dur, presetId == QLatin1String("lower-third-wipe")));

    if (presetId == QLatin1String("title-zoom") || presetId == QLatin1String("badge-wiggle")
        || presetId == QLatin1String("burst-lines") || presetId == QLatin1String("lower-third-wipe")
        || presetId == QLatin1String("blank")) {
        const QString move = presetId == QLatin1String("title-zoom") ? QStringLiteral("zoomIn") : QStringLiteral("static");
        d = step(edit::addCamera(doc, move, 0.0, presetId == QLatin1String("title-zoom") ? dur : 2.0), &err);
    } else if (presetId == QLatin1String("title-dolly")) {
        d = step(edit::addCamera(doc, QStringLiteral("dollyIn"), 0.0, dur), &err);
        if (d)
            d = step(edit::setDepth(*d, QStringLiteral("plate"), 900.0), &err);
        if (d)
            d = step(edit::setDepth(*d, QStringLiteral("title"), -300.0), &err);
    }
    if (d && presetId == QLatin1String("lower-third-wipe")) {
        QJsonArray box;
        for (const QJsonValue &a : d->value(QStringLiteral("actors")).toArray())
            if (a.toObject().value(QStringLiteral("id")).toString() == QLatin1String("plate"))
                box = a.toObject().value(QStringLiteral("box")).toArray();
        const double x0 = box.at(0).toDouble(), y0 = box.at(1).toDouble(), x1 = box.at(2).toDouble(), y1 = box.at(3).toDouble();
        const double mid = std::round((x0 + x1) / 2.0);
        d = step(edit::addMask(*d, QStringLiteral("plate"), QStringLiteral("rect"),
                               {{QStringLiteral("box"), QJsonArray{mid - 1, y0, mid + 1, y1}}}, {}, QStringLiteral("wipe")),
                 &err);
        if (d)
            d = step(edit::setMaskProperty(*d, QStringLiteral("plate"), QStringLiteral("wipe"), QStringLiteral("box"),
                                           QJsonArray{mid - 1, y0, mid + 1, y1}, 0.15, true, QStringLiteral("easeOutCubic")),
                     &err);
        if (d)
            d = step(edit::setMaskProperty(*d, QStringLiteral("plate"), QStringLiteral("wipe"), QStringLiteral("box"),
                                           QJsonArray{x0, y0, x1, y1}, 0.85, true),
                     &err);
    }
    if (d && presetId == QLatin1String("badge-wiggle"))
        d = step(edit::addWiggle(*d, QStringLiteral("accent.transform.rotationDeg"), 2.0, 3.0, 7), &err);
    if (d && presetId == QLatin1String("burst-lines")) {
        const double cx = w / 2.0, cy = h * 0.22;
        Result r = edit::addPath(*d, {QPointF(cx + 40 * s, cy), QPointF(cx + 140 * s, cy)}, false, QStringLiteral("ray"));
        d = step(r, &err);
        if (d)
            d = step(edit::applyOperatorPreset(*d, QStringLiteral("ray"), QStringLiteral("radialBurst")), &err);
        if (d)
            d = step(edit::setDrawOn(*d, QStringLiteral("ray"), 0.2, 0.6), &err);
    }
    if (!d)
        return failed(QStringLiteral("The preset '%1' could not be built: %2").arg(presetId, err));
    // The edits above raise and keep the document; the label and the mg block stay ours.
    QJsonObject out = *d;
    out.insert(kMg, doc.value(kMg));
    out.insert(QStringLiteral("label"), name);
    return checked(out, {{QStringLiteral("preset"), presetId}, {QStringLiteral("width"), w}, {QStringLiteral("height"), h}});
}

// ---- layers ---------------------------------------------------------------------------------------

Outcome addLayer(const QJsonObject &doc, const QString &kind, const QString &textIn)
{
    if (kind != QLatin1String("text") && kind != QLatin1String("shape"))
        return failed(QStringLiteral("A new layer is \"text\", \"shape\" or \"image\" (with a picture). Use add_null for a null and add_scene_camera for the camera."));
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    QSet<QString> ids;
    for (const QJsonValue &a : actors)
        ids.insert(a.toObject().value(QStringLiteral("id")).toString());
    QString id = kind;
    for (int n = 2; ids.contains(id); ++n)
        id = kind + QString::number(n);
    const QJsonObject canvas = doc.value(QStringLiteral("canvas")).toObject();
    const double w = canvas.value(QStringLiteral("width")).toDouble(1920), h = canvas.value(QStringLiteral("height")).toDouble(1080);
    const double s = std::min(w, h) / 1080.0;
    const QStringList fonts = doc.value(QStringLiteral("fonts")).toObject().keys();
    const QStringList colors = doc.value(QStringLiteral("palette")).toObject().keys();
    const QJsonValue white = colors.contains(QStringLiteral("WHITE")) ? QJsonValue(QStringLiteral("WHITE")) : QJsonValue(QJsonArray{242, 243, 240});
    QJsonObject a{{QStringLiteral("id"), id}};
    if (kind == QLatin1String("text")) {
        if (fonts.isEmpty())
            return failed(QStringLiteral("This graphic has no fonts to write text with."));
        const QString text = textIn.trimmed().isEmpty() ? QStringLiteral("New text") : textIn.trimmed().left(200);
        a.insert(QStringLiteral("type"), QStringLiteral("text"));
        a.insert(QStringLiteral("text"), text);
        a.insert(QStringLiteral("font"), fonts.contains(QStringLiteral("semi")) ? QStringLiteral("semi") : fonts.first());
        a.insert(QStringLiteral("size"), std::round(72 * s));
        a.insert(QStringLiteral("color"), white);
        a.insert(QStringLiteral("at"), QJsonObject{{QStringLiteral("baseline"), QJsonArray{std::round(w * 0.3), std::round(h / 2.0)}}});
    } else {
        a.insert(QStringLiteral("type"), QStringLiteral("rect"));
        a.insert(QStringLiteral("box"), QJsonArray{std::round(w / 2 - 200 * s), std::round(h / 2 - 120 * s), std::round(w / 2 + 200 * s),
                                                   std::round(h / 2 + 120 * s)});
        a.insert(QStringLiteral("color"), colors.contains(QStringLiteral("AQUA")) ? QJsonValue(QStringLiteral("AQUA")) : white);
    }
    actors.append(a);
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return checked(out, {{QStringLiteral("id"), id}});
}

Outcome addImageLayer(const QJsonObject &doc, const QString &dataUri, int width, int height)
{
    if (width <= 0 || height <= 0)
        return failed(QStringLiteral("The picture could not be read."));
    if (doc.value(QStringLiteral("version")).toInt() < 2)
        return failed(QStringLiteral("Pictures need a version 2 graphic. Open it in Motion Graphics and change anything first."));
    QJsonArray actors = doc.value(QStringLiteral("actors")).toArray();
    QSet<QString> ids;
    for (const QJsonValue &a : actors)
        ids.insert(a.toObject().value(QStringLiteral("id")).toString());
    QString id = QStringLiteral("image");
    for (int n = 2; ids.contains(id); ++n)
        id = QStringLiteral("image") + QString::number(n);
    const QJsonObject canvas = doc.value(QStringLiteral("canvas")).toObject();
    const double cw = canvas.value(QStringLiteral("width")).toDouble(1920), ch = canvas.value(QStringLiteral("height")).toDouble(1080);
    const double s = std::min(cw * 0.6 / width, ch * 0.6 / height);
    const double w = std::round(width * s), h = std::round(height * s);
    const double x0 = std::round((cw - w) / 2.0), y0 = std::round((ch - h) / 2.0);
    actors.append(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("type"), QStringLiteral("image")},
                              {QStringLiteral("box"), QJsonArray{x0, y0, x0 + w, y0 + h}}, {QStringLiteral("fit"), QStringLiteral("cover")},
                              {QStringLiteral("src"), dataUri}});
    QJsonObject out = doc;
    out.insert(QStringLiteral("actors"), actors);
    return checked(out, {{QStringLiteral("id"), id}});
}

// ---- graph editor --------------------------------------------------------------------------------

namespace {

void keyedTracks(const QJsonValue &node, const QString &prefix, QList<QPair<QString, QJsonArray>> *out)
{
    if (!node.isObject())
        return;
    const QJsonObject o = node.toObject();
    if (o.value(QStringLiteral("keys")).isArray()) {
        out->append({prefix, o.value(QStringLiteral("keys")).toArray()});
        return;
    }
    for (auto it = o.begin(); it != o.end(); ++it)
        if (it.key() != QLatin1String("masks") && it.key() != QLatin1String("operators") && it.key() != QLatin1String("in")
            && it.key() != QLatin1String("out"))
            keyedTracks(it.value(), prefix.isEmpty() ? it.key() : prefix + QLatin1Char('.') + it.key(), out);
}

QJsonValue exactBezier(const QString &ease)
{
    if (ease.isEmpty() || ease == QLatin1String("smoothstep"))
        return QJsonArray{1.0 / 3.0, 0.0, 2.0 / 3.0, 1.0};
    if (ease == QLatin1String("easeOutCubic"))
        return QJsonArray{1.0 / 3.0, 1.0, 2.0 / 3.0, 1.0};
    if (ease == QLatin1String("linear"))
        return QJsonArray{1.0 / 3.0, 1.0 / 3.0, 2.0 / 3.0, 2.0 / 3.0};
    static const QRegularExpression re(QStringLiteral("^cubic-bezier\\(([^,]+),([^,]+),([^,]+),([^)]+)\\)$"));
    const QRegularExpressionMatch m = re.match(QString(ease).remove(QLatin1Char(' ')));
    if (m.hasMatch())
        return QJsonArray{m.captured(1).toDouble(), m.captured(2).toDouble(), m.captured(3).toDouble(), m.captured(4).toDouble()};
    return QJsonValue::Null; // overshoot, bounce, ...: no cubic shows them
}

} // namespace

QString bezierEase(double x1, double y1, double x2, double y2)
{
    const auto r = [](double v) { return QString::number(std::round(v * 1000.0) / 1000.0, 'g', 6); };
    return QStringLiteral("cubic-bezier(%1, %2, %3, %4)")
        .arg(r(std::clamp(x1, 0.0, 1.0)), r(std::clamp(y1, -1.0, 2.0)), r(std::clamp(x2, 0.0, 1.0)), r(std::clamp(y2, -1.0, 2.0)));
}

QJsonArray keyCurves(const QJsonObject &doc)
{
    QJsonArray out;
    for (const QJsonValue &av : doc.value(QStringLiteral("actors")).toArray()) {
        const QJsonObject a = av.toObject();
        const QString id = a.value(QStringLiteral("id")).toString();
        const bool camera = a.value(QStringLiteral("type")).toString() == QLatin1String("camera");
        QList<QPair<QString, QJsonArray>> tracks;
        keyedTracks(a, {}, &tracks);
        for (const auto &tr : tracks) {
            if (!camera && !tr.first.startsWith(QLatin1String("transform.")) && tr.first != QLatin1String("depthPx"))
                continue;
            const QJsonArray keys = tr.second;
            QJsonArray ks, segs;
            for (int i = 0; i < keys.size(); ++i) {
                const QJsonObject k = keys.at(i).toObject();
                if (!k.value(QStringLiteral("t")).isDouble())
                    continue;
                const QString easeName = k.value(QStringLiteral("ease")).toString(QStringLiteral("smoothstep"));
                ks.append(QJsonObject{{QStringLiteral("t"), k.value(QStringLiteral("t"))}, {QStringLiteral("v"), k.value(QStringLiteral("v"))},
                                      {QStringLiteral("ease"), easeName}});
                if (i + 1 >= keys.size() || !keys.at(i + 1).toObject().value(QStringLiteral("t")).isDouble())
                    continue;
                Ease e;
                QJsonArray curve;
                if (easeFromJson(QJsonValue(easeName), &e))
                    for (int s = 0; s <= 24; ++s)
                        curve.append(QJsonArray{s / 24.0, e(s / 24.0)});
                segs.append(QJsonObject{{QStringLiteral("t0"), k.value(QStringLiteral("t"))},
                                        {QStringLiteral("t1"), keys.at(i + 1).toObject().value(QStringLiteral("t"))},
                                        {QStringLiteral("ease"), easeName},
                                        {QStringLiteral("bezier"), exactBezier(easeName)},
                                        {QStringLiteral("curve"), curve}});
            }
            if (segs.isEmpty())
                continue;
            QString prop = tr.first;
            prop.replace(QStringLiteral("transform."), QString());
            out.append(QJsonObject{{QStringLiteral("target"), id + QLatin1Char('.') + tr.first},
                                   {QStringLiteral("label"), (camera ? QStringLiteral("Camera") : pretty(id)) + QLatin1Char(' ') + prop},
                                   {QStringLiteral("keys"), ks},
                                   {QStringLiteral("segments"), segs}});
        }
    }
    return out;
}

// ---- pinned controls ------------------------------------------------------------------------------

QJsonArray pinnableProperties(const QJsonObject &doc)
{
    QSet<QString> pinned;
    for (const QJsonValue &c : controls(doc))
        pinned.insert(c.toObject().value(QStringLiteral("path")).toString());
    QJsonArray out;
    for (QJsonObject r : pinnableRows(doc)) {
        r.insert(QStringLiteral("pinned"), pinned.contains(r.value(QStringLiteral("path")).toString()));
        out.append(r);
    }
    return out;
}

QJsonArray controls(const QJsonObject &doc)
{
    return mgBlock(doc).value(QStringLiteral("controls")).toArray();
}

Outcome pinProperty(const QJsonObject &doc, const QString &path, const QString &label)
{
    if (mgBlock(doc).value(QStringLiteral("compiled")).toBool())
        return failed(QStringLiteral("Open the graphic in Motion Graphics to pin controls."));
    const std::optional<QJsonObject> r = pinnableRow(doc, path);
    if (!r)
        return failed(QStringLiteral("'%1' cannot be pinned. Pin a text, a color, a font, a size, the value a move ends on, "
                                     "or Speed.").arg(path));
    QJsonArray list = controls(doc);
    for (const QJsonValue &c : list)
        if (c.toObject().value(QStringLiteral("path")).toString() == path)
            return failed(QStringLiteral("“%1” is already on the timeline controls.").arg(r->value(QStringLiteral("label")).toString()));
    if (list.size() >= 24)
        return failed(QStringLiteral("A graphic can show at most 24 controls on the timeline."));
    const QString text = label.trimmed().isEmpty() ? r->value(QStringLiteral("label")).toString() : label.trimmed().left(60);
    const QString id = controlId(path);
    list.append(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("path"), path}, {QStringLiteral("label"), text},
                            {QStringLiteral("type"), r->value(QStringLiteral("type"))}});
    QJsonObject mg = mgBlock(doc);
    mg.insert(QStringLiteral("format"), 1);
    mg.insert(QStringLiteral("controls"), list);
    return done(withMg(doc, mg), {{QStringLiteral("id"), id}, {QStringLiteral("label"), text}});
}

Outcome unpinProperty(const QJsonObject &doc, const QString &path)
{
    QJsonArray list = controls(doc);
    for (int i = 0; i < list.size(); ++i) {
        if (list.at(i).toObject().value(QStringLiteral("path")).toString() == path) {
            list.removeAt(i);
            QJsonObject mg = mgBlock(doc);
            mg.insert(QStringLiteral("controls"), list);
            return done(withMg(doc, mg));
        }
    }
    return failed(QStringLiteral("'%1' is not pinned.").arg(path));
}

Outcome editControl(const QJsonObject &doc, const QString &path, const QString &label, int index)
{
    QJsonArray list = controls(doc);
    for (int i = 0; i < list.size(); ++i) {
        QJsonObject c = list.at(i).toObject();
        if (c.value(QStringLiteral("path")).toString() != path)
            continue;
        if (!label.trimmed().isEmpty())
            c.insert(QStringLiteral("label"), label.trimmed().left(60));
        list.removeAt(i);
        const int to = index < 0 ? i : std::min<int>(index, int(list.size()));
        list.insert(to, c);
        QJsonObject mg = mgBlock(doc);
        mg.insert(QStringLiteral("controls"), list);
        return done(withMg(doc, mg));
    }
    return failed(QStringLiteral("'%1' is not pinned.").arg(path));
}

// ---- authoring <-> clip ----------------------------------------------------------------------------

Outcome compile(const QJsonObject &authoringDoc)
{
    QJsonObject mg = mgBlock(authoringDoc);
    if (mg.value(QStringLiteral("compiled")).toBool())
        return done(authoringDoc);
    QJsonObject doc = authoringDoc;
    QJsonArray params = doc.value(QStringLiteral("params")).toArray();
    QSet<QString> taken;
    for (const QJsonValue &p : params)
        taken.insert(p.toObject().value(QStringLiteral("id")).toString());
    const double duration = doc.value(QStringLiteral("timing")).toObject().value(QStringLiteral("duration")).toDouble();
    for (const QJsonValue &cv : controls(authoringDoc)) {
        const QJsonObject c = cv.toObject();
        const QString id = c.value(QStringLiteral("id")).toString();
        const QString path = c.value(QStringLiteral("path")).toString();
        const QString type = c.value(QStringLiteral("type")).toString();
        const QString label = c.value(QStringLiteral("label")).toString();
        if (taken.contains(id))
            return failed(QStringLiteral("The scene already has a param called '%1'.").arg(id));
        taken.insert(id);
        if (type == QLatin1String("speed")) {
            params.append(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("type"), QStringLiteral("number")},
                                      {QStringLiteral("default"), 1.0}, {QStringLiteral("min"), minSpeed(doc)},
                                      {QStringLiteral("max"), 2.0}, {QStringLiteral("clamp"), true}, {QStringLiteral("label"), label}});
            doc = speedify(doc, id, duration);
            continue;
        }
        const std::optional<QJsonValue> value = valueAt(doc, path);
        if (!value)
            return failed(QStringLiteral("The control “%1” points at '%2', which the graphic no longer has. Unpin it first.").arg(label, path));
        QJsonValue def = *value;
        // A palette name becomes its colour, so the inspector's swatch shows it (and a value set there is a colour too).
        if (type == QLatin1String("color") && def.isString())
            def = doc.value(QStringLiteral("palette")).toObject().value(def.toString()).isArray()
                      ? doc.value(QStringLiteral("palette")).toObject().value(def.toString())
                      : def;
        QJsonObject p{{QStringLiteral("id"), id}, {QStringLiteral("default"), def}, {QStringLiteral("label"), label}};
        if (type == QLatin1String("text")) {
            p.insert(QStringLiteral("type"), QStringLiteral("text"));
            doc = setValueAt(doc, path, QStringLiteral("{%1}").arg(id));
        } else {
            if (type == QLatin1String("font")) {
                p.insert(QStringLiteral("type"), QStringLiteral("enum"));
                p.insert(QStringLiteral("options"), QJsonArray::fromStringList(doc.value(QStringLiteral("fonts")).toObject().keys()));
            } else {
                p.insert(QStringLiteral("type"), type == QLatin1String("color") ? QStringLiteral("color") : QStringLiteral("number"));
            }
            doc = setValueAt(doc, path, QJsonObject{{QStringLiteral("expr"), id}});
        }
        params.append(p);
    }
    doc.insert(QStringLiteral("params"), params);
    mg.insert(QStringLiteral("compiled"), true);
    return checked(withMg(doc, mg));
}

Outcome openForEditing(const QJsonObject &clipDoc, const QJsonObject &clipParams)
{
    QJsonObject mg = mgBlock(clipDoc);
    if (!mg.value(QStringLiteral("compiled")).toBool())
        return checked(clipDoc, {}, clipParams);
    QJsonObject doc = clipDoc;
    QJsonArray params = doc.value(QStringLiteral("params")).toArray();
    QHash<QString, QJsonValue> defaults;
    for (const QJsonValue &p : params)
        defaults.insert(p.toObject().value(QStringLiteral("id")).toString(), p.toObject().value(QStringLiteral("default")));
    QSet<QString> ids;
    for (const QJsonValue &cv : controls(clipDoc)) {
        const QJsonObject c = cv.toObject();
        const QString id = c.value(QStringLiteral("id")).toString();
        ids.insert(id);
        const QJsonValue value = clipParams.contains(id) ? clipParams.value(id) : defaults.value(id);
        if (c.value(QStringLiteral("type")).toString() == QLatin1String("speed")) {
            doc = unspeedify(doc, id, std::clamp(value.toDouble(1.0), 0.5, 2.0));
        } else {
            doc = setValueAt(doc, c.value(QStringLiteral("path")).toString(), value);
        }
    }
    QJsonArray kept;
    for (const QJsonValue &p : params)
        if (!ids.contains(p.toObject().value(QStringLiteral("id")).toString()))
            kept.append(p);
    if (kept.isEmpty())
        doc.remove(QStringLiteral("params"));
    else
        doc.insert(QStringLiteral("params"), kept);
    mg.remove(QStringLiteral("compiled"));
    // Params of the scene's own (not controls) keep the clip's values.
    QJsonObject own;
    for (auto it = clipParams.begin(); it != clipParams.end(); ++it)
        if (!ids.contains(it.key()))
            own.insert(it.key(), it.value());
    Outcome o = checked(withMg(doc, mg), {}, own);
    if (o.ok)
        o.info.insert(QStringLiteral("params"), own);
    return o;
}

// ---- the asset link ------------------------------------------------------------------------------

QJsonObject assetInfo(const QJsonObject &doc)
{
    const QJsonObject mg = mgBlock(doc);
    return {{QStringLiteral("assetId"), mg.value(QStringLiteral("assetId")).toString()},
            {QStringLiteral("revision"), mg.value(QStringLiteral("revision")).toInt()},
            {QStringLiteral("name"), mg.value(QStringLiteral("name")).toString(doc.value(QStringLiteral("label")).toString())}};
}

QJsonObject withAsset(const QJsonObject &doc, const QString &assetId, int revision, const QString &name)
{
    QJsonObject mg = mgBlock(doc);
    mg.insert(QStringLiteral("format"), 1);
    mg.insert(QStringLiteral("assetId"), assetId);
    mg.insert(QStringLiteral("revision"), revision);
    mg.insert(QStringLiteral("name"), name);
    QJsonObject out = withMg(doc, mg);
    out.insert(QStringLiteral("label"), name);
    return out;
}

bool isInstanceOf(const QJsonObject &clipDoc, const QString &assetId)
{
    return !assetId.isEmpty() && mgBlock(clipDoc).value(QStringLiteral("assetId")).toString() == assetId;
}

InstanceUpdate updateInstance(const QJsonObject &newClipDoc, const QJsonObject &oldParams)
{
    InstanceUpdate u;
    u.doc = newClipDoc;
    QHash<QString, QString> typeOf;
    for (const QJsonValue &c : controls(newClipDoc))
        typeOf.insert(c.toObject().value(QStringLiteral("id")).toString(), c.toObject().value(QStringLiteral("type")).toString());
    for (const QJsonValue &p : newClipDoc.value(QStringLiteral("params")).toArray())
        if (!typeOf.contains(p.toObject().value(QStringLiteral("id")).toString()))
            typeOf.insert(p.toObject().value(QStringLiteral("id")).toString(), QStringLiteral("own"));
    for (auto it = oldParams.begin(); it != oldParams.end(); ++it) {
        if (!typeOf.contains(it.key()))
            continue;
        QJsonObject trial = u.params;
        trial.insert(it.key(), it.value());
        if (loadScene(newClipDoc, trial))
            u.params = trial;
    }
    return u;
}

// ---- the library ------------------------------------------------------------------------------------

QJsonObject AssetEntry::toJson() const
{
    return {{QStringLiteral("id"), id}, {QStringLiteral("name"), name}, {QStringLiteral("revision"), revision},
            {QStringLiteral("duration"), duration}, {QStringLiteral("width"), width}, {QStringLiteral("height"), height},
            {QStringLiteral("savedMs"), double(savedMs)},
            {QStringLiteral("thumbnail"), QDir(folder).filePath(QStringLiteral("thumb.png"))},
            {QStringLiteral("preview"), QDir(folder).filePath(QStringLiteral("preview.png"))}};
}

AssetLibrary::AssetLibrary(QString root)
    : m_root(std::move(root))
{
}

namespace {

std::optional<AssetEntry> readEntry(const QString &folder)
{
    QFile f(QDir(folder).filePath(QStringLiteral("meta.json")));
    if (!f.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QJsonObject m = QJsonDocument::fromJson(f.readAll()).object();
    AssetEntry e;
    e.id = m.value(QStringLiteral("id")).toString();
    if (e.id.isEmpty() || !QFile::exists(QDir(folder).filePath(QStringLiteral("graphic.scene.json"))))
        return std::nullopt;
    e.folder = folder;
    e.name = m.value(QStringLiteral("name")).toString(e.id);
    e.revision = m.value(QStringLiteral("revision")).toInt(1);
    e.duration = m.value(QStringLiteral("duration")).toDouble();
    e.width = m.value(QStringLiteral("width")).toInt();
    e.height = m.value(QStringLiteral("height")).toInt();
    e.savedMs = qint64(m.value(QStringLiteral("savedMs")).toDouble());
    return e;
}

bool writeFile(const QString &path, const QByteArray &bytes)
{
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.commit();
}

bool writeMeta(const AssetEntry &e)
{
    const QJsonObject m{{QStringLiteral("id"), e.id}, {QStringLiteral("name"), e.name}, {QStringLiteral("revision"), e.revision},
                        {QStringLiteral("duration"), e.duration}, {QStringLiteral("width"), e.width},
                        {QStringLiteral("height"), e.height}, {QStringLiteral("savedMs"), double(e.savedMs)}};
    return writeFile(QDir(e.folder).filePath(QStringLiteral("meta.json")), QJsonDocument(m).toJson());
}

bool validAssetId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_-]{1,64}$"));
    return re.match(id).hasMatch();
}

} // namespace

QList<AssetEntry> AssetLibrary::list() const
{
    QList<AssetEntry> out;
    const QDir dir(m_root);
    for (const QString &sub : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (const auto e = readEntry(dir.filePath(sub)))
            out.append(*e);
    std::sort(out.begin(), out.end(), [](const AssetEntry &a, const AssetEntry &b) {
        return a.savedMs != b.savedMs ? a.savedMs > b.savedMs : a.id < b.id;
    });
    return out;
}

std::optional<AssetEntry> AssetLibrary::find(const QString &id) const
{
    if (!validAssetId(id))
        return std::nullopt;
    return readEntry(QDir(m_root).filePath(id));
}

std::optional<QJsonObject> AssetLibrary::load(const QString &id, QString *error) const
{
    const std::optional<AssetEntry> e = find(id);
    if (!e) {
        if (error)
            *error = QStringLiteral("There is no motion graphic '%1' in Media.").arg(id);
        return std::nullopt;
    }
    QFile f(QDir(e->folder).filePath(QStringLiteral("graphic.scene.json")));
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("The motion graphic '%1' could not be read.").arg(e->name);
        return std::nullopt;
    }
    const QJsonObject doc = QJsonDocument::fromJson(f.readAll()).object();
    QString err;
    if (!loadScene(doc, {}, &err)) {
        if (error)
            *error = QStringLiteral("The motion graphic '%1' is damaged: %2").arg(e->name, err);
        return std::nullopt;
    }
    return doc;
}

std::optional<AssetEntry> AssetLibrary::save(const QJsonObject &authoringDoc, const QString &nameIn, const QString &assetId,
                                             const QByteArray &thumbPng, const QByteArray &previewPng, QString *error)
{
    const auto fail = [&](const QString &why) -> std::optional<AssetEntry> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    const QString name = nameIn.trimmed().isEmpty() ? authoringDoc.value(QStringLiteral("label")).toString(QStringLiteral("Motion graphic"))
                                                    : nameIn.trimmed().left(80);
    AssetEntry e;
    if (!assetId.isEmpty()) {
        if (!validAssetId(assetId))
            return fail(QStringLiteral("'%1' is not a motion graphic id.").arg(assetId));
        if (const auto old = find(assetId))
            e = *old;
        e.id = assetId;
        e.folder = QDir(m_root).filePath(assetId);
        e.revision = e.revision + 1;
    } else {
        e.id = QStringLiteral("mg-") + QUuid::createUuid().toString(QUuid::Id128).left(12);
        e.folder = QDir(m_root).filePath(e.id);
        e.revision = 1;
    }
    e.name = name;
    const QJsonObject linked = withAsset(authoringDoc, e.id, e.revision, name);
    const Outcome c = compile(linked);
    if (!c.ok)
        return fail(c.error);
    const QJsonObject timing = c.doc.value(QStringLiteral("timing")).toObject();
    const QJsonObject canvas = c.doc.value(QStringLiteral("canvas")).toObject();
    e.duration = timing.value(QStringLiteral("duration")).toDouble();
    e.width = canvas.value(QStringLiteral("width")).toInt();
    e.height = canvas.value(QStringLiteral("height")).toInt();
    e.savedMs = QDateTime::currentMSecsSinceEpoch();
    if (!QDir().mkpath(e.folder))
        return fail(QStringLiteral("The Motion Graphics folder could not be made: %1").arg(e.folder));
    if (!writeFile(QDir(e.folder).filePath(QStringLiteral("graphic.scene.json")), QJsonDocument(c.doc).toJson(QJsonDocument::Indented)))
        return fail(QStringLiteral("The graphic could not be written to %1.").arg(e.folder));
    if (!thumbPng.isEmpty())
        writeFile(QDir(e.folder).filePath(QStringLiteral("thumb.png")), thumbPng);
    if (!previewPng.isEmpty())
        writeFile(QDir(e.folder).filePath(QStringLiteral("preview.png")), previewPng);
    if (!writeMeta(e))
        return fail(QStringLiteral("The graphic's details could not be written to %1.").arg(e.folder));
    return e;
}

bool AssetLibrary::rename(const QString &id, const QString &nameIn, QString *error)
{
    std::optional<AssetEntry> e = find(id);
    const QString name = nameIn.trimmed().left(80);
    if (!e || name.isEmpty()) {
        if (error)
            *error = !e ? QStringLiteral("There is no motion graphic '%1' in Media.").arg(id) : QStringLiteral("A name cannot be empty.");
        return false;
    }
    e->name = name;
    // The stored document's label and link name follow, so a new insert shows the new name.
    if (const auto doc = load(id)) {
        const QJsonObject info = assetInfo(*doc);
        writeFile(QDir(e->folder).filePath(QStringLiteral("graphic.scene.json")),
                  QJsonDocument(withAsset(*doc, id, info.value(QStringLiteral("revision")).toInt(), name)).toJson(QJsonDocument::Indented));
    }
    return writeMeta(*e);
}

bool AssetLibrary::remove(const QString &id)
{
    const std::optional<AssetEntry> e = find(id);
    return e && QDir(e->folder).removeRecursively();
}

} // namespace drift::scene::mg
