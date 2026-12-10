#pragma once

#include <vector>

// Dafin: the Pilot keyframe camera's flight maths (docs/pilot-keyframe-camera.md). Plain C++ with
// no Qt, so tests/tst_pilotflight.cpp runs it natively, and the preview and the MCP tools share it.
//
// World space is the scene camera's (ClipTransform3d.h): project px from the canvas top-left, +X
// right, +Y down, +Z away from the viewer. Yaw + turns the view toward +X and pitch + tips it up
// (toward -Y): the signs of SceneCamera3d's rotationY and rotationX, so a pose is written to a
// camera clip as it is, and C = translate(eye) · Ry(yaw) · Rx(pitch) · Rz(roll) holds for both.
//
// The flight is a helicopter without the wobble: W/S move along the level heading (looking down
// while pressing W never dives), A/D strafe level, E/Q go straight up and down, and turning never
// moves the eye. Yaw is never wrapped, so keys a full turn apart spin the full turn.
namespace drift::pilot {

struct Vec3
{
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

// A camera as the pilot flies it. Roll is carried untouched: the pilot keeps the horizon level.
struct CameraPose
{
    Vec3 eye;           // project px
    double yaw = 0.0;   // degrees, SceneCamera3d::rotationY
    double pitch = 0.0; // degrees, SceneCamera3d::rotationX; kept within +-kMaxPitch
    double roll = 0.0;  // degrees, SceneCamera3d::rotationZ
    double zoom = 1.0;  // px, SceneCamera3d::zoom (the lens)
};

// A flat clip (title, video, picture) as the pilot moves it: the clip's own tracks, project px.
struct ObjectPose
{
    double x = 0.0; // layout rect top-left (transformX / transformY)
    double y = 0.0;
    double width = 0.0; // layout size (transformW / transformH)
    double height = 0.0;
    double z = 0.0;         // positionZ, + away from the viewer
    double rotationX = 0.0; // tilt: + tips the top edge toward the viewer
    double rotationY = 0.0; // turn: + swings the right edge toward the viewer
    double rotation = 0.0;  // in-plane spin, clockwise
    double bendH = 0.0;     // CardBend.h, degrees
    double bendV = 0.0;
    double twist = 0.0;
    double thickness = 0.0; // px, the card extruded behind its face
};

enum class FlightMode
{
    Helicopter, // forward is the level heading; the default
    Free,       // forward follows the look, as a drone camera does
};

// One step of input, already scaled: movement axes in -1..1 (multiplied by the step's distance),
// turns in degrees.
struct Stick
{
    double forward = 0.0; // W (+) / S (-)
    double right = 0.0;   // D (+) / A (-)
    double up = 0.0;      // E (+, rises toward -Y) / Q (-)
    double lookRight = 0.0;
    double lookUp = 0.0;
};

inline constexpr double kMaxPitch = 89.0;
inline constexpr double kPi = 3.14159265358979323846;

double radians(double degrees);
double degrees(double radians);

// Unit vectors: where the view looks, its level heading (the look with the pitch taken out), its
// screen right (always level) and the world's up (-Y).
Vec3 lookDirection(double yaw, double pitch);
Vec3 levelForward(double yaw);
Vec3 levelRight(double yaw);
Vec3 worldUp();

// The heading of a look direction: {yaw, pitch} in degrees, yaw in (-180, 180]. For a camera that
// aims at a target, where the yaw is not stored.
void headingOf(const Vec3 &direction, double *yaw, double *pitch);

// The camera turned (lookRight, lookUp) and then moved `distance` px along the stick. In Helicopter
// mode forward is the level heading; in Free mode it is the look. Right is level and up is the
// world's vertical in both, so E/Q never drift sideways.
CameraPose flyCamera(const CameraPose &pose, const Stick &stick, double distance, FlightMode mode);

// The object moved `distance` px along the stick as seen from a camera heading `viewYaw`: forward
// is away from that camera along the floor, right is its screen right, up the world's. The look
// turns it: lookRight turns its face toward the screen's right (rotationY goes down), lookUp tips
// its top edge away from the viewer (rotationX goes down).
ObjectPose flyObject(const ObjectPose &pose, const Stick &stick, double distance, double viewYaw);

// The object scaled about its centre by `factor` (clamped so it never falls under 1 px).
ObjectPose scaleObject(const ObjectPose &pose, double factor);

// The object bent by drag: `dxDeg` adds to the horizontal bend, `dyDeg` to the vertical one, and
// `twistDeg` to the twist, each clamped to CardBend's range.
ObjectPose bendObject(const ObjectPose &pose, double dxDeg, double dyDeg, double twistDeg);

// The lens after `steps` wheel steps (+ zooms in, 1.1x per step), clamped to a 6 mm .. 600 mm
// equivalent for a frame `height` px tall.
double zoomedLens(double zoom, double steps, double height);

// Cruising speed in px per second: a third of the frame height per second, so a first press
// neither crawls nor jumps whatever the project's size.
double cruiseSpeed(double projectHeight);

// Degrees turned per px dragged in a viewport `viewportHeight` px tall showing a vertical field of
// view of `fovDeg`: a drag over the whole height turns by the field of view, so the picture stays
// under the pointer the way a 360° video player grabs it.
double lookDegreesPerPixel(double viewportHeight, double fovDeg);

// Vertical field of view, degrees, of a lens of `zoom` px over a frame `height` px tall.
double fovFromZoom(double zoom, double height);

// Speed factor after `wheelSteps` steps (1.25x per step), between 1/16 and 16.
double nextSpeedFactor(double factor, double wheelSteps);

// Difference `to - from` wrapped into (-180, 180].
double angleDelta(double from, double to);

// --- The 360° navigator ---------------------------------------------------------------------
// The preview's corner control for looking around 360° video: a map of the whole sphere with the
// view's box on it, a look pad, arrows and a zoom slider (docs/pilot-keyframe-camera.md).

// A heading wrapped into (-180, 180].
double wrapYaw(double yawDeg);
// The lens (px) giving a vertical field of view of `fovDeg` over a frame `height` px tall; the
// inverse of fovFromZoom. The field is kept between 1 and 170 degrees.
double zoomFromFov(double fovDeg, double height);
// The horizontal field of view of a `width` x `height` frame whose vertical field is `fovDeg`.
double horizontalFov(double fovDeg, double width, double height);
// The navigator's map is the picture unrolled: across, the heading over `spanDeg` (360, or 180 for
// a 180° picture) with the front in the middle; down, the pitch from straight up (0) to straight
// down (1). mapX is where a heading sits (a 180° map clamps at its edges), yawFromMapX its inverse.
double mapX(double yawDeg, double spanDeg);
double yawFromMapX(double x, double spanDeg);
double mapY(double pitchDeg);
double pitchFromMapY(double y);
// The look pad: how fast the view turns, degrees per second, for the knob pushed `deflection`
// (0 centre .. 1 rim). A small dead zone, then a square curve, so small pushes aim finely and a
// full push turns at `maxDegPerSecond`.
double padRate(double deflection, double maxDegPerSecond);
// The way a heading faces, for the compass: "front", "right", "behind" or "left".
const char *headingName(double yawDeg);

// --- Flight recording -----------------------------------------------------------------------
// While Record is on and the timeline plays, the pilot samples its pose every frame; when the
// playback stops the samples become keys. Keys are linear (Dafin's default), so the reduction
// below keeps exactly the samples a straight line between kept neighbours would miss.

struct Sample
{
    long long timeUs = 0; // clip-relative, increasing
    CameraPose pose;
};

// Makes each sample's yaw continuous with the one before (350 then 10 reads 350 then 370), so a
// key never spins the long way round.
void unwrapYaw(std::vector<Sample> &samples);

// The samples worth keying: the first and the last always, and between them the fewest a linear
// interpolation of the kept ones reproduces within `tolerancePx` of the eye and `toleranceDeg` of
// yaw and pitch (Ramer-Douglas-Peucker over time). Zoom counts in px like the eye. At most
// `maxKeys`: the tolerances are doubled until it fits. Samples with the same time keep the last.
std::vector<Sample> reduceFlight(const std::vector<Sample> &samples, double tolerancePx,
                                 double toleranceDeg, int maxKeys = 240);

// The pose between two samples at `timeUs`, linear in every channel: what linear keys evaluate to.
CameraPose interpolatePose(const Sample &a, const Sample &b, long long timeUs);

} // namespace drift::pilot
