// Dafin: the Pilot keyframe camera's flight maths and the card bend (PilotFlight.h, CardBend.h,
// CardBendGlsl.h). Plain C++ with no Qt, so it also runs where Qt is not installed.
#include "engine/render3d/scene/CardBend.h"
#include "engine/render3d/scene/CardBendGlsl.h"
#include "engine/render3d/scene/PilotFlight.h"
#include "engine/render3d/scene/SkyFormat.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace drift;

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

// The shader's bend, compiled as C++: GLSL floats read as doubles, vec3 a plain struct.
namespace glsl {
using std::abs;
using std::asin;
using std::clamp;
using std::cos;
using std::floor;
using std::max;
using std::sin;
using std::sqrt;
inline double atan(double y, double x)
{
    return std::atan2(y, x);
}
struct vec3
{
    double x, y, z;
    vec3(double ax, double ay, double az) : x(ax), y(ay), z(az) { }
};
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wkeyword-macro"
#endif
#define float double
DAFIN_CARD_BEND_GLSL_BODY
DAFIN_SKY_FORMAT_GLSL_BODY
#undef float
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
} // namespace glsl

static double len(const pilot::Vec3 &v)
{
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

static pilot::Vec3 cross(const pilot::Vec3 &a, const pilot::Vec3 &b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static double dot(const pilot::Vec3 &a, const pilot::Vec3 &b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static void directions()
{
    using namespace pilot;
    // At rest the camera looks along +Z; yaw + turns it toward +X, pitch + tips it up (-Y).
    const Vec3 rest = lookDirection(0, 0);
    NEAR(rest.x, 0, 1e-12);
    NEAR(rest.y, 0, 1e-12);
    NEAR(rest.z, 1, 1e-12);
    const Vec3 right = lookDirection(90, 0);
    NEAR(right.x, 1, 1e-12);
    NEAR(right.z, 0, 1e-12);
    const Vec3 up = lookDirection(0, 90);
    NEAR(up.y, -1, 1e-12);
    // The screen axes stay a right-handed frame for any heading: right x down = forward, and right
    // is always level.
    for (double yaw : {-270.0, -45.0, 0.0, 30.0, 135.0, 400.0}) {
        const Vec3 f = levelForward(yaw);
        const Vec3 r = levelRight(yaw);
        const Vec3 c = cross(r, Vec3{0, 1, 0});
        NEAR(c.x, f.x, 1e-12);
        NEAR(c.y, f.y, 1e-12);
        NEAR(c.z, f.z, 1e-12);
        NEAR(r.y, 0, 1e-12);
        NEAR(len(f), 1, 1e-12);
        NEAR(dot(f, r), 0, 1e-12);
        for (double pitch : {-80.0, -10.0, 0.0, 45.0}) {
            const Vec3 d = lookDirection(yaw, pitch);
            NEAR(len(d), 1, 1e-12);
            NEAR(dot(d, r), 0, 1e-12); // turning up or down never leans the horizon
            double y = 0, p = 0;
            headingOf(d, &y, &p);
            NEAR(angleDelta(y, yaw), 0, 1e-9);
            NEAR(p, pitch, 1e-9);
        }
    }
}

static void helicopterFlight()
{
    using namespace pilot;
    CameraPose pose;
    pose.eye = {960, 540, -2250};
    pose.yaw = 30;
    pose.pitch = -60; // looking well down
    pose.zoom = 2250;

    // W in helicopter mode follows the level heading: no dive, exactly `distance` along the floor.
    Stick w;
    w.forward = 1;
    const CameraPose a = flyCamera(pose, w, 100, FlightMode::Helicopter);
    NEAR(a.eye.y, pose.eye.y, 1e-9);
    NEAR(a.eye.x - pose.eye.x, 100 * std::sin(radians(30)), 1e-9);
    NEAR(a.eye.z - pose.eye.z, 100 * std::cos(radians(30)), 1e-9);
    NEAR(a.yaw, pose.yaw, 1e-12);
    NEAR(a.pitch, pose.pitch, 1e-12);

    // The same press in free mode goes where the camera looks: down, so y grows (+Y is down).
    const CameraPose free = flyCamera(pose, w, 100, FlightMode::Free);
    CHECK(free.eye.y > pose.eye.y + 80);

    // E rises straight up whatever the heading, Q sinks; neither drifts sideways.
    Stick e;
    e.up = 1;
    const CameraPose b = flyCamera(pose, e, 50, FlightMode::Helicopter);
    NEAR(b.eye.x, pose.eye.x, 1e-12);
    NEAR(b.eye.z, pose.eye.z, 1e-12);
    NEAR(b.eye.y, pose.eye.y - 50, 1e-12);
    Stick q;
    q.up = -1;
    NEAR(flyCamera(pose, q, 50, FlightMode::Free).eye.y, pose.eye.y + 50, 1e-12);

    // D strafes right along the level right vector; A is its opposite.
    Stick d;
    d.right = 1;
    const CameraPose c = flyCamera(pose, d, 10, FlightMode::Helicopter);
    NEAR(c.eye.x - pose.eye.x, 10 * std::cos(radians(30)), 1e-9);
    NEAR(c.eye.z - pose.eye.z, -10 * std::sin(radians(30)), 1e-9);
    NEAR(c.eye.y, pose.eye.y, 1e-12);

    // Turning never moves the eye; the pitch stops short of straight up or down; yaw never wraps.
    Stick look;
    look.lookRight = 170;
    look.lookUp = 200;
    const CameraPose t = flyCamera(pose, look, 0, FlightMode::Helicopter);
    NEAR(t.eye.x, pose.eye.x, 0);
    NEAR(t.eye.y, pose.eye.y, 0);
    NEAR(t.eye.z, pose.eye.z, 0);
    NEAR(t.yaw, 200, 1e-12);
    NEAR(t.pitch, kMaxPitch, 1e-12);
    look.lookUp = -400;
    NEAR(flyCamera(pose, look, 0, FlightMode::Helicopter).pitch, -kMaxPitch, 1e-12);
    // Roll and lens ride along untouched.
    pose.roll = 12;
    const CameraPose r = flyCamera(pose, w, 5, FlightMode::Free);
    NEAR(r.roll, 12, 0);
    NEAR(r.zoom, 2250, 0);

    // A turn and a move in one step: the move uses the new heading.
    Stick both;
    both.lookRight = 60;
    both.forward = 1;
    const CameraPose m = flyCamera(pose, both, 10, FlightMode::Helicopter);
    NEAR(m.eye.x - pose.eye.x, 10 * std::sin(radians(90)), 1e-9);
    NEAR(m.eye.z - pose.eye.z, 0, 1e-9);
}

static void objects()
{
    using namespace pilot;
    ObjectPose card;
    card.x = 100;
    card.y = 200;
    card.width = 640;
    card.height = 360;

    // Seen from a camera at rest, W pushes the card away (+z), D to the right, E up (-y).
    Stick w;
    w.forward = 1;
    NEAR(flyObject(card, w, 40, 0).z, 40, 1e-12);
    NEAR(flyObject(card, w, 40, 0).x, 100, 1e-9);
    // From a camera turned to face +X, W pushes it along +X instead.
    NEAR(flyObject(card, w, 40, 90).x, 140, 1e-9);
    NEAR(flyObject(card, w, 40, 90).z, 0, 1e-9);
    Stick d;
    d.right = 1;
    NEAR(flyObject(card, d, 25, 0).x, 125, 1e-12);
    Stick e;
    e.up = 1;
    NEAR(flyObject(card, e, 25, 0).y, 175, 1e-12);
    // Dragging right turns its face toward the right (rotationY down); up tips the top away.
    Stick look;
    look.lookRight = 15;
    look.lookUp = 10;
    const ObjectPose turned = flyObject(card, look, 0, 0);
    NEAR(turned.rotationY, -15, 1e-12);
    NEAR(turned.rotationX, -10, 1e-12);
    NEAR(turned.width, 640, 0);

    // Scaling keeps the centre.
    const ObjectPose big = scaleObject(card, 1.5);
    NEAR(big.x + big.width / 2, card.x + card.width / 2, 1e-9);
    NEAR(big.y + big.height / 2, card.y + card.height / 2, 1e-9);
    NEAR(big.width, 960, 1e-9);
    CHECK(scaleObject(card, 1e-9).width >= 1.0);
    NEAR(scaleObject(card, -2).width, 640, 0); // nonsense factors change nothing

    // Bends add up and stop at their limits.
    ObjectPose bent = bendObject(card, 30, -20, 45);
    NEAR(bent.bendH, 30, 0);
    NEAR(bent.bendV, -20, 0);
    NEAR(bent.twist, 45, 0);
    bent = bendObject(bent, 1000, -1000, 5000);
    NEAR(bent.bendH, bend::kMaxBend, 0);
    NEAR(bent.bendV, -bend::kMaxBend, 0);
    NEAR(bent.twist, bend::kMaxTwist, 0);
}

static void lensAndSpeed()
{
    using namespace pilot;
    const double h = 1080;
    const double fifty = h * 0.5 / 0.24; // SceneCamera3d's default: a 50 mm lens
    NEAR(fovFromZoom(fifty, h), degrees(2 * std::atan(0.24)), 1e-9);
    // Wheel steps are reversible inside the range and clamp at 6 mm and 600 mm.
    NEAR(zoomedLens(zoomedLens(fifty, 3, h), -3, h), fifty, 1e-6);
    NEAR(zoomedLens(fifty, 500, h), 600 * h / 24, 1e-6);
    NEAR(zoomedLens(fifty, -500, h), 6 * h / 24, 1e-6);
    // A drag over the whole viewport turns by the field of view.
    NEAR(lookDegreesPerPixel(720, 27) * 720, 27, 1e-9);
    NEAR(cruiseSpeed(1080), 360, 1e-12);
    NEAR(nextSpeedFactor(1, 1), 1.25, 1e-12);
    NEAR(nextSpeedFactor(1, 100), 16, 0);
    NEAR(nextSpeedFactor(1, -100), 1.0 / 16, 0);
}

static void navigator()
{
    using namespace pilot;
    NEAR(wrapYaw(370), 10, 1e-12);
    NEAR(wrapYaw(-190), 170, 1e-12);
    // The lens and the field of view are each other's inverse.
    for (double fov : {20.0, 50.0, 90.0, 120.0})
        NEAR(fovFromZoom(zoomFromFov(fov, 1080), 1080), fov, 1e-9);
    NEAR(horizontalFov(90, 1000, 1000), 90, 1e-9);
    CHECK(horizontalFov(60, 1920, 1080) > 60 && horizontalFov(60, 1920, 1080) < 120);
    // The map: front in the middle, right to the right, behind at both edges, a turn wraps round.
    NEAR(mapX(0, 360), 0.5, 1e-12);
    NEAR(mapX(90, 360), 0.75, 1e-12);
    NEAR(mapX(-90, 360), 0.25, 1e-12);
    NEAR(mapX(450, 360), 0.75, 1e-12);
    NEAR(mapX(180, 360), 1.0, 1e-12);
    // A 180° map spans the front half and stops at its edges.
    NEAR(mapX(45, 180), 0.75, 1e-12);
    NEAR(mapX(120, 180), 1.0, 1e-12);
    NEAR(mapX(-170, 180), 0.0, 1e-12);
    for (double x : {0.0, 0.2, 0.5, 0.9, 1.0}) {
        // On a 360° map both edges are the heading straight behind, so compare round the seam.
        const double back = mapX(yawFromMapX(x, 360), 360);
        NEAR(std::min(std::abs(back - x), 1.0 - std::abs(back - x)), 0, 1e-12);
        NEAR(mapX(yawFromMapX(x, 180), 180), x, 1e-12);
    }
    NEAR(mapY(0), 0.5, 1e-12);
    NEAR(mapY(90), 0.0, 1e-12);
    NEAR(mapY(-90), 1.0, 1e-12);
    NEAR(pitchFromMapY(0.25), 45, 1e-12);
    NEAR(pitchFromMapY(0.0), kMaxPitch, 1e-12);
    // The pad: nothing in the dead zone, full speed at the rim, symmetric, gentle near the centre.
    NEAR(padRate(0.05, 120), 0, 0);
    NEAR(padRate(1, 120), 120, 1e-12);
    NEAR(padRate(-1, 120), -120, 1e-12);
    CHECK(padRate(0.3, 120) < 120 * 0.3);
    CHECK(padRate(0.6, 120) > padRate(0.3, 120));
    CHECK(std::strcmp(headingName(0), "front") == 0);
    CHECK(std::strcmp(headingName(100), "right") == 0);
    CHECK(std::strcmp(headingName(-100), "left") == 0);
    CHECK(std::strcmp(headingName(179), "behind") == 0);
    CHECK(std::strcmp(headingName(-181), "behind") == 0);
}

static void angles()
{
    using namespace pilot;
    NEAR(angleDelta(350, 10), 20, 1e-12);
    NEAR(angleDelta(10, 350), -20, 1e-12);
    NEAR(angleDelta(0, 180), 180, 1e-12);
    NEAR(angleDelta(0, -180), 180, 1e-12);
    NEAR(angleDelta(720, 0), 0, 1e-12);
    std::vector<Sample> s(4);
    const double yaws[] = {350, 10, 30, -170};
    for (int i = 0; i < 4; ++i) {
        s[i].timeUs = i * 1000;
        s[i].pose.yaw = yaws[i];
    }
    unwrapYaw(s);
    NEAR(s[1].pose.yaw, 370, 1e-12);
    NEAR(s[2].pose.yaw, 390, 1e-12);
    NEAR(s[3].pose.yaw, 550, 1e-12); // -170 is 190 on from 360: +160 from 390
}

// The worst miss of linear keys `keys` against every sample.
static void worstMiss(const std::vector<pilot::Sample> &samples, const std::vector<pilot::Sample> &keys,
                      double *px, double *deg)
{
    *px = 0;
    *deg = 0;
    size_t k = 0;
    for (const pilot::Sample &s : samples) {
        while (k + 2 < keys.size() && keys[k + 1].timeUs <= s.timeUs)
            ++k;
        const pilot::CameraPose p = pilot::interpolatePose(keys[k], keys[k + 1], s.timeUs);
        const double dx = s.pose.eye.x - p.eye.x, dy = s.pose.eye.y - p.eye.y, dz = s.pose.eye.z - p.eye.z;
        *px = std::max(*px, std::sqrt(dx * dx + dy * dy + dz * dz));
        *deg = std::max({*deg, std::abs(s.pose.yaw - p.yaw), std::abs(s.pose.pitch - p.pitch)});
    }
}

static void recording()
{
    using namespace pilot;
    // A straight, steady flight needs two keys.
    std::vector<Sample> line;
    for (int i = 0; i <= 120; ++i) {
        Sample s;
        s.timeUs = i * 33333LL;
        s.pose.eye = {i * 4.0, 500, -2000 + i * 2.0};
        s.pose.yaw = i * 0.25;
        s.pose.zoom = 2250;
        line.push_back(s);
    }
    std::vector<Sample> keys = reduceFlight(line, 0.5, 0.1);
    CHECK(keys.size() == 2);
    CHECK(keys.front().timeUs == 0 && keys.back().timeUs == 120 * 33333LL);

    // A turn at the halfway mark adds exactly one key there.
    std::vector<Sample> corner = line;
    for (int i = 61; i <= 120; ++i)
        corner[i].pose.eye.x = 240.0 - (i - 60) * 4.0;
    keys = reduceFlight(corner, 0.5, 0.1);
    CHECK(keys.size() == 3);
    if (keys.size() == 3)
        CHECK(keys[1].timeUs == 60 * 33333LL);

    // A wandering flight: every recorded frame is reproduced within the tolerance.
    std::vector<Sample> wander;
    for (int i = 0; i <= 600; ++i) {
        Sample s;
        s.timeUs = i * 16667LL;
        const double t = i / 60.0;
        s.pose.eye = {400 * std::sin(t * 1.3), 100 * std::cos(t * 2.1), -2000 + 300 * t};
        s.pose.yaw = 40 * std::sin(t * 0.7) + 10 * t;
        s.pose.pitch = 15 * std::sin(t * 1.9);
        s.pose.zoom = 2250;
        wander.push_back(s);
    }
    keys = reduceFlight(wander, 2.0, 0.5);
    double px = 0, deg = 0;
    worstMiss(wander, keys, &px, &deg);
    CHECK(px <= 2.0 + 1e-9);
    CHECK(deg <= 0.5 + 1e-9);
    CHECK(keys.size() < wander.size() / 4); // far fewer keys than frames
    // A cap on the number of keys is honoured by relaxing the tolerance.
    const std::vector<Sample> capped = reduceFlight(wander, 0.01, 0.01, 20);
    CHECK(capped.size() <= 20 && capped.size() >= 2);

    // Out-of-order and repeated times: the later sample at a time wins, earlier times are dropped.
    std::vector<Sample> messy = {line[0], line[5], line[3], line[5], line[9]};
    messy[3].pose.eye.x = 999;
    keys = reduceFlight(messy, 0.5, 0.1);
    CHECK(keys.size() >= 2);
    bool sawRetake = false;
    for (size_t i = 1; i < keys.size(); ++i)
        CHECK(keys[i].timeUs > keys[i - 1].timeUs);
    for (const Sample &k : keys)
        sawRetake = sawRetake || k.pose.eye.x == 999;
    CHECK(sawRetake);
    CHECK(reduceFlight({}, 1, 1).empty());
    CHECK(reduceFlight({line[0]}, 1, 1).size() == 1);
}

static double kPiForTest()
{
    return 3.14159265358979323846;
}

static void cardBend()
{
    using namespace bend;
    const double hw = 320, hh = 180;
    CardBend flat;
    CHECK(!flat.isActive());
    int cols = 0, rows = 0;
    bendGridSize(flat, &cols, &rows);
    CHECK(cols == 1 && rows == 1);
    const Point3 same = bendCardPoint(flat, 123, -45, hw, hh);
    NEAR(same.x, 123, 1e-12);
    NEAR(same.y, -45, 1e-12);
    NEAR(same.z, 0, 1e-12);

    // A bend round the vertical axis: the centre stays, + brings the side edges toward the viewer
    // (-z), the length along the card is kept, and 360 degrees closes it into a cylinder.
    for (double degrees : {-300.0, -90.0, -1.0, 0.001, 30.0, 120.0, 360.0}) {
        CardBend b;
        b.bendH = degrees;
        const Point3 c = bendCardPoint(b, 0, 50, hw, hh);
        NEAR(c.x, 0, 1e-9);
        NEAR(c.z, 0, 1e-9);
        NEAR(c.y, 50, 1e-9);
        const Point3 edge = bendCardPoint(b, hw, 0, hw, hh);
        CHECK(degrees > 0 ? edge.z < 0 : edge.z > 0);
        const Point3 other = bendCardPoint(b, -hw, 0, hw, hh);
        NEAR(other.z, edge.z, 1e-9); // symmetric
        double arc = 0;
        Point3 prev = bendCardPoint(b, -hw, 0, hw, hh);
        for (int i = 1; i <= 2000; ++i) {
            const Point3 p = bendCardPoint(b, -hw + 2 * hw * i / 2000.0, 0, hw, hh);
            arc += std::sqrt((p.x - prev.x) * (p.x - prev.x) + (p.z - prev.z) * (p.z - prev.z));
            prev = p;
        }
        NEAR(arc, 2 * hw, 2 * hw * 1e-5);
    }
    CardBend cylinder;
    cylinder.bendH = 360;
    const Point3 l = bendCardPoint(cylinder, -hw, 0, hw, hh);
    const Point3 r = bendCardPoint(cylinder, hw, 0, hw, hh);
    NEAR(l.x, r.x, 1e-9);
    NEAR(l.z, r.z, 1e-9);
    NEAR(r.z, -2 * (2 * hw) / (2 * kPiForTest()), 1e-9); // the far side is a diameter away

    // Bending along the height: + curls the top and bottom toward the viewer.
    CardBend v;
    v.bendV = 90;
    CHECK(bendCardPoint(v, 0, -hh, hw, hh).z < 0);
    CHECK(bendCardPoint(v, 0, hh, hw, hh).z < 0);
    NEAR(bendCardPoint(v, 77, 0, hw, hh).x, 77, 1e-12);

    // Twist: the bottom row's right end goes away, the top row's comes toward the viewer, the
    // centre line does not move.
    CardBend t;
    t.twist = 90;
    CHECK(bendCardPoint(t, hw, hh, hw, hh).z > 0);
    CHECK(bendCardPoint(t, hw, -hh, hw, hh).z < 0);
    NEAR(bendCardPoint(t, 0, 99, hw, hh).z, 0, 1e-12);
    NEAR(bendCardPoint(t, hw, 0, hw, hh).x, hw, 1e-9); // the middle row is not turned

    // Nearly flat is continuous with flat across the series threshold.
    CardBend tiny;
    tiny.bendH = 0.0057; // phi at the edge right about 1e-4 rad / 2
    const Point3 a = bendCardPoint(tiny, hw, 0, hw, hh);
    NEAR(a.x, hw, 1e-6);
    CHECK(a.z < 0 && a.z > -1e-2);
    for (double angle : {0.99e-4, 1.01e-4, -0.99e-4, -1.01e-4}) {
        NEAR(sinc(angle), std::sin(angle) / angle, 1e-15);
        NEAR(versinc(angle), (1 - std::cos(angle)) / angle, 1e-12);
    }

    // Grid fineness follows the amount, and is capped.
    CardBend quarter;
    quarter.bendH = 90;
    bendGridSize(quarter, &cols, &rows);
    CHECK(cols == 32 && rows == 2);
    CardBend wild;
    wild.bendH = 360;
    wild.bendV = -360;
    wild.twist = 720;
    bendGridSize(wild, &cols, &rows);
    CHECK(cols == 160 && rows == 160);
    CHECK(std::abs(clampBend(1e9)) == kMaxBend && clampTwist(-1e9) == -kMaxTwist);
    CHECK(clampBend(std::nan("")) == 0 && clampTwist(INFINITY) == 0);
}

static void shaderParity()
{
    using namespace bend;
    // The GLSL body, compiled here as C++, lands every point where bendCardPoint does.
    const double hw = 410, hh = 233;
    const double cases[][3] = {{0, 0, 0}, {30, 0, 0}, {-120, 45, 0}, {0, 0, 200}, {360, -360, 720},
                               {0.002, 0, 0}, {75, 20, -35}, {-15, 300, 90}};
    for (const auto &c : cases) {
        CardBend b;
        b.bendH = c[0];
        b.bendV = c[1];
        b.twist = c[2];
        for (int i = 0; i <= 8; ++i) {
            for (int j = 0; j <= 8; ++j) {
                const double x = -hw + 2 * hw * i / 8.0;
                const double y = -hh + 2 * hh * j / 8.0;
                const Point3 want = bendCardPoint(b, x, y, hw, hh);
                const glsl::vec3 got = glsl::dafinBendCard(x, y, hw, hh, pilot::radians(clampBend(b.bendH)),
                                                           pilot::radians(clampBend(b.bendV)),
                                                           pilot::radians(clampTwist(b.twist)));
                NEAR(got.x, want.x, 1e-9);
                NEAR(got.y, want.y, 1e-9);
                NEAR(got.z, want.z, 1e-9);
            }
        }
    }
    CHECK(std::strstr(kCardBendGlsl, "vec3 dafinBendCard(float x") != nullptr);
    CHECK(std::strstr(kCardBendGlsl, "double") == nullptr);
}

static void skyFormats()
{
    using namespace sky;
    // 360: straight ahead is the middle of the picture, right is +u, up is -v, behind is the seam.
    PanoramaUv a = panoramaUv(0, 0, 1, 0, Projection::Equirect360);
    NEAR(a.u, 0.5, 1e-12);
    NEAR(a.v, 0.5, 1e-12);
    CHECK(a.inside);
    NEAR(panoramaUv(1, 0, 0, 0, Projection::Equirect360).u, 0.75, 1e-12);
    NEAR(panoramaUv(0, -1, 0, 0, Projection::Equirect360).v, 0.0, 1e-12);
    NEAR(panoramaUv(0, 1, 0, 0, Projection::Equirect360).v, 1.0, 1e-12);
    const double behind = panoramaUv(0, 0, -1, 0, Projection::Equirect360).u;
    CHECK(std::abs(behind) < 1e-9 || std::abs(behind - 1) < 1e-9);
    // Turning the sky right by 90 degrees brings what was on the left straight ahead.
    NEAR(panoramaUv(0, 0, 1, 90, Projection::Equirect360).u, 0.25, 1e-12);
    // 180: the front half fills the whole width, nothing behind.
    PanoramaUv f = panoramaUv(0, 0, 1, 0, Projection::Equirect180);
    NEAR(f.u, 0.5, 1e-12);
    CHECK(f.inside);
    NEAR(panoramaUv(1, 0, 0.0001, 0, Projection::Equirect180).u, 1.0, 1e-3);
    NEAR(panoramaUv(-1, 0, 0.0001, 0, Projection::Equirect180).u, 0.0, 1e-3);
    CHECK(!panoramaUv(0, 0, -1, 0, Projection::Equirect180).inside);
    CHECK(!panoramaUv(1, 0, -0.2, 0, Projection::Equirect180).inside);
    CHECK(panoramaUv(1, -3, 0.2, 0, Projection::Equirect180).inside);
    // Length of the direction does not matter.
    NEAR(panoramaUv(0, -3, 3, 0, Projection::Equirect360).v, 0.25, 1e-12);

    // Eyes: top-bottom has the left eye on top, side-by-side on the left; swapped files flip them.
    EyeRect l = eyeRect(Stereo::TopBottom, 0, false);
    EyeRect r = eyeRect(Stereo::TopBottom, 1, false);
    NEAR(l.y, 0, 0);
    NEAR(r.y, 0.5, 0);
    NEAR(l.h, 0.5, 0);
    NEAR(eyeRect(Stereo::TopBottom, 0, true).y, 0.5, 0);
    NEAR(eyeRect(Stereo::SideBySide, 1, false).x, 0.5, 0);
    NEAR(eyeRect(Stereo::SideBySide, 1, true).x, 0.0, 0);
    NEAR(eyeRect(Stereo::Mono, 1, true).w, 1.0, 0);
    CHECK(primaryEye(View::Merged) == 0 && primaryEye(View::RightEye) == 1);

    // Both eyes: each half of the frame is centred on its own middle.
    double aim = 0;
    CHECK(bothEyesColumn(480, 1920, &aim) == 0);
    NEAR(aim, 960, 1e-12);
    CHECK(bothEyesColumn(1440, 1920, &aim) == 1);
    NEAR(aim, 960, 1e-12);
    CHECK(bothEyesColumn(0, 1920, &aim) == 0);
    NEAR(aim, 480, 1e-12);

    // Size guesses and tags.
    Projection p = Projection::Equirect180;
    Stereo st = Stereo::SideBySide;
    guessFormat(3840, 1920, &p, &st);
    CHECK(p == Projection::Equirect360 && st == Stereo::Mono);
    guessFormat(3840, 3840, &p, &st);
    CHECK(st == Stereo::TopBottom);
    guessFormat(7680, 1920, &p, &st);
    CHECK(st == Stereo::SideBySide);
    CHECK(formatFromTags(0.5, "side by side", &p, &st));
    CHECK(p == Projection::Equirect180 && st == Stereo::SideBySide);
    CHECK(formatFromTags(1.0, "top and bottom", &p, &st));
    CHECK(p == Projection::Equirect360 && st == Stereo::TopBottom);
    CHECK(!formatFromTags(0.0, "", &p, &st));
    double ew = 0, eh = 0;
    eyePictureSize(Stereo::TopBottom, 3840, 3840, &ew, &eh);
    NEAR(ew / eh, 2.0, 1e-12);

    // Stored values and names round-trip; unknown values fall back to the defaults.
    for (int i = 0; i < 2; ++i)
        CHECK(int(projectionFromInt(i)) == i);
    for (int i = 0; i < 3; ++i)
        CHECK(int(stereoFromInt(i)) == i);
    for (int i = 0; i < 5; ++i) {
        CHECK(int(viewFromInt(i)) == i);
        View back = View::Merged;
        CHECK(viewFromName(viewName(View(i)), &back) && back == View(i));
    }
    CHECK(projectionFromInt(7) == Projection::Equirect360 && viewFromInt(-1) == View::Merged);
    CHECK(projectionFromName("VR180", &p) && p == Projection::Equirect180);
    CHECK(stereoFromName("SBS", &st) && st == Stereo::SideBySide);
    CHECK(!stereoFromName("checkerboard", &st));

    // The shader's mapping, compiled here, agrees everywhere.
    for (int proj = 0; proj < 2; ++proj) {
        for (double heading : {0.0, 37.0, -200.0, 720.0}) {
            for (int i = 0; i < 24; ++i) {
                for (int j = 1; j < 12; ++j) {
                    const double lon = i * 2 * 3.14159265358979323846 / 24 + 0.01;
                    const double lat = -1.5 + 3.0 * j / 12;
                    const double dx = std::cos(lat) * std::sin(lon) * 2.5;
                    const double dy = -std::sin(lat) * 2.5;
                    const double dz = std::cos(lat) * std::cos(lon) * 2.5;
                    const PanoramaUv want = panoramaUv(dx, dy, dz, heading, Projection(proj));
                    const glsl::vec3 got = glsl::dafinPanoramaUv(dx, dy, dz, pilot::radians(heading), proj);
                    NEAR(got.x, want.u, 1e-9);
                    NEAR(got.y, want.v, 1e-9);
                    CHECK((got.z > 0.5) == want.inside);
                }
            }
        }
    }
    for (double px : {0.0, 100.0, 959.0, 960.0, 1500.0}) {
        double aimPx = 0;
        bothEyesColumn(px, 1920, &aimPx);
        NEAR(glsl::dafinBothEyesAim(px, 1920), aimPx, 1e-12);
    }
    CHECK(std::strstr(kSkyFormatGlsl, "vec3 dafinPanoramaUv(float dx") != nullptr);
    CHECK(std::strstr(kSkyFormatGlsl, "half ") == nullptr); // a reserved word in GLSL
}

int main()
{
    directions();
    helicopterFlight();
    objects();
    lensAndSpeed();
    angles();
    navigator();
    recording();
    cardBend();
    shaderParity();
    skyFormats();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
