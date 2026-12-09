#include "core/scene/SceneFxUi.h"

#include "core/scene/SceneFx.h"
#include "core/scene/SceneFxEdit.h"
#include "core/scene/SceneTitle.h"

#include <QJsonArray>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace drift::scene::ui {

namespace {

namespace motion = drift::scene::motion;

Outcome fail(const QString &m)
{
    Outcome o;
    o.error = m;
    return o;
}

Outcome fromResult(const edit::Result &r, const QJsonObject &info = {})
{
    if (!r.ok)
        return fail(r.error);
    Outcome o;
    o.ok = true;
    o.doc = r.doc;
    o.info = info;
    if (!r.id.isEmpty())
        o.info.insert(QStringLiteral("id"), r.id);
    return o;
}

struct Meta
{
    QString suffix, label, unit;
    double ampDefault, ampMax, step;
};

// How each property is worded and ranged. Order matters: the first suffix that matches wins.
const QList<Meta> &metas()
{
    static const QList<Meta> m = {
        {QStringLiteral("transform.position"), QStringLiteral("Position"), QStringLiteral("px"), 12.0, 300.0, 1.0},
        {QStringLiteral("transform.rotationDeg"), QStringLiteral("Rotation"), QStringLiteral("degrees"), 3.0, 90.0, 0.5},
        {QStringLiteral("transform.scale"), QStringLiteral("Size"), QStringLiteral("x"), 0.04, 0.5, 0.01},
        {QStringLiteral("transform.opacity"), QStringLiteral("Opacity"), QString(), 0.1, 1.0, 0.01},
        {QStringLiteral("transform.anchor"), QStringLiteral("Anchor point"), QStringLiteral("px"), 8.0, 200.0, 1.0},
        {QStringLiteral("depthPx"), QStringLiteral("Depth"), QStringLiteral("px"), 40.0, 600.0, 1.0},
        {QStringLiteral("camera.position"), QStringLiteral("Camera position"), QStringLiteral("px"), 20.0, 400.0, 1.0},
        {QStringLiteral("camera.anchorWorld"), QStringLiteral("Camera target"), QStringLiteral("px"), 15.0, 400.0, 1.0},
        {QStringLiteral("camera.rotationDeg"), QStringLiteral("Camera angle"), QStringLiteral("degrees"), 1.0, 20.0, 0.1},
        {QStringLiteral("camera.focalLengthPx"), QStringLiteral("Lens"), QStringLiteral("px"), 20.0, 500.0, 1.0},
        {QStringLiteral("camera.zoom"), QStringLiteral("Zoom"), QStringLiteral("x"), 0.02, 0.5, 0.01},
        {QStringLiteral("camera.principalPointPx"), QStringLiteral("Lens centre"), QStringLiteral("px"), 8.0, 200.0, 1.0},
        {QStringLiteral("camera.nearPlanePx"), QStringLiteral("Near cut-off"), QStringLiteral("px"), 5.0, 200.0, 1.0},
        {QStringLiteral("camera.nearFadePx"), QStringLiteral("Near fade"), QStringLiteral("px"), 5.0, 200.0, 1.0},
    };
    return m;
}

Meta metaOf(const QString &path)
{
    for (const Meta &m : metas())
        if (path.endsWith(m.suffix))
            return m;
    return {QString(), QStringLiteral("Value"), QString(), 1.0, 100.0, 0.1};
}

QString componentOf(const QString &path, QString *base)
{
    for (const char *c : {".x", ".y", ".z"})
        if (path.endsWith(QLatin1String(c))) {
            *base = path.left(path.size() - 2);
            return QString(QLatin1String(c)).mid(1);
        }
    *base = path;
    return {};
}

QString labelOf(const QString &path)
{
    QString base;
    const QString comp = componentOf(path, &base);
    const QString owner = base.section(QLatin1Char('.'), 0, 0);
    const Meta m = metaOf(base);
    QString s = owner == QLatin1String("camera") ? m.label : QStringLiteral("%1 of %2").arg(m.label, owner);
    if (!comp.isEmpty())
        s += QStringLiteral(" (%1)").arg(comp);
    return s;
}

QJsonValue jsonOfVec(const motion::Vec &v)
{
    if (v.size() == 1)
        return v.first();
    QJsonArray a;
    for (double d : v)
        a.append(d);
    return a;
}

struct Ctx
{
    std::optional<Scene> scene;
    std::shared_ptr<const motion::FxGraph> graph;
    QString error;
};

// The scene and the graph of every animatable property. Without any modifier the graph does not exist, so one is
// built from a copy of the document that carries a harmless modifier on a property.
Ctx contextOf(const QJsonObject &doc, const QJsonObject &params)
{
    Ctx c;
    c.scene = loadScene(doc, params, &c.error);
    if (!c.scene)
        return c;
    if (c.scene->motion)
        c.graph = c.scene->motion->fxGraph;
    return c;
}

QList<motion::fx::PropInfo> propsOf(const Ctx &c)
{
    if (!c.scene || !c.scene->motion)
        return {};
    return motion::fx::targetableProperties(*c.scene, *c.scene->motion);
}

// The track of a property: from the graph when there is one, otherwise from the rig.
bool trackOf(const Ctx &c, const QString &base, motion::Track *out)
{
    if (c.graph && c.graph->props.contains(base)) {
        *out = c.graph->props.value(base);
        return true;
    }
    if (!c.scene || !c.scene->motion)
        return false;
    const drift::scene::MotionRig &rig = *c.scene->motion;
    const QStringList parts = base.split(QLatin1Char('.'));
    if (parts.size() < 2)
        return false;
    if (parts.first() == QLatin1String("camera") && rig.camera) {
        const QString p = parts.last();
        const motion::Camera &cam = *rig.camera;
        if (p == QLatin1String("position")) *out = cam.position;
        else if (p == QLatin1String("anchorWorld")) *out = cam.anchorWorld;
        else if (p == QLatin1String("rotationDeg")) *out = cam.rotationDeg;
        else if (p == QLatin1String("focalLengthPx")) *out = cam.focalLengthPx;
        else if (p == QLatin1String("zoom")) *out = cam.zoom;
        else if (p == QLatin1String("principalPointPx")) *out = cam.principalPointPx;
        else if (p == QLatin1String("nearPlanePx")) *out = cam.nearPlanePx;
        else if (p == QLatin1String("nearFadePx")) *out = cam.nearFadePx;
        else return false;
        return true;
    }
    const auto it = rig.nodes.constFind(parts.first());
    if (it == rig.nodes.constEnd())
        return false;
    const motion::Node &n = it.value();
    const QString p = parts.last();
    if (p == QLatin1String("depthPx")) { *out = n.depthPx; return true; }
    if (parts.size() == 3 && parts.at(1) == QLatin1String("transform")) {
        if (p == QLatin1String("anchor")) *out = n.transform.anchor;
        else if (p == QLatin1String("position")) *out = n.transform.hasPosition ? n.transform.position : n.transform.anchor;
        else if (p == QLatin1String("rotationDeg")) *out = n.transform.rotationDeg;
        else if (p == QLatin1String("scale")) *out = n.transform.scale;
        else if (p == QLatin1String("opacity")) *out = n.transform.opacity;
        else return false;
        return true;
    }
    return false;
}

QJsonArray itemsOf(const QJsonObject &doc)
{
    return edit::motionItems(doc);
}

QStringList kindsOnTarget(const QJsonArray &items, const QString &base)
{
    QStringList out;
    for (const QJsonValue &v : items) {
        const QJsonObject o = v.toObject();
        QString b;
        componentOf(o.value(QStringLiteral("target")).toString(), &b);
        if (b != base || !o.value(QStringLiteral("enabled")).toBool(true))
            continue;
        const QString type = o.value(QStringLiteral("type")).toString();
        const QString badge = type == QLatin1String("link") ? QStringLiteral("linked")
                              : type == QLatin1String("timeOffset") ? QStringLiteral("delay")
                              : type == QLatin1String("expr") ? QStringLiteral("formula") : type;
        if (!out.contains(badge))
            out << badge;
    }
    return out;
}

QString kindOfType(const QString &type)
{
    return type == QLatin1String("timeOffset") ? QStringLiteral("delay") : type == QLatin1String("expr") ? QStringLiteral("formula") : type;
}

QString number(double v)
{
    return QString::number(v, 'g', 4);
}

QString plainLabel(const QJsonObject &o)
{
    const QString type = o.value(QStringLiteral("type")).toString();
    const QString target = o.value(QStringLiteral("target")).toString();
    QString base;
    componentOf(target, &base);
    const Meta m = metaOf(base);
    const QString what = labelOf(target);
    const QString unit = m.unit.isEmpty() ? QString() : QStringLiteral(" ") + m.unit;
    if (type == QLatin1String("wiggle")) {
        const QJsonValue a = o.value(QStringLiteral("amp"));
        QString amount;
        if (a.isArray()) {
            QStringList l;
            for (const QJsonValue &x : a.toArray())
                l << number(x.toDouble());
            l.removeDuplicates(); // "12, 12" is just "12"
            amount = l.join(QStringLiteral(", "));
        } else {
            amount = number(a.toDouble());
        }
        return QStringLiteral("%1 wiggles %2 times a second, up to %3%4.")
            .arg(what, number(o.value(QStringLiteral("freqHz")).toDouble()), amount, unit);
    }
    if (type == QLatin1String("loop")) {
        const QString mode = o.value(QStringLiteral("mode")).toString(QStringLiteral("cycle"));
        return QStringLiteral("%1 %2 after its last key.")
            .arg(what, mode == QLatin1String("pingpong") ? QStringLiteral("plays back and forth")
                       : mode == QLatin1String("offset") ? QStringLiteral("keeps going, adding each round's change")
                                                         : QStringLiteral("repeats from its first key"));
    }
    if (type == QLatin1String("link")) {
        const QString add = o.value(QStringLiteral("mode")).toString() == QLatin1String("add") ? QStringLiteral(" on top of its own animation") : QString();
        return QStringLiteral("%1 follows %2 (x %3, plus %4)%5.")
            .arg(what, labelOf(o.value(QStringLiteral("source")).toString()), number(o.value(QStringLiteral("scale")).toDouble(1.0)),
                 number(o.value(QStringLiteral("offset")).toDouble(0.0)), add);
    }
    if (type == QLatin1String("timeOffset")) {
        const double s = o.value(QStringLiteral("seconds")).toDouble();
        return QStringLiteral("%1 plays %2 seconds %3.").arg(what, number(std::abs(s)), s < 0 ? QStringLiteral("later") : QStringLiteral("earlier"));
    }
    return QStringLiteral("%1 is set by a formula.").arg(what);
}

QJsonObject slider(const QString &field, const QString &label, const QString &unit, double lo, double hi, double step, double def,
                   double value, const QString &tip)
{
    return {{QStringLiteral("field"), field}, {QStringLiteral("label"), label}, {QStringLiteral("unit"), unit}, {QStringLiteral("min"), lo},
            {QStringLiteral("max"), hi}, {QStringLiteral("step"), step}, {QStringLiteral("default"), def}, {QStringLiteral("value"), value},
            {QStringLiteral("tooltip"), tip}};
}

QJsonObject option(const QString &id, const QString &label, const QString &tip)
{
    return {{QStringLiteral("id"), id}, {QStringLiteral("label"), label}, {QStringLiteral("tooltip"), tip}};
}

QJsonObject itemById(const QJsonObject &doc, const QString &id)
{
    for (const QJsonValue &v : itemsOf(doc))
        if (v.toObject().value(QStringLiteral("id")).toString() == id)
            return v.toObject();
    return {};
}

// The wiggle amount a property starts at: one number for a single value, the same for every component of a vector.
QJsonValue defaultAmp(const QString &target, int dims)
{
    const double a = metaOf(target).ampDefault;
    if (dims <= 1)
        return a;
    QJsonArray l;
    for (int i = 0; i < dims; ++i)
        l.append(a);
    return l;
}

} // namespace

QJsonObject propertyInfo(const QJsonObject &doc, const QString &target, double t, const QJsonObject &params)
{
    const Ctx c = contextOf(doc, params);
    if (!c.scene)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), c.error}};
    QString base;
    const QString comp = componentOf(target, &base);
    int dims = 0;
    for (const auto &p : propsOf(c))
        if (p.path == base)
            dims = p.dims;
    if (!dims)
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("'%1' is not a property that can have motion. Use <actor>.transform.position, "
                                                         "rotationDeg, scale, opacity or anchor, <actor>.depthPx, or camera.position, anchorWorld, "
                                                         "rotationDeg, focalLengthPx, zoom or principalPointPx (a component may end in .x, .y or .z).")
                                       .arg(target)}};
    const Meta m = metaOf(base);
    motion::Track tr;
    const bool have = trackOf(c, base, &tr);
    return {{QStringLiteral("ok"), true}, {QStringLiteral("path"), target}, {QStringLiteral("base"), base},
            {QStringLiteral("component"), comp}, {QStringLiteral("label"), labelOf(target)}, {QStringLiteral("unit"), m.unit},
            {QStringLiteral("dims"), comp.isEmpty() ? dims : 1}, {QStringLiteral("ampDefault"), m.ampDefault}, {QStringLiteral("ampMax"), m.ampMax},
            {QStringLiteral("keyed"), have && tr.keys.size() >= 2}, {QStringLiteral("keys"), have ? int(tr.keys.size()) : 0},
            {QStringLiteral("value"), have ? jsonOfVec(tr.at(t)) : QJsonValue()}};
}

QJsonObject addMotionMenu(const QJsonObject &doc, const QString &target, const QJsonObject &params)
{
    const QJsonObject info = propertyInfo(doc, target, 0.0, params);
    if (!info.value(QStringLiteral("ok")).toBool())
        return info;
    const bool keyed = info.value(QStringLiteral("keyed")).toBool();
    const bool wholeProperty = info.value(QStringLiteral("component")).toString().isEmpty();
    const auto entry = [](const QString &kind, const QString &label, const QString &summary, bool enabled, const QString &reason, bool more) {
        return QJsonObject{{QStringLiteral("kind"), kind}, {QStringLiteral("label"), label}, {QStringLiteral("summary"), summary},
                           {QStringLiteral("enabled"), enabled}, {QStringLiteral("reason"), reason}, {QStringLiteral("more"), more}};
    };
    QJsonArray entries;
    entries << entry(QStringLiteral("wiggle"), QStringLiteral("Wiggle"), QStringLiteral("Makes it shake a little, in a random but repeatable way."), true, {}, false);
    entries << entry(QStringLiteral("loop"), QStringLiteral("Loop"), QStringLiteral("Plays its animation again and again."), keyed && wholeProperty,
                     !wholeProperty ? QStringLiteral("Loop works on the whole property, not one part of it.")
                     : keyed ? QString() : QStringLiteral("Loop needs movement: key this property at two different times first."), false);
    entries << entry(QStringLiteral("link"), QStringLiteral("Link to..."), QStringLiteral("Makes it follow another property: drag the pick whip onto it."), true, {}, false);
    entries << entry(QStringLiteral("delay"), QStringLiteral("Delay"), QStringLiteral("Starts its animation later (or earlier) without moving its keys."), keyed && wholeProperty,
                     !wholeProperty ? QStringLiteral("Delay works on the whole property, not one part of it.")
                     : keyed ? QString() : QStringLiteral("Delay needs movement: key this property at two different times first."), true);
    entries << entry(QStringLiteral("formula"), QStringLiteral("Formula"), QStringLiteral("A small calculation from a list of safe building blocks, for when the presets are not enough."), true, {}, true);
    return {{QStringLiteral("ok"), true}, {QStringLiteral("property"), info}, {QStringLiteral("entries"), entries},
            {QStringLiteral("existing"), QJsonArray::fromStringList(kindsOnTarget(itemsOf(doc), info.value(QStringLiteral("base")).toString()))},
            {QStringLiteral("empty"), QStringLiteral("Nothing is moving this property yet. Pick Wiggle, Loop or Link to start.")}};
}

QJsonObject motionPanel(const QJsonObject &doc, const QString &kind, const QString &target, const QString &id, const QJsonObject &params)
{
    const QJsonObject info = propertyInfo(doc, target, 0.0, params);
    if (!info.value(QStringLiteral("ok")).toBool())
        return info;
    const QJsonObject cur = id.isEmpty() ? QJsonObject() : itemById(doc, id);
    if (!id.isEmpty() && cur.isEmpty())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no motion '%1'").arg(id)}};
    const Meta m = metaOf(info.value(QStringLiteral("base")).toString());
    const QString unit = m.unit;
    QJsonArray sliders, choices;
    QString title;
    if (kind == QLatin1String("wiggle")) {
        title = QStringLiteral("Wiggle %1").arg(info.value(QStringLiteral("label")).toString());
        const QJsonValue amp = cur.value(QStringLiteral("amp"));
        const double ampNow = amp.isArray() ? (amp.toArray().isEmpty() ? m.ampDefault : amp.toArray().at(0).toDouble()) : amp.isDouble() ? amp.toDouble() : m.ampDefault;
        sliders << slider(QStringLiteral("freqHz"), QStringLiteral("Speed"), QStringLiteral("times a second"), 0.1, 20.0, 0.1, 2.0,
                          cur.value(QStringLiteral("freqHz")).toDouble(2.0), QStringLiteral("How many times a second it picks a new direction. Low is a slow drift, high is a buzz."));
        sliders << slider(QStringLiteral("amp"), QStringLiteral("Amount"), unit, 0.0, m.ampMax, m.step, m.ampDefault, ampNow,
                          QStringLiteral("How far it may wander from where it would be. 0 turns the wiggle off without removing it."));
        sliders << slider(QStringLiteral("seed"), QStringLiteral("Pattern"), QString(), 1.0, 99.0, 1.0, 1.0, cur.value(QStringLiteral("seed")).toDouble(1.0),
                          QStringLiteral("Which random pattern it follows. The same number always wiggles the same way; use Shuffle to try another."));
    } else if (kind == QLatin1String("loop")) {
        title = QStringLiteral("Loop %1").arg(info.value(QStringLiteral("label")).toString());
        choices << QJsonObject{{QStringLiteral("field"), QStringLiteral("mode")}, {QStringLiteral("label"), QStringLiteral("After the last key")},
                               {QStringLiteral("default"), QStringLiteral("cycle")},
                               {QStringLiteral("value"), cur.value(QStringLiteral("mode")).toString(QStringLiteral("cycle"))},
                               {QStringLiteral("options"), QJsonArray{option(QStringLiteral("cycle"), QStringLiteral("Repeat"), QStringLiteral("Starts again from the first key, so it jumps back.")),
                                                                      option(QStringLiteral("pingpong"), QStringLiteral("Back and forth"), QStringLiteral("Plays forwards, then backwards, with no jump.")),
                                                                      option(QStringLiteral("offset"), QStringLiteral("Keep going"), QStringLiteral("Repeats the move and adds its change each round, so it keeps travelling."))}}};
    } else if (kind == QLatin1String("link")) {
        title = QStringLiteral("Link %1").arg(info.value(QStringLiteral("label")).toString());
        const double range = std::max(10.0, m.ampMax);
        sliders << slider(QStringLiteral("scale"), QStringLiteral("Strength"), QStringLiteral("x"), -10.0, 10.0, 0.05, 1.0, cur.value(QStringLiteral("scale")).toDouble(1.0),
                          QStringLiteral("How strongly it copies the other property. 1 is the same, 0.5 is half, -1 goes the opposite way."));
        sliders << slider(QStringLiteral("offset"), QStringLiteral("Shift"), unit, -range, range, m.step, 0.0, cur.value(QStringLiteral("offset")).toDouble(0.0),
                          QStringLiteral("Added after copying, to keep it a little apart from the other property."));
        choices << QJsonObject{{QStringLiteral("field"), QStringLiteral("mode")}, {QStringLiteral("label"), QStringLiteral("With its own animation")},
                               {QStringLiteral("default"), QStringLiteral("replace")},
                               {QStringLiteral("value"), cur.value(QStringLiteral("mode")).toString(QStringLiteral("replace"))},
                               {QStringLiteral("options"), QJsonArray{option(QStringLiteral("replace"), QStringLiteral("Follow only"), QStringLiteral("It does what the other property does and ignores its own keys.")),
                                                                      option(QStringLiteral("add"), QStringLiteral("Add to it"), QStringLiteral("Its own keys still play, and the other property's movement is added on top."))}}};
    } else if (kind == QLatin1String("delay")) {
        title = QStringLiteral("Delay %1").arg(info.value(QStringLiteral("label")).toString());
        sliders << slider(QStringLiteral("seconds"), QStringLiteral("Time shift"), QStringLiteral("seconds"), -5.0, 5.0, 0.05, 0.0, cur.value(QStringLiteral("seconds")).toDouble(0.0),
                          QStringLiteral("Negative delays the animation (it starts later), positive plays it earlier. The keys stay where they are."));
    } else if (kind == QLatin1String("formula")) {
        title = QStringLiteral("Formula for %1").arg(info.value(QStringLiteral("label")).toString());
    } else {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("'%1' is not a kind of motion; use wiggle, loop, link, delay or formula").arg(kind)}};
    }
    return {{QStringLiteral("ok"), true}, {QStringLiteral("kind"), kind}, {QStringLiteral("title"), title}, {QStringLiteral("property"), info},
            {QStringLiteral("sliders"), sliders}, {QStringLiteral("choices"), choices},
            {QStringLiteral("reset"), QStringLiteral("Reset puts these settings back to what they were when you added the motion.")},
            {QStringLiteral("id"), id}};
}

Outcome addMotion(const QJsonObject &doc, const QString &kind, const QString &target, const QJsonObject &values, const QJsonObject &params)
{
    const QJsonObject info = propertyInfo(doc, target, 0.0, params);
    if (!info.value(QStringLiteral("ok")).toBool())
        return fail(info.value(QStringLiteral("error")).toString());
    const QString base = info.value(QStringLiteral("base")).toString();
    const int dims = info.value(QStringLiteral("dims")).toInt(1);
    const bool wholeProperty = info.value(QStringLiteral("component")).toString().isEmpty();
    // `amount` overrides the default amount of a wiggle: one number for every part, or a list per part.
    edit::Result r;
    if (kind == QLatin1String("wiggle")) {
        const double freq = values.contains(QStringLiteral("freq_hz")) ? values.value(QStringLiteral("freq_hz")).toDouble(2.0) : 2.0;
        QJsonValue amp = defaultAmp(base, dims);
        if (values.contains(QStringLiteral("amount"))) {
            const QJsonValue a = values.value(QStringLiteral("amount"));
            if (a.isArray() || a.isDouble())
                amp = a;
            else
                return fail(QStringLiteral("'amount' must be a number, or a list with one number per part"));
        }
        const int seed = values.contains(QStringLiteral("seed")) ? int(values.value(QStringLiteral("seed")).toDouble(-1.0)) : -1;
        r = edit::addWiggle(doc, target, freq, amp, seed, params);
    } else if (kind == QLatin1String("loop")) {
        if (!wholeProperty)
            return fail(QStringLiteral("Loop works on the whole property, not one part of it."));
        r = edit::addLoop(doc, target, values.value(QStringLiteral("mode")).toString(QStringLiteral("cycle")), params);
    } else if (kind == QLatin1String("link")) {
        const QString source = values.value(QStringLiteral("source")).toString();
        if (source.isEmpty())
            return fail(QStringLiteral("'source' is required: the property to follow, for example title.transform.position"));
        r = edit::addLink(doc, target, source, values.value(QStringLiteral("scale")).toDouble(1.0), values.value(QStringLiteral("offset")).toDouble(0.0),
                          values.value(QStringLiteral("mode")).toString(QStringLiteral("replace")), params);
    } else if (kind == QLatin1String("delay")) {
        if (!wholeProperty)
            return fail(QStringLiteral("Delay works on the whole property, not one part of it."));
        r = edit::setTimeOffset(doc, target, values.value(QStringLiteral("seconds")).toDouble(-0.5), params);
    } else if (kind == QLatin1String("formula")) {
        if (!values.contains(QStringLiteral("expr")))
            return fail(QStringLiteral("'expr' is required: a formula such as value + 10 * sin(time * 2), or its JSON form"));
        r = edit::addExpression(doc, target, values.value(QStringLiteral("expr")), params);
    } else {
        return fail(QStringLiteral("'%1' is not a kind of motion; use wiggle, loop, link, delay or formula").arg(kind));
    }
    return fromResult(r, {{QStringLiteral("target"), target}, {QStringLiteral("kind"), kind}});
}

Outcome setMotion(const QJsonObject &doc, const QString &id, const QString &field, const QJsonValue &value, const QJsonObject &params)
{
    return fromResult(edit::setMotion(doc, id, field, value, params));
}

Outcome resetMotion(const QJsonObject &doc, const QString &id, const QJsonObject &params)
{
    const QJsonObject cur = itemById(doc, id);
    QJsonValue amp;
    if (!cur.isEmpty() && cur.value(QStringLiteral("type")).toString() == QLatin1String("wiggle")) {
        const QJsonObject info = propertyInfo(doc, cur.value(QStringLiteral("target")).toString(), 0.0, params);
        if (info.value(QStringLiteral("ok")).toBool())
            amp = defaultAmp(info.value(QStringLiteral("base")).toString(), info.value(QStringLiteral("dims")).toInt(1));
    }
    return fromResult(edit::resetMotion(doc, id, params, amp));
}

Outcome rerollMotion(const QJsonObject &doc, const QString &id, const QJsonObject &params)
{
    return fromResult(edit::rerollWiggle(doc, id, params));
}

Outcome removeMotion(const QJsonObject &doc, const QString &idOrTarget, const QJsonObject &params)
{
    return fromResult(edit::removeMotion(doc, idOrTarget, params));
}

Outcome setKeyFeel(const QJsonObject &doc, const QString &target, double t, const QString &ease, const QJsonObject &params)
{
    return fromResult(edit::setKeyEase(doc, target, t, ease, params), {{QStringLiteral("target"), target}, {QStringLiteral("ease"), ease}});
}

QJsonArray motionRows(const QJsonObject &doc, double t, const QJsonObject &params)
{
    QJsonArray rows;
    const QJsonArray items = itemsOf(doc);
    if (items.isEmpty())
        return rows;
    const Ctx c = contextOf(doc, params);
    for (const QJsonValue &v : items) {
        const QJsonObject o = v.toObject();
        const QString target = o.value(QStringLiteral("target")).toString();
        QString base;
        const QString comp = componentOf(target, &base);
        QJsonObject row{{QStringLiteral("id"), o.value(QStringLiteral("id"))}, {QStringLiteral("kind"), kindOfType(o.value(QStringLiteral("type")).toString())},
                        {QStringLiteral("target"), target}, {QStringLiteral("enabled"), o.value(QStringLiteral("enabled")).toBool(true)},
                        {QStringLiteral("label"), plainLabel(o)}, {QStringLiteral("settings"), o}};
        motion::Track tr;
        if (c.scene && trackOf(c, base, &tr)) {
            motion::Vec now = tr.at(t), raw = tr.rawAt(t);
            if (!comp.isEmpty()) {
                const int i = comp == QLatin1String("x") ? 0 : comp == QLatin1String("y") ? 1 : 2;
                if (i < now.size()) now = {now.at(i)};
                if (i < raw.size()) raw = {raw.at(i)};
            }
            row.insert(QStringLiteral("value"), jsonOfVec(now));
            row.insert(QStringLiteral("keyframeValue"), jsonOfVec(raw));
        }
        if (o.value(QStringLiteral("type")).toString() == QLatin1String("expr")) {
            try {
                row.insert(QStringLiteral("expression"), motion::fx::exprToJson(motion::fx::parseExpression(o.value(QStringLiteral("expr")), QStringLiteral("expr"))));
            } catch (const motion::fx::Error &) {
            }
        }
        rows.append(row);
    }
    return rows;
}

QJsonObject motionBadges(const QJsonObject &doc)
{
    QJsonObject out;
    QSet<QString> seen;
    for (const QJsonValue &v : itemsOf(doc)) {
        QString base;
        componentOf(v.toObject().value(QStringLiteral("target")).toString(), &base);
        if (seen.contains(base))
            continue;
        seen.insert(base);
        const QStringList k = kindsOnTarget(itemsOf(doc), base);
        if (!k.isEmpty())
            out.insert(base, QJsonArray::fromStringList(k));
    }
    return out;
}

QJsonArray pickwhipTargets(const QJsonObject &doc, const QString &target, const QJsonObject &params)
{
    QJsonArray out;
    const Ctx c = contextOf(doc, params);
    if (!c.scene)
        return out;
    QString targetBase;
    const QString targetComp = componentOf(target, &targetBase);
    int targetDims = 1;
    for (const auto &p : propsOf(c))
        if (p.path == targetBase)
            targetDims = targetComp.isEmpty() ? p.dims : 1;
    const auto consider = [&](const QString &path, int dims) {
        QJsonObject row{{QStringLiteral("path"), path}, {QStringLiteral("label"), labelOf(path)}, {QStringLiteral("dims"), dims}};
        QString reason;
        QString base;
        componentOf(path, &base);
        if (base == targetBase && (targetComp.isEmpty() || path == target || path == targetBase)) {
            reason = QStringLiteral("A property cannot follow itself.");
        } else {
            // Try it: the loader's own cycle and shape checks give the reason in plain words.
            const edit::Result r = edit::addLink(doc, target, path, 1.0, 0.0, QStringLiteral("replace"), params);
            if (!r.ok) {
                reason = r.error;
                const int colon = reason.indexOf(QStringLiteral("): "));
                if (reason.startsWith(QStringLiteral("motionFx (")) && colon > 0)
                    reason = reason.mid(colon + 3); // "motionFx (link2): " is for files, not for people
            }
        }
        row.insert(QStringLiteral("ok"), reason.isEmpty());
        row.insert(QStringLiteral("reason"), reason);
        out.append(row);
    };
    for (const auto &p : propsOf(c)) {
        if (p.dims == targetDims)
            consider(p.path, p.dims); // the whole property, when it has the same shape as the one that follows
        if (p.dims > 1)
            for (int k = 0; k < p.dims; ++k) // or one part of it
                consider(p.path + QLatin1Char('.') + QLatin1Char("xyz"[k]), 1);
    }
    return out;
}

QJsonObject motionState(const QJsonObject &doc, double t, const QJsonObject &params)
{
    QJsonObject out{{QStringLiteral("items"), motionRows(doc, t, params)}, {QStringLiteral("badges"), motionBadges(doc)}};
    if (out.value(QStringLiteral("items")).toArray().isEmpty())
        out.insert(QStringLiteral("empty"), QStringLiteral("No motion yet. Right-click a property and choose Add Motion."));
    QJsonArray props;
    const Ctx c = contextOf(doc, params);
    for (const auto &p : propsOf(c))
        props.append(QJsonObject{{QStringLiteral("path"), p.path}, {QStringLiteral("label"), labelOf(p.path)}, {QStringLiteral("dims"), p.dims}});
    out.insert(QStringLiteral("properties"), props);
    return out;
}

} // namespace drift::scene::ui
