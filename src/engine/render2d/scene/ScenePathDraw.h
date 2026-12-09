#pragma once

// Dafin: Skia drawing of the Scene Title v2 `path` actor (docs/scene-titles.md, "Shapes and operators
// (v2)"). Plain 2D Skia calls only (SkPath, SkPaint strokes, SkPathOps for Merge Paths), so it works
// on the GPU path and on the CPU raster of compatibility mode alike: no shader, no OpenGL 3.3.
// The geometry (flatten, trim, dashes, Offset Path, copies) comes from core/scene/SceneShapes and is
// the same numbers the reference computes; Skia only rasterises it.

#include "core/scene/SceneShapes.h"

#include "include/core/SkColor.h"

class SkCanvas;

namespace drift::scene::pathdraw {

// Merge Paths: the boolean result of the contours (each filled even-odd, combined in order with its
// mode, the first one as "add"), as closed polylines. Skia's SkPathOps, exact. Holes come back as
// contours of their own (mode "add"); the result is filled even-odd. Empty when the ops fail.
QList<shapes::Contour> mergeContours(const QList<shapes::Contour> &contours);

struct Paints
{
    bool hasFill = false;
    SkColor fill = SK_ColorBLACK;   // alpha is the colour's own; the copy's opacity scales it
    SkColor stroke = SK_ColorBLACK;
};

// Draws every copy of `g` (fills even-odd, then strokes) under its own matrix, offset by (dx, dy).
void draw(SkCanvas &canvas, const shapes::Geometry &g, const shapes::StrokeSpec &stroke, const Paints &paints,
          double dx, double dy);

} // namespace drift::scene::pathdraw
