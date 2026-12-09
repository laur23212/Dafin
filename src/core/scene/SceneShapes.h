#pragma once

// Dafin: Scene Title v2 shapes (docs/scene-titles.md, "Shapes and operators (v2)"): the `path`
// actor, stroke trim and dashes, Offset Path, Merge Paths and the nested Repeater. No pixels and no
// Skia here: engine/render2d/scene/ScenePainter draws what this evaluates.
//
// Mirror of tools/scene-ref/scene_shapes.py, binary64 throughout. SceneShapes.cpp is compiled
// without FMA contraction or fast-math (like SceneMotion.cpp), so the flattened, trimmed, dashed and
// offset geometry and every repeater matrix match the reference to 1e-9 relative (tier A:
// tools/scene-ref/shapes/golden/geometry.json, tests/tst_sceneshapes.cpp). Merge Paths needs real path
// booleans: the painter passes a `MergeFn` (Skia's SkOpBuilder); the reference traces a raster mask
// instead, so a merged outline is tier B only.

#include "core/scene/SceneMotion.h"

#include <QJsonObject>
#include <QList>
#include <QPointF>
#include <QString>
#include <QVector>

#include <array>
#include <functional>
#include <optional>

namespace drift::scene::shapes {

constexpr int kFlattenSteps = 24;
constexpr int kMaxCopies = 256;
constexpr int kMaxDashes = 20000;

struct Node
{
    QPointF p, in, out; // handles are relative to the node
};

struct ContourSpec
{
    QVector<Node> nodes;
    bool closed = false;
    QString mode = QStringLiteral("add"); // add subtract intersect exclude (Merge Paths)
};

struct StrokeSpec
{
    bool present = false;
    double width = 1.0;
    QString cap = QStringLiteral("butt");   // butt round square
    QString join = QStringLiteral("miter"); // miter round bevel
    double miterLimit = 4.0;
    QVector<double> dash;
    motion::Track dashOffset{{0.0}, true};
};

struct Operator
{
    enum Kind { OffsetPath, MergePaths, Repeater } kind = OffsetPath;
    // offsetPath
    motion::Track amount{{0.0}, true};
    QString join = QStringLiteral("miter");
    double miterLimit = 4.0;
    // repeater
    int count = 1;
    bool hasAnchor = false;
    QPointF anchor;
    motion::Track positionStep{{0.0, 0.0}, false};
    motion::Track rotationStepDeg{{0.0}, true};
    motion::Track scaleStep{{0.0}, true};
    motion::Track opacityStep{{0.0}, true};
};

struct PathSpec
{
    QList<ContourSpec> contours;
    StrokeSpec stroke;
    bool hasFill = false;
    motion::Track trimStart{{0.0}, true}, trimEnd{{1.0}, true}, trimOffset{{0.0}, true};
    QList<Operator> ops;
};

// A polyline. A closed contour does not repeat its first point.
struct Contour
{
    QVector<QPointF> pts;
    bool closed = false;
    QString mode = QStringLiteral("add");
};

struct Copy
{
    std::array<double, 4> A{1, 0, 0, 1}; // row-major 2x2
    QPointF t;
    double opacity = 1.0;
};

struct Geometry
{
    QList<Contour> fills;
    QList<Contour> strokes;
    bool merged = false;
    QList<Copy> copies;
    QPointF anchor;
};

// scene_shapes.check_actor + parsing. `version` is the file's version; version 1 refuses paths.
std::optional<PathSpec> parsePath(const QJsonObject &actor, int version, QString *error);

QVector<QPointF> flatten(const QVector<Node> &nodes, bool closed);
double length(const Contour &c);
QList<Contour> trim(const Contour &c, double start, double end, double offset);
QList<Contour> dash(const Contour &c, const QVector<double> &pattern, double offset, QString *error);
double signedArea(const QVector<QPointF> &pts);
Contour offsetClosed(const Contour &c, double amount, const QString &join, double miterLimit, QString *error);
QList<Copy> repeaterCopies(const Operator &rep, double baseOpacity, QPointF anchor, double t);
QList<Copy> repeaterChain(const QList<Operator> &reps, double baseOpacity, QPointF anchor, double t);

// Merge Paths. Given the contours (all closed, with their modes), returns the outlines of the
// boolean result as closed contours (mode "add"; holes are contours of their own, filled even-odd).
using MergeFn = std::function<QList<Contour>(const QList<Contour> &)>;

// The actor at design time t, `progress` the in/out channel (draw-on), `baseOpacity` its opacity.
// Without a MergeFn a mergePaths operator leaves the contours as they are and sets `merged`.
std::optional<Geometry> geometry(const PathSpec &spec, double t, double progress, double baseOpacity,
                                 const MergeFn &merge, QString *error);

QRectF restBox(const PathSpec &spec);

// The tier A layout (tools/scene-ref/scene_shapes.py dump_scene).
QJsonObject dumpGeometry(const PathSpec &spec, double t, double progress, double baseOpacity);

} // namespace drift::scene::shapes
