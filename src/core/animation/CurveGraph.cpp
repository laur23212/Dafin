#include "core/animation/CurveGraph.h"

#include <algorithm>
#include <cmath>

namespace drift::graph {

double smoothstep(double u)
{
    u = std::clamp(u, 0.0, 1.0);
    return u * u * (3.0 - 2.0 * u);
}

double easeOutCubic(double u)
{
    u = std::clamp(u, 0.0, 1.0);
    const double v = 1.0 - u;
    return 1.0 - v * v * v;
}

const std::vector<PresetInfo> &presets()
{
    // Smooth and Ease Out are the cubics whose x runs linearly (x1 = 1/3, x2 = 2/3), which makes
    // y(x) the Bernstein form of u^2(3-2u) and 1-(1-u)^3 exactly (see tst_curvegraph).
    static const std::vector<PresetInfo> list = {
        {Preset::Smooth, "smooth", "Smooth", "Starts and ends gently, fastest in the middle.", true,
         1.0 / 3.0, 0.0, 2.0 / 3.0, 1.0, ""},
        {Preset::EaseOut, "easeOut", "Ease Out", "Starts fast and settles gently into the end.", true,
         1.0 / 3.0, 1.0, 2.0 / 3.0, 1.0, ""},
        {Preset::Bounce, "bounce", "Bounce", "Lands on the end value and bounces a few times.", false, 0, 0, 1, 1,
         "bounceOut"},
        {Preset::Overshoot, "overshoot", "Overshoot", "Swings a little past the end value, then comes back.", true,
         0.34, 1.56, 0.64, 1.0, ""},
        {Preset::Linear, "linear", "Linear", "Moves at the same speed the whole way.", true, 0.0, 0.0, 1.0, 1.0, ""},
    };
    return list;
}

const PresetInfo *findPreset(const std::string &id)
{
    for (const PresetInfo &info : presets()) {
        if (id == info.id)
            return &info;
    }
    return nullptr;
}

namespace {

double bez(double p0, double p1, double p2, double p3, double u)
{
    const double v = 1.0 - u;
    return v * v * v * p0 + 3.0 * v * v * u * p1 + 3.0 * v * u * u * p2 + u * u * u * p3;
}

double dbez(double p0, double p1, double p2, double p3, double u)
{
    const double v = 1.0 - u;
    return 3.0 * v * v * (p1 - p0) + 6.0 * v * u * (p2 - p1) + 3.0 * u * u * (p3 - p2);
}

// Bisection on a monotone x(u); 64 halvings land on the double, and it cannot wander.
double solveU(double p0, double p1, double p2, double p3, double x)
{
    double lo = 0.0;
    double hi = 1.0;
    for (int i = 0; i < 64; ++i) {
        const double mid = 0.5 * (lo + hi);
        if (bez(p0, p1, p2, p3, mid) < x)
            lo = mid;
        else
            hi = mid;
    }
    return 0.5 * (lo + hi);
}

struct Control
{
    double x1, y1, x2, y2;
};

// The inner control points of the segment a..b. A handle with no length at all is a handle a third
// of the way along the chord, which is what a straight segment is.
Control controls(const Key &a, const Key &b)
{
    const double span = b.t - a.t;
    double ox = a.outDx;
    double oy = a.outDy;
    double ix = b.inDx;
    double iy = b.inDy;
    if (ox == 0.0 && oy == 0.0) {
        ox = span / 3.0;
        oy = (b.v - a.v) / 3.0;
    }
    if (ix == 0.0 && iy == 0.0) {
        ix = -span / 3.0;
        iy = -(b.v - a.v) / 3.0;
    }
    // x must stay monotone or the curve folds back on itself.
    ox = std::clamp(ox, 0.0, span);
    ix = std::clamp(ix, -span, 0.0);
    return {a.t + ox, a.v + oy, b.t + ix, b.v + iy};
}

} // namespace

double evalCubicEase(double x1, double y1, double x2, double y2, double x)
{
    if (x <= 0.0)
        return 0.0;
    if (x >= 1.0)
        return 1.0;
    const double u = solveU(0.0, x1, x2, 1.0, x);
    return bez(0.0, y1, y2, 1.0, u);
}

Sample segmentAt(const Key &a, const Key &b, double t)
{
    Sample s;
    s.t = t;
    if (a.hold) {
        s.value = t >= b.t ? b.v : a.v;
        s.speed = 0.0;
        return s;
    }
    const double span = b.t - a.t;
    if (!(span > 0.0)) {
        s.value = b.v;
        return s;
    }
    const Control c = controls(a, b);
    const double u = solveU(a.t, c.x1, c.x2, b.t, std::clamp(t, a.t, b.t));
    s.value = bez(a.v, c.y1, c.y2, b.v, u);
    const double dx = dbez(a.t, c.x1, c.x2, b.t, u);
    s.speed = dx > 1e-300 ? dbez(a.v, c.y1, c.y2, b.v, u) / dx : 0.0;
    return s;
}

std::vector<Sample> sampleCurve(const std::vector<Key> &keys, int n)
{
    std::vector<Sample> out;
    if (keys.empty() || n < 1)
        return out;
    if (keys.size() == 1) {
        out.push_back({keys[0].t, keys[0].v, 0.0});
        return out;
    }
    const double t0 = keys.front().t;
    const double t1 = keys.back().t;
    size_t seg = 0;
    for (int i = 0; i <= n; ++i) {
        const double t = i == n ? t1 : t0 + (t1 - t0) * double(i) / double(n);
        while (seg + 2 < keys.size() && t > keys[seg + 1].t)
            ++seg;
        out.push_back(segmentAt(keys[seg], keys[seg + 1], t));
    }
    return out;
}

double snapToStep(double t, double step, double tolerance)
{
    if (!(step > 0.0))
        return t;
    const double m = std::round(t / step) * step;
    return std::fabs(t - m) <= tolerance ? m : t;
}

double snapToNearest(double t, const std::vector<double> &targets, double tolerance)
{
    double best = t;
    double bestDist = tolerance;
    for (double target : targets) {
        const double d = std::fabs(t - target);
        if (d <= bestDist) {
            best = target;
            bestDist = d;
        }
    }
    return best;
}

void dragHandle(std::vector<Key> &keys, size_t i, bool outgoing, double dx, double dy)
{
    if (i >= keys.size())
        return;
    Key &k = keys[i];
    if (outgoing) {
        const double room = i + 1 < keys.size() ? keys[i + 1].t - k.t : dx;
        dx = std::clamp(dx, 0.0, std::max(0.0, room));
        k.outDx = dx;
        k.outDy = dy;
    } else {
        const double room = i > 0 ? k.t - keys[i - 1].t : -dx;
        dx = std::clamp(dx, -std::max(0.0, room), 0.0);
        k.inDx = dx;
        k.inDy = dy;
    }
    if (k.corner || dx == 0.0)
        return;
    // Keep the other handle's length along time and turn it to the same slope.
    const double slope = dy / dx;
    if (outgoing) {
        const double len = k.inDx != 0.0 ? k.inDx : -dx;
        k.inDx = len;
        k.inDy = slope * len;
    } else {
        const double len = k.outDx != 0.0 ? k.outDx : -dx;
        k.outDx = len;
        k.outDy = slope * len;
    }
}

double moveKeys(std::vector<Key> &keys, const std::vector<size_t> &selected, double dt, double dv)
{
    if (selected.empty())
        return 0.0;
    std::vector<bool> sel(keys.size(), false);
    for (size_t i : selected) {
        if (i < keys.size())
            sel[i] = true;
    }
    constexpr double kGap = 1e-9;
    double lo = -1e300;
    double hi = 1e300;
    for (size_t i = 0; i < keys.size(); ++i) {
        if (!sel[i])
            continue;
        if (i > 0 && !sel[i - 1])
            lo = std::max(lo, keys[i - 1].t - keys[i].t + kGap);
        if (i + 1 < keys.size() && !sel[i + 1])
            hi = std::min(hi, keys[i + 1].t - keys[i].t - kGap);
    }
    dt = std::clamp(dt, lo, std::max(lo, hi));
    for (size_t i = 0; i < keys.size(); ++i) {
        if (!sel[i])
            continue;
        keys[i].t += dt;
        keys[i].v += dv;
    }
    return dt;
}

// ---- Time remap -----------------------------------------------------------------------------

namespace {

// Seconds a source interval `ds` takes when the rate runs linearly from v1 to v2 across it.
double intervalTime(double ds, double v1, double v2)
{
    if (std::fabs(v2 - v1) < 1e-12 * std::max(v1, v2))
        return ds / v1;
    return ds * std::log(v2 / v1) / (v2 - v1);
}

} // namespace

RemapResult remapToSpeedKnots(const std::vector<RemapPoint> &points, double minSpeed, double maxSpeed, bool *clamped)
{
    RemapResult r;
    if (clamped)
        *clamped = false;
    if (points.size() < 2) {
        r.error = "a time remap needs at least two points";
        return r;
    }
    for (size_t i = 1; i < points.size(); ++i) {
        if (!(points[i].timeline > points[i - 1].timeline)) {
            r.error = "remap points must run forward in timeline time";
            return r;
        }
        if (!(points[i].source > points[i - 1].source)) {
            r.error = "remap points must run forward in source time (a backwards remap is a reverse, not a ramp)";
            return r;
        }
    }
    const double s0 = points.front().source;
    const double span = points.back().source - s0;
    std::vector<double> rate(points.size() - 1);
    for (size_t i = 0; i + 1 < points.size(); ++i)
        rate[i] = (points[i + 1].source - points[i].source) / (points[i + 1].timeline - points[i].timeline);
    auto clampRate = [&](double v) {
        const double c = std::clamp(v, minSpeed, maxSpeed);
        if (c != v && clamped)
            *clamped = true;
        return c;
    };
    r.knots.resize(points.size());
    for (size_t i = 0; i < points.size(); ++i) {
        double v;
        if (i == 0) {
            v = rate.front();
        } else if (i + 1 == points.size()) {
            v = rate.back();
        } else {
            // The average rate over both neighbouring segments.
            v = (points[i + 1].source - points[i - 1].source) / (points[i + 1].timeline - points[i - 1].timeline);
        }
        r.knots[i] = {(points[i].source - s0) / span, clampRate(v)};
    }
    double total = 0.0;
    for (size_t i = 0; i + 1 < r.knots.size(); ++i)
        total += intervalTime((r.knots[i + 1].pos - r.knots[i].pos) * span, r.knots[i].speed, r.knots[i + 1].speed);
    r.timelineDuration = total;
    r.ok = true;
    return r;
}

std::vector<RemapPoint> speedKnotsToRemap(const std::vector<SpeedKnot> &knots, double sourceSpan)
{
    std::vector<RemapPoint> out;
    double t = 0.0;
    for (size_t i = 0; i < knots.size(); ++i) {
        if (i > 0)
            t += intervalTime((knots[i].pos - knots[i - 1].pos) * sourceSpan, knots[i - 1].speed, knots[i].speed);
        out.push_back({t, knots[i].pos * sourceSpan});
    }
    return out;
}

} // namespace drift::graph
