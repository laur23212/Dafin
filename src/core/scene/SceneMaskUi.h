#pragma once

// Dafin: the logic behind the mask and matte panels of a Scene Title (docs/scene-mask-ui.md). Core only,
// like SceneMotionUi: JSON in, JSON out, so every panel question and every tool has a headless test
// (tests/tst_scenemask.cpp). Edits themselves are SceneMaskEdit; this file reads the scene for the panels
// and turns pointer gestures into the numbers an edit takes.

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QRectF>
#include <QString>

namespace drift::scene::ui {

// The mask list under a layer, first to last (the order masks combine in). Row: id, shape, label
// ("Rectangle 1"), mode, modeLocked (the first mask is always "add"), enabled, invert, feather,
// expansion, opacity, rotationDeg at `t`, keyed[] (property names animated), points (path), summary (a
// plain sentence), warnings[].
QJsonArray maskRows(const QJsonObject &doc, const QString &actorId, double t, const QJsonObject &params = {});

// The matte section of a layer: {has, source, sourceLabel, mode, invert, hideSource, enabled, above (the
// layer above, or ""), candidates[{id, label, ok, reason}], summary, warnings[], sourceBox (when `rest`
// knows it, design px [x, y, w, h], for the small preview)}.
QJsonObject mattePanel(const QJsonObject &doc, const QString &actorId, const QHash<QString, QRectF> &rest = {},
                       const QJsonObject &params = {});

// What the preview draws for one mask at `t`, in the actor's own design px: outline (the shape), edge
// (the shape grown by `expansion`, what the mask really cuts at), featherOutline (the dotted outline,
// `feather` px outside the edge; empty without feather), handles[{kind, index, x, y}] (corners / radii /
// path points, the move handle, the feather handle at the right of the edge), bounds [x, y, w, h], feather, and
// geometry (shape, rotationDeg and box | center + radii | points as at `t`, what a drag that moves the shape changes).
QJsonObject maskGizmo(const QJsonObject &doc, const QString &actorId, const QString &maskId, double t,
                      const QJsonObject &params = {});

// Dragging the feather handle: the new feather from where the drag started. Moving outward softens;
// clamped to 0 .. 1000 and rounded to half a pixel so the number stays tidy.
double featherFromDrag(double startFeather, double dragPx);

// A rectangle or ellipse dragged out on the preview, from corner to corner: the geometry an addMask
// takes ({box} or {center, radii}). A drag shorter than 2 px gives {}. `fromCenter` (Alt) grows both
// ways, `square` (Shift) keeps it square / round.
QJsonObject shapeFromDrag(const QString &shape, double x0, double y0, double x1, double y1, bool fromCenter = false,
                          bool square = false);

} // namespace drift::scene::ui
