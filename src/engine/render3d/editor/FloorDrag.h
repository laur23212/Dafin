#pragma once

#include <QMatrix4x4>
#include <QPointF>
#include <QVector3D>

#include <optional>

// Dafin: moving a 3D object the way a decorating game does (The Sims' build mode, House Flipper):
// grab it and it slides across the floor under the pointer, keeping its height; hold Shift and it
// rises or sinks instead. Pure geometry on a world -> canvas projection (see ClipGizmo.h for the
// world's axes: canvas px, +x right, +y down, +z away from the viewer), so it is testable without
// QML. The floor is level: a plane of constant y.
//
// A view that looks at the floor edge-on (the Edit preview without a scene camera looks straight
// ahead) has no floor to slide on, so there the object follows the pointer across the screen, and
// Shift pushes it away or pulls it nearer instead.

namespace drift::floordrag {

enum class Mode {
    Floor,  // across the level plane through the anchor (x and z change)
    Lift,   // up and down only, on the upright plane through the anchor that faces the viewer
    Screen, // across the screen at the anchor's depth
    Depth,  // nearer or farther along the line of sight: up the screen is farther
};

// Whether the floor through `anchor` is seen from at least `minDegrees` above or below its edge.
bool floorVisible(const QMatrix4x4 &worldToCanvas, const QVector3D &anchor, double minDegrees = 12.0);

// The mode a body drag takes: Floor or Lift where the floor can be seen, else Screen or Depth.
Mode modeFor(const QMatrix4x4 &worldToCanvas, const QVector3D &anchor, bool shift);

// How far the anchor moves in the world when the pointer goes from `press` to `now` (canvas px)
// in `mode`. Empty when the pointer's line of sight misses the plane (above the horizon, or behind
// the eye), so the caller holds the object where it was.
std::optional<QVector3D> dragDelta(const QMatrix4x4 &worldToCanvas, const QVector3D &anchor, QPointF press,
                                   QPointF now, Mode mode);

// `delta` adjusted so that `anchor + delta` lands on a `step` px grid along the axes `mode` moves
// (x and z on the floor, y when lifting, x and y on the screen, z in depth). No change for a step
// of zero or less.
QVector3D snapDelta(const QVector3D &anchor, const QVector3D &delta, double step, Mode mode);

} // namespace drift::floordrag
