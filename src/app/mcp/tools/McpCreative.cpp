// Dafin: creative features for agents (agent coverage audit, Batch E). Split screens, title
// templates and fonts, face props, Source Lab marks (ranges, markers, ratings, sub-clips) and the
// Masking panel's pen / polygon / brush masks, mask shape keys and "blur this area". Each op sits in
// the toolbox the feature belongs to (canvas, text, effects, media) and calls the controller the
// panel uses, so an agent's edit is the same edit, with the same undo step, as the user's.

#include "app/mcp/tools/McpDispatcher.h"

#include "app/bin/AssetLibrary.h"
#include "app/bin/SourceLabController.h"
#include "app/editor/AppController.h"
#include "app/editor/sessions/MaskingController.h"
#include "app/mcp/McpController.h"
#include "app/mcp/protocol/McpJson.h"
#include "app/mcp/tools/McpAsyncWait.h"

#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QObject>
#include <QSet>
#include <QUrl>

#include <cmath>

namespace drift::mcp {

namespace {

const QSet<QString> &creativeOps()
{
    static const QSet<QString> k = {
        // canvas: split screen
        QStringLiteral("list_split_layouts"), QStringLiteral("add_split_screen"), QStringLiteral("get_split_screen"),
        QStringLiteral("set_split_screen"), QStringLiteral("set_split_cell"),
        // canvas: masks
        QStringLiteral("list_masks"), QStringLiteral("add_mask"), QStringLiteral("edit_mask"),
        QStringLiteral("mask_path_key"), QStringLiteral("convert_clip_to_mask"), QStringLiteral("mask_to_effect_layer"),
        // effects: face props
        QStringLiteral("list_face_props"), QStringLiteral("add_face_prop"), QStringLiteral("import_face_props"),
        // text: title templates and fonts
        QStringLiteral("list_title_templates"), QStringLiteral("template_controls"), QStringLiteral("set_template_control"),
        QStringLiteral("install_title_template"), QStringLiteral("import_font"), QStringLiteral("install_google_font"),
        // media: Source Lab
        QStringLiteral("source_marks"), QStringLiteral("set_source_ranges"), QStringLiteral("edit_source_markers"),
        QStringLiteral("rate_asset"), QStringLiteral("make_subclips"), QStringLiteral("auto_split_source"),
    };
    return k;
}

// An absolute path to an existing file or folder; empty when it is not one.
QString existingPath(const QJsonObject &args, bool folderOk)
{
    const QFileInfo info(args.value(QStringLiteral("path")).toString().trimmed());
    if (info.filePath().isEmpty() || !info.isAbsolute() || !(info.isFile() || (folderOk && info.isDir())))
        return {};
    return info.absoluteFilePath();
}

QJsonObject noPath(const QJsonObject &args, const QString &what)
{
    return err("not_found", QStringLiteral("path must be the absolute path of %1 (got \"%2\")")
                                .arg(what, QDir::toNativeSeparators(args.value(QStringLiteral("path")).toString())));
}

// [{x, y}] in 0..1 to the QVariantList the mask calls take; empty on a bad point.
QVariantList unitPoints(const QJsonValue &value, int minimum)
{
    QVariantList out;
    for (const QJsonValue &p : value.toArray()) {
        double x = NAN;
        double y = NAN;
        if (p.isObject()) {
            x = p.toObject().value(QStringLiteral("x")).toDouble(NAN);
            y = p.toObject().value(QStringLiteral("y")).toDouble(NAN);
        } else if (p.isArray() && p.toArray().size() == 2) {
            x = p.toArray().at(0).toDouble(NAN);
            y = p.toArray().at(1).toDouble(NAN);
        }
        if (!(x >= -0.5 && x <= 1.5 && y >= -0.5 && y <= 1.5))
            return {};
        out.append(QVariantMap{{QStringLiteral("x"), x}, {QStringLiteral("y"), y}});
    }
    return out.size() >= minimum ? out : QVariantList{};
}

} // namespace

QJsonObject McpDispatcher::opCreative(const QString &tool, const QJsonObject &args)
{
    if (!creativeOps().contains(tool))
        return err("unknown_op", tool);
    MessageCapture message(m_controller);
    const auto failed = [&](const QString &fallback) {
        return err("failed", message.text().isEmpty() ? fallback : message.text());
    };
    // A clip id to its current (track, clip); ClipRef invalid when gone.
    const auto locate = [&](const QString &id) { return resolveClip(QJsonObject{{QStringLiteral("clip"), id}}); };
    const auto assetIdOf = [&](const QJsonValue &ref, int *indexOut = nullptr) {
        const int index = resolveAsset(ref);
        if (indexOut)
            *indexOut = index;
        AssetLibrary *lib = m_controller->assetLibrary();
        return index >= 0 && lib ? lib->assetAt(index).value(QStringLiteral("id")).toString() : QString();
    };

    // ==== Split screen (canvas) ===================================================================
    if (tool == QLatin1String("list_split_layouts")) {
        QJsonArray rows;
        for (const QVariant &v : m_controller->splitScreenLayouts()) {
            const QVariantMap layout = v.toMap();
            rows.append(QJsonObject{{QStringLiteral("id"), layout.value(QStringLiteral("id")).toString()},
                                    {QStringLiteral("label"), layout.value(QStringLiteral("label")).toString()},
                                    {QStringLiteral("cells"), int(layout.value(QStringLiteral("cells")).toList().size())}});
        }
        return ok({{QStringLiteral("layouts"), rows}});
    }
    const auto layoutKnown = [&](const QString &id) {
        for (const QVariant &v : m_controller->splitScreenLayouts()) {
            if (v.toMap().value(QStringLiteral("id")).toString() == id)
                return true;
        }
        return false;
    };
    const auto splitInfo = [&](const QString &clipId) {
        const ClipRef ref = locate(clipId);
        QJsonObject info = QJsonObject::fromVariantMap(m_controller->splitScreenInfo(ref.track, ref.clip));
        QJsonArray views;
        const int cells = int(info.value(QStringLiteral("cells")).toArray().size());
        for (int i = 0; i < cells; ++i)
            views.append(QJsonObject::fromVariantMap(m_controller->splitScreenCellView(ref.track, ref.clip, i)));
        info.insert(QStringLiteral("cellViews"), views);
        info.insert(QStringLiteral("clip"), clipId);
        return info;
    };
    if (tool == QLatin1String("add_split_screen")) {
        const QString layout = args.value(QStringLiteral("layout")).toString().trimmed();
        if (!layoutKnown(layout))
            return err("not_found", QStringLiteral("No split layout %1 — list_split_layouts gives the ids").arg(layout));
        // Clips already on the timeline go into the cells, in order.
        if (args.contains(QStringLiteral("clips"))) {
            QVariantList pairs;
            for (const QJsonValue &v : args.value(QStringLiteral("clips")).toArray()) {
                const ClipRef ref = locate(v.toString());
                if (!ref.valid())
                    return clipRefError(QJsonObject{{QStringLiteral("clip"), v.toString()}});
                pairs.append(QVariantMap{{QStringLiteral("track"), ref.track}, {QStringLiteral("clip"), ref.clip}});
            }
            if (pairs.size() < 2)
                return err("bad_args", QStringLiteral("clips needs two or more picture clips"));
            m_controller->setSelection(pairs);
            const int placed = m_controller->applySplitScreen(layout);
            if (placed <= 0)
                return failed(QStringLiteral("No clips could be placed in that layout"));
            return ok({{QStringLiteral("placed"), placed}, {QStringLiteral("layout"), layout}});
        }
        // Otherwise a split screen clip, optionally filled with bin media.
        QList<int> assets;
        for (const QJsonValue &ref : args.value(QStringLiteral("assets")).toArray()) {
            int index = -1;
            if (assetIdOf(ref, &index).isEmpty())
                return err("not_found", QStringLiteral("Unknown asset %1").arg(ref.toVariant().toString()));
            assets.append(index);
        }
        const int track = args.value(QStringLiteral("track")).isDouble() ? args.value(QStringLiteral("track")).toInt() : -1;
        const double at = args.value(QStringLiteral("at")).isDouble() ? args.value(QStringLiteral("at")).toDouble() : -1.0;
        const QString id = m_controller->insertSplitScreen(layout, track, at);
        if (id.isEmpty())
            return failed(QStringLiteral("Could not add the split screen"));
        QJsonArray refused;
        for (int i = 0; i < assets.size(); ++i) {
            const ClipRef ref = locate(id);
            if (!m_controller->fillSplitScreenCell(ref.track, ref.clip, i, assets.at(i)))
                refused.append(QJsonObject{{QStringLiteral("cell"), i}, {QStringLiteral("why"), message.text()}});
        }
        if (args.value(QStringLiteral("duration")).isDouble()) {
            const ClipRef ref = locate(id);
            m_controller->setSplitScreenDuration(ref.track, ref.clip, args.value(QStringLiteral("duration")).toDouble());
        }
        QJsonObject out = splitInfo(id);
        if (!refused.isEmpty())
            out.insert(QStringLiteral("refused"), refused);
        return ok(out);
    }
    if (tool == QLatin1String("get_split_screen") || tool == QLatin1String("set_split_screen")
        || tool == QLatin1String("set_split_cell")) {
        const ClipRef first = resolveClip(args);
        if (!first.valid())
            return clipRefError(args);
        if (m_controller->splitScreenInfo(first.track, first.clip).isEmpty())
            return err("type_mismatch", QStringLiteral("Not a split screen clip — add_split_screen makes one"));
        const QString id = first.id;
        if (tool == QLatin1String("set_split_screen")) {
            if (args.contains(QStringLiteral("layout"))) {
                const QString layout = args.value(QStringLiteral("layout")).toString();
                if (!layoutKnown(layout))
                    return err("not_found", QStringLiteral("No split layout %1").arg(layout));
                const ClipRef ref = locate(id);
                m_controller->setSplitScreenLayout(ref.track, ref.clip, layout);
            }
            if (args.contains(QStringLiteral("border_width")) || args.contains(QStringLiteral("border_color"))) {
                const QJsonObject current = splitInfo(id);
                const double width = args.value(QStringLiteral("border_width"))
                                         .toDouble(current.value(QStringLiteral("borderWidth")).toDouble());
                const QString color = args.value(QStringLiteral("border_color"))
                                          .toString(current.value(QStringLiteral("borderColor")).toString(QStringLiteral("#ffffff")));
                if (!(width >= 0.0 && width <= 200.0) || !QColor::isValidColorName(color))
                    return err("bad_args", QStringLiteral("border_width is 0..200 px, border_color #rrggbb"));
                const ClipRef ref = locate(id);
                m_controller->setSplitScreenBorder(ref.track, ref.clip, width, color);
            }
            if (args.contains(QStringLiteral("animation"))) {
                const ClipRef ref = locate(id);
                m_controller->setSplitScreenAnimation(ref.track, ref.clip, args.value(QStringLiteral("animation")).toBool());
            }
            if (args.value(QStringLiteral("duration")).isDouble()) {
                const ClipRef ref = locate(id);
                m_controller->setSplitScreenDuration(ref.track, ref.clip, args.value(QStringLiteral("duration")).toDouble());
            }
        }
        if (tool == QLatin1String("set_split_cell")) {
            const int cells = int(splitInfo(id).value(QStringLiteral("cells")).toArray().size());
            const int cell = args.value(QStringLiteral("cell")).toInt(-1);
            if (cell < 0 || cell >= cells)
                return err("bad_args", QStringLiteral("cell is 0..%1").arg(cells - 1));
            if (args.contains(QStringLiteral("asset"))) {
                int index = -1;
                if (assetIdOf(args.value(QStringLiteral("asset")), &index).isEmpty())
                    return err("not_found", QStringLiteral("Unknown asset"));
                const ClipRef ref = locate(id);
                if (!m_controller->fillSplitScreenCell(ref.track, ref.clip, cell, index))
                    return failed(QStringLiteral("That media cannot go in a cell (a video or an image)"));
            }
            if (args.value(QStringLiteral("clear")).toBool()) {
                const ClipRef ref = locate(id);
                m_controller->clearSplitScreenCell(ref.track, ref.clip, cell);
            }
            if (args.contains(QStringLiteral("swap_with"))) {
                const int other = args.value(QStringLiteral("swap_with")).toInt(-1);
                if (other < 0 || other >= cells || other == cell)
                    return err("bad_args", QStringLiteral("swap_with is another cell, 0..%1").arg(cells - 1));
                const ClipRef ref = locate(id);
                m_controller->swapSplitScreenCells(ref.track, ref.clip, cell, other);
            }
            if (args.contains(QStringLiteral("zoom")) || args.contains(QStringLiteral("pan_x")) || args.contains(QStringLiteral("pan_y"))) {
                const ClipRef ref = locate(id);
                const QVariantMap view = m_controller->splitScreenCellView(ref.track, ref.clip, cell);
                const double zoom = args.value(QStringLiteral("zoom")).toDouble(view.value(QStringLiteral("zoom")).toDouble());
                const double panX = args.value(QStringLiteral("pan_x")).toDouble(view.value(QStringLiteral("panX")).toDouble());
                const double panY = args.value(QStringLiteral("pan_y")).toDouble(view.value(QStringLiteral("panY")).toDouble());
                if (!(zoom >= 1.0 && zoom <= 5.0) || std::abs(panX) > 1.0 || std::abs(panY) > 1.0)
                    return err("bad_args", QStringLiteral("zoom is 1..5, pan_x / pan_y -1..1"));
                if (!m_controller->setSplitScreenCellView(ref.track, ref.clip, cell, zoom, panX, panY))
                    return err("bad_state", QStringLiteral("Cell %1 is empty — give it media first").arg(cell));
            }
            if (args.contains(QStringLiteral("muted"))) {
                const ClipRef ref = locate(id);
                m_controller->setSplitScreenCellMuted(ref.track, ref.clip, cell, args.value(QStringLiteral("muted")).toBool());
            }
        }
        return ok(splitInfo(id));
    }

    // ==== Masks (canvas) ==========================================================================
    MaskingController *masking = m_controller->masking();
    const auto maskRows = [&](const QString &clipId) {
        const ClipRef ref = locate(clipId);
        QJsonArray rows;
        for (const QVariant &v : masking->maskStack(ref.track, ref.clip)) {
            QJsonObject row = QJsonObject::fromVariantMap(v.toMap());
            row.remove(QStringLiteral("track"));
            row.remove(QStringLiteral("clip"));
            row.remove(QStringLiteral("selected"));
            rows.append(row);
        }
        return rows;
    };
    const auto maskIds = [&](const QJsonArray &rows) {
        QSet<QString> ids;
        for (const QJsonValue &v : rows)
            ids.insert(v.toObject().value(QStringLiteral("id")).toString());
        return ids;
    };
    if (tool == QLatin1String("list_masks") || tool == QLatin1String("add_mask") || tool == QLatin1String("convert_clip_to_mask")) {
        if (!masking)
            return err("unsupported", QStringLiteral("Masking is not available in this build"));
        const ClipRef ref = resolveClip(args);
        if (!ref.valid())
            return clipRefError(args);
        const QString clipId = ref.id;
        if (tool == QLatin1String("list_masks"))
            return ok({{QStringLiteral("clip"), clipId}, {QStringLiteral("masks"), maskRows(clipId)}});
        if (tool == QLatin1String("convert_clip_to_mask")) {
            if (!masking->canConvertClipToMask(ref.track, ref.clip)) {
                const QString why = masking->convertClipToMaskBlocker(ref.track, ref.clip);
                return err("bad_args", why.isEmpty() ? QStringLiteral("This clip cannot become a mask (a video or image over another clip)") : why);
            }
            masking->convertClipToMask(ref.track, ref.clip);
            return ok({{QStringLiteral("converted"), clipId}});
        }

        const QString type = args.value(QStringLiteral("type")).toString(QStringLiteral("rectangle"));
        const QSet<QString> before = maskIds(maskRows(clipId));
        // A brush stroke paints into the selected brush mask of this clip, so later strokes add to the
        // first one's matte; every other kind is drawn on the clip itself.
        if (type != QLatin1String("brush"))
            m_controller->selectClip(ref.track, ref.clip);
        if (type == QLatin1String("rectangle") || type == QLatin1String("ellipse")) {
            const double x = args.value(QStringLiteral("x")).toDouble(0.25);
            const double y = args.value(QStringLiteral("y")).toDouble(0.25);
            const double w = args.value(QStringLiteral("w")).toDouble(0.5);
            const double h = args.value(QStringLiteral("h")).toDouble(0.5);
            if (!(w > 0.0 && h > 0.0))
                return err("bad_args", QStringLiteral("w and h must be above 0 (fractions of the frame)"));
            masking->addShapeMask(ref.track, ref.clip, type, x, y, w, h);
        } else if (type == QLatin1String("polygon") || type == QLatin1String("pen")) {
            const bool pen = type == QLatin1String("pen");
            const QVariantList points = unitPoints(args.value(QStringLiteral("points")), pen ? 2 : 3);
            if (points.isEmpty())
                return err("bad_args", QStringLiteral("points: %1+ {x, y} in frame fractions").arg(pen ? 2 : 3));
            if (pen) {
                QVariantList handles;
                const QJsonArray given = args.value(QStringLiteral("handles")).toArray();
                if (!given.isEmpty() && given.size() != points.size() * 2)
                    return err("bad_args", QStringLiteral("handles: two {x, y} offsets per point (in, then out)"));
                for (int i = 0; i < points.size() * 2; ++i) {
                    const QJsonObject h = given.at(i).toObject();
                    handles.append(QVariantMap{{QStringLiteral("x"), h.value(QStringLiteral("x")).toDouble()},
                                               {QStringLiteral("y"), h.value(QStringLiteral("y")).toDouble()}});
                }
                masking->addPenMask(ref.track, ref.clip, points, handles);
            } else {
                masking->addPolygonMask(ref.track, ref.clip, points);
            }
        } else if (type == QLatin1String("brush")) {
            const QVariantList points = unitPoints(args.value(QStringLiteral("points")), 1);
            if (points.isEmpty())
                return err("bad_args", QStringLiteral("points: the stroke, 1+ {x, y} in frame fractions"));
            masking->brushStroke(ref.track, ref.clip, points, args.value(QStringLiteral("erase")).toBool());
        } else {
            return err("bad_args", QStringLiteral("type is rectangle, ellipse, polygon, pen or brush"));
        }
        const QJsonArray rows = maskRows(clipId);
        QSet<QString> fresh = maskIds(rows);
        fresh.subtract(before);
        const QString added = fresh.isEmpty() ? QString() : *fresh.constBegin();
        if (added.isEmpty() && type != QLatin1String("brush"))
            return failed(QStringLiteral("No mask was added"));
        return ok({{QStringLiteral("clip"), clipId}, {QStringLiteral("mask"), added}, {QStringLiteral("masks"), rows}});
    }
    if (tool == QLatin1String("edit_mask") || tool == QLatin1String("mask_path_key")
        || tool == QLatin1String("mask_to_effect_layer")) {
        if (!masking)
            return err("unsupported", QStringLiteral("Masking is not available in this build"));
        const QString maskId = args.value(QStringLiteral("mask")).toString().trimmed();
        const ClipRef ref = locate(maskId);
        if (!ref.valid())
            return err("not_found", QStringLiteral("No mask %1 — list_masks gives the ids").arg(maskId));
        if (tool == QLatin1String("mask_to_effect_layer")) {
            const QString effect = args.value(QStringLiteral("effect")).toString(QStringLiteral("blur.gaussian")).trimmed();
            const QString layer = masking->moveMaskToEffectLayer(maskId, effect);
            if (layer.isEmpty())
                return failed(QStringLiteral("That mask cannot move to an effects layer (a pinned, non-cutout mask is needed)"));
            return ok({{QStringLiteral("layer"), layer}, {QStringLiteral("effect"), effect}});
        }
        if (tool == QLatin1String("edit_mask")) {
            if (args.value(QStringLiteral("remove")).toBool()) {
                masking->removeMask(ref.track, ref.clip);
                return ok({{QStringLiteral("removed"), maskId}});
            }
            for (const char *key : {"name", "op", "invert", "enabled", "feather", "mediaChannel"}) {
                if (!args.contains(QLatin1String(key)))
                    continue;
                const ClipRef now = locate(maskId);
                masking->setMaskProperty(now.track, now.clip, QLatin1String(key), args.value(QLatin1String(key)).toVariant());
            }
            return ok({{QStringLiteral("mask"), maskId}});
        }
        // mask_path_key
        if (args.contains(QStringLiteral("animated")))
            masking->setMaskPathAnimated(ref.track, ref.clip, args.value(QStringLiteral("animated")).toBool());
        if (args.value(QStringLiteral("at")).isDouble()) {
            const double at = args.value(QStringLiteral("at")).toDouble();
            const ClipRef now = locate(maskId);
            if (args.value(QStringLiteral("remove")).toBool()) {
                masking->removeMaskPathKey(now.track, now.clip, at);
            } else {
                const QVariantList points = unitPoints(args.value(QStringLiteral("points")), 3);
                if (points.isEmpty())
                    return err("bad_args", QStringLiteral("points: the shape at `at`, 3+ {x, y} (same count as the mask's)"));
                masking->setMaskPathKey(now.track, now.clip, at, points);
            }
        }
        const ClipRef now = locate(maskId);
        return ok({{QStringLiteral("mask"), maskId},
                   {QStringLiteral("keys"), QJsonArray::fromVariantList(masking->maskPathKeyTimes(now.track, now.clip))}});
    }

    // ==== Face props (effects) ====================================================================
    if (tool == QLatin1String("list_face_props")) {
        QJsonArray rows;
        for (const QVariant &v : m_controller->facePropLibrary()) {
            QJsonObject row = QJsonObject::fromVariantMap(v.toMap());
            row.remove(QStringLiteral("thumbnailPath"));
            row.remove(QStringLiteral("modelPath"));
            rows.append(row);
        }
        return ok({{QStringLiteral("props"), rows}});
    }
    if (tool == QLatin1String("add_face_prop")) {
        const ClipRef ref = resolveClip(args);
        if (!ref.valid())
            return clipRefError(args);
        const QString prop = args.value(QStringLiteral("prop")).toString().trimmed();
        bool known = false;
        for (const QVariant &v : m_controller->facePropLibrary())
            known = known || v.toMap().value(QStringLiteral("id")).toString() == prop;
        if (!known)
            return err("not_found", QStringLiteral("No face prop %1 — list_face_props gives the ids").arg(prop));
        if (!m_controller->addFaceProp(ref.track, ref.clip, prop))
            return failed(QStringLiteral("Could not put the prop on this clip"));
        return ok({{QStringLiteral("clip"), ref.id}, {QStringLiteral("prop"), prop},
                   {QStringLiteral("hint"), QStringLiteral("The prop follows the face from the face track: run detect_faces if the clip has none")}});
    }
    if (tool == QLatin1String("import_face_props")) {
        const QString path = existingPath(args, true);
        if (path.isEmpty())
            return noPath(args, QStringLiteral("a .zip or folder of face props"));
        const QVariantMap result = m_controller->importFaceProps(QUrl::fromLocalFile(path));
        const QJsonArray installed = QJsonArray::fromStringList(result.value(QStringLiteral("installed")).toStringList());
        if (installed.isEmpty())
            return err("import_failed", result.value(QStringLiteral("errors")).toStringList().join(QStringLiteral("; ")));
        return ok({{QStringLiteral("installed"), installed},
                   {QStringLiteral("errors"), QJsonArray::fromStringList(result.value(QStringLiteral("errors")).toStringList())}});
    }

    // ==== Title templates and fonts (text) ========================================================
    if (tool == QLatin1String("list_title_templates")) {
        QVariantList rows = m_controller->textTemplates();
        const QString q = args.value(QStringLiteral("q")).toString().trimmed();
        if (!q.isEmpty())
            rows = m_controller->rankTitles(rows, q);
        const QString category = args.value(QStringLiteral("category")).toString().trimmed();
        const int limit = qBound(1, args.value(QStringLiteral("limit")).toInt(50), 500);
        QJsonArray out;
        for (const QVariant &v : rows) {
            const QVariantMap row = v.toMap();
            if (!category.isEmpty() && row.value(QStringLiteral("category")).toString().compare(category, Qt::CaseInsensitive) != 0
                && row.value(QStringLiteral("panelCategory")).toString().compare(category, Qt::CaseInsensitive) != 0)
                continue;
            QJsonObject item;
            for (const char *key : {"id", "label", "name", "category", "panelCategory", "description", "origin"}) {
                if (row.contains(QLatin1String(key)))
                    item.insert(QLatin1String(key), QJsonValue::fromVariant(row.value(QLatin1String(key))));
            }
            out.append(item);
            if (out.size() >= limit)
                break;
        }
        return ok({{QStringLiteral("templates"), out},
                   {QStringLiteral("categories"), QJsonArray::fromVariantList(m_controller->titleCategories())},
                   {QStringLiteral("hint"), QStringLiteral("Add one with add_text({text, preset:<id>}); then template_controls")}});
    }
    if (tool == QLatin1String("template_controls") || tool == QLatin1String("set_template_control")) {
        const ClipRef ref = resolveClip(args);
        if (!ref.valid())
            return clipRefError(args);
        const QVariantMap info = m_controller->textTemplateInfo(ref.track, ref.clip);
        if (info.isEmpty())
            return err("type_mismatch", QStringLiteral("This clip is not from a title template (add one with add_text({preset:<template id>}))"));
        if (tool == QLatin1String("set_template_control")) {
            if (args.value(QStringLiteral("reset_all")).toBool()) {
                m_controller->resetTextTemplate(ref.track, ref.clip);
            } else {
                const QString control = args.value(QStringLiteral("control")).toString();
                bool known = false;
                for (const QVariant &v : m_controller->templateControls(ref.track, ref.clip))
                    known = known || v.toMap().value(QStringLiteral("id")).toString() == control;
                if (!known)
                    return err("not_found", QStringLiteral("No control %1 — template_controls lists them").arg(control));
                if (args.value(QStringLiteral("reset")).toBool())
                    m_controller->resetTemplateControl(ref.track, ref.clip, control);
                else if (args.contains(QStringLiteral("value")))
                    m_controller->setTemplateControl(ref.track, ref.clip, control, args.value(QStringLiteral("value")).toVariant());
                else
                    return err("bad_args", QStringLiteral("Pass value, or reset:true"));
            }
        }
        const ClipRef now = locate(ref.id);
        return ok({{QStringLiteral("clip"), ref.id},
                   {QStringLiteral("template"), QJsonObject::fromVariantMap(m_controller->textTemplateInfo(now.track, now.clip))},
                   {QStringLiteral("controls"), QJsonArray::fromVariantList(m_controller->templateControls(now.track, now.clip))}});
    }
    if (tool == QLatin1String("install_title_template")) {
        const QString path = existingPath(args, false);
        if (path.isEmpty())
            return noPath(args, QStringLiteral("a title template .json"));
        const QUrl url = QUrl::fromLocalFile(path);
        const QVariantMap check = m_controller->checkTextTemplateFile(url);
        if (!check.value(QStringLiteral("ok")).toBool()) {
            QJsonObject out = err("bad_package", check.value(QStringLiteral("report")).toString());
            out.insert(QStringLiteral("issues"), QJsonArray::fromVariantList(check.value(QStringLiteral("issues")).toList()));
            return out;
        }
        if (args.value(QStringLiteral("check_only")).toBool())
            return ok(QJsonObject::fromVariantMap(check));
        const QVariantMap installed = m_controller->installTextTemplate(url);
        if (!installed.value(QStringLiteral("ok")).toBool())
            return failed(installed.value(QStringLiteral("error")).toString().isEmpty()
                              ? QStringLiteral("Could not install the template")
                              : installed.value(QStringLiteral("error")).toString());
        QJsonObject out = QJsonObject::fromVariantMap(installed);
        out.remove(QStringLiteral("ok"));
        return ok(out);
    }
    if (tool == QLatin1String("import_font")) {
        const QString path = existingPath(args, false);
        if (path.isEmpty())
            return noPath(args, QStringLiteral("a .ttf, .otf, .ttc or .woff2 font file"));
        const QStringList families = m_controller->importFontFile(QUrl::fromLocalFile(path));
        if (families.isEmpty())
            return failed(QStringLiteral("Could not read a font from that file"));
        return ok({{QStringLiteral("families"), QJsonArray::fromStringList(families)},
                   {QStringLiteral("hint"), QStringLiteral("Use a family as style.fontFamily in set_text")}});
    }
    if (tool == QLatin1String("install_google_font")) {
        const QString typed = args.value(QStringLiteral("family")).toString().trimmed();
        if (typed.isEmpty())
            return err("bad_args", QStringLiteral("family is required, e.g. \"Playfair Display\""));
        const int wait = qBound(5, args.value(QStringLiteral("wait")).toInt(60), 600) * 1000;
        bool ready = false;
        QMetaObject::Connection readyConnection =
            QObject::connect(m_controller, &AppController::googleFontsReady, [&] { ready = true; });
        m_controller->googleFontsPrepare();
        QString family = m_controller->googleFontMatch(typed);
        if (family.isEmpty() && !ready)
            waitFor(qMin(wait, 20000), [&] { return ready || !m_controller->googleFontMatch(typed).isEmpty(); });
        QObject::disconnect(readyConnection);
        family = m_controller->googleFontMatch(typed);
        if (family.isEmpty())
            return message.text().isEmpty()
                       ? err("not_found", QStringLiteral("No Google Fonts family matches \"%1\"").arg(typed))
                       : failed(QString());
        QStringList installed;
        bool finished = false;
        QMetaObject::Connection doneConnection = QObject::connect(
            m_controller, &AppController::googleFontInstalled, [&](const QStringList &families) {
                installed = families;
                finished = true;
            });
        m_controller->googleFontInstall(family);
        waitFor(wait, [&] { return finished || !message.text().isEmpty(); });
        QObject::disconnect(doneConnection);
        if (!finished)
            return message.text().isEmpty() ? err("busy", QStringLiteral("Still downloading %1; call again later").arg(family))
                                            : failed(QString());
        return ok({{QStringLiteral("families"), QJsonArray::fromStringList(installed)}, {QStringLiteral("matched"), family}});
    }

    // ==== Source Lab (media) ======================================================================
    SourceLabController *lab = m_controller->sourceLab();
    if (!lab)
        return err("unsupported", QStringLiteral("Source Lab is not available in this build"));
    const QString assetId = assetIdOf(args.value(QStringLiteral("asset")));
    if (assetId.isEmpty())
        return err("not_found", QStringLiteral("Unknown asset — list_assets gives the ids"));
    if (!lab->load(assetId))
        return failed(QStringLiteral("Source Lab cannot open that item"));
    const auto marks = [&]() {
        return QJsonObject{{QStringLiteral("asset"), assetId},
                           {QStringLiteral("rating"), lab->rating()},
                           {QStringLiteral("ranges"), QJsonArray::fromVariantList(lab->ranges())},
                           {QStringLiteral("markers"), QJsonArray::fromVariantList(lab->markers())}};
    };
    if (tool == QLatin1String("source_marks"))
        return ok(marks());
    if (tool == QLatin1String("rate_asset")) {
        const int rating = args.value(QStringLiteral("rating")).toInt(99);
        if (rating < -1 || rating > 1)
            return err("bad_args", QStringLiteral("rating is -1 (reject), 0 (none) or 1 (favorite)"));
        lab->setAssetRating(rating);
        return ok(marks());
    }
    if (tool == QLatin1String("set_source_ranges")) {
        QVariantList ranges;
        for (const QJsonValue &v : args.value(QStringLiteral("ranges")).toArray()) {
            const QJsonObject r = v.toObject();
            const double in = r.value(QStringLiteral("in")).toDouble(NAN);
            const double out = r.value(QStringLiteral("out")).toDouble(NAN);
            if (!(in >= 0.0) || !(out > in))
                return err("bad_args", QStringLiteral("each range needs in < out (source seconds)"));
            const int rating = r.value(QStringLiteral("rating")).toInt(0);
            if (rating < -1 || rating > 1)
                return err("bad_args", QStringLiteral("a range's rating is -1, 0 or 1"));
            ranges.append(r.toVariantMap());
        }
        if (!lab->replaceRanges(ranges) && !ranges.isEmpty())
            return failed(QStringLiteral("The ranges did not change"));
        return ok(marks());
    }
    if (tool == QLatin1String("edit_source_markers")) {
        for (const QJsonValue &v : args.value(QStringLiteral("remove")).toArray()) {
            if (!lab->removeMarker(v.toString()))
                return err("not_found", QStringLiteral("No marker %1").arg(v.toString()));
        }
        for (const QJsonValue &v : args.value(QStringLiteral("add")).toArray()) {
            const QJsonObject m = v.toObject();
            const double time = m.value(QStringLiteral("time")).toDouble(NAN);
            if (!(time >= 0.0))
                return err("bad_args", QStringLiteral("each marker needs time (source seconds)"));
            const QString id = lab->addMarker(time);
            if (id.isEmpty())
                return failed(QStringLiteral("Could not add a marker at %1 s").arg(time));
            if (m.contains(QStringLiteral("name")))
                lab->renameMarker(id, m.value(QStringLiteral("name")).toString());
            if (m.contains(QStringLiteral("note")))
                lab->setMarkerNote(id, m.value(QStringLiteral("note")).toString());
        }
        return ok(marks());
    }
    if (tool == QLatin1String("make_subclips")) {
        QStringList ids;
        for (const QJsonValue &v : args.value(QStringLiteral("ranges")).toArray())
            ids.append(v.toString());
        if (ids.isEmpty()) {
            for (const QVariant &v : lab->ranges())
                ids.append(v.toMap().value(QStringLiteral("id")).toString());
        }
        if (ids.isEmpty())
            return err("bad_state", QStringLiteral("No ranges: set_source_ranges or auto_split_source first"));
        const QStringList made = lab->makeSubclips(ids);
        if (made.isEmpty())
            return failed(QStringLiteral("No sub-clips were made"));
        return ok({{QStringLiteral("assets"), QJsonArray::fromStringList(made)}});
    }
    if (tool == QLatin1String("auto_split_source")) {
        if (lab->busy())
            return err("busy", QStringLiteral("Source Lab is already working"));
        QVariantMap options;
        if (args.value(QStringLiteral("threshold")).isDouble())
            options.insert(QStringLiteral("threshold"), args.value(QStringLiteral("threshold")).toDouble());
        if (args.value(QStringLiteral("min_scene")).isDouble())
            options.insert(QStringLiteral("minSceneSeconds"), args.value(QStringLiteral("min_scene")).toDouble());
        lab->autoSplit(options);
        const int wait = qBound(0, args.value(QStringLiteral("wait")).toInt(300), 3600);
        if (wait == 0)
            return ok({{QStringLiteral("started"), lab->busy()}});
        waitFor(wait * 1000, [&] { return !lab->busy(); });
        if (lab->busy())
            return ok({{QStringLiteral("started"), true}, {QStringLiteral("progress"), lab->progress()}});
        if (!lab->lastError().isEmpty())
            return err("failed", lab->lastError());
        return ok(marks());
    }

    return err("unknown_op", tool);
}

} // namespace drift::mcp
