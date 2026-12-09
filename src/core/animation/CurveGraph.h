#pragma once

// Graph-editor maths with no Qt in it, so it can be tested anywhere and shared by the panel and the
// MCP tools. Times are in whatever unit the caller uses (seconds in the editor, microseconds in
// the engine); handles are relative to their key, as the engine stores them.

#include <optional>
#include <string>
#include <vector>

namespace drift::graph {

// The two reference curves. Their operation order is the one SceneTitle.cpp (Ease::operator())
// uses, so the same u gives the same bits. Do not "simplify" them.
double smoothstep(double u);
double easeOutCubic(double u);

// The five names the easing dropdown offers.
enum class Preset { Smooth, EaseOut, Bounce, Overshoot, Linear };

struct PresetInfo
{
    Preset preset;
    const char *id;    // "smooth", "easeOut", "bounce", "overshoot", "linear"
    const char *label; // what the dropdown shows
    const char *sentence; // plain-sentence tooltip
    // A cubic (x1, y1, x2, y2) when the curve is one. Bounce is a Penner function instead, so
    // bezier is false and `engineFn` names it (EasingFn id).
    bool bezier;
    double x1, y1, x2, y2;
    const char *engineFn;
};

const std::vector<PresetInfo> &presets();
const PresetInfo *findPreset(const std::string &id);

// y at x for a cubic-bezier easing (0,0)-(x1,y1)-(x2,y2)-(1,1), the way CSS and the engine read it.
double evalCubicEase(double x1, double y1, double x2, double y2, double x);

// One key of a value graph. dx in time units, dy in value units, both relative to the key.
struct Key
{
    double t = 0;
    double v = 0;
    double inDx = 0;
    double inDy = 0;
    double outDx = 0;
    double outDy = 0;
    bool corner = false;
    bool hold = false;
};

// Value and slope (value per time unit) of the segment a..b at time t, for a bezier segment whose
// handles are the keys' own (a handle of zero length reads as a third of the chord, like the
// engine's Ease). `hold` returns a's value with slope 0 until b.
struct Sample
{
    double t = 0;
    double value = 0;
    double speed = 0;
};
Sample segmentAt(const Key &a, const Key &b, double t);

// The value graph and the speed graph (its derivative) at n + 1 even steps from the first to the
// last key. Fewer than two keys gives a flat line at the one value (or nothing for none).
std::vector<Sample> sampleCurve(const std::vector<Key> &keys, int n);

// Snapping for drags. Returns t unchanged when nothing is within `tolerance`.
double snapToStep(double t, double step, double tolerance);
double snapToNearest(double t, const std::vector<double> &targets, double tolerance);

// A handle drag: moves one handle of keys[i] to (dx, dy). Time stays on its side of the key and
// inside the neighbouring key, and, unless the key is a corner, the other handle turns to the same
// slope keeping its length.
void dragHandle(std::vector<Key> &keys, size_t i, bool outgoing, double dx, double dy);

// A multi-select drag: moves every key in `selected` by (dt, dv), handles riding along, never
// past an unselected neighbour (the selection as a whole stops there). Returns the dt applied.
double moveKeys(std::vector<Key> &keys, const std::vector<size_t> &selected, double dt, double dv);

// ---- Time remap -----------------------------------------------------------------------------

// A point on the remap graph: at `timeline` the picture shows `source`. Both in seconds.
struct RemapPoint
{
    double timeline = 0;
    double source = 0;
};

struct SpeedKnot
{
    double pos = 0;   // 0..1 along the clip's source span, as SpeedPoint.pos
    double speed = 1; // playback rate there
};

struct RemapResult
{
    bool ok = false;
    std::string error;
    std::vector<SpeedKnot> knots;
    double timelineDuration = 0; // what the remap makes of the source span
};

// Turns remap points into the clip's speed ramp. Points must run forward in both time and source
// (a remap that plays backwards is a reverse, not a ramp); the first is the clip's start and the
// last its end. A rate outside [minSpeed, maxSpeed] is clamped and `clamped` says so.
RemapResult remapToSpeedKnots(const std::vector<RemapPoint> &points, double minSpeed, double maxSpeed,
                              bool *clamped = nullptr);

// The reverse: what remap points (timeline, source) a speed ramp makes, one per knot, for describe.
std::vector<RemapPoint> speedKnotsToRemap(const std::vector<SpeedKnot> &knots, double sourceSpan);

} // namespace drift::graph
