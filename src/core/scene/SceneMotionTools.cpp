#include "core/scene/SceneMotionTools.h"

#include "core/scene/SceneMaskEdit.h"
#include "core/scene/SceneFxEdit.h"
#include "core/scene/SceneFxUi.h"
#include "core/scene/SceneMaskUi.h"
#include "core/scene/SceneMotionEdit.h"

#include <QJsonArray>
#include <cmath>

namespace drift::scene::tools {

namespace {

using ui::Outcome;

Outcome fail(const QString &message)
{
    Outcome o;
    o.error = message;
    return o;
}

// Typed argument readers. Each fills `error` with a sentence naming the argument and returns false.
struct Args
{
    const QJsonObject &a;
    QString error;

    bool has(const QString &k) const { return a.contains(k) && !a.value(k).isNull(); }

    bool str(const QString &k, QString &out, bool required)
    {
        if (!has(k)) {
            if (required)
                error = QStringLiteral("'%1' is required (a string)").arg(k);
            return !required;
        }
        if (!a.value(k).isString()) {
            error = QStringLiteral("'%1' must be a string").arg(k);
            return false;
        }
        out = a.value(k).toString().trimmed();
        if (required && out.isEmpty()) {
            error = QStringLiteral("'%1' must not be empty").arg(k);
            return false;
        }
        return true;
    }

    bool num(const QString &k, double &out, bool required)
    {
        if (!has(k)) {
            if (required)
                error = QStringLiteral("'%1' is required (a number)").arg(k);
            return !required;
        }
        if (!a.value(k).isDouble() || !std::isfinite(a.value(k).toDouble())) {
            error = QStringLiteral("'%1' must be a finite number").arg(k);
            return false;
        }
        out = a.value(k).toDouble();
        return true;
    }

    bool flag(const QString &k, bool &out)
    {
        if (!has(k))
            return true;
        if (!a.value(k).isBool()) {
            error = QStringLiteral("'%1' must be true or false").arg(k);
            return false;
        }
        out = a.value(k).toBool();
        return true;
    }
};

#define NEED(call)                                                                                                     \
    if (!(call))                                                                                                       \
    return fail(in.error)

Outcome addSceneCamera(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString preset = QStringLiteral("static");
    double start = 0.0, duration = 2.0, intensity = 1.0;
    NEED(in.str(QStringLiteral("preset"), preset, false));
    NEED(in.num(QStringLiteral("start"), start, false));
    NEED(in.num(QStringLiteral("duration"), duration, false));
    NEED(in.num(QStringLiteral("intensity"), intensity, false));
    if (ui::hasCamera(doc))
        return fail(QStringLiteral("this title already has a camera; use apply_camera_preset to change its move"));
    if (!edit::cameraPresets().contains(preset))
        return fail(QStringLiteral("unknown camera preset '%1'; use one of: %2")
                        .arg(preset, edit::cameraPresets().join(QStringLiteral(", "))));
    // Add the resting camera, then apply the preset: the same camera as addCamera(preset), with the
    // intensity applied and the same refusals as the UI.
    const edit::Result base = edit::addCamera(doc, QStringLiteral("static"), start, duration, params);
    if (!base.ok)
        return fail(base.error);
    Outcome o = ui::applyCameraPreset(base.doc, preset, start, duration, intensity, params);
    if (o.ok)
        o.info.insert(QStringLiteral("camera"), base.id);
    return o;
}

Outcome applyPreset(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString preset;
    double start = 0.0, duration = 2.0, intensity = 1.0;
    NEED(in.str(QStringLiteral("preset"), preset, true));
    NEED(in.num(QStringLiteral("start"), start, false));
    NEED(in.num(QStringLiteral("duration"), duration, false));
    NEED(in.num(QStringLiteral("intensity"), intensity, false));
    return ui::applyCameraPreset(doc, preset, start, duration, intensity, params);
}

Outcome setCameraKeyframe(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString property, ease = QStringLiteral("smoothstep");
    double t = 0.0;
    bool key = true;
    NEED(in.str(QStringLiteral("property"), property, true));
    NEED(in.num(QStringLiteral("t"), t, true));
    NEED(in.str(QStringLiteral("ease"), ease, false));
    NEED(in.flag(QStringLiteral("key"), key));
    if (!in.has(QStringLiteral("value")))
        return fail(QStringLiteral("'value' is required (a number, or [x, y, z] for position, anchorWorld and rotationDeg)"));
    return ui::setCameraProperty(doc, property, t, args.value(QStringLiteral("value")), key, ease, params);
}

Outcome setParentTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString child, parent, mode = QStringLiteral("link");
    double offset = 0.0;
    NEED(in.str(QStringLiteral("child"), child, true));
    NEED(in.str(QStringLiteral("parent"), parent, false));
    NEED(in.num(QStringLiteral("offset_frames"), offset, false));
    NEED(in.str(QStringLiteral("mode"), mode, false));
    if (mode == QLatin1String("bake"))
        return ui::unparentAndBake(doc, child, params);
    if (mode == QLatin1String("unparent"))
        parent.clear();
    else if (mode != QLatin1String("link"))
        return fail(QStringLiteral("'mode' must be link, unparent or bake"));
    return ui::setParentChecked(doc, child, parent, offset, params);
}

Outcome addNullTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    double x = 960.0, y = 540.0;
    QString id;
    NEED(in.num(QStringLiteral("x"), x, false));
    NEED(in.num(QStringLiteral("y"), y, false));
    NEED(in.str(QStringLiteral("id"), id, false));
    const edit::Result r = edit::addNull(doc, QPointF(x, y), id, params);
    Outcome o;
    o.ok = r.ok;
    o.doc = r.doc;
    o.error = r.error;
    o.info.insert(QStringLiteral("id"), r.id);
    return o;
}

Outcome setMotionBlur(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString preset, quality, actor;
    double phase = 0.0;
    bool sharp = false;
    NEED(in.str(QStringLiteral("preset"), preset, false));
    NEED(in.str(QStringLiteral("quality"), quality, false));
    NEED(in.num(QStringLiteral("phase_deg"), phase, false));
    NEED(in.str(QStringLiteral("actor"), actor, false));
    NEED(in.flag(QStringLiteral("sharp"), sharp));
    if (!actor.isEmpty()) { // a per-actor opt-out: stays sharp while the rest blurs
        const edit::Result r = edit::setActorMotionBlur(doc, actor, !sharp, params);
        Outcome o;
        o.ok = r.ok;
        o.doc = r.doc;
        o.error = r.error;
        return o;
    }
    if (preset.isEmpty())
        return fail(QStringLiteral("'preset' is required: off, crisp, natural or long"));
    return ui::setBlurPreset(doc, preset, quality, phase, params);
}

Outcome setDepthTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString actor;
    double depth = 0.0;
    bool stage = false;
    NEED(in.flag(QStringLiteral("stage"), stage));
    if (stage) {
        const QJsonValue r = args.value(QStringLiteral("roles")), d = args.value(QStringLiteral("depths"));
        if ((!r.isUndefined() && !r.isNull() && !r.isObject()) || (!d.isUndefined() && !d.isNull() && !d.isObject()))
            return fail(QStringLiteral("'roles' and 'depths' must be objects: {actorId: role} and {role: px}"));
        return ui::stageDepth(doc, r.toObject(), d.toObject(), params);
    }
    NEED(in.str(QStringLiteral("actor"), actor, true));
    NEED(in.num(QStringLiteral("depth_px"), depth, true));
    const edit::Result r = edit::setDepth(doc, actor, depth, params);
    Outcome o;
    o.ok = r.ok;
    o.doc = r.doc;
    o.error = r.error;
    return o;
}

Outcome setShake(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    double seed = 1.0, amp = 0.0, roll = 0.0, rate = 7.0;
    NEED(in.num(QStringLiteral("seed"), seed, false));
    NEED(in.num(QStringLiteral("amount_px"), amp, true));
    NEED(in.num(QStringLiteral("roll_deg"), roll, false));
    NEED(in.num(QStringLiteral("rate_hz"), rate, false));
    if (seed != std::floor(seed))
        return fail(QStringLiteral("'seed' must be a whole number"));
    return ui::setCameraShake(doc, int(seed), amp, roll, rate, params);
}

Outcome retimeKeys(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    double from = 0.0, to = 0.0;
    NEED(in.num(QStringLiteral("from"), from, true));
    NEED(in.num(QStringLiteral("to"), to, true));
    return ui::retimeCameraKeys(doc, from, to, params);
}

Outcome reframe(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString subject;
    double t = 0.0, cx = 0.0, cy = 0.0, dx = 0.0, dy = 0.0;
    bool key = false;
    NEED(in.str(QStringLiteral("subject"), subject, true));
    NEED(in.num(QStringLiteral("t"), t, false));
    NEED(in.num(QStringLiteral("center_x"), cx, true));
    NEED(in.num(QStringLiteral("center_y"), cy, true));
    NEED(in.num(QStringLiteral("dx"), dx, true));
    NEED(in.num(QStringLiteral("dy"), dy, true));
    NEED(in.flag(QStringLiteral("key"), key));
    return ui::reframeCamera(doc, t, subject, QPointF(cx, cy), dx, dy, key, params);
}

Outcome removeCameraTool(const QJsonObject &, const QJsonObject &doc, const QJsonObject &params)
{
    return ui::removeCamera(doc, params);
}

Outcome deleteTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString actor, children = QStringLiteral("convert");
    NEED(in.str(QStringLiteral("actor"), actor, true));
    NEED(in.str(QStringLiteral("children"), children, false));
    return ui::deleteActor(doc, actor, children, params);
}

// ---- masks and mattes (docs/scene-mask-ui.md) ---------------------------------------------------------
Outcome fromResult(const edit::Result &r, const QString &idKey = QStringLiteral("id"))
{
    if (!r.ok)
        return fail(r.error);
    Outcome o;
    o.ok = true;
    o.doc = r.doc;
    if (!r.id.isEmpty())
        o.info.insert(idKey, r.id);
    return o;
}

bool readPoints(const QJsonValue &v, QJsonArray *out, QString *error)
{
    if (!v.isArray()) {
        *error = QStringLiteral("points must be a list of [x, y]");
        return false;
    }
    for (const QJsonValue &p : v.toArray()) {
        const QJsonArray a = p.toArray();
        if (a.size() != 2 || !a.at(0).isDouble() || !a.at(1).isDouble() || !std::isfinite(a.at(0).toDouble())
            || !std::isfinite(a.at(1).toDouble())) {
            *error = QStringLiteral("every point must be [x, y] with finite numbers");
            return false;
        }
    }
    *out = v.toArray();
    return true;
}

Outcome addMaskTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString actor, shape, id;
    NEED(in.str(QStringLiteral("actor"), actor, true));
    NEED(in.str(QStringLiteral("shape"), shape, true));
    NEED(in.str(QStringLiteral("id"), id, false));
    QJsonObject props;
    for (const char *k : {"mode"}) {
        QString v;
        NEED(in.str(QLatin1String(k), v, false));
        if (in.has(QLatin1String(k)))
            props.insert(QLatin1String(k), v);
    }
    for (const char *k : {"feather", "expansion", "opacity"}) {
        double v = 0.0;
        NEED(in.num(QLatin1String(k), v, false));
        if (in.has(QLatin1String(k)))
            props.insert(QLatin1String(k), v);
    }
    for (const char *k : {"invert", "enabled"}) {
        bool v = false;
        NEED(in.flag(QLatin1String(k), v));
        if (in.has(QLatin1String(k)))
            props.insert(QLatin1String(k), v);
    }
    // Where the shape is: `geometry` (the file's own fields), `drag` [x0, y0, x1, y1] (a rectangle or ellipse
    // dragged out on the preview), `stroke` [[x, y] ...] (a freehand line, simplified to a path) or nothing
    // (a default shape in the actor's box).
    QJsonObject geometry;
    QString error;
    if (in.has(QStringLiteral("geometry"))) {
        if (!args.value(QStringLiteral("geometry")).isObject())
            return fail(QStringLiteral("'geometry' must be an object with box, center and radii, or points"));
        geometry = args.value(QStringLiteral("geometry")).toObject();
    } else if (in.has(QStringLiteral("drag"))) {
        const QJsonArray d = args.value(QStringLiteral("drag")).toArray();
        if (d.size() != 4)
            return fail(QStringLiteral("'drag' must be [x0, y0, x1, y1]"));
        if (shape == QLatin1String("path"))
            return fail(QStringLiteral("a path is drawn with 'stroke', not 'drag'"));
        geometry = ui::shapeFromDrag(shape, d.at(0).toDouble(), d.at(1).toDouble(), d.at(2).toDouble(), d.at(3).toDouble(),
                                     args.value(QStringLiteral("from_center")).toBool(), args.value(QStringLiteral("square")).toBool());
        if (geometry.isEmpty())
            return fail(QStringLiteral("that drag is too small to make a shape"));
    } else if (in.has(QStringLiteral("stroke"))) {
        QJsonArray pts;
        if (!readPoints(args.value(QStringLiteral("stroke")), &pts, &error))
            return fail(error);
        const QJsonArray path = edit::simplifyStroke(pts, args.value(QStringLiteral("tolerance_px")).toDouble(1.5));
        if (path.isEmpty())
            return fail(QStringLiteral("the stroke needs at least 3 different points"));
        if (shape != QLatin1String("path"))
            return fail(QStringLiteral("a stroke makes a path mask: use shape \"path\""));
        geometry = {{QStringLiteral("points"), path}};
    }
    Outcome o = fromResult(edit::addMask(doc, actor, shape, geometry, props, id, params), QStringLiteral("mask"));
    if (o.ok && geometry.contains(QStringLiteral("points")))
        o.info.insert(QStringLiteral("points"), int(geometry.value(QStringLiteral("points")).toArray().size()));
    return o;
}

Outcome setMaskTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString actor, mask, property, ease = QStringLiteral("smoothstep");
    double t = 0.0;
    bool key = false;
    NEED(in.str(QStringLiteral("actor"), actor, true));
    NEED(in.str(QStringLiteral("mask"), mask, true));
    NEED(in.str(QStringLiteral("property"), property, true));
    NEED(in.num(QStringLiteral("t"), t, false));
    NEED(in.str(QStringLiteral("ease"), ease, false));
    NEED(in.flag(QStringLiteral("key"), key));
    if (!in.has(QStringLiteral("value")))
        return fail(QStringLiteral("'value' is required"));
    return fromResult(edit::setMaskProperty(doc, actor, mask, property, args.value(QStringLiteral("value")), t, key, ease, params),
                      QStringLiteral("mask"));
}

Outcome removeMaskKeyTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString actor, mask, property;
    double t = 0.0;
    NEED(in.str(QStringLiteral("actor"), actor, true));
    NEED(in.str(QStringLiteral("mask"), mask, true));
    NEED(in.str(QStringLiteral("property"), property, true));
    NEED(in.num(QStringLiteral("t"), t, true));
    return fromResult(edit::removeMaskKeyframe(doc, actor, mask, property, t, params));
}

Outcome editPointTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString actor, mask, op;
    double index = 0.0, x = std::nan(""), y = std::nan(""), t = 0.0;
    bool key = false;
    NEED(in.str(QStringLiteral("actor"), actor, true));
    NEED(in.str(QStringLiteral("mask"), mask, true));
    NEED(in.str(QStringLiteral("op"), op, true));
    NEED(in.num(QStringLiteral("index"), index, true));
    NEED(in.num(QStringLiteral("x"), x, false));
    NEED(in.num(QStringLiteral("y"), y, false));
    NEED(in.num(QStringLiteral("t"), t, false));
    NEED(in.flag(QStringLiteral("key"), key));
    if (index != std::floor(index))
        return fail(QStringLiteral("'index' must be a whole number"));
    return fromResult(edit::editMaskPoint(doc, actor, mask, op, int(index), x, y, t, key, params));
}

Outcome removeMaskTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString actor, mask;
    NEED(in.str(QStringLiteral("actor"), actor, true));
    NEED(in.str(QStringLiteral("mask"), mask, true));
    return fromResult(edit::removeMask(doc, actor, mask, params));
}

Outcome duplicateMaskTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString actor, mask;
    NEED(in.str(QStringLiteral("actor"), actor, true));
    NEED(in.str(QStringLiteral("mask"), mask, true));
    return fromResult(edit::duplicateMask(doc, actor, mask, params), QStringLiteral("mask"));
}

Outcome reorderMaskTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString actor, mask;
    double to = 0.0;
    NEED(in.str(QStringLiteral("actor"), actor, true));
    NEED(in.str(QStringLiteral("mask"), mask, true));
    NEED(in.num(QStringLiteral("to_index"), to, true));
    if (to != std::floor(to))
        return fail(QStringLiteral("'to_index' must be a whole number"));
    return fromResult(edit::moveMask(doc, actor, mask, int(to), params));
}

Outcome resetMaskTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString actor, mask, group;
    NEED(in.str(QStringLiteral("actor"), actor, true));
    NEED(in.str(QStringLiteral("mask"), mask, true));
    NEED(in.str(QStringLiteral("group"), group, true));
    return fromResult(edit::resetMask(doc, actor, mask, group, params));
}

Outcome setMatteTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString actor, source, mode = QStringLiteral("alpha");
    bool invert = false, hide = true, enabled = true;
    NEED(in.str(QStringLiteral("actor"), actor, true));
    NEED(in.str(QStringLiteral("source"), source, true));
    NEED(in.str(QStringLiteral("mode"), mode, false));
    NEED(in.flag(QStringLiteral("invert"), invert));
    NEED(in.flag(QStringLiteral("hide_source"), hide));
    NEED(in.flag(QStringLiteral("enabled"), enabled));
    return fromResult(edit::setMatte(doc, actor, source, mode, invert, hide, enabled, params), QStringLiteral("source"));
}

Outcome clearMatteTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString actor;
    NEED(in.str(QStringLiteral("actor"), actor, true));
    return fromResult(edit::clearMatte(doc, actor, params));
}

// ---- motion expressions (docs/scene-fx-ui.md) ----------------------------------------------------------
Outcome addWiggleTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString target;
    double freq = 2.0, seed = -1.0;
    NEED(in.str(QStringLiteral("target"), target, true));
    NEED(in.num(QStringLiteral("freq_hz"), freq, false));
    NEED(in.num(QStringLiteral("seed"), seed, false));
    if (seed != std::floor(seed))
        return fail(QStringLiteral("'seed' must be a whole number"));
    QJsonObject values{{QStringLiteral("freq_hz"), freq}};
    if (in.has(QStringLiteral("seed")))
        values.insert(QStringLiteral("seed"), seed);
    if (in.has(QStringLiteral("amount"))) {
        const QJsonValue a = args.value(QStringLiteral("amount"));
        if (!a.isDouble() && !a.isArray())
            return fail(QStringLiteral("'amount' must be a number, or a list with one number per part"));
        values.insert(QStringLiteral("amount"), a);
    }
    return ui::addMotion(doc, QStringLiteral("wiggle"), target, values, params);
}

Outcome addLoopTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString target, mode = QStringLiteral("cycle");
    NEED(in.str(QStringLiteral("target"), target, true));
    NEED(in.str(QStringLiteral("mode"), mode, false));
    return ui::addMotion(doc, QStringLiteral("loop"), target, {{QStringLiteral("mode"), mode}}, params);
}

Outcome addLinkTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString target, source, mode = QStringLiteral("replace");
    double scale = 1.0, offset = 0.0;
    NEED(in.str(QStringLiteral("target"), target, true));
    NEED(in.str(QStringLiteral("source"), source, true));
    NEED(in.num(QStringLiteral("scale"), scale, false));
    NEED(in.num(QStringLiteral("offset"), offset, false));
    NEED(in.str(QStringLiteral("mode"), mode, false));
    return ui::addMotion(doc, QStringLiteral("link"), target,
                         {{QStringLiteral("source"), source}, {QStringLiteral("scale"), scale}, {QStringLiteral("offset"), offset}, {QStringLiteral("mode"), mode}},
                         params);
}

Outcome setTimeOffsetTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString target;
    double seconds = 0.0;
    NEED(in.str(QStringLiteral("target"), target, true));
    NEED(in.num(QStringLiteral("seconds"), seconds, true));
    return ui::addMotion(doc, QStringLiteral("delay"), target, {{QStringLiteral("seconds"), seconds}}, params);
}

Outcome addExpressionTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString target;
    NEED(in.str(QStringLiteral("target"), target, true));
    const QJsonValue e = args.value(QStringLiteral("expr"));
    if (!e.isString() && !e.isObject())
        return fail(QStringLiteral("'expr' is required: a formula as text, or as the JSON form {\"op\": ..., \"args\": [...]}"));
    return ui::addMotion(doc, QStringLiteral("formula"), target, {{QStringLiteral("expr"), e}}, params);
}

Outcome setMotionTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString id, field;
    NEED(in.str(QStringLiteral("id"), id, true));
    NEED(in.str(QStringLiteral("field"), field, true));
    if (!in.has(QStringLiteral("value")))
        return fail(QStringLiteral("'value' is required"));
    return ui::setMotion(doc, id, field, args.value(QStringLiteral("value")), params);
}

Outcome rerollMotionTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString id;
    NEED(in.str(QStringLiteral("id"), id, true));
    return ui::rerollMotion(doc, id, params);
}

Outcome resetMotionTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString id;
    NEED(in.str(QStringLiteral("id"), id, true));
    return ui::resetMotion(doc, id, params);
}

Outcome removeMotionTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString id;
    NEED(in.str(QStringLiteral("id"), id, true));
    return ui::removeMotion(doc, id, params);
}

Outcome setKeyFeelTool(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    Args in{args, {}};
    QString target, ease;
    double t = 0.0;
    NEED(in.str(QStringLiteral("target"), target, true));
    NEED(in.num(QStringLiteral("t"), t, true));
    NEED(in.str(QStringLiteral("ease"), ease, true));
    return ui::setKeyFeel(doc, target, t, ease, params);
}

} // namespace

static QStringList fxToolNames()
{
    return {QStringLiteral("add_scene_wiggle"), QStringLiteral("add_scene_loop"),       QStringLiteral("add_scene_link"),
            QStringLiteral("set_scene_time_offset"), QStringLiteral("add_scene_expression"), QStringLiteral("set_scene_motion"),
            QStringLiteral("reroll_scene_wiggle"),   QStringLiteral("reset_scene_motion"),   QStringLiteral("remove_scene_motion"),
            QStringLiteral("set_scene_key_feel")};
}

static QStringList maskToolNames()
{
    return {QStringLiteral("add_scene_mask"),    QStringLiteral("set_scene_mask"),       QStringLiteral("remove_scene_mask_key"),
            QStringLiteral("edit_scene_mask_point"), QStringLiteral("remove_scene_mask"), QStringLiteral("duplicate_scene_mask"),
            QStringLiteral("reorder_scene_mask"), QStringLiteral("reset_scene_mask"),    QStringLiteral("set_scene_matte"),
            QStringLiteral("clear_scene_matte")};
}

QStringList toolNames()
{
    QStringList names = {QStringLiteral("add_scene_camera"),   QStringLiteral("apply_camera_preset"), QStringLiteral("set_camera_keyframe"),
            QStringLiteral("reframe_camera"),     QStringLiteral("set_camera_shake"),    QStringLiteral("retime_camera_keys"), QStringLiteral("remove_scene_camera"), QStringLiteral("set_parent"),
            QStringLiteral("add_null"),           QStringLiteral("delete_scene_actor"),  QStringLiteral("set_motion_blur"),
            QStringLiteral("set_depth")};
    names << maskToolNames() << fxToolNames() << QStringLiteral("describe_scene") << QStringLiteral("list_scene_motion") << QStringLiteral("render_frame");
    return names;
}

bool isEditTool(const QString &tool)
{
    return toolNames().contains(tool) && tool != QLatin1String("describe_scene") && tool != QLatin1String("render_frame")
           && tool != QLatin1String("list_scene_motion");
}

Outcome run(const QString &tool, const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    if (tool == QLatin1String("add_scene_camera"))
        return addSceneCamera(args, doc, params);
    if (tool == QLatin1String("apply_camera_preset"))
        return applyPreset(args, doc, params);
    if (tool == QLatin1String("set_camera_keyframe"))
        return setCameraKeyframe(args, doc, params);
    if (tool == QLatin1String("reframe_camera"))
        return reframe(args, doc, params);
    if (tool == QLatin1String("retime_camera_keys"))
        return retimeKeys(args, doc, params);
    if (tool == QLatin1String("set_camera_shake"))
        return setShake(args, doc, params);
    if (tool == QLatin1String("remove_scene_camera"))
        return removeCameraTool(args, doc, params);
    if (tool == QLatin1String("set_parent"))
        return setParentTool(args, doc, params);
    if (tool == QLatin1String("add_null"))
        return addNullTool(args, doc, params);
    if (tool == QLatin1String("delete_scene_actor"))
        return deleteTool(args, doc, params);
    if (tool == QLatin1String("set_motion_blur"))
        return setMotionBlur(args, doc, params);
    if (tool == QLatin1String("set_depth"))
        return setDepthTool(args, doc, params);
    if (tool == QLatin1String("add_scene_mask"))
        return addMaskTool(args, doc, params);
    if (tool == QLatin1String("set_scene_mask"))
        return setMaskTool(args, doc, params);
    if (tool == QLatin1String("remove_scene_mask_key"))
        return removeMaskKeyTool(args, doc, params);
    if (tool == QLatin1String("edit_scene_mask_point"))
        return editPointTool(args, doc, params);
    if (tool == QLatin1String("remove_scene_mask"))
        return removeMaskTool(args, doc, params);
    if (tool == QLatin1String("duplicate_scene_mask"))
        return duplicateMaskTool(args, doc, params);
    if (tool == QLatin1String("reorder_scene_mask"))
        return reorderMaskTool(args, doc, params);
    if (tool == QLatin1String("reset_scene_mask"))
        return resetMaskTool(args, doc, params);
    if (tool == QLatin1String("set_scene_matte"))
        return setMatteTool(args, doc, params);
    if (tool == QLatin1String("clear_scene_matte"))
        return clearMatteTool(args, doc, params);
    if (tool == QLatin1String("add_scene_wiggle"))
        return addWiggleTool(args, doc, params);
    if (tool == QLatin1String("add_scene_loop"))
        return addLoopTool(args, doc, params);
    if (tool == QLatin1String("add_scene_link"))
        return addLinkTool(args, doc, params);
    if (tool == QLatin1String("set_scene_time_offset"))
        return setTimeOffsetTool(args, doc, params);
    if (tool == QLatin1String("add_scene_expression"))
        return addExpressionTool(args, doc, params);
    if (tool == QLatin1String("set_scene_motion"))
        return setMotionTool(args, doc, params);
    if (tool == QLatin1String("reroll_scene_wiggle"))
        return rerollMotionTool(args, doc, params);
    if (tool == QLatin1String("reset_scene_motion"))
        return resetMotionTool(args, doc, params);
    if (tool == QLatin1String("remove_scene_motion"))
        return removeMotionTool(args, doc, params);
    if (tool == QLatin1String("set_scene_key_feel"))
        return setKeyFeelTool(args, doc, params);
    return fail(QStringLiteral("'%1' is not a scene tool").arg(tool));
}

QJsonObject describe(const QJsonObject &args, const QJsonObject &doc, const QHash<QString, QRectF> &restBoxes,
                     const QJsonObject &params)
{
    double t = 0.0;
    if (args.contains(QStringLiteral("t"))) {
        if (!args.value(QStringLiteral("t")).isDouble())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("'t' must be a number of seconds")}};
        t = args.value(QStringLiteral("t")).toDouble();
    }
    QJsonObject d = ui::describeScene(doc, t, restBoxes, params);
    if (!d.value(QStringLiteral("ok")).toBool(true))
        return d;
    // Masks and mattes of every drawn actor, as the mask panel shows them (docs/scene-mask-ui.md).
    QJsonArray rows = d.value(QStringLiteral("actors")).toArray();
    for (int i = 0; i < rows.size(); ++i) {
        QJsonObject row = rows.at(i).toObject();
        if (row.value(QStringLiteral("kind")).toString() != QLatin1String("actor"))
            continue;
        const QString id = row.value(QStringLiteral("id")).toString();
        row.insert(QStringLiteral("masks"), ui::maskRows(doc, id, t, params));
        row.insert(QStringLiteral("matte"), ui::mattePanel(doc, id, restBoxes, params));
        rows.replace(i, row);
    }
    d.insert(QStringLiteral("actors"), rows);
    // Motion expressions (docs/scene-fx-ui.md): every modifier, the badges and what can be animated.
    d.insert(QStringLiteral("motion"), ui::motionState(doc, t, params));
    return d;
}

QJsonObject listMotion(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params)
{
    double t = 0.0;
    if (args.contains(QStringLiteral("t"))) {
        if (!args.value(QStringLiteral("t")).isDouble())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("'t' must be a number of seconds")}};
        t = args.value(QStringLiteral("t")).toDouble();
    }
    QJsonObject out = ui::motionState(doc, t, params);
    out.insert(QStringLiteral("ok"), true);
    out.insert(QStringLiteral("t"), t);
    if (args.contains(QStringLiteral("target"))) {
        if (!args.value(QStringLiteral("target")).isString())
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("'target' must be a property path such as title.transform.position")}};
        const QString target = args.value(QStringLiteral("target")).toString();
        const QJsonObject menu = ui::addMotionMenu(doc, target, params);
        if (!menu.value(QStringLiteral("ok")).toBool())
            return menu;
        out.insert(QStringLiteral("menu"), menu);
        out.insert(QStringLiteral("pickwhip"), ui::pickwhipTargets(doc, target, params));
        const QString kind = args.value(QStringLiteral("panel")).toString();
        if (!kind.isEmpty())
            out.insert(QStringLiteral("panel"), ui::motionPanel(doc, kind, target, args.value(QStringLiteral("id")).toString(), params));
    }
    return out;
}

} // namespace drift::scene::tools
