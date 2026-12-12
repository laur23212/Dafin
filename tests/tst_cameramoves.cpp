// Dafin: the Pilot's camera moves (CameraMoves.h). Plain C++ with no Qt, so it also runs where Qt
// is not installed. Every move is planned from a few start poses and checked against what the shot
// is: an orbit keeps its radius, a dolly zoom keeps the subject's size, an FPV turn banks into the
// turn, the keys reproduce every frame, and so on.
#include "engine/render3d/scene/CameraMoves.h"
#include "engine/render3d/scene/PilotFlight.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

using namespace drift;
using pilot::CameraPose;
using pilot::MoveInput;
using pilot::MoveKind;
using pilot::MovePlan;
using pilot::MoveSettings;
using pilot::Vec3;

static int failures = 0;
static int checks = 0;
#define CHECK(c)                                                                                  \
    do {                                                                                          \
        ++checks;                                                                                 \
        if (!(c)) {                                                                               \
            std::printf("FAIL line %d: %s\n", __LINE__, #c);                                      \
            ++failures;                                                                           \
        }                                                                                         \
    } while (0)
#define NEAR(a, b, eps) CHECK(std::abs(double(a) - double(b)) <= (eps))

static const double W = 1920.0;
static const double H = 1080.0;

static Vec3 sub(const Vec3 &a, const Vec3 &b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

static Vec3 add(const Vec3 &a, const Vec3 &b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

static Vec3 mul(const Vec3 &a, double s)
{
    return {a.x * s, a.y * s, a.z * s};
}

static double dot(const Vec3 &a, const Vec3 &b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static double len(const Vec3 &v)
{
    return std::sqrt(dot(v, v));
}

static double levelLen(const Vec3 &v)
{
    return std::sqrt(v.x * v.x + v.z * v.z);
}

static CameraPose restCamera()
{
    CameraPose cam;
    cam.zoom = H * 0.5 / 0.24;
    cam.eye = {W * 0.5, H * 0.5, -cam.zoom};
    return cam;
}

// A camera looking at a subject from up and to the side, turned and tilted: nothing lines up with an
// axis, so a sign mistake shows.
static CameraPose aimedCamera(const Vec3 &subject)
{
    CameraPose cam = restCamera();
    cam.eye = {subject.x - 900.0, subject.y - 700.0, subject.z - 1600.0};
    pilot::headingOf(sub(subject, cam.eye), &cam.yaw, &cam.pitch);
    cam.yaw += 360.0; // a camera that has already turned once: the moves must stay continuous with it
    return cam;
}

static MoveInput inputFor(const CameraPose &start, const Vec3 &subject)
{
    MoveInput in;
    in.start = start;
    in.subject = [subject](double) { return subject; };
    in.frameHeight = H;
    return in;
}

// Every sample's look points at where the subject is at that time.
static void looksAt(const MovePlan &plan, const MoveInput &in, double eps)
{
    for (const pilot::Sample &s : plan.samples) {
        const Vec3 S = in.subject(double(s.timeUs) / 1e6);
        const Vec3 d = sub(S, s.pose.eye);
        const double l = len(d);
        if (l < 1e-6)
            continue;
        const Vec3 look = pilot::lookDirection(s.pose.yaw, s.pose.pitch);
        if (std::abs(s.pose.pitch) >= pilot::kMaxPitch - 1e-9)
            continue; // clamped straight up or down
        NEAR(dot(look, mul(d, 1.0 / l)), 1.0, eps);
    }
}

// What every plan must be: finite, timed from 0 to the length, smooth in yaw, and its keys
// reproducing every sample within the tolerances.
static void wellFormed(const MovePlan &plan, double seconds, double tolPx, double tolDeg, bool smoothYaw = true)
{
    CHECK(plan.error.empty());
    CHECK(plan.samples.size() >= 3);
    CHECK(plan.keys.size() >= 2);
    CHECK(plan.keys.size() <= std::max<size_t>(240, size_t(std::ceil(20.0 * seconds))));
    if (plan.samples.size() < 3 || plan.keys.size() < 2)
        return;
    CHECK(plan.samples.front().timeUs == 0);
    NEAR(double(plan.samples.back().timeUs) / 1e6, seconds, 1e-6);
    CHECK(plan.keys.front().timeUs == plan.samples.front().timeUs);
    CHECK(plan.keys.back().timeUs == plan.samples.back().timeUs);
    for (size_t i = 0; i < plan.samples.size(); ++i) {
        const CameraPose &p = plan.samples[i].pose;
        CHECK(std::isfinite(p.eye.x) && std::isfinite(p.eye.y) && std::isfinite(p.eye.z));
        CHECK(std::isfinite(p.yaw) && std::isfinite(p.pitch) && std::isfinite(p.roll) && std::isfinite(p.zoom));
        CHECK(std::abs(p.pitch) <= pilot::kMaxPitch + 1e-9);
        CHECK(p.zoom >= 1.0);
        if (i > 0) {
            CHECK(plan.samples[i].timeUs > plan.samples[i - 1].timeUs);
            if (smoothYaw)
                CHECK(std::abs(p.yaw - plan.samples[i - 1].pose.yaw) < 90.0); // never the long way round
        }
    }
    // The keys, played back linearly, land within the tolerance of every frame.
    size_t k = 0;
    double worstPx = 0.0;
    double worstDeg = 0.0;
    for (const pilot::Sample &s : plan.samples) {
        while (k + 2 < plan.keys.size() && plan.keys[k + 1].timeUs < s.timeUs)
            ++k;
        const pilot::Sample &a = plan.keys[k];
        const pilot::Sample &b = plan.keys[std::min(k + 1, plan.keys.size() - 1)];
        const CameraPose p = pilot::interpolatePose(a, b, s.timeUs);
        worstPx = std::max({worstPx, len(sub(p.eye, s.pose.eye)), std::abs(p.zoom - s.pose.zoom)});
        worstDeg = std::max({worstDeg, std::abs(p.yaw - s.pose.yaw), std::abs(p.pitch - s.pose.pitch),
                             std::abs(p.roll - s.pose.roll)});
    }
    CHECK(worstPx <= tolPx + 1e-9);
    CHECK(worstDeg <= tolDeg + 1e-9);
}

static int smp_sign(double v)
{
    return v > 0.0 ? 1 : v < 0.0 ? -1 : 0;
}

static MovePlan plan(MoveKind kind, const MoveSettings &s, const MoveInput &in)
{
    return pilot::planMove(kind, s, in);
}

static void catalogue()
{
    const auto &all = pilot::moveCatalogue();
    CHECK(all.size() == 21);
    std::set<std::string> ids;
    std::set<int> kinds;
    for (const pilot::MoveInfo &info : all) {
        CHECK(ids.insert(info.id).second);
        CHECK(kinds.insert(int(info.kind)).second);
        CHECK(pilot::moveInfo(info.id) == &info);
        CHECK(pilot::moveInfo(info.kind) == &info);
        CHECK(std::strlen(info.name) > 0 && std::strlen(info.blurb) > 0);
        const std::string group = info.group;
        CHECK(group == "drone" || group == "fpv" || group == "handheld" || group == "draw");
        CHECK(!info.params.empty() && std::string(info.params.front().key) == "seconds");
        const MoveSettings d = pilot::defaultMoveSettings(info.kind);
        CHECK(d.ease == info.ease);
        std::set<std::string> keys;
        for (const pilot::MoveParam &p : info.params) {
            CHECK(keys.insert(p.key).second);
            CHECK(p.min <= p.value && p.value <= p.max);
            CHECK(p.step > 0.0);
            const std::string key = p.key;
            const double got = key == "seconds" ? d.seconds
                               : key == "angle" ? d.angle
                               : key == "travel" ? d.travel
                               : key == "rise" ? d.rise
                               : key == "tilt" ? d.tilt
                               : key == "side" ? d.side
                               : key == "amount" ? d.amount
                               : key == "metres" ? d.metres
                                                 : 1e300;
            NEAR(got, p.value, 0.0);
            if (key == "side")
                CHECK(p.sideMinus && p.sidePlus);
        }
    }
    CHECK(pilot::moveInfo("nope") == nullptr);
    for (pilot::MoveEase e : {pilot::MoveEase::Smooth, pilot::MoveEase::Linear, pilot::MoveEase::EaseIn,
                              pilot::MoveEase::EaseOut}) {
        CHECK(pilot::moveEaseFromName(pilot::moveEaseName(e), pilot::MoveEase::Linear) == e);
        NEAR(pilot::moveEase(e, 0.0), 0.0, 1e-12);
        NEAR(pilot::moveEase(e, 1.0), 1.0, 1e-12);
        double last = 0.0;
        for (int i = 1; i <= 100; ++i) {
            const double v = pilot::moveEase(e, i / 100.0);
            CHECK(v >= last - 1e-12);
            last = v;
        }
        NEAR(pilot::moveEase(e, -3.0), 0.0, 1e-12);
        NEAR(pilot::moveEase(e, 7.0), 1.0, 1e-12);
    }
    CHECK(pilot::moveEaseFromName("bogus", pilot::MoveEase::EaseOut) == pilot::MoveEase::EaseOut);
}

// Every move at its defaults, from two cameras: well formed, starting where the camera is.
static void everyMove()
{
    const Vec3 subject{W * 0.5 + 300.0, H * 0.5 + 100.0, 400.0};
    for (const CameraPose &start : {restCamera(), aimedCamera(subject)}) {
        for (const pilot::MoveInfo &info : pilot::moveCatalogue()) {
            MoveSettings s = pilot::defaultMoveSettings(info.kind);
            MoveInput in = inputFor(start, subject);
            const Vec3 second{subject.x - 2500.0, subject.y, subject.z + 1800.0};
            in.second = [second](double) { return second; };
            in.path = {{{start.eye.x + 400.0, start.eye.y - 100.0, start.eye.z + 1500.0}},
                       {{start.eye.x - 300.0, start.eye.y - 400.0, start.eye.z + 2800.0}}};
            const MovePlan p = plan(info.kind, s, in);
            const bool fine = info.kind == MoveKind::NinjaWalk;
            wellFormed(p, s.seconds, fine ? 0.15 : 1.0, fine ? 0.03 : 0.25);
            if (p.samples.empty())
                continue;
            // Where the camera is now is where the move starts (the top-down shot climbs over the
            // subject first).
            if (info.kind != MoveKind::TopDownRise)
                NEAR(len(sub(p.samples.front().pose.eye, start.eye)), 0.0, 1e-6);
            // Its heading is continuous with the camera's: never a turn the long way round.
            CHECK(std::abs(p.samples.front().pose.yaw - start.yaw) <= 180.0 + 1e-9);
            // Moves that aim do aim.
            if (p.aimsAtSubject)
                looksAt(p, in, 1e-9);
            CHECK(p.usesLens == (info.kind == MoveKind::DollyZoom));
            CHECK(p.usesRoll == (info.kind == MoveKind::FpvRoute || info.kind == MoveKind::NinjaWalk
                                 || info.kind == MoveKind::DrawnPath)); // a drawn path looks along by default
            // A lens is never touched except by the dolly zoom.
            if (!p.usesLens) {
                for (const pilot::Sample &smp : p.samples)
                    NEAR(smp.pose.zoom, start.zoom, 0.0);
            }
            // Only the bank and the walk roll.
            if (!p.usesRoll) {
                for (const pilot::Sample &smp : p.samples)
                    NEAR(smp.pose.roll, start.roll, 0.0);
            }
            // Every ease and a short and a long length stay well formed.
            for (pilot::MoveEase e : {pilot::MoveEase::Linear, pilot::MoveEase::EaseIn, pilot::MoveEase::EaseOut}) {
                for (double seconds : {0.4, 20.0}) {
                    MoveSettings t = s;
                    t.ease = e;
                    t.seconds = seconds;
                    t.side = -s.side;
                    const MovePlan q = plan(info.kind, t, in);
                    wellFormed(q, seconds, fine ? 0.15 : 1.0, fine ? 0.03 : 0.25, info.kind != MoveKind::WhipPan);
                }
            }
        }
    }
}

static void orbits()
{
    const Vec3 S{1200.0, 300.0, 900.0};
    const CameraPose start = aimedCamera(S);
    const double r0 = levelLen(sub(start.eye, S));
    const double h0 = start.eye.y - S.y;
    for (double side : {1.0, -1.0}) {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::Orbit);
        s.angle = 270.0;
        s.side = side;
        const MoveInput in = inputFor(start, S);
        const MovePlan p = plan(MoveKind::Orbit, s, in);
        for (const pilot::Sample &smp : p.samples) {
            NEAR(levelLen(sub(smp.pose.eye, S)), r0, 1e-6);
            NEAR(smp.pose.eye.y - S.y, h0, 1e-6);
        }
        // Turned the angle asked: the yaw has moved round by it too.
        NEAR(std::abs(p.samples.back().pose.yaw - p.samples.front().pose.yaw), 270.0, 1e-6);
        // "Right" moves the camera toward its own right at first, and the turn is that way.
        const Vec3 step = sub(p.samples[3].pose.eye, p.samples[0].pose.eye);
        CHECK(dot(step, pilot::levelRight(start.yaw)) * side > 0.0);
        CHECK((p.samples.back().pose.yaw - p.samples.front().pose.yaw) * side < 0.0);
        // A full circle ends where it began.
        MoveSettings full = s;
        full.angle = 360.0;
        const MovePlan c = plan(MoveKind::Orbit, full, in);
        NEAR(len(sub(c.samples.back().pose.eye, start.eye)), 0.0, 1e-6);
    }
    // A moving subject is circled as it moves.
    {
        const Vec3 v{120.0, 0.0, -60.0}; // px a second
        MoveInput in = inputFor(start, S);
        in.subject = [S, v](double t) { return add(S, mul(v, t)); };
        const MovePlan p = plan(MoveKind::Orbit, pilot::defaultMoveSettings(MoveKind::Orbit), in);
        for (const pilot::Sample &smp : p.samples) {
            const Vec3 St = in.subject(double(smp.timeUs) / 1e6);
            NEAR(levelLen(sub(smp.pose.eye, St)), r0, 1e-4); // times are whole microseconds
        }
        looksAt(p, in, 1e-9);
    }
    // A camera straight over its subject still orbits: half its distance out along its heading.
    {
        CameraPose over = restCamera();
        over.eye = {S.x, S.y - 1500.0, S.z};
        over.pitch = -89.0;
        const MovePlan p = plan(MoveKind::Orbit, pilot::defaultMoveSettings(MoveKind::Orbit), inputFor(over, S));
        wellFormed(p, 8.0, 1.0, 0.25);
        NEAR(levelLen(sub(p.samples[p.samples.size() / 2].pose.eye, S)), 750.0, 1e-6);
    }
    // Spiral: the same circle, climbing by rise x distance.
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::Spiral);
        const MovePlan p = plan(MoveKind::Spiral, s, inputFor(start, S));
        const double D = len(sub(start.eye, S));
        NEAR(p.distance, D, 1e-9);
        NEAR(p.samples.back().pose.eye.y, start.eye.y - s.rise * D, 1e-6);
        for (const pilot::Sample &smp : p.samples)
            NEAR(levelLen(sub(smp.pose.eye, S)), r0, 1e-6);
    }
    // Arc: a short turn that closes in.
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::Arc);
        const MovePlan p = plan(MoveKind::Arc, s, inputFor(start, S));
        NEAR(levelLen(sub(p.samples.back().pose.eye, S)), r0 * (1.0 - s.travel), 1e-6);
        NEAR(std::abs(p.samples.back().pose.yaw - p.samples.front().pose.yaw), s.angle, 1e-6);
    }
    // Hand-off: needs a second subject; with one it starts on the first and ends on the second.
    {
        MoveInput in = inputFor(start, S);
        const MovePlan none = plan(MoveKind::OrbitHandoff, pilot::defaultMoveSettings(MoveKind::OrbitHandoff), in);
        CHECK(!none.error.empty());
        CHECK(none.samples.empty());
        const Vec3 B{S.x + 3000.0, S.y + 200.0, S.z - 1000.0};
        in.second = [B](double) { return B; };
        const MovePlan p = plan(MoveKind::OrbitHandoff, pilot::defaultMoveSettings(MoveKind::OrbitHandoff), in);
        wellFormed(p, 12.0, 1.0, 0.25);
        const auto lookingAt = [](const CameraPose &pose, const Vec3 &target) {
            const Vec3 d = sub(target, pose.eye);
            return dot(pilot::lookDirection(pose.yaw, pose.pitch), mul(d, 1.0 / len(d)));
        };
        NEAR(lookingAt(p.samples.front().pose, S), 1.0, 1e-9);
        NEAR(lookingAt(p.samples.back().pose, B), 1.0, 1e-9);
        NEAR(levelLen(sub(p.samples.back().pose.eye, B)), r0, 1e-6);
        NEAR(p.samples.back().pose.eye.y - B.y, h0, 1e-6);
    }
}

static void straightMoves()
{
    const Vec3 S{1000.0, 500.0, 600.0};
    const CameraPose start = aimedCamera(S);
    const double D = len(sub(start.eye, S));
    const MoveInput in = inputFor(start, S);
    const Vec3 up{0.0, -1.0, 0.0};

    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::PushIn);
        const MovePlan p = plan(MoveKind::PushIn, s, in);
        NEAR(len(sub(p.samples.back().pose.eye, S)), D * (1.0 - s.travel), 1e-6);
        s.travel = 5.0; // never through the subject
        NEAR(len(sub(plan(MoveKind::PushIn, s, in).samples.back().pose.eye, S)), D * 0.05, 1e-6);
    }
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::PullOut);
        const MovePlan p = plan(MoveKind::PullOut, s, in);
        NEAR(len(sub(p.samples.back().pose.eye, S)), D * (1.0 + s.travel), 1e-6);
    }
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::Parallax);
        const MovePlan p = plan(MoveKind::Parallax, s, in);
        const Vec3 moved = sub(p.samples.back().pose.eye, start.eye);
        NEAR(len(moved), s.travel * D, 1e-6);
        NEAR(moved.y, 0.0, 1e-9);
        // Square to the line to the subject, and to the camera's right for "right".
        NEAR(dot(moved, sub(S, start.eye)), 0.0, 1e-6);
        CHECK(dot(moved, pilot::levelRight(start.yaw)) > 0.0);
    }
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::Dronie);
        const MovePlan p = plan(MoveKind::Dronie, s, in);
        const Vec3 moved = sub(p.samples.back().pose.eye, start.eye);
        NEAR(moved.y, -s.rise * D, 1e-6);
        NEAR(levelLen(moved), s.travel * D, 1e-6);
        CHECK(levelLen(sub(p.samples.back().pose.eye, S)) > levelLen(sub(start.eye, S)));
    }
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::ReverseReveal);
        const MovePlan p = plan(MoveKind::ReverseReveal, s, in);
        const Vec3 expect = add(add(start.eye, mul(pilot::levelForward(start.yaw), -s.travel * D)), mul(up, s.rise * D));
        NEAR(len(sub(p.samples.back().pose.eye, expect)), 0.0, 1e-6);
        for (const pilot::Sample &smp : p.samples) {
            NEAR(smp.pose.yaw, start.yaw, 1e-9);
            NEAR(smp.pose.pitch, start.pitch, 1e-9);
        }
    }
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::ForwardTiltUp);
        const MovePlan p = plan(MoveKind::ForwardTiltUp, s, in);
        NEAR(p.samples.front().pose.pitch, s.tilt, 1e-9);
        NEAR(p.samples.back().pose.pitch, 0.0, 1e-9);
        for (size_t i = 1; i < p.samples.size(); ++i)
            CHECK(p.samples[i].pose.pitch >= p.samples[i - 1].pose.pitch - 1e-12);
        NEAR(len(sub(p.samples.back().pose.eye, start.eye)), s.travel * D, 1e-6);
    }
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::PanReveal);
        s.side = -1.0;
        const MovePlan p = plan(MoveKind::PanReveal, s, in);
        NEAR(p.samples.back().pose.yaw, start.yaw - s.angle, 1e-9);
    }
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::Boom);
        for (double side : {1.0, -1.0}) {
            s.side = side;
            const MovePlan p = plan(MoveKind::Boom, s, in);
            const Vec3 moved = sub(p.samples.back().pose.eye, start.eye);
            NEAR(moved.x, 0.0, 1e-9);
            NEAR(moved.z, 0.0, 1e-9);
            NEAR(moved.y, -side * s.rise * D, 1e-6);
        }
    }
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::TopDownRise);
        const MovePlan p = plan(MoveKind::TopDownRise, s, in);
        for (const pilot::Sample &smp : p.samples) {
            NEAR(smp.pose.pitch, -pilot::kMaxPitch, 1e-12);
            NEAR(smp.pose.eye.x, S.x, 1e-9);
            NEAR(smp.pose.eye.z, S.z, 1e-9);
            CHECK(smp.pose.eye.y < S.y);
        }
        const double above0 = S.y - p.samples.front().pose.eye.y;
        CHECK(above0 >= 0.6 * D - 1e-6);
        NEAR(S.y - p.samples.back().pose.eye.y, above0 + s.rise * D, 1e-6);
        NEAR(p.samples.back().pose.yaw - p.samples.front().pose.yaw, s.angle, 1e-9);
    }
    // Track: a moving subject keeps its offset; a still one gets the slide alongside.
    {
        MoveInput moving = inputFor(start, S);
        const Vec3 v{200.0, -30.0, 90.0};
        moving.subject = [S, v](double t) { return add(S, mul(v, t)); };
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::Track);
        const MovePlan p = plan(MoveKind::Track, s, moving);
        const Vec3 offset = sub(start.eye, S);
        for (const pilot::Sample &smp : p.samples)
            NEAR(len(sub(sub(smp.pose.eye, moving.subject(double(smp.timeUs) / 1e6)), offset)), 0.0, 1e-4);
        looksAt(p, moving, 1e-9);
        s.travel = 0.5;
        const MovePlan q = plan(MoveKind::Track, s, in);
        NEAR(len(sub(q.samples.back().pose.eye, start.eye)), 0.5 * D, 1e-6);
    }
}

static void dollyZoom()
{
    const Vec3 S{900.0, 540.0, 300.0};
    const CameraPose start = aimedCamera(S);
    const double D = len(sub(start.eye, S));
    const MoveInput in = inputFor(start, S);
    for (double side : {1.0, -1.0}) {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::DollyZoom);
        s.side = side;
        const MovePlan p = plan(MoveKind::DollyZoom, s, in);
        // The lens over the distance never changes: the subject keeps its size in the frame.
        for (const pilot::Sample &smp : p.samples)
            NEAR(smp.pose.zoom / len(sub(smp.pose.eye, S)), start.zoom / D, 1e-12);
        NEAR(len(sub(p.samples.back().pose.eye, S)), D * (1.0 - side * s.travel), 1e-6);
        // In: closer, wider. Out: farther, longer lens.
        CHECK((p.samples.back().pose.zoom - start.zoom) * side < 0.0);
        // Along the line to the subject.
        const Vec3 moved = sub(p.samples.back().pose.eye, start.eye);
        NEAR(std::abs(dot(moved, sub(S, start.eye))) / (len(moved) * D), 1.0, 1e-9);
    }
    // Pushed past what the lens can do, it stops where the lens does, still exact.
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::DollyZoom);
        s.travel = 3.0;
        s.side = -1.0;
        const MovePlan out = plan(MoveKind::DollyZoom, s, in);
        CHECK(out.samples.back().pose.zoom <= 600.0 * H / 24.0 + 1e-6);
        for (const pilot::Sample &smp : out.samples)
            NEAR(smp.pose.zoom / len(sub(smp.pose.eye, S)), start.zoom / D, 1e-12);
        s.side = 1.0;
        CameraPose wide = start;
        wide.zoom = 8.0 * H / 24.0; // an 8 mm lens: it can barely zoom out more
        MoveInput win = inputFor(wide, S);
        const MovePlan in2 = plan(MoveKind::DollyZoom, s, win);
        CHECK(in2.samples.back().pose.zoom >= 6.0 * H / 24.0 - 1e-6);
        for (const pilot::Sample &smp : in2.samples)
            NEAR(smp.pose.zoom / len(sub(smp.pose.eye, S)), wide.zoom / D, 1e-12);
    }
}

static void flyOver()
{
    const Vec3 S{960.0, 540.0, 1500.0};
    CameraPose start = restCamera();
    start.eye.y = S.y - 300.0;
    const MoveInput in = inputFor(start, S);
    MoveSettings s = pilot::defaultMoveSettings(MoveKind::FlyOver);
    const MovePlan p = plan(MoveKind::FlyOver, s, in);
    const double D = p.distance;
    const Vec3 toward{0.0, 0.0, 1.0};
    // It ends past the subject, passed above it, looked straight down there, and ends looking out.
    CHECK(dot(sub(p.samples.back().pose.eye, S), toward) > 0.0);
    double highest = 1e18;
    double steepest = 0.0;
    for (const pilot::Sample &smp : p.samples) {
        highest = std::min(highest, smp.pose.eye.y);
        steepest = std::min(steepest, smp.pose.pitch);
    }
    NEAR(highest, S.y - s.rise * D, 1e-6);
    NEAR(steepest, -pilot::kMaxPitch, 1e-9);
    NEAR(p.samples.back().pose.pitch, start.pitch, 1e-9);
    // Before passing, it looks at the subject.
    for (const pilot::Sample &smp : p.samples) {
        const Vec3 d = sub(S, smp.pose.eye);
        if (dot(d, toward) > 50.0) {
            const Vec3 look = pilot::lookDirection(smp.pose.yaw, smp.pose.pitch);
            NEAR(dot(look, mul(d, 1.0 / len(d))), 1.0, 1e-9);
        }
    }
}

static void fpv()
{
    const Vec3 S{960.0, 540.0, 2000.0};
    CameraPose start = restCamera();
    // A route that bends right (toward +X) and climbs a little.
    const std::vector<Vec3> route{{start.eye.x + 200.0, start.eye.y, start.eye.z + 1800.0},
                                  {start.eye.x + 1600.0, start.eye.y - 150.0, start.eye.z + 3000.0},
                                  {start.eye.x + 3200.0, start.eye.y - 200.0, start.eye.z + 3300.0}};
    MoveInput in = inputFor(start, S);
    in.route = route;
    MoveSettings s = pilot::defaultMoveSettings(MoveKind::FpvRoute);
    const MovePlan p = plan(MoveKind::FpvRoute, s, in);
    wellFormed(p, s.seconds, 1.0, 0.25);
    // It passes through every point (to within a frame's travel).
    double pathLength = 0.0;
    for (size_t i = 1; i < p.samples.size(); ++i)
        pathLength += len(sub(p.samples[i].pose.eye, p.samples[i - 1].pose.eye));
    const double perFrame = pathLength / double(p.samples.size() - 1);
    for (const Vec3 &q : route) {
        double nearest = 1e18;
        for (const pilot::Sample &smp : p.samples)
            nearest = std::min(nearest, len(sub(smp.pose.eye, q)));
        CHECK(nearest <= perFrame);
    }
    NEAR(len(sub(p.samples.back().pose.eye, route.back())), 0.0, 1e-6);
    // Turning right banks right (roll +), and the turn happened.
    double banked = 0.0;
    for (const pilot::Sample &smp : p.samples)
        banked = std::max(banked, smp.pose.roll);
    CHECK(banked > 5.0);
    CHECK(p.samples.back().pose.yaw > p.samples.front().pose.yaw + 45.0);
    // Frame by frame: wherever the heading turns briskly, the roll leans the same way.
    int brisk = 0;
    for (size_t i = 18; i + 18 < p.samples.size(); ++i) {
        const double rate = (p.samples[i + 18].pose.yaw - p.samples[i - 18].pose.yaw)
                            / (double(p.samples[i + 18].timeUs - p.samples[i - 18].timeUs) / 1e6);
        if (std::abs(rate) > 15.0) {
            ++brisk;
            CHECK(smp_sign(p.samples[i].pose.roll) == smp_sign(rate));
        }
    }
    CHECK(brisk > 30);
    // Mirrored, it banks the other way.
    MoveInput left = in;
    for (Vec3 &q : left.route)
        q.x = start.eye.x - (q.x - start.eye.x);
    const MovePlan m = plan(MoveKind::FpvRoute, s, left);
    double bankedLeft = 0.0;
    for (const pilot::Sample &smp : m.samples)
        bankedLeft = std::min(bankedLeft, smp.pose.roll);
    NEAR(bankedLeft, -banked, 1e-6);
    // No bank asked, no bank.
    s.amount = 0.0;
    for (const pilot::Sample &smp : plan(MoveKind::FpvRoute, s, in).samples)
        NEAR(smp.pose.roll, 0.0, 1e-12);
    // It looks where it flies (less the mount's tilt), at the middle.
    {
        s = pilot::defaultMoveSettings(MoveKind::FpvRoute);
        const pilot::Sample &a = p.samples[p.samples.size() / 2];
        const pilot::Sample &b = p.samples[p.samples.size() / 2 + 1];
        double yaw = 0.0;
        double pitch = 0.0;
        pilot::headingOf(sub(b.pose.eye, a.pose.eye), &yaw, &pitch);
        NEAR(pilot::angleDelta(yaw, a.pose.yaw), 0.0, 1.0);
    }
    // No route and no subject: nothing to fly. No route but a subject: a swoop past it.
    {
        MoveInput nothing;
        nothing.start = start;
        CHECK(!plan(MoveKind::FpvRoute, s, nothing).error.empty());
        MoveInput past = inputFor(start, S);
        const MovePlan q = plan(MoveKind::FpvRoute, s, past);
        wellFormed(q, s.seconds, 1.0, 0.25);
        double nearest = 1e18;
        for (const pilot::Sample &smp : q.samples)
            nearest = std::min(nearest, len(sub(smp.pose.eye, S)));
        const double D = len(sub(start.eye, S));
        CHECK(nearest < 0.6 * D);
        CHECK(nearest > 0.2 * D); // past it, not through it
        CHECK(dot(sub(q.samples.back().pose.eye, S), {0.0, 0.0, 1.0}) > 0.0);
    }
    // The dive: drops by rise x distance, starts and ends level, steep in the middle.
    {
        MoveSettings d = pilot::defaultMoveSettings(MoveKind::FpvDive);
        const MovePlan q = plan(MoveKind::FpvDive, d, inputFor(start, S));
        wellFormed(q, d.seconds, 1.0, 0.25);
        NEAR(q.samples.back().pose.eye.y - start.eye.y, d.rise * q.distance, 1e-6);
        CHECK(std::abs(q.samples.front().pose.pitch) < 3.0);
        CHECK(std::abs(q.samples.back().pose.pitch) < 3.0);
        double steepest = 0.0;
        for (const pilot::Sample &smp : q.samples)
            steepest = std::min(steepest, smp.pose.pitch);
        CHECK(steepest < -30.0);
    }
}

static void handheld()
{
    CameraPose start = restCamera();
    start.yaw = 30.0;
    const Vec3 S{0.0, 0.0, 0.0};
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::NinjaWalk);
        const MovePlan p = plan(MoveKind::NinjaWalk, s, inputFor(start, S));
        wellFormed(p, s.seconds, 0.15, 0.03);
        // Three metres forward on the heading, and only a breath of float on the way.
        const Vec3 expect = add(start.eye, mul(pilot::levelForward(start.yaw), s.metres * 100.0));
        NEAR(len(sub(p.samples.back().pose.eye, expect)), 0.0, 1e-6);
        for (const pilot::Sample &smp : p.samples) {
            CHECK(std::abs(smp.pose.eye.y - start.eye.y) <= 1.2 + 1e-9);
            CHECK(std::abs(smp.pose.roll - start.roll) <= 0.35 + 1e-9);
            CHECK(std::abs(smp.pose.yaw - start.yaw) <= 0.25 + 1e-9);
        }
        // There is a float (it is a walk, not a dolly), and still at both ends.
        double most = 0.0;
        for (const pilot::Sample &smp : p.samples)
            most = std::max(most, std::abs(smp.pose.eye.y - start.eye.y));
        CHECK(most > 0.5);
        NEAR(p.samples.back().pose.roll, start.roll, 1e-9);
        NEAR(p.samples.back().pose.eye.y, start.eye.y, 1e-9);
        // Float 0 is a perfect glide.
        s.amount = 0.0;
        const MovePlan glide = plan(MoveKind::NinjaWalk, s, inputFor(start, S));
        for (const pilot::Sample &smp : glide.samples)
            NEAR(smp.pose.eye.y, start.eye.y, 1e-12);
        CHECK(glide.keys.size() < 40);
        // A long walk keeps its float as finely keyed as a short one.
        s.amount = 1.0;
        s.seconds = 60.0;
        s.metres = 30.0;
        wellFormed(plan(MoveKind::NinjaWalk, s, inputFor(start, S)), 60.0, 0.15, 0.03);
    }
    {
        MoveSettings s = pilot::defaultMoveSettings(MoveKind::WhipPan);
        const MovePlan p = plan(MoveKind::WhipPan, s, inputFor(start, S));
        NEAR(p.samples.back().pose.yaw, start.yaw + s.angle, 1e-9);
        // Still at both ends, fast in the middle.
        const size_t n = p.samples.size();
        const double first = std::abs(p.samples[1].pose.yaw - p.samples[0].pose.yaw);
        const double last = std::abs(p.samples[n - 1].pose.yaw - p.samples[n - 2].pose.yaw);
        const double middle = std::abs(p.samples[n / 2].pose.yaw - p.samples[n / 2 - 1].pose.yaw);
        CHECK(first < 0.05 * middle);
        CHECK(last < 0.05 * middle);
        for (const pilot::Sample &smp : p.samples)
            NEAR(len(sub(smp.pose.eye, start.eye)), 0.0, 0.0);
    }
}

static void robustness()
{
    // A subject on the eye, nonsense lengths and settings: plans still come out finite.
    CameraPose start = restCamera();
    for (const pilot::MoveInfo &info : pilot::moveCatalogue()) {
        MoveSettings s = pilot::defaultMoveSettings(info.kind);
        s.seconds = std::nan("");
        MoveInput in = inputFor(start, start.eye);
        in.second = [](double) { return Vec3{5000.0, 0.0, 0.0}; };
        in.path = {{{start.eye.x, start.eye.y, start.eye.z + 900.0}}};
        in.sampleRate = 1e9;
        const MovePlan p = plan(info.kind, s, in);
        CHECK(p.error.empty());
        for (const pilot::Sample &smp : p.samples) {
            CHECK(std::isfinite(smp.pose.eye.x) && std::isfinite(smp.pose.eye.y) && std::isfinite(smp.pose.eye.z));
            CHECK(std::isfinite(smp.pose.yaw) && std::isfinite(smp.pose.pitch) && std::isfinite(smp.pose.roll));
            CHECK(std::isfinite(smp.pose.zoom) && smp.pose.zoom >= 1.0);
        }
        CHECK(p.keys.size() <= 240);
        // Without a subject, the point a lens-length ahead stands in.
        MoveInput bare;
        bare.start = start;
        bare.frameHeight = H;
        const MovePlan q = plan(info.kind, pilot::defaultMoveSettings(info.kind), bare);
        if (info.kind == MoveKind::OrbitHandoff || info.kind == MoveKind::FpvRoute || info.kind == MoveKind::DrawnPath) {
            CHECK(!q.error.empty()); // a second subject / a route, a subject to fly past / points
        } else {
            CHECK(q.error.empty());
            NEAR(q.distance, start.zoom, 1e-9);
        }
    }
}

static void maps()
{
    // A camera at rest looking at a subject straight ahead, then orbiting it.
    CameraPose start = restCamera();
    const Vec3 S = add(start.eye, mul(pilot::lookDirection(start.yaw, start.pitch), start.zoom));
    const MovePlan orbit = plan(MoveKind::Orbit, pilot::defaultMoveSettings(MoveKind::Orbit), inputFor(start, S));
    const pilot::MoveMap m = pilot::moveMap(orbit, start, {S}, 50);
    CHECK(m.top.path.size() <= 51 && m.top.path.size() >= 40);
    CHECK(m.top.keys.size() == orbit.keys.size());
    CHECK(m.top.marks.size() == 1 && m.side.marks.size() == 1);
    for (const pilot::MoveMapView *v : {&m.top, &m.side}) {
        for (const pilot::MapPoint &p : v->path)
            CHECK(p.x >= 0.08 - 1e-9 && p.x <= 0.92 + 1e-9 && p.y >= 0.08 - 1e-9 && p.y <= 0.92 + 1e-9);
    }
    // From above the subject is straight ahead (up), and the path is a circle round it.
    NEAR(m.top.marks[0].x, m.top.start.x, 1e-9);
    CHECK(m.top.marks[0].y < m.top.start.y);
    const double r = std::hypot(m.top.start.x - m.top.marks[0].x, m.top.start.y - m.top.marks[0].y);
    for (const pilot::MapPoint &p : m.top.path)
        NEAR(std::hypot(p.x - m.top.marks[0].x, p.y - m.top.marks[0].y), r, 1e-9);
    NEAR(m.top.path.front().x, m.top.start.x, 1e-9);
    NEAR(m.top.path.back().x, m.top.marks[0].x + (m.top.path.back().x - m.top.marks[0].x), 0.0);
    // "Right" goes right first, seen from above.
    CHECK(m.top.path[2].x > m.top.start.x);
    // From the side the orbit is level: one height.
    for (const pilot::MapPoint &p : m.side.path)
        NEAR(p.y, m.side.start.y, 1e-9);
    // A boom up, from the side, climbs straight up; from above it does not move.
    const MovePlan boom = plan(MoveKind::Boom, pilot::defaultMoveSettings(MoveKind::Boom), inputFor(start, S));
    const pilot::MoveMap b = pilot::moveMap(boom, start, {});
    CHECK(b.side.path.back().y < b.side.path.front().y - 0.1);
    NEAR(b.side.path.back().x, b.side.path.front().x, 1e-9);
    NEAR(b.top.path.back().x, b.top.path.front().x, 1e-9);
    NEAR(b.top.path.back().y, b.top.path.front().y, 1e-9);
    // A move that goes nowhere (a whip pan) still maps, into the middle.
    const MovePlan whip = plan(MoveKind::WhipPan, pilot::defaultMoveSettings(MoveKind::WhipPan), inputFor(start, S));
    const pilot::MoveMap w = pilot::moveMap(whip, start, {});
    for (const pilot::MapPoint &p : w.top.path) {
        CHECK(std::isfinite(p.x) && std::isfinite(p.y));
        NEAR(p.x, 0.5, 1e-9);
    }
    // An empty plan maps to nothing but its start.
    const pilot::MoveMap e = pilot::moveMap(MovePlan{}, start, {});
    CHECK(e.top.path.empty() && e.side.keys.empty());
    NEAR(e.top.start.x, 0.5, 1e-9);
}

static void drawnPath()
{
    CameraPose start = restCamera();
    start.yaw = 20.0;
    start.pitch = -10.0;
    const Vec3 S{start.eye.x + 600.0, start.eye.y + 200.0, start.eye.z + 2500.0};
    const std::vector<pilot::PathPoint> pts{
        {{start.eye.x + 500.0, start.eye.y - 200.0, start.eye.z + 1200.0}},
        {{start.eye.x + 1800.0, start.eye.y - 600.0, start.eye.z + 2000.0}, true, 140.0, -30.0},
        {{start.eye.x + 2200.0, start.eye.y - 100.0, start.eye.z + 3600.0}}};
    MoveInput in = inputFor(start, S);
    in.path = pts;
    MoveSettings s = pilot::defaultMoveSettings(MoveKind::DrawnPath);

    for (pilot::PathLook look : {pilot::PathLook::Along, pilot::PathLook::Subject, pilot::PathLook::Fixed,
                                 pilot::PathLook::PerPoint}) {
        in.pathLook = look;
        for (pilot::MoveEase e : {pilot::MoveEase::Smooth, pilot::MoveEase::Linear, pilot::MoveEase::EaseIn}) {
            s.ease = e;
            const MovePlan p = plan(MoveKind::DrawnPath, s, in);
            wellFormed(p, s.seconds, 1.0, 0.25);
            // From the start, through every point, to the last.
            NEAR(len(sub(p.samples.front().pose.eye, start.eye)), 0.0, 1e-6);
            NEAR(len(sub(p.samples.back().pose.eye, pts.back().at)), 0.0, 1e-6);
            CHECK(p.pointTimesUs.size() == pts.size());
            double pathLength = 0.0;
            for (size_t i = 1; i < p.samples.size(); ++i)
                pathLength += len(sub(p.samples[i].pose.eye, p.samples[i - 1].pose.eye));
            const double perFrame = pathLength / double(p.samples.size() - 1);
            for (size_t k = 0; k < pts.size(); ++k) {
                // At the time it is said to pass the point, the nearest frame is within a frame of it.
                const long long t = p.pointTimesUs[k];
                CHECK(t > 0 && t <= p.samples.back().timeUs);
                if (k > 0)
                    CHECK(t > p.pointTimesUs[k - 1]);
                size_t nearest = 0;
                for (size_t i = 0; i < p.samples.size(); ++i) {
                    if (std::llabs(p.samples[i].timeUs - t) < std::llabs(p.samples[nearest].timeUs - t))
                        nearest = i;
                }
                CHECK(len(sub(p.samples[nearest].pose.eye, pts[k].at)) <= perFrame * 3.0 + 1e-6);
            }
            NEAR(double(p.pointTimesUs.back()), double(p.samples.back().timeUs), 1.0);
            switch (look) {
            case pilot::PathLook::Along:
                CHECK(p.usesRoll);
                CHECK(!p.aimsAtSubject);
                break;
            case pilot::PathLook::Subject:
                CHECK(p.aimsAtSubject);
                looksAt(p, in, 1e-9);
                CHECK(!p.usesRoll);
                break;
            case pilot::PathLook::Fixed:
                for (const pilot::Sample &smp : p.samples) {
                    NEAR(smp.pose.yaw, start.yaw, 1e-9);
                    NEAR(smp.pose.pitch, start.pitch, 1e-9);
                    NEAR(smp.pose.roll, start.roll, 0.0);
                }
                break;
            case pilot::PathLook::PerPoint: {
                // Starts with the start's look; passes point 2 looking its own way (140 deg, -30),
                // turning the short way.
                NEAR(p.samples.front().pose.yaw, start.yaw, 1e-9);
                NEAR(p.samples.front().pose.pitch, start.pitch, 1e-9);
                const long long t = p.pointTimesUs[1];
                size_t nearest = 0;
                for (size_t i = 0; i < p.samples.size(); ++i) {
                    if (std::llabs(p.samples[i].timeUs - t) < std::llabs(p.samples[nearest].timeUs - t))
                        nearest = i;
                }
                NEAR(pilot::angleDelta(p.samples[nearest].pose.yaw, 140.0), 0.0, 1.0);
                NEAR(p.samples[nearest].pose.pitch, -30.0, 1.0);
                break;
            }
            }
        }
    }
    // Banks the way it turns, like the FPV route; no bank asked, none given.
    in.pathLook = pilot::PathLook::Along;
    s = pilot::defaultMoveSettings(MoveKind::DrawnPath);
    s.amount = 0.0;
    for (const pilot::Sample &smp : plan(MoveKind::DrawnPath, s, in).samples)
        NEAR(smp.pose.roll, start.roll, 1e-12);
    // Nothing to fly: no points, or one on the start.
    MoveInput none = inputFor(start, S);
    CHECK(!plan(MoveKind::DrawnPath, s, none).error.empty());
    none.path = {{start.eye}};
    CHECK(!plan(MoveKind::DrawnPath, s, none).error.empty());
    // Two points on top of each other count once, and still time both.
    MoveInput twice = inputFor(start, S);
    twice.path = {pts[0], pts[0], pts[2]};
    const MovePlan tp = plan(MoveKind::DrawnPath, s, twice);
    CHECK(tp.error.empty());
    CHECK(tp.pointTimesUs.size() == 3);
    CHECK(tp.pointTimesUs[0] == tp.pointTimesUs[1]);
}

static void strokes()
{
    // A straight stroke is its two ends.
    std::vector<Vec3> line;
    for (int i = 0; i <= 100; ++i)
        line.push_back({double(i) * 10.0, 5.0, double(i) * 3.0});
    std::vector<Vec3> out = pilot::simplifyStroke(line, 2.0);
    CHECK(out.size() == 2);
    NEAR(len(sub(out.front(), line.front())), 0.0, 0.0);
    NEAR(len(sub(out.back(), line.back())), 0.0, 0.0);
    // An L keeps its corner.
    std::vector<Vec3> ell;
    for (int i = 0; i <= 50; ++i)
        ell.push_back({double(i) * 10.0, 0.0, 0.0});
    for (int i = 1; i <= 50; ++i)
        ell.push_back({500.0, 0.0, double(i) * 10.0});
    out = pilot::simplifyStroke(ell, 2.0);
    CHECK(out.size() == 3);
    NEAR(len(sub(out[1], {500.0, 0.0, 0.0})), 0.0, 1e-9);
    // Every point of a wobbly stroke is within the tolerance of what is kept.
    std::vector<Vec3> wave;
    for (int i = 0; i <= 400; ++i)
        wave.push_back({double(i) * 5.0, 80.0 * std::sin(i * 0.05), 30.0 * std::cos(i * 0.031)});
    out = pilot::simplifyStroke(wave, 4.0, 200);
    CHECK(out.size() > 3 && out.size() <= 200);
    for (const Vec3 &q : wave) {
        double best = 1e18;
        for (size_t i = 1; i < out.size(); ++i) {
            const Vec3 ab = sub(out[i], out[i - 1]);
            const double t = std::clamp(dot(sub(q, out[i - 1]), ab) / std::max(1e-12, dot(ab, ab)), 0.0, 1.0);
            best = std::min(best, len(sub(q, add(out[i - 1], mul(ab, t)))));
        }
        CHECK(best <= 4.0 + 1e-9);
    }
    // The cap holds (the tolerance grows), the ends stay.
    out = pilot::simplifyStroke(wave, 0.01, 6);
    CHECK(out.size() <= 6 && out.size() >= 2);
    NEAR(len(sub(out.back(), wave.back())), 0.0, 0.0);
    // Duplicates and nonsense drop out.
    out = pilot::simplifyStroke({{0, 0, 0}, {0.2, 0, 0}, {std::nan(""), 0, 0}, {100, 0, 0}}, 1.0);
    CHECK(out.size() == 2);
    CHECK(pilot::simplifyStroke({}, 1.0).empty());
}

int main()
{
    catalogue();
    everyMove();
    orbits();
    straightMoves();
    dollyZoom();
    flyOver();
    fpv();
    handheld();
    robustness();
    maps();
    drawnPath();
    strokes();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
