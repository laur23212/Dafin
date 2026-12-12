#pragma once

#include "engine/render3d/scene/PilotFlight.h"

#include <functional>
#include <string>
#include <vector>

// Dafin: the Pilot's camera moves (docs/pilot-keyframe-camera.md, "Camera moves"). Preset shots that
// drone, FPV and gimbal operators fly by hand (orbit, dronie, parallax, dolly zoom, FPV route, ninja
// walk...), planned as a pose for every frame and written as the fewest linear keys that reproduce
// them (reduceFlight), so the result is ordinary camera keys the user can edit afterwards.
//
// Plain C++ with no Qt, like PilotFlight: tests/tst_cameramoves.cpp runs it natively, and the
// preview, the menu and the MCP tool share it. World space and the pose conventions are
// PilotFlight's (project px, +X right, +Y down, +Z away; yaw + turns toward +X, pitch + tips up).
namespace drift::pilot {

enum class MoveKind
{
    Orbit,         // circle the subject at the same distance and height, looking at it
    OrbitHandoff,  // orbit one subject and carry on into an orbit of a second (the "infinite orbit")
    Spiral,        // orbit while rising: a helix round the subject
    Parallax,      // slide sideways while turning to keep the subject centred
    Dronie,        // back away and up, looking at the subject
    ReverseReveal, // fly backward and up on the heading, uncovering what was behind the subject
    ForwardTiltUp, // fly forward while tilting up from the ground to the horizon
    PanReveal,     // turn on the spot (a slow drift forward optional) to reveal the scene
    Track,         // follow a moving subject at the same offset (and slide alongside it)
    FlyOver,       // fly toward the subject, over it, then tilt up to what lies beyond
    TopDownRise,   // straight down over the subject, rising and turning (the "rocket")
    Boom,          // straight up or down, tilting to keep the subject in frame (crane)
    PushIn,        // fly toward the subject along the line of sight
    PullOut,       // fly away from it along the line of sight
    DollyZoom,     // move and zoom against each other: the subject keeps its size, the world warps
    FpvRoute,      // a fast banked flight along a smooth path through points (or past the subject)
    FpvDive,       // dive down off an edge and pull out level
    NinjaWalk,     // a slow, smooth handheld walk forward with a living, barely-there float
    Arc,           // a short gimbal arc round the subject with a slight push in
    WhipPan,       // a very fast turn, for a whip-pan cut
    DrawnPath,     // the user's own path: points drawn in the picture from any view (MoveInput::path)
};

// Where the camera looks while it flies a drawn path.
enum class PathLook
{
    Along,    // where it flies, banking into turns (as the FPV route)
    Subject,  // at the subject the whole way (MoveInput::subject)
    Fixed,    // the start's heading, like a dolly on rails
    PerPoint, // each point's own look (or along the path where a point has none), blended between
};

// A point of a drawn path, in world px. `ownLook`: the camera looks (yaw, pitch) as it passes it
// (PathLook::PerPoint only).
struct PathPoint
{
    Vec3 at;
    bool ownLook = false;
    double yaw = 0.0;
    double pitch = 0.0;
};

enum class MoveEase
{
    Smooth,  // eases in and out, as a pilot feathers the sticks
    Linear,  // constant speed
    EaseIn,  // starts slow
    EaseOut, // ends slow
};

// Every setting a move can read; each move uses only the ones its catalogue entry lists.
struct MoveSettings
{
    double seconds = 5.0;
    double angle = 90.0;  // degrees: orbit / spiral / arc / pan / whip / top-down spin
    double travel = 0.5;  // how far, as a fraction of the start distance to the subject
    double rise = 0.4;    // how high, as a fraction of the start distance to the subject
    double tilt = -60.0;  // degrees: where the tilt starts (forward tilt-up), the FPV camera tilt
    double side = 1.0;    // +1 right / up / in, -1 left / down / out
    double amount = 1.0;  // strength: FPV bank, ninja-walk float
    double metres = 3.0;  // ninja walk: how far, metres (Dafin's 3D scale, 100 px a metre)
    MoveEase ease = MoveEase::Smooth;
};

// What a move is planned from.
struct MoveInput
{
    CameraPose start;
    // Where the subject is `seconds` into the move (a moving clip is followed). Empty: the point one
    // lens-length straight ahead, where the flat canvas sits for a camera at rest.
    std::function<Vec3(double seconds)> subject;
    // The orbit hand-off's second subject.
    std::function<Vec3(double seconds)> second;
    // FPV route: the points the flight passes through after the start eye, in order.
    std::vector<Vec3> route;
    // Draw path: the points after the start eye, and where the camera looks.
    std::vector<PathPoint> path;
    PathLook pathLook = PathLook::Along;
    double frameHeight = 1080.0; // px, for the lens limits
    double sampleRate = 60.0;    // samples a second
};

struct MovePlan
{
    std::vector<Sample> samples; // a pose for every sampled time, move-relative, yaw unwrapped
    std::vector<Sample> keys;    // the fewest linear keys reproducing the samples within tolerance
    double distance = 0.0;       // the start distance to the subject, px
    bool aimsAtSubject = false;
    bool usesRoll = false;       // keys roll (FPV bank, the walk's float)
    bool usesLens = false;       // keys the lens (dolly zoom)
    std::string error;           // non-empty: no plan (a missing second subject...)
    // Draw path: when (us, move-relative) the camera passes each of MoveInput::path's points.
    std::vector<long long> pointTimesUs;
};

// The plan for `kind`: every frame's pose from the start pose, then reduced to keys within 1 px of
// the eye (and lens) and 0.25° of the turn, as Record flight keys a flight. The walk's float and
// the whip pan need finer keys and get tighter tolerances. At most 240 keys (the walk: 20 a second).
MovePlan planMove(MoveKind kind, const MoveSettings &settings, const MoveInput &input);

// The move's easing of a 0..1 time fraction.
double moveEase(MoveEase ease, double fraction);

// A freehand stroke (world points, in order) as the few points that keep its shape: the ends, and
// between them the fewest points a straight line between kept neighbours misses by no more than
// `tolerance` px (Ramer-Douglas-Peucker in 3D). At most `maxPoints`: the tolerance grows until it
// fits. Points closer than a px to the one before are dropped first.
std::vector<Vec3> simplifyStroke(const std::vector<Vec3> &stroke, double tolerance, int maxPoints = 24);

// --- The move's map ----------------------------------------------------------------------------
// The menu's two small views of a planned move, so a move that the camera sees edge-on (an orbit
// at its own height lies on the horizon) still reads: from above, with the start's heading up, and
// from the side, with the heading to the right and up up. Every point is fitted into 0..1 (y down)
// with the same scale across and down, so shapes are true.

struct MapPoint
{
    double x = 0.0;
    double y = 0.0;
};

struct MoveMapView
{
    std::vector<MapPoint> path;  // the eye, at most `maxPoints`, the last sample included
    std::vector<MapPoint> keys;  // where the keys land
    std::vector<MapPoint> marks; // the `marks` asked for (subjects, route points), in order
    MapPoint start;              // where the move begins
};

struct MoveMap
{
    MoveMapView top;
    MoveMapView side;
};

MoveMap moveMap(const MovePlan &plan, const CameraPose &start, const std::vector<Vec3> &marks, int maxPoints = 160);

// --- The catalogue --------------------------------------------------------------------------
// What the menu shows and the MCP tool accepts: one entry per move, with the settings it reads.

struct MoveParam
{
    const char *key;   // seconds, angle, travel, rise, tilt, side, amount, metres
    const char *label; // English; the UI translates it
    double min;
    double max;
    double value; // the default
    double step;
    // "s", "°", "m"; "×" a fraction of the distance to the subject; "x" a strength; "" (side)
    const char *unit;
    const char *sideMinus = nullptr; // side only: the label for -1
    const char *sidePlus = nullptr;  // and for +1
};

struct MoveInfo
{
    MoveKind kind;
    const char *id;    // orbit, orbit-handoff, spiral, ...
    const char *name;  // English; the UI translates it
    const char *group; // drone, fpv, handheld
    const char *blurb; // one line: what the shot looks like
    bool subject;      // aims at or circles a subject (the menu offers a pick)
    bool second;       // needs a second subject (orbit hand-off)
    bool route;        // reads route points (FPV route)
    MoveEase ease;     // the default easing
    std::vector<MoveParam> params; // "seconds" first
};

const std::vector<MoveInfo> &moveCatalogue();
// The entry for an id, or null.
const MoveInfo *moveInfo(const std::string &id);
const MoveInfo *moveInfo(MoveKind kind);
// A move's settings at the catalogue's defaults.
MoveSettings defaultMoveSettings(MoveKind kind);
// "smooth", "linear", "in", "out" <-> MoveEase.
MoveEase moveEaseFromName(const std::string &name, MoveEase fallback);
const char *moveEaseName(MoveEase ease);

} // namespace drift::pilot
