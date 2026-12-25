// Dafin: the color toolbox — colour grading, looks (LUTs) and the finishing stack for agents, on
// top of ColorController (the Color panel). The grade is one color.grade effect on the adjustment
// that hosts a clip's effects; the finishing effects (film grain, bloom, chromatic aberration,
// vignette, halation) sit beside it. Every op that names a clip selects it first, because the
// controller grades the selected clip; a set of grade values is one undo step, like one drag in
// the panel. The controller reports refusals on the status line, so ops listen for them.

#include "app/mcp/tools/McpDispatcher.h"

#include "app/color/ColorController.h"
#include "app/editor/AppController.h"
#include "app/mcp/protocol/McpJson.h"
#include "app/mcp/tools/McpAsyncWait.h"
#include "core/effects/ColorWarp.h"
#include "core/effects/EffectPreset.h"
#include "engine/packages/effects/EffectCatalog.h"
#include "engine/packages/looks/LookCatalog.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <optional>

namespace drift::mcp {

namespace {

const QString kGrade = QStringLiteral("color.grade");

const QSet<QString> &colorOps()
{
    static const QSet<QString> k = {
        QStringLiteral("get_grade"),      QStringLiteral("grade_clip"),       QStringLiteral("reset_grade"),
        QStringLiteral("list_looks"),     QStringLiteral("apply_look"),       QStringLiteral("import_look"),
        QStringLiteral("rename_look"),    QStringLiteral("remove_look"),      QStringLiteral("set_finishing"),
        QStringLiteral("grade_timeline"), QStringLiteral("copy_grade_to_all"), QStringLiteral("grade_bypass"),
    };
    return k;
}

QJsonObject specRow(const drift::EffectParamSpec &spec)
{
    QJsonObject row{{QStringLiteral("key"), spec.key},
                    {QStringLiteral("label"), spec.label},
                    {QStringLiteral("type"), spec.typeName()},
                    {QStringLiteral("group"), spec.group}};
    if (spec.isVec2()) {
        row.insert(QStringLiteral("min"), spec.min);
        row.insert(QStringLiteral("max"), spec.max);
        row.insert(QStringLiteral("default"), QJsonArray{spec.defaultX, spec.defaultY});
    } else if (spec.isColor()) {
        row.insert(QStringLiteral("default"), spec.defaultColorHex);
    } else if (spec.isText()) {
        if (spec.type == drift::EffectParamType::Curve)
            row.insert(QStringLiteral("hue"), spec.curveMode == QLatin1String("hue"));
    } else if (spec.isBoolean()) {
        row.insert(QStringLiteral("default"), spec.defaultValue > 0.5);
    } else {
        row.insert(QStringLiteral("min"), spec.min);
        row.insert(QStringLiteral("max"), spec.max);
        row.insert(QStringLiteral("default"), spec.defaultValue);
        if (spec.isEnum())
            row.insert(QStringLiteral("options"), QJsonArray::fromStringList(spec.options));
    }
    return row;
}

QJsonObject lookRow(const drift::LookEntry &look, int usedBy)
{
    return {{QStringLiteral("id"), look.id},
            {QStringLiteral("label"), look.label},
            {QStringLiteral("category"), look.category},
            {QStringLiteral("description"), look.description},
            {QStringLiteral("userInstalled"), look.userInstalled},
            {QStringLiteral("usedBy"), usedBy}};
}

// One grade value, checked and ready to write.
struct GradeWrite
{
    QString key;
    enum Kind { Number, Vec2, Text } kind = Number;
    double v = 0.0;
    double x = 0.0;
    double y = 0.0;
    QString text;
};

bool inRange(double v, const drift::EffectParamSpec &spec)
{
    return std::isfinite(v) && (spec.max <= spec.min || (v >= spec.min - 1e-9 && v <= spec.max + 1e-9));
}

// A curve as the effect stores it: a JSON array of {x, y, ease} in 0..1. Accepts that string, or
// an array of {x, y} / [x, y]. Empty on a bad curve.
QString curveText(const QJsonValue &value)
{
    QJsonArray points;
    if (value.isString()) {
        const QJsonDocument doc = QJsonDocument::fromJson(value.toString().toUtf8());
        if (!doc.isArray())
            return {};
        points = doc.array();
    } else if (value.isArray()) {
        points = value.toArray();
    } else {
        return {};
    }
    if (points.size() < 2)
        return {};
    QJsonArray out;
    double lastX = -1.0;
    for (const QJsonValue &p : points) {
        double x = 0.0;
        double y = 0.0;
        QString ease = QStringLiteral("spline");
        if (p.isArray() && p.toArray().size() == 2) {
            x = p.toArray().at(0).toDouble(-1);
            y = p.toArray().at(1).toDouble(-1);
        } else if (p.isObject()) {
            const QJsonObject o = p.toObject();
            x = o.value(QStringLiteral("x")).toDouble(-1);
            y = o.value(QStringLiteral("y")).toDouble(-1);
            if (o.value(QStringLiteral("ease")).isString())
                ease = o.value(QStringLiteral("ease")).toString();
        } else {
            return {};
        }
        if (x < 0.0 || x > 1.0 || y < 0.0 || y > 1.0 || x <= lastX)
            return {};
        lastX = x;
        out.append(QJsonObject{{QStringLiteral("x"), x}, {QStringLiteral("y"), y}, {QStringLiteral("ease"), ease}});
    }
    return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
}

// The Color Warper from an agent: its own text ("cw1|..." as get_grade gives it, "" to clear it), or
// {"hues": 6..24, "sats": 2..16, "moves": [{"hue", "sat", "to_hue", "to_sat", "luma", "lock"}]} in
// degrees and 0..1, applied to a fresh web. Null when it cannot be read.
QString warpText(const QJsonValue &value)
{
    namespace cw = drift::colorwarp;
    if (value.isString()) {
        const QString text = value.toString().trimmed();
        if (text.isEmpty())
            return QStringLiteral("");
        if (!text.startsWith(QLatin1String("cw1|")))
            return {};
        const QString clean = cw::format(cw::parse(text));
        return clean.isNull() ? QStringLiteral("") : clean;
    }
    const QJsonObject o = value.toObject();
    if (!o.value(QStringLiteral("moves")).isArray())
        return {};
    cw::Spec spec;
    spec.web.resize(o.value(QStringLiteral("hues")).toInt(12), o.value(QStringLiteral("sats")).toInt(6));
    for (const QJsonValue &v : o.value(QStringLiteral("moves")).toArray()) {
        const QJsonObject m = v.toObject();
        const double hue = m.value(QStringLiteral("hue")).toDouble(NAN);
        const double sat = m.value(QStringLiteral("sat")).toDouble(0.5);
        const double toHue = m.value(QStringLiteral("to_hue")).toDouble(hue);
        const double toSat = m.value(QStringLiteral("to_sat")).toDouble(sat);
        const double luma = m.value(QStringLiteral("luma")).toDouble(0.0);
        if (!std::isfinite(hue) || std::abs(hue) > 3600.0 || std::abs(toHue) > 3600.0 || sat < 0.0 || sat > 1.0
            || toSat < 0.0 || toSat > 1.0 || luma < -1.0 || luma > 1.0)
            return {};
        cw::moveColor(&spec, hue, sat, toHue, toSat, luma, std::clamp(m.value(QStringLiteral("lock")).toInt(2), 0, 12));
    }
    const QString text = cw::format(spec);
    return text.isNull() ? QStringLiteral("") : text;
}

// Checks every value in `params` against the grade's own parameter list before anything is
// written, so a bad key leaves the grade untouched.
QJsonObject checkGradeParams(const QJsonObject &params, QList<GradeWrite> *writes)
{
    const EffectPresetEntry *def = effectDefForId(kGrade);
    if (!def)
        return err("unsupported", QStringLiteral("The color.grade effect is not installed"));
    for (auto it = params.constBegin(); it != params.constEnd(); ++it) {
        const drift::EffectParamSpec *spec = nullptr;
        for (const drift::EffectParamSpec &s : def->meta.parameters) {
            if (s.key == it.key()) {
                spec = &s;
                break;
            }
        }
        if (!spec)
            return err("bad_args", QStringLiteral("No grade value %1 — get_grade lists the keys").arg(it.key()));
        GradeWrite w;
        w.key = spec->key;
        const QJsonValue value = it.value();
        if (spec->isVec2()) {
            w.kind = GradeWrite::Vec2;
            if (value.isArray() && value.toArray().size() == 2) {
                w.x = value.toArray().at(0).toDouble(NAN);
                w.y = value.toArray().at(1).toDouble(NAN);
            } else if (value.isObject()) {
                w.x = value.toObject().value(QStringLiteral("x")).toDouble(NAN);
                w.y = value.toObject().value(QStringLiteral("y")).toDouble(NAN);
            } else {
                w.x = w.y = NAN;
            }
            if (!inRange(w.x, *spec) || !inRange(w.y, *spec))
                return err("bad_args", QStringLiteral("%1 is a colour-wheel offset [x, y], each %2..%3")
                                           .arg(spec->key)
                                           .arg(spec->min)
                                           .arg(spec->max));
        } else if (spec->type == drift::EffectParamType::Curve) {
            w.kind = GradeWrite::Text;
            w.text = curveText(value);
            if (w.text.isEmpty())
                return err("bad_args", QStringLiteral("%1 is a curve: 2+ points [{x, y}] in 0..1, x rising "
                                                      "(identity is [{x:0,y:0},{x:1,y:1}])")
                                           .arg(spec->key));
        } else if (spec->type == drift::EffectParamType::Lut) {
            w.kind = GradeWrite::Text;
            w.text = value.toString().trimmed();
            if (!value.isString() || (!w.text.isEmpty() && !drift::lookForId(w.text)))
                return err("not_found", QStringLiteral("No look %1 — list_looks gives the ids").arg(value.toString()));
        } else if (spec->type == drift::EffectParamType::Warp) {
            w.kind = GradeWrite::Text;
            w.text = warpText(value);
            if (w.text.isNull())
                return err("bad_args", QStringLiteral("%1 is the Color Warper: \"\" for none, or {hues, sats, moves: "
                                                      "[{hue, sat, to_hue, to_sat, luma, lock}]} with hues in degrees, "
                                                      "sat 0..1, luma -1..1 and lock 0 (soft) or 1+ (steps that follow)")
                                           .arg(spec->key));
        } else if (spec->isText()) {
            return err("unsupported", QStringLiteral("%1 cannot be set here").arg(spec->key));
        } else {
            w.kind = GradeWrite::Number;
            w.v = value.isBool() ? (value.toBool() ? 1.0 : 0.0) : value.toDouble(NAN);
            if (!inRange(w.v, *spec))
                return err("bad_args", QStringLiteral("%1 must be %2..%3").arg(spec->key).arg(spec->min).arg(spec->max));
        }
        writes->append(w);
    }
    return {};
}

} // namespace

QJsonObject McpDispatcher::opColor(const QString &tool, const QJsonObject &args)
{
    if (!colorOps().contains(tool))
        return err("unknown_op", tool);
    ColorController *color = m_controller->color();
    if (!color)
        return err("unsupported", QStringLiteral("Colour grading is not available in this build"));
    MessageCapture message(m_controller);

    // The grade target as the Color panel shows it, without the panel-only fields.
    const auto gradeOf = [&](bool withSpecs) {
        QJsonObject out = QJsonObject::fromVariantMap(color->target());
        out.insert(QStringLiteral("clip"), out.take(QStringLiteral("sourceClipId")));
        for (const char *key : {"selectionCount", "hasTarget", "gradeIndex", "canApplyToAll"})
            out.remove(QLatin1String(key));
        QJsonArray finishing;
        for (const QJsonValue &v : out.value(QStringLiteral("finishing")).toArray()) {
            QJsonObject row = v.toObject();
            row.remove(QStringLiteral("index"));
            finishing.append(row);
        }
        out.insert(QStringLiteral("finishing"), finishing);
        if (withSpecs) {
            QJsonArray specs;
            if (const EffectPresetEntry *def = effectDefForId(kGrade)) {
                for (const drift::EffectParamSpec &spec : def->meta.parameters)
                    specs.append(specRow(spec));
            }
            out.insert(QStringLiteral("specs"), specs);
            QJsonObject finishingSpecs;
            for (const QVariant &f : color->finishingCatalog()) {
                const QString id = f.toMap().value(QStringLiteral("id")).toString();
                if (const EffectPresetEntry *def = effectDefForId(id)) {
                    QJsonArray rows;
                    for (const drift::EffectParamSpec &spec : def->meta.parameters)
                        rows.append(specRow(spec));
                    finishingSpecs.insert(id, rows);
                }
            }
            out.insert(QStringLiteral("finishingSpecs"), finishingSpecs);
        }
        return out;
    };
    const auto failed = [&](const QString &fallback) {
        return err("failed", message.text().isEmpty() ? fallback : message.text());
    };
    // Writes checked grade values as one undo step on the focused clip.
    const auto writeGrade = [&](const QList<GradeWrite> &writes, const QString &label) -> QJsonObject {
        if (writes.isEmpty())
            return {};
        color->beginEdit(label);
        if (!color->editing())
            return failed(QStringLiteral("Could not start a grade on this clip"));
        for (const GradeWrite &w : writes) {
            if (w.kind == GradeWrite::Vec2)
                color->setVec2(w.key, w.x, w.y);
            else if (w.kind == GradeWrite::Text && w.key == QLatin1String("look"))
                color->setLook(w.text);
            else if (w.kind == GradeWrite::Text)
                color->setText(w.key, w.text);
            else
                color->setParam(w.key, w.v);
        }
        color->commitEdit();
        return {};
    };
    const auto lookParams = [&](QJsonObject *params) {
        if (args.contains(QStringLiteral("look"))) {
            QString look = args.value(QStringLiteral("look")).toString().trimmed();
            if (look == QLatin1String("none"))
                look.clear();
            params->insert(QStringLiteral("look"), look);
        }
        if (args.contains(QStringLiteral("amount")))
            params->insert(QStringLiteral("lookAmount"), args.value(QStringLiteral("amount")));
    };

    // ---- The look library: no clip ------------------------------------------------------------
    if (tool == QLatin1String("list_looks")) {
        const QString query = args.value(QStringLiteral("query")).toString().trimmed();
        const QString category = args.value(QStringLiteral("category")).toString().trimmed();
        QJsonArray rows;
        QStringList categories;
        for (const drift::LookEntry &look : drift::lookCatalog()) {
            if (!look.category.isEmpty() && !categories.contains(look.category))
                categories.append(look.category);
            if (!category.isEmpty() && look.category.compare(category, Qt::CaseInsensitive) != 0)
                continue;
            if (!query.isEmpty()) {
                const QString hay = QStringList{look.id, look.label, look.category, look.description,
                                                look.tags.join(QLatin1Char(' '))}
                                        .join(QLatin1Char(' '));
                if (!hay.contains(query, Qt::CaseInsensitive))
                    continue;
            }
            rows.append(lookRow(look, color->clipsUsingLook(look.id)));
        }
        return ok({{QStringLiteral("looks"), rows},
                   {QStringLiteral("count"), rows.size()},
                   {QStringLiteral("categories"), QJsonArray::fromStringList(categories)}});
    }
    if (tool == QLatin1String("rename_look") || tool == QLatin1String("remove_look")) {
        const QString id = args.value(QStringLiteral("look")).toString().trimmed();
        const std::optional<drift::LookEntry> look = drift::lookForId(id);
        if (!look)
            return err("not_found", QStringLiteral("No look %1 — list_looks gives the ids").arg(id));
        if (!look->userInstalled)
            return err("bad_args", QStringLiteral("%1 ships with Dafin; only imported looks can be renamed or removed")
                                       .arg(look->label));
        if (tool == QLatin1String("rename_look")) {
            const QString name = args.value(QStringLiteral("name")).toString().trimmed();
            if (name.isEmpty())
                return err("bad_args", QStringLiteral("name is required"));
            color->renameLook(id, name);
            const std::optional<drift::LookEntry> after = drift::lookForId(id);
            if (!after || after->label != name)
                return failed(QStringLiteral("Could not rename the look"));
            return ok({{QStringLiteral("look"), lookRow(*after, color->clipsUsingLook(id))}});
        }
        const int used = color->clipsUsingLook(id);
        if (used > 0 && !args.value(QStringLiteral("force")).toBool())
            return err("conflict", QStringLiteral("%1 clip(s) use this look; they would show Missing look. Pass "
                                                  "force:true to remove it anyway, or apply_look another first")
                                       .arg(used));
        color->removeLook(id);
        if (drift::lookForId(id))
            return failed(QStringLiteral("Could not remove the look"));
        return ok({{QStringLiteral("removed"), id}, {QStringLiteral("clipsMissingIt"), used}});
    }
    if (tool == QLatin1String("import_look")) {
        const QString path = args.value(QStringLiteral("path")).toString().trimmed();
        const QFileInfo info(path);
        if (path.isEmpty() || !info.isAbsolute())
            return err("bad_args", QStringLiteral("path must be the absolute path of a .cube file"));
        if (!info.isFile())
            return err("not_found", QStringLiteral("No file at %1").arg(QDir::toNativeSeparators(path)));
        if (info.suffix().compare(QLatin1String("cube"), Qt::CaseInsensitive) != 0)
            return err("bad_args", QStringLiteral("Only .cube LUTs can be imported as looks"));
        QString error;
        const QString id = color->importLookFile(info.absoluteFilePath(), &error);
        if (id.isEmpty())
            return err("import_failed", error.isEmpty() ? QStringLiteral("Could not import that look") : error);
        const QString name = args.value(QStringLiteral("name")).toString().trimmed();
        if (!name.isEmpty())
            color->renameLook(id, name);
        QJsonObject out{{QStringLiteral("look"), lookRow(drift::lookForId(id).value_or(drift::LookEntry{id}), 0)}};
        if (args.contains(QStringLiteral("clip")) || args.contains(QStringLiteral("track"))) {
            const ClipRef ref = resolveClip(args);
            if (!ref.valid())
                return clipRefError(args);
            if (!color->focusClip(ref.id))
                return err("type_mismatch", QStringLiteral("The look was imported as %1, but this clip cannot be graded").arg(id));
            QList<GradeWrite> writes;
            QJsonObject params{{QStringLiteral("look"), id}};
            if (args.contains(QStringLiteral("amount")))
                params.insert(QStringLiteral("lookAmount"), args.value(QStringLiteral("amount")));
            if (const QJsonObject bad = checkGradeParams(params, &writes); !bad.isEmpty())
                return bad;
            if (const QJsonObject bad = writeGrade(writes, QObject::tr("Set look")); !bad.isEmpty())
                return bad;
            out.insert(QStringLiteral("grade"), gradeOf(false));
        }
        return ok(out);
    }

    // ---- grade_timeline: makes or finds the whole-timeline grade -------------------------------
    if (tool == QLatin1String("grade_timeline")) {
        if (m_controller->durationSeconds() <= 0.0)
            return err("bad_state", QStringLiteral("The timeline is empty"));
        QJsonObject params = args.value(QStringLiteral("params")).toObject();
        lookParams(&params);
        QList<GradeWrite> writes;
        if (const QJsonObject bad = checkGradeParams(params, &writes); !bad.isEmpty())
            return bad;
        const bool existed = !color->timelineGradeClipId().isEmpty();
        color->gradeWholeTimeline();
        const QString id = color->timelineGradeClipId();
        if (id.isEmpty() || !color->focusClip(id))
            return failed(QStringLiteral("Could not add the timeline grade"));
        if (const QJsonObject bad = writeGrade(writes, QObject::tr("Grade timeline")); !bad.isEmpty())
            return bad;
        QJsonObject out = gradeOf(false);
        out.insert(QStringLiteral("created"), !existed);
        return ok(out);
    }

    // ---- Everything else grades one clip -------------------------------------------------------
    const ClipRef ref = resolveClip(args);
    if (!ref.valid())
        return clipRefError(args);
    if (args.value(QStringLiteral("at")).isDouble())
        m_controller->setPlayheadSeconds(args.value(QStringLiteral("at")).toDouble());
    if (!color->focusClip(ref.id))
        return err("type_mismatch", QStringLiteral("This clip cannot be graded: pick a video, image, title, composite, "
                                                   "3D or PDF clip, or a video-effects adjustment clip"));

    if (tool == QLatin1String("get_grade"))
        return ok(gradeOf(args.value(QStringLiteral("specs")).toBool(true)));

    if (tool == QLatin1String("grade_clip") || tool == QLatin1String("apply_look")) {
        QJsonObject params = tool == QLatin1String("grade_clip") ? args.value(QStringLiteral("params")).toObject()
                                                                 : QJsonObject{};
        lookParams(&params);
        if (tool == QLatin1String("apply_look") && !params.contains(QStringLiteral("look")))
            return err("bad_args", QStringLiteral("look is required (an id from list_looks, or \"none\")"));
        if (params.isEmpty())
            return err("bad_args", QStringLiteral("params is empty — e.g. {exposure:0.3, contrast:0.1}; get_grade lists the keys"));
        QList<GradeWrite> writes;
        if (const QJsonObject bad = checkGradeParams(params, &writes); !bad.isEmpty())
            return bad;
        const QString label = tool == QLatin1String("apply_look") ? QObject::tr("Set look") : QObject::tr("Adjust color");
        if (const QJsonObject bad = writeGrade(writes, label); !bad.isEmpty())
            return bad;
        return ok(gradeOf(false));
    }

    if (tool == QLatin1String("reset_grade")) {
        const EffectPresetEntry *def = effectDefForId(kGrade);
        QStringList known;
        if (def) {
            for (const drift::EffectParamSpec &spec : def->meta.parameters) {
                if (!spec.group.isEmpty() && !known.contains(spec.group))
                    known.append(spec.group);
            }
        }
        const QString band = args.value(QStringLiteral("hsl_band")).toString().trimmed();
        QStringList groups;
        for (const QJsonValue &g : args.value(QStringLiteral("groups")).toArray()) {
            const QString name = g.toString();
            if (!known.contains(name))
                return err("bad_args", QStringLiteral("No grade group %1 — groups are %2").arg(name, known.join(QStringLiteral(", "))));
            groups.append(name);
        }
        static const QStringList kBands = {QStringLiteral("Red"),  QStringLiteral("Orange"), QStringLiteral("Yellow"),
                                           QStringLiteral("Green"), QStringLiteral("Aqua"),   QStringLiteral("Blue"),
                                           QStringLiteral("Purple"), QStringLiteral("Magenta")};
        if (!band.isEmpty()) {
            QString match;
            for (const QString &b : kBands) {
                if (b.compare(band, Qt::CaseInsensitive) == 0)
                    match = b;
            }
            if (match.isEmpty())
                return err("bad_args", QStringLiteral("hsl_band is one of %1").arg(kBands.join(QStringLiteral(", "))));
            color->resetHslBand(match, match);
        } else if (!groups.isEmpty()) {
            color->resetGroups(groups);
        } else {
            color->resetAll();
        }
        return ok(gradeOf(false));
    }

    if (tool == QLatin1String("set_finishing")) {
        QString id = args.value(QStringLiteral("effect")).toString().trimmed();
        QStringList ids;
        for (const QVariant &f : color->finishingCatalog()) {
            const QVariantMap row = f.toMap();
            ids.append(row.value(QStringLiteral("id")).toString());
            if (row.value(QStringLiteral("label")).toString().compare(id, Qt::CaseInsensitive) == 0)
                id = row.value(QStringLiteral("id")).toString();
        }
        if (!ids.contains(id))
            return err("bad_args", QStringLiteral("effect is one of %1").arg(ids.join(QStringLiteral(", "))));
        const auto entry = [&]() {
            for (const QJsonValue &v : gradeOf(false).value(QStringLiteral("finishing")).toArray()) {
                if (v.toObject().value(QStringLiteral("id")).toString() == id)
                    return v.toObject();
            }
            return QJsonObject{};
        };

        // Check every param before changing anything.
        const QJsonObject params = args.value(QStringLiteral("params")).toObject();
        QList<QPair<QString, double>> numbers;
        QList<QPair<QString, QString>> colors;
        const EffectPresetEntry *def = effectDefForId(id);
        static const QRegularExpression kHex(QStringLiteral("^#[0-9a-fA-F]{6}([0-9a-fA-F]{2})?$"));
        for (auto it = params.constBegin(); it != params.constEnd(); ++it) {
            const drift::EffectParamSpec *spec = nullptr;
            if (def) {
                for (const drift::EffectParamSpec &s : def->meta.parameters) {
                    if (s.key == it.key())
                        spec = &s;
                }
            }
            if (!spec)
                return err("bad_args", QStringLiteral("%1 has no value %2 — get_grade's finishingSpecs lists them").arg(id, it.key()));
            if (spec->isColor()) {
                if (!kHex.match(it.value().toString()).hasMatch())
                    return err("bad_args", QStringLiteral("%1 is a colour, #rrggbb").arg(it.key()));
                colors.append({spec->key, it.value().toString()});
            } else if (spec->isText() || spec->isVec2() || spec->isRegion()) {
                return err("unsupported", QStringLiteral("%1 cannot be set here; use set_effect_param").arg(it.key()));
            } else {
                const double v = it.value().isBool() ? (it.value().toBool() ? 1.0 : 0.0) : it.value().toDouble(NAN);
                if (!inRange(v, *spec))
                    return err("bad_args", QStringLiteral("%1 must be %2..%3").arg(it.key()).arg(spec->min).arg(spec->max));
                numbers.append({spec->key, v});
            }
        }

        if (args.contains(QStringLiteral("on"))) {
            const bool on = args.value(QStringLiteral("on")).toBool();
            color->toggleFinishing(id, on);
            if (entry().value(QStringLiteral("present")).toBool() != on)
                return failed(on ? QStringLiteral("Could not add %1").arg(id) : QStringLiteral("Could not remove %1").arg(id));
            if (!on)
                return ok({{QStringLiteral("finishing"), entry()}});
        }
        const bool changes = args.contains(QStringLiteral("enabled")) || !numbers.isEmpty() || !colors.isEmpty();
        if (changes && !entry().value(QStringLiteral("present")).toBool())
            return err("not_found", QStringLiteral("%1 is not on this clip — pass on:true to add it").arg(id));
        if (args.contains(QStringLiteral("enabled")))
            color->setFinishingEnabled(id, args.value(QStringLiteral("enabled")).toBool());
        if (!numbers.isEmpty()) {
            color->beginFinishingEdit(id, def ? def->meta.displayName : id);
            if (!color->editing())
                return failed(QStringLiteral("Could not edit %1").arg(id));
            for (const auto &[key, v] : numbers)
                color->setFinishingParam(id, key, v);
            color->commitEdit();
        }
        for (const auto &[key, hex] : colors)
            color->setFinishingColor(id, key, hex);
        return ok({{QStringLiteral("finishing"), entry()}});
    }

    if (tool == QLatin1String("copy_grade_to_all")) {
        const int applied = color->applyToAll(args.value(QStringLiteral("finishing")).toBool(true));
        if (applied <= 0)
            return failed(QStringLiteral("Nothing to copy: grade this clip first, and it cannot be an adjustment clip"));
        return ok({{QStringLiteral("applied"), applied}, {QStringLiteral("from"), ref.id}});
    }

    if (tool == QLatin1String("grade_bypass")) {
        color->setBypass(args.value(QStringLiteral("on")).toBool(true));
        return ok({{QStringLiteral("bypass"), color->bypass()}, {QStringLiteral("clip"), ref.id}});
    }

    return err("unknown_op", tool);
}

} // namespace drift::mcp
