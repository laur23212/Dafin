#pragma once

// Dafin: the core edit operations of the Scene Title v2 shapes (docs/scene-titles.md, "Shapes and
// operators (v2)"), for the pen tool, the operator panel and the MCP tools. Same contract as
// SceneMotionEdit: each call takes a scene document and returns the edited one, checked by
// loadScene before it is returned; a v1 document is raised to version 2 by the first edit; no undo
// here (AppController stores each call as one project edit).

#include "core/scene/SceneMotionEdit.h"

#include <QJsonArray>
#include <QPointF>
#include <QStringList>

namespace drift::scene::edit {

// The operator presets of the editor: "radialBurst", "grid", "trail", "ripple" (the blocks of the
// golden scenes 02-05; the anchor is left to default to the shape's centre).
QStringList operatorPresets();
// The preset's operator list, or an empty array for an unknown name.
QJsonArray presetOperators(const QString &preset);

// Adds a path actor from the pen tool: `points` are design px (corner nodes; drag a handle later
// with setNode), at least two (three when closed). Stroke defaults to white 8 px round caps and
// joins, no fill. `id` empty: "path", "path2", ...
Result addPath(const QJsonObject &doc, const QList<QPointF> &points, bool closed = false, const QString &id = {},
               const QJsonObject &params = {});

// Replaces one node of a path's first contour: p (always), in/out handle offsets (relative; omit
// to keep). Index -1 appends, otherwise it must exist.
Result setNode(const QJsonObject &doc, const QString &actorId, int index, const QPointF &p,
               const QPointF &handleIn = QPointF(), const QPointF &handleOut = QPointF(), const QJsonObject &params = {});
Result removeNode(const QJsonObject &doc, const QString &actorId, int index, const QJsonObject &params = {});
Result setClosed(const QJsonObject &doc, const QString &actorId, bool closed, const QJsonObject &params = {});

// Patches the stroke / fill (only supplied keys): stroke keys color, width, cap, join, miterLimit,
// dash, dashOffset; `fill` a colour or null to remove it.
Result setStroke(const QJsonObject &doc, const QString &actorId, const QJsonObject &stroke, const QJsonObject &params = {});
Result setFill(const QJsonObject &doc, const QString &actorId, const QJsonValue &fill, const QJsonObject &params = {});
// Trim window: start, end, offset (fractions). A draw-on is `drawOn`: the actor's `in` animation
// from progress 0 starting at `start` seconds for `duration`.
Result setTrim(const QJsonObject &doc, const QString &actorId, double start, double end, double offset,
               const QJsonObject &params = {});
Result setDrawOn(const QJsonObject &doc, const QString &actorId, double start, double duration, const QJsonObject &params = {});

// Operators. addOperator `type` is repeater | offsetPath | mergePaths, `values` its fields (defaults
// as in the spec); repeaters go last whatever the order of calls. An index of -1 is the end.
Result addOperator(const QJsonObject &doc, const QString &actorId, const QString &type, const QJsonObject &values = {},
                   const QJsonObject &params = {});
Result setOperator(const QJsonObject &doc, const QString &actorId, int index, const QJsonObject &values,
                   const QJsonObject &params = {});
Result removeOperator(const QJsonObject &doc, const QString &actorId, int index, const QJsonObject &params = {});
// "Reset" for the operator group: drops all operators.
Result clearOperators(const QJsonObject &doc, const QString &actorId, const QJsonObject &params = {});
// Replaces the operators with a preset.
Result applyOperatorPreset(const QJsonObject &doc, const QString &actorId, const QString &preset, const QJsonObject &params = {});

} // namespace drift::scene::edit
