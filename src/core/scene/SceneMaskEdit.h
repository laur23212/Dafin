#pragma once

// Dafin: the core edit operations of the Scene Title v2 masks and track mattes, for the UI and MCP
// (docs/scene-titles.md, "Masks and mattes (v2)"). Same contract as SceneMotionEdit: a scene document
// goes in, the edited document comes out, checked by loadScene before it is returned, so a caller never
// stores a scene that does not load. A v1 document is raised to "version": 2 by the first edit. No undo
// here: AppController wraps each call in one project edit.
//
// The vocabulary of a mask is the file's: shape rect | ellipse | path; mode add | subtract | intersect;
// feather and expansion in output px; opacity 0..1; invert; enabled (the eye). Any of box / center /
// radii / points / rotationDeg / feather / expansion / opacity may be keyed.

#include "core/scene/SceneMotionEdit.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

#include <limits>

namespace drift::scene::edit {

QStringList maskShapes();      // rect, ellipse, path
QStringList maskModes();       // add, subtract, intersect
QStringList matteModes();      // alpha, luma
// Properties setMaskProperty knows; the first group can be keyed.
QStringList maskKeyedProperties();   // box, center, radii, points, rotationDeg, feather, expansion, opacity
QStringList maskPlainProperties();   // mode, enabled, invert

// A freehand stroke (the Draw tool) turned into a clean outline: Ramer-Douglas-Peucker at `tolerancePx`
// (the tolerance grows until at most 512 points are left), a closing duplicate dropped. At least 3
// points are kept; a stroke with fewer distinct points gives an empty array.
QJsonArray simplifyStroke(const QJsonArray &points, double tolerancePx = 1.5);

// The geometry a new mask of `shape` gets when the caller gives none: the actor's own box (a rect-like
// actor) or the middle of the canvas, inset by 8 %. {box} | {center, radii} | {points}.
QJsonObject defaultMaskGeometry(const QJsonObject &doc, const QString &actorId, const QString &shape);

// Adds a mask to a top-level drawn actor, last in the list. `geometry` holds the shape's fields (box |
// center + radii | points, optional rotationDeg); empty uses defaultMaskGeometry. `props` may hold mode,
// feather, expansion, opacity, invert, enabled. The first mask is always "add". `id` empty: mask1, mask2 ...
Result addMask(const QJsonObject &doc, const QString &actorId, const QString &shape, const QJsonObject &geometry = {},
               const QJsonObject &props = {}, const QString &id = {}, const QJsonObject &params = {});

// Sets one property. key = false writes a constant (refused while the property is keyed: remove its keys
// first); key = true records a key at design time `t` (a constant property keeps its old value at 0 s, so
// earlier frames do not change). `ease` shapes the segment that starts at the key. mode / enabled / invert
// are never keyed.
Result setMaskProperty(const QJsonObject &doc, const QString &actorId, const QString &maskId, const QString &property,
                       const QJsonValue &value, double t = 0.0, bool key = false,
                       const QString &ease = QStringLiteral("smoothstep"), const QJsonObject &params = {});
Result removeMaskKeyframe(const QJsonObject &doc, const QString &actorId, const QString &maskId, const QString &property,
                          double t, const QJsonObject &params = {});

// Point editing of a path mask: op "move" (point `index` to x, y at time t; key = true records a key,
// otherwise a keyed path is refused and a constant one is changed), "insert" (a new point after
// `index`, at x, y, or at the middle of the edge when x and y are NaN; inserted in every key) and
// "delete" (point `index`, in every key; never below 3 points).
Result editMaskPoint(const QJsonObject &doc, const QString &actorId, const QString &maskId, const QString &op, int index,
                     double x = std::numeric_limits<double>::quiet_NaN(), double y = std::numeric_limits<double>::quiet_NaN(),
                     double t = 0.0, bool key = false, const QJsonObject &params = {});

Result removeMask(const QJsonObject &doc, const QString &actorId, const QString &maskId, const QJsonObject &params = {});
// A copy right after the original, id "<id>2" (next free), nudged by 0 px: the copy is the same shape.
Result duplicateMask(const QJsonObject &doc, const QString &actorId, const QString &maskId, const QJsonObject &params = {});
// Moves the mask to `toIndex` (0 = first). The first mask must be "add", so a move that would put another
// mode first is refused with that sentence.
Result moveMask(const QJsonObject &doc, const QString &actorId, const QString &maskId, int toIndex,
                const QJsonObject &params = {});
// Reset per group, as the panel's Reset buttons do: "edge" (feather 0, expansion 0, keys removed), "blend"
// (mode add, opacity 1, not inverted, enabled), "shape" (the default geometry again, keys removed).
Result resetMask(const QJsonObject &doc, const QString &actorId, const QString &maskId, const QString &group,
                 const QJsonObject &params = {});

// ---- track mattes ------------------------------------------------------------------------------------
// The top-level drawn actor in front of `actorId` (the next one in draw order, camera and nulls skipped): what
// "Use layer above as matte" picks. Empty when there is none.
QString layerAbove(const QJsonObject &doc, const QString &actorId);
// `source` may be an actor id or "above" (layerAbove). mode alpha | luma. hideSource: the source itself is
// not drawn (the default, as in After Effects).
Result setMatte(const QJsonObject &doc, const QString &actorId, const QString &source, const QString &mode = QStringLiteral("alpha"),
                bool invert = false, bool hideSource = true, bool enabled = true, const QJsonObject &params = {});
Result clearMatte(const QJsonObject &doc, const QString &actorId, const QJsonObject &params = {});

} // namespace drift::scene::edit
