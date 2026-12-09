// Dafin: the MCP tools of the Scene Title camera UI as one pure function (docs/scene-camera-ui.md).
// The dispatcher resolves the scene clip, calls run() with the tool name and its JSON arguments, and
// commits the returned document as one undo step. Core only: no Qt Quick, no controller, so every
// tool has a headless parity test (tests/tst_scenemotionui.cpp).
#pragma once

#include "core/scene/SceneMotionUi.h"

#include <QJsonObject>
#include <QStringList>

namespace drift::scene::tools {

// The tool names this layer answers, in catalog order.
QStringList toolNames();

// Tools that change the document (everything except describe_scene and render_frame).
bool isEditTool(const QString &tool);

// Runs one editing tool on `doc`. Unknown tool, missing or mistyped argument: ok=false with a plain
// sentence in `error` that names the argument. On success `doc` is the edited document and `info` what
// happened (ids, key counts, warnings). Nothing is applied when ok is false.
ui::Outcome run(const QString &tool, const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params = {});

// describe_scene: the whole scene as JSON at time `args.t` (default 0). Read only.
QJsonObject describe(const QJsonObject &args, const QJsonObject &doc, const QHash<QString, QRectF> &restBoxes = {},
                     const QJsonObject &params = {});

// list_scene_motion: every motion modifier with the value it gives at `args.t`, the badges, and what can be animated;
// with `args.target` (a property path) also the Add Motion menu of that property, its pickwhip candidates and, with
// `args.panel` (wiggle | loop | link | delay | formula), the slider panel. Read only.
QJsonObject listMotion(const QJsonObject &args, const QJsonObject &doc, const QJsonObject &params = {});

} // namespace drift::scene::tools
