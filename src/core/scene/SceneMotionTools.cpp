#include "core/scene/SceneMotionTools.h"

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

} // namespace

QStringList toolNames()
{
    return {QStringLiteral("add_scene_camera"),   QStringLiteral("apply_camera_preset"), QStringLiteral("set_camera_keyframe"),
            QStringLiteral("reframe_camera"),     QStringLiteral("set_camera_shake"),    QStringLiteral("retime_camera_keys"), QStringLiteral("remove_scene_camera"), QStringLiteral("set_parent"),
            QStringLiteral("add_null"),           QStringLiteral("delete_scene_actor"),  QStringLiteral("set_motion_blur"),
            QStringLiteral("set_depth"),          QStringLiteral("describe_scene"),      QStringLiteral("render_frame")};
}

bool isEditTool(const QString &tool)
{
    return toolNames().contains(tool) && tool != QLatin1String("describe_scene") && tool != QLatin1String("render_frame");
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
    return fail(QStringLiteral("'%1' is not a scene camera tool").arg(tool));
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
    return ui::describeScene(doc, t, restBoxes, params);
}

} // namespace drift::scene::tools
