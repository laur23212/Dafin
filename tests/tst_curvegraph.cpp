// Plain C++ (no Qt): the graph-editor maths. Run anywhere: tst_curvegraph exits non-zero on failure.
#include "core/animation/CurveGraph.h"

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace drift::graph;

static int g_fail = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);                               \
            ++g_fail;                                                                              \
        }                                                                                          \
    } while (0)
#define NEAR(a, b, tol) CHECK(std::fabs((a) - (b)) <= (tol))

static void exactCurves()
{
    // Independently written, same operation order as SceneTitle.cpp's Ease::operator().
    for (int i = 0; i <= 1000; ++i) {
        const double u = i / 1000.0;
        const double s = u * u * (3.0 - 2.0 * u);
        const double v = 1.0 - u;
        const double c = 1.0 - v * v * v;
        CHECK(smoothstep(u) == s);
        CHECK(easeOutCubic(u) == c);
        // The two presets are those curves as cubics; the solver is exact to ~1e-15.
        NEAR(evalCubicEase(1.0 / 3.0, 0, 2.0 / 3.0, 1, u), s, 1e-13);
        NEAR(evalCubicEase(1.0 / 3.0, 1, 2.0 / 3.0, 1, u), c, 1e-13);
        NEAR(evalCubicEase(0, 0, 1, 1, u), u, 1e-13);
    }
    CHECK(smoothstep(0) == 0 && smoothstep(1) == 1 && easeOutCubic(0) == 0 && easeOutCubic(1) == 1);
    CHECK(smoothstep(-3) == 0 && smoothstep(7) == 1);
}

static void presetTable()
{
    const char *ids[] = {"smooth", "easeOut", "bounce", "overshoot", "linear"};
    CHECK(presets().size() == 5);
    for (int i = 0; i < 5; ++i) {
        CHECK(findPreset(ids[i]) && std::strcmp(findPreset(ids[i])->id, ids[i]) == 0);
        CHECK(findPreset(ids[i])->sentence[0] != 0);
    }
    CHECK(!findPreset("nope"));
    CHECK(!findPreset("bounce")->bezier && std::strcmp(findPreset("bounce")->engineFn, "bounceOut") == 0);
    CHECK(findPreset("overshoot")->y1 > 1.0); // really passes the end value
    double peak = 0;
    for (int i = 0; i <= 200; ++i) {
        const PresetInfo *o = findPreset("overshoot");
        peak = std::fmax(peak, evalCubicEase(o->x1, o->y1, o->x2, o->y2, i / 200.0));
    }
    CHECK(peak > 1.0);
}

static void segments()
{
    // Zero handles are a straight segment.
    Key a;
    a.t = 0;
    a.v = 10;
    Key b;
    b.t = 4;
    b.v = 30;
    for (double t : {0.0, 1.0, 2.5, 4.0}) {
        const Sample s = segmentAt(a, b, t);
        NEAR(s.value, 10 + 5 * t, 1e-12);
        NEAR(s.speed, 5.0, 1e-9);
    }
    // The engine's Ease (handles a third of the span, dy 0) is exactly smoothstep.
    a.outDx = 4.0 / 3.0;
    b.inDx = -4.0 / 3.0;
    a.corner = b.corner = false;
    for (int i = 0; i <= 100; ++i) {
        const double u = i / 100.0;
        NEAR(segmentAt(a, b, 4 * u).value, 10 + 20 * smoothstep(u), 1e-12);
    }
    // The speed graph is the derivative of the value graph.
    a.outDx = 1.1;
    a.outDy = 7;
    b.inDx = -0.9;
    b.inDy = -3;
    for (double t : {0.3, 1.0, 2.2, 3.7}) {
        const double h = 1e-6;
        const double num = (segmentAt(a, b, t + h).value - segmentAt(a, b, t - h).value) / (2 * h);
        NEAR(segmentAt(a, b, t).speed, num, 1e-5);
    }
    // A handle longer than the segment is held inside it, so the curve cannot fold back.
    a.outDx = 99;
    b.inDx = -99;
    double prev = -1e9;
    for (int i = 0; i <= 100; ++i) {
        const double v = segmentAt(a, b, 4.0 * i / 100).value;
        CHECK(v >= prev - 1e-9);
        prev = v;
    }
    // Hold.
    a = Key{};
    a.hold = true;
    a.v = 1;
    b = Key{};
    b.t = 2;
    b.v = 5;
    CHECK(segmentAt(a, b, 1.0).value == 1 && segmentAt(a, b, 1.0).speed == 0 && segmentAt(a, b, 2.0).value == 5);
}

static void sampling()
{
    std::vector<Key> keys(3);
    keys[0].t = 0;
    keys[0].v = 0;
    keys[1].t = 1;
    keys[1].v = 10;
    keys[2].t = 3;
    keys[2].v = 4;
    const auto s = sampleCurve(keys, 30);
    CHECK(s.size() == 31);
    CHECK(s.front().t == 0 && s.back().t == 3);
    NEAR(s.front().value, 0, 1e-12);
    NEAR(s.back().value, 4, 1e-12);
    NEAR(s[10].value, 10, 1e-9); // t = 1 is a key
    CHECK(sampleCurve({}, 10).empty());
    CHECK(sampleCurve({keys[0]}, 10).size() == 1);
}

static void snapping()
{
    NEAR(snapToStep(1.015, 0.1, 0.02), 1.0, 1e-12);
    NEAR(snapToStep(1.06, 0.1, 0.02), 1.06, 0);
    CHECK(snapToStep(3.3, 0, 1) == 3.3);
    NEAR(snapToNearest(2.04, {1.0, 2.0, 2.1}, 0.05), 2.0, 0);
    NEAR(snapToNearest(2.2, {1.0, 2.0}, 0.05), 2.2, 0);
}

static void handles()
{
    std::vector<Key> k(3);
    k[0].t = 0;
    k[1].t = 2;
    k[2].t = 5;
    k[1].v = 1;
    dragHandle(k, 1, true, 1.0, 2.0); // outgoing slope 2
    NEAR(k[1].outDx, 1.0, 0);
    NEAR(k[1].outDy, 2.0, 0);
    NEAR(k[1].inDy / k[1].inDx, 2.0, 1e-12); // other side turned to the same slope
    CHECK(k[1].inDx < 0);
    dragHandle(k, 1, true, 99.0, 0.0); // stays inside the next key
    NEAR(k[1].outDx, 3.0, 0);
    dragHandle(k, 1, false, 5.0, 0.0); // incoming must point backwards
    NEAR(k[1].inDx, 0.0, 0);
    k[1].corner = true;
    k[1].outDx = 1;
    k[1].outDy = 1;
    dragHandle(k, 1, false, -1.0, 4.0);
    NEAR(k[1].outDy, 1.0, 0); // a corner keeps its other handle
    dragHandle(k, 99, true, 1, 1);
}

static void multiMove()
{
    std::vector<Key> k(5);
    for (int i = 0; i < 5; ++i) {
        k[i].t = i;
        k[i].v = i * 10;
        k[i].outDx = 0.3;
    }
    double d = moveKeys(k, {1, 2}, 0.5, 5);
    NEAR(d, 0.5, 0);
    NEAR(k[1].t, 1.5, 1e-12);
    NEAR(k[2].t, 2.5, 1e-12);
    NEAR(k[1].v, 15, 1e-12);
    NEAR(k[1].outDx, 0.3, 0); // handles ride along
    d = moveKeys(k, {1, 2}, 10.0, 0); // stops short of key 3
    CHECK(d < 0.5 + 1e-6 && k[2].t < k[3].t);
    d = moveKeys(k, {1, 2}, -10.0, 0); // and of key 0
    CHECK(k[1].t > k[0].t);
    CHECK(moveKeys(k, {}, 1, 1) == 0);
    for (int i = 1; i < 5; ++i)
        CHECK(k[i].t > k[i - 1].t);
}

static void remap()
{
    bool clamped = false;
    RemapResult r = remapToSpeedKnots({{0, 0}, {4, 2}}, 0.1, 8, &clamped);
    CHECK(r.ok && !clamped && r.knots.size() == 2);
    NEAR(r.knots[0].speed, 0.5, 1e-12);
    NEAR(r.knots[1].speed, 0.5, 1e-12);
    NEAR(r.timelineDuration, 4.0, 1e-9);
    NEAR(r.knots[1].pos, 1.0, 0);

    // Normal, then slow-mo, then normal again: 1 s, 1 s of source over 4 s, 1 s.
    r = remapToSpeedKnots({{0, 0}, {1, 1}, {5, 2}, {6, 3}}, 0.1, 8, &clamped);
    CHECK(r.ok);
    NEAR(r.knots[0].pos, 0, 0);
    NEAR(r.knots[3].pos, 1, 0);
    NEAR(r.knots[1].pos, 1.0 / 3.0, 1e-12);
    CHECK(r.knots[1].speed > 0.25 && r.knots[1].speed < 1.0);
    const auto back = speedKnotsToRemap(r.knots, 3.0);
    CHECK(back.size() == 4 && back[0].timeline == 0);
    NEAR(back[3].timeline, r.timelineDuration, 1e-12);
    NEAR(back[3].source, 3.0, 1e-12);

    // Too fast / too slow are clamped and reported.
    r = remapToSpeedKnots({{0, 0}, {1, 20}}, 0.1, 8, &clamped);
    CHECK(r.ok && clamped && r.knots[0].speed == 8);
    r = remapToSpeedKnots({{0, 0}, {100, 1}}, 0.1, 8, &clamped);
    CHECK(r.ok && clamped && r.knots[0].speed == 0.1);

    // Rejected.
    CHECK(!remapToSpeedKnots({{0, 0}}, 0.1, 8).ok);
    CHECK(!remapToSpeedKnots({{0, 0}, {0, 1}}, 0.1, 8).ok);
    CHECK(!remapToSpeedKnots({{0, 1}, {1, 0}}, 0.1, 8).ok);
    CHECK(remapToSpeedKnots({{0, 0}, {0, 1}}, 0.1, 8).error.size() > 0);
}

int main()
{
    exactCurves();
    presetTable();
    segments();
    sampling();
    snapping();
    handles();
    multiMove();
    remap();
    std::printf(g_fail ? "tst_curvegraph: %d FAILED\n" : "tst_curvegraph: all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
