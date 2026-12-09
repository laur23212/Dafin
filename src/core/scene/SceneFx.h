#pragma once

// Dafin: Scene Title v2 motion expressions (docs/scene-titles.md, "Motion expressions (v2)", M10): wiggle, loop,
// link, time offset and a whitelist expression language on the animated properties of the motion layer.
//
// Mirror of tools/scene-ref/scene_fx.py. Binary64 everywhere; SceneFx.cpp is compiled without FMA
// contraction or fast-math (CMakeLists.txt, as SceneMotion.cpp), so the values match the reference to
// 1e-9 (tier A, compare.py fx check) and the noise is the same function on every platform.
//
// A scene lists its modifiers in the top-level array "motionFx". One property is evaluated as
//   1. the time stage (timeOffset, then loop) -> 2. the keyframes -> 3. the value stage (wiggle, link, expr,
//   in list order) -> 4. constraints (finite numbers; the camera checks) -> 5. parenting and projection,
// which read the result through Track::at() like any other animated value.

#include "core/scene/SceneMotion.h"

#include <QHash>
#include <QJsonValue>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace drift::scene::motion {

// A node of the expression whitelist AST (numbers, time, value, index, + - * / and unary minus, min, max, clamp,
// lerp, mapRange, sin, cos, noise, prop).
struct Expr
{
    enum Kind { Num, Var, Neg, Bin, Call, Prop } kind = Num;
    double num = 0.0;
    int var = 0;         // Var: 0 time, 1 value, 2 index
    char op = 0;         // Bin: + - * /
    QString fn;          // Call: min max clamp lerp mapRange sin cos noise
    QString path;        // Prop: as written
    QString propBase;    // Prop: the resolved property ("title.transform.rotationDeg")
    int propComp = -1;   // Prop: the resolved component, -1 none
    std::vector<Expr> args;
};

struct FxItem
{
    enum Type { Wiggle, Loop, Link, TimeOffset, ExprItem } type = Wiggle;
    enum LoopMode { Cycle, PingPong, Offset } loopMode = Cycle;
    QString id, target, targetBase;
    int comp = -1;           // a component of the target (.x .y .z), -1 = all
    bool enabled = true;
    double freqHz = 2.0;     // wiggle
    quint32 seed = 1;
    QVector<double> ampList; // wiggle: one number per component, or ampScalar
    double ampScalar = 0.0;
    bool ampIsList = false;
    double seconds = 0.0;    // timeOffset
    QString source, sourceBase; // link
    int sourceComp = -1;
    double scale = 1.0, offset = 0.0;
    bool linkAdd = false;
    Expr ast;                // expr
    QString exprText;
};

struct FxGraph;

// The modifiers of one property, shared by the Track copies that carry them.
struct FxChain
{
    QList<FxItem> items;
    std::weak_ptr<const FxGraph> graph;
    mutable std::atomic<int> hits{0}; // evaluations that fell back to the plain keyframe value (non-finite)

    // The resolved value at design time t. False (and `what` set) when a result is not finite.
    bool eval(const Track &self, double t, Vec &out, QString *what) const;
};

// Every addressable property of the scene (copies of the rig's tracks, modifiers included), by
// "<actor>.<property>": what link and prop() read.
struct FxGraph
{
    QHash<QString, Track> props;
};

namespace fx {

struct Error
{
    QString message;
};

constexpr int kMaxItems = 64;
constexpr int kMaxPerTarget = 8;
constexpr int kMaxExprChars = 400;

// "{...}" repr as Python prints a string (error sentences are equal to the reference's).
QString pyRepr(const QString &s);

// Parses an expression written as a string or as a JSON AST. Throws Error.
Expr parseExpression(const QJsonValue &v, const QString &where);
// The JSON AST of an expression (what describe_scene returns).
QJsonValue exprToJson(const Expr &e);
// Every prop("...") path of an expression, in order.
QStringList exprProps(const Expr &e);

// Reads "motionFx", checks it, and attaches the chains to the rig's tracks. Throws Error (the
// reference's sentences). Called by buildRig after the rest of the motion layer is built.
void apply(const Scene &scene, MotionRig &rig);

// Evaluates one expression (tests, UI previews). `prop` reads a property path, a component allowed.
bool evalExpr(const Expr &e, double time, double value, double index, const std::function<bool(const Expr &, double &)> &prop,
              double &out, QString *what);

// The property paths a modifier may target in this scene ("title.transform.position", "camera.zoom", ...), with
// their number of components.
struct PropInfo
{
    QString path;
    int dims = 1;
};
QList<PropInfo> targetableProperties(const Scene &scene, const MotionRig &rig);

} // namespace fx

} // namespace drift::scene::motion
