#include "engine/render3d/scene/PilotFlight.h"

#include "engine/render3d/scene/CardBend.h"

#include <algorithm>
#include <cmath>

namespace drift::pilot {

namespace {

Vec3 add(const Vec3 &a, const Vec3 &b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

Vec3 scaled(const Vec3 &v, double s)
{
    return {v.x * s, v.y * s, v.z * s};
}

double length(const Vec3 &v)
{
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

double clampPitch(double pitch)
{
    return std::clamp(pitch, -kMaxPitch, kMaxPitch);
}

// The stick's movement as a world offset, given the forward it moves along.
Vec3 moveAlong(const Stick &stick, double distance, const Vec3 &forward, const Vec3 &right)
{
    Vec3 move = scaled(forward, stick.forward * distance);
    move = add(move, scaled(right, stick.right * distance));
    move = add(move, scaled(worldUp(), stick.up * distance));
    return move;
}

double lerp(double a, double b, double t)
{
    return a + (b - a) * t;
}

// How far `s` is from the straight line between `a` and `b`: the eye (and lens) in px, the heading
// in degrees.
void deviation(const Sample &a, const Sample &b, const Sample &s, double *px, double *deg)
{
    const CameraPose p = interpolatePose(a, b, s.timeUs);
    const Vec3 d{s.pose.eye.x - p.eye.x, s.pose.eye.y - p.eye.y, s.pose.eye.z - p.eye.z};
    *px = std::max(length(d), std::abs(s.pose.zoom - p.zoom));
    *deg = std::max({std::abs(s.pose.yaw - p.yaw), std::abs(s.pose.pitch - p.pitch),
                     std::abs(s.pose.roll - p.roll)});
}

void simplify(const std::vector<Sample> &samples, size_t first, size_t last, double tolerancePx,
              double toleranceDeg, std::vector<bool> &keep)
{
    // Iterative, so a long recording cannot run the stack out.
    std::vector<std::pair<size_t, size_t>> spans{{first, last}};
    while (!spans.empty()) {
        const auto [a, b] = spans.back();
        spans.pop_back();
        if (b <= a + 1)
            continue;
        size_t worst = 0;
        double worstScore = 0.0;
        for (size_t i = a + 1; i < b; ++i) {
            double px = 0.0;
            double deg = 0.0;
            deviation(samples[a], samples[b], samples[i], &px, &deg);
            // Each channel against its own tolerance; the worst ratio decides.
            const double score = std::max(px / std::max(1e-9, tolerancePx), deg / std::max(1e-9, toleranceDeg));
            if (score > worstScore) {
                worstScore = score;
                worst = i;
            }
        }
        if (worstScore > 1.0) {
            keep[worst] = true;
            spans.push_back({a, worst});
            spans.push_back({worst, b});
        }
    }
}

} // namespace

double radians(double degrees)
{
    return degrees * kPi / 180.0;
}

double degrees(double radians)
{
    return radians * 180.0 / kPi;
}

Vec3 lookDirection(double yaw, double pitch)
{
    // Ry(yaw) · Rx(pitch) · (0, 0, 1), right-handed rotations as QMatrix4x4::rotate makes them.
    const double y = radians(yaw);
    const double p = radians(pitch);
    return {std::cos(p) * std::sin(y), -std::sin(p), std::cos(p) * std::cos(y)};
}

Vec3 levelForward(double yaw)
{
    const double y = radians(yaw);
    return {std::sin(y), 0.0, std::cos(y)};
}

Vec3 levelRight(double yaw)
{
    // Ry(yaw) · (1, 0, 0).
    const double y = radians(yaw);
    return {std::cos(y), 0.0, -std::sin(y)};
}

Vec3 worldUp()
{
    return {0.0, -1.0, 0.0};
}

void headingOf(const Vec3 &direction, double *yaw, double *pitch)
{
    const double len = length(direction);
    if (len <= 1e-12) {
        *yaw = 0.0;
        *pitch = 0.0;
        return;
    }
    const Vec3 d = scaled(direction, 1.0 / len);
    *pitch = degrees(std::asin(std::clamp(-d.y, -1.0, 1.0)));
    *yaw = degrees(std::atan2(d.x, d.z));
}

CameraPose flyCamera(const CameraPose &pose, const Stick &stick, double distance, FlightMode mode)
{
    CameraPose next = pose;
    next.yaw = pose.yaw + stick.lookRight;
    next.pitch = clampPitch(pose.pitch + stick.lookUp);
    const Vec3 forward = mode == FlightMode::Free ? lookDirection(next.yaw, next.pitch) : levelForward(next.yaw);
    next.eye = add(pose.eye, moveAlong(stick, distance, forward, levelRight(next.yaw)));
    return next;
}

ObjectPose flyObject(const ObjectPose &pose, const Stick &stick, double distance, double viewYaw)
{
    ObjectPose next = pose;
    const Vec3 move = moveAlong(stick, distance, levelForward(viewYaw), levelRight(viewYaw));
    next.x += move.x;
    next.y += move.y;
    next.z += move.z;
    next.rotationY -= stick.lookRight;
    next.rotationX -= stick.lookUp;
    return next;
}

ObjectPose scaleObject(const ObjectPose &pose, double factor)
{
    ObjectPose next = pose;
    if (!std::isfinite(factor) || factor <= 0.0)
        return next;
    const double w = std::max(1.0, pose.width * factor);
    const double h = std::max(1.0, pose.height * factor);
    next.x = pose.x + (pose.width - w) * 0.5;
    next.y = pose.y + (pose.height - h) * 0.5;
    next.width = w;
    next.height = h;
    return next;
}

ObjectPose bendObject(const ObjectPose &pose, double dxDeg, double dyDeg, double twistDeg)
{
    ObjectPose next = pose;
    next.bendH = bend::clampBend(pose.bendH + dxDeg);
    next.bendV = bend::clampBend(pose.bendV + dyDeg);
    next.twist = bend::clampTwist(pose.twist + twistDeg);
    return next;
}

// ---- Placing things in the world as the camera sees them -------------------------------------

namespace {

Vec3 sub(const Vec3 &a, const Vec3 &b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

double dot(const Vec3 &a, const Vec3 &b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 cross(const Vec3 &a, const Vec3 &b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

Vec3 normalized(const Vec3 &v, const Vec3 &fallback)
{
    const double l = length(v);
    return l > 1e-12 ? scaled(v, 1.0 / l) : fallback;
}

// Right-handed rotations as QMatrix4x4::rotate makes them.
Vec3 rotX(const Vec3 &v, double deg)
{
    const double c = std::cos(radians(deg));
    const double s = std::sin(radians(deg));
    return {v.x, c * v.y - s * v.z, s * v.y + c * v.z};
}

Vec3 rotY(const Vec3 &v, double deg)
{
    const double c = std::cos(radians(deg));
    const double s = std::sin(radians(deg));
    return {c * v.x + s * v.z, v.y, -s * v.x + c * v.z};
}

Vec3 rotZ(const Vec3 &v, double deg)
{
    const double c = std::cos(radians(deg));
    const double s = std::sin(radians(deg));
    return {c * v.x - s * v.y, s * v.x + c * v.y, v.z};
}

ObjectPose turned(const ObjectPose &pose, const Turn &turn)
{
    ObjectPose out = pose;
    out.rotationX = turn.rotationX;
    out.rotationY = turn.rotationY;
    out.rotation = turn.rotation;
    return out;
}

double tanOf(double deg)
{
    return std::tan(radians(std::clamp(deg, -kMaxSkew, kMaxSkew)));
}

} // namespace

ViewBasis viewBasis(const CameraPose &camera)
{
    // C = Ry(yaw) · Rx(pitch) · Rz(roll): the frame's right and down are C's x and y columns.
    const Vec3 right0 = levelRight(camera.yaw);
    const double y = radians(camera.yaw);
    const double p = radians(camera.pitch);
    const Vec3 down0{std::sin(p) * std::sin(y), std::cos(p), std::sin(p) * std::cos(y)};
    const double c = std::cos(radians(camera.roll));
    const double s = std::sin(radians(camera.roll));
    ViewBasis b;
    b.right = add(scaled(right0, c), scaled(down0, s));
    b.down = add(scaled(right0, -s), scaled(down0, c));
    b.forward = lookDirection(camera.yaw, camera.pitch);
    return b;
}

Vec3 turnVector(const Turn &turn, const Vec3 &v)
{
    return rotX(rotY(rotZ(v, turn.rotation), turn.rotationY), turn.rotationX);
}

Turn turnFacing(const Vec3 &facing, const Vec3 &down)
{
    const Vec3 f = normalized(facing, {0.0, 0.0, -1.0});
    // `down` made square to the face; a down along the face falls back to the world's, then forward.
    Vec3 d = sub(down, scaled(f, dot(down, f)));
    if (length(d) < 1e-6) {
        const Vec3 world{0.0, 1.0, 0.0};
        d = sub(world, scaled(f, dot(world, f)));
        if (length(d) < 1e-6) {
            const Vec3 ahead{0.0, 0.0, 1.0};
            d = sub(ahead, scaled(f, dot(ahead, f)));
        }
    }
    d = normalized(d, {0.0, 1.0, 0.0});
    const Vec3 back = scaled(f, -1.0); // the card's local +Z
    const Vec3 right = cross(d, back);
    // R's columns are the card's x, y and z in the world: R = Rx(a) · Ry(b) · Rz(c).
    const double r02 = back.x;
    const double r12 = back.y;
    const double r22 = back.z;
    const double r00 = right.x;
    const double r01 = d.x;
    const double r11 = d.y;
    const double r21 = d.z;
    Turn t;
    const double b = std::asin(std::clamp(r02, -1.0, 1.0));
    t.rotationY = degrees(b);
    if (std::abs(std::cos(b)) > 1e-6) {
        t.rotationX = degrees(std::atan2(-r12, r22));
        t.rotation = degrees(std::atan2(-r01, r00));
    } else {
        // Face along the world's x: the in-plane turn and the tilt share an axis; keep the turn 0.
        t.rotationX = degrees(std::atan2(r21, r11));
        t.rotation = 0.0;
    }
    return t;
}

Turn turnOf(const ObjectPose &pose)
{
    return {pose.rotationX, pose.rotationY, pose.rotation};
}

Vec3 objectCentre(const ObjectPose &pose)
{
    return {pose.x + pose.width * 0.5, pose.y + pose.height * 0.5, pose.z};
}

ObjectPose withCentre(const ObjectPose &pose, const Vec3 &centre)
{
    ObjectPose out = pose;
    out.x = centre.x - pose.width * 0.5;
    out.y = centre.y - pose.height * 0.5;
    out.z = centre.z;
    return out;
}

double depthOf(const CameraPose &camera, const Vec3 &point)
{
    return dot(sub(point, camera.eye), lookDirection(camera.yaw, camera.pitch));
}

Vec3 pointOnScreen(const CameraPose &camera, double canvasX, double canvasY, double canvasW, double canvasH,
                   double depth)
{
    const ViewBasis b = viewBasis(camera);
    const double k = depth / std::max(1.0, camera.zoom);
    Vec3 p = add(camera.eye, scaled(b.forward, depth));
    p = add(p, scaled(b.right, (canvasX - canvasW * 0.5) * k));
    return add(p, scaled(b.down, (canvasY - canvasH * 0.5) * k));
}

ObjectPose dragObjectAcross(const ObjectPose &pose, const CameraPose &camera, double dxCanvas, double dyCanvas)
{
    const Vec3 centre = objectCentre(pose);
    const double depth = depthOf(camera, centre);
    if (!(depth > 1.0) || !std::isfinite(dxCanvas) || !std::isfinite(dyCanvas))
        return pose;
    const ViewBasis b = viewBasis(camera);
    const double k = depth / std::max(1.0, camera.zoom);
    const Vec3 move = add(scaled(b.right, dxCanvas * k), scaled(b.down, dyCanvas * k));
    return withCentre(pose, add(centre, move));
}

ObjectPose pushObject(const ObjectPose &pose, const CameraPose &camera, double steps, double minDistance)
{
    if (!std::isfinite(steps) || steps == 0.0)
        return pose;
    const double nearest = std::max(1.0, minDistance);
    const Vec3 centre = objectCentre(pose);
    const Vec3 v = sub(centre, camera.eye);
    const double distance = length(v);
    if (!(depthOf(camera, centre) > 1e-6)) {
        // Behind (or level with) the eye: brought round to straight ahead, as far as it was.
        const Vec3 ahead = lookDirection(camera.yaw, camera.pitch);
        return withCentre(pose, add(camera.eye, scaled(ahead, std::max(nearest, distance))));
    }
    const double next = std::clamp(distance * std::pow(1.15, steps), nearest, 1e9);
    return withCentre(pose, add(camera.eye, scaled(v, next / distance)));
}

ObjectPose skewObject(const ObjectPose &pose, double dSkewXDeg, double dSkewYDeg)
{
    ObjectPose out = pose;
    if (std::isfinite(dSkewXDeg))
        out.skewX = std::clamp(pose.skewX + dSkewXDeg, -kMaxSkew, kMaxSkew);
    if (std::isfinite(dSkewYDeg))
        out.skewY = std::clamp(pose.skewY + dSkewYDeg, -kMaxSkew, kMaxSkew);
    return out;
}

ObjectPose skewByEdge(const ObjectPose &pose, int edge, double along)
{
    if (edge < 0 || edge > 3 || !std::isfinite(along) || along == 0.0)
        return pose;
    // The edge's side of the centre: top and left are the - side of their axis.
    const bool horizontalEdge = edge == 0 || edge == 2;
    const double side = (edge == 0 || edge == 3) ? -1.0 : 1.0;
    const double span = std::max(1.0, horizontalEdge ? pose.height : pose.width);
    // About the centre the edge moves side * dTan * span / 2; the centre's own shift by half the
    // way makes it `along` and holds the opposite edge still.
    const double limit = tanOf(kMaxSkew);
    const double before = horizontalEdge ? tanOf(pose.skewX) : tanOf(pose.skewY);
    const double after = std::clamp(before + side * along / span, -limit, limit);
    const double moved = side * (after - before) * span; // the edge's travel, clamp included
    ObjectPose out = pose;
    const double deg = degrees(std::atan(after));
    if (horizontalEdge)
        out.skewX = deg;
    else
        out.skewY = deg;
    const Vec3 axis = turnVector(turnOf(pose), horizontalEdge ? Vec3{1.0, 0.0, 0.0} : Vec3{0.0, 1.0, 0.0});
    return withCentre(out, add(objectCentre(pose), scaled(axis, moved * 0.5)));
}

double dragAlongAxis(const ObjectPose &pose, const CameraPose &camera, int axis, double dxCanvas, double dyCanvas)
{
    const double depth = depthOf(camera, objectCentre(pose));
    if (!(depth > 1.0) || !std::isfinite(dxCanvas) || !std::isfinite(dyCanvas))
        return 0.0;
    const Vec3 a = turnVector(turnOf(pose), axis == 0 ? Vec3{1.0, 0.0, 0.0} : Vec3{0.0, 1.0, 0.0});
    const ViewBasis b = viewBasis(camera);
    // Canvas px per card px along the axis, as the frame shows it near the card's centre.
    const double k = std::max(1.0, camera.zoom) / depth;
    const double sx = dot(a, b.right) * k;
    const double sy = dot(a, b.down) * k;
    const double floor = 0.04 * k * k; // a fifth of the axis' full length, squared
    return (dxCanvas * sx + dyCanvas * sy) / std::max(sx * sx + sy * sy, floor);
}

ObjectPose placeInView(const ObjectPose &pose, const CameraPose &camera, double canvasX, double canvasY,
                       double canvasW, double canvasH, double depth)
{
    const ViewBasis b = viewBasis(camera);
    const Vec3 centre = pointOnScreen(camera, canvasX, canvasY, canvasW, canvasH, std::max(1.0, depth));
    return turned(withCentre(pose, centre), turnFacing(scaled(b.forward, -1.0), b.down));
}

Vec3 objectPoint(const ObjectPose &pose, double u, double v)
{
    const double lx = u * pose.width * 0.5;
    const double ly = v * pose.height * 0.5;
    const Vec3 local{lx + tanOf(pose.skewX) * ly, ly + tanOf(pose.skewY) * lx, 0.0};
    return add(objectCentre(pose), turnVector(turnOf(pose), local));
}

ObjectPose stickOnto(const ObjectPose &pose, const ObjectPose &target, const Vec3 &point, double gap)
{
    const Turn turn = turnOf(target);
    const Vec3 front = turnVector(turn, {0.0, 0.0, -1.0});
    return turned(withCentre(pose, add(point, scaled(front, gap))), turn);
}

std::vector<ObjectPose> arrange(const std::vector<ObjectPose> &cards, const CameraPose &camera,
                                Arrangement arrangement, double canvasW, double canvasH)
{
    std::vector<ObjectPose> out;
    out.reserve(cards.size());
    if (cards.empty())
        return out;
    double w = 1.0;
    double h = 1.0;
    for (const ObjectPose &card : cards) {
        w = std::max(w, card.width);
        h = std::max(h, card.height);
    }
    const Vec3 worldDown{0.0, 1.0, 0.0};
    const Vec3 ahead = levelForward(camera.yaw);
    const Vec3 side = levelRight(camera.yaw);
    const double lens = std::max(1.0, camera.zoom);
    const ViewBasis view = viewBasis(camera);
    const size_t n = cards.size();
    for (size_t i = 0; i < n; ++i) {
        const ObjectPose &card = cards[i];
        Vec3 centre;
        Turn turn;
        switch (arrangement) {
        case Arrangement::Tunnel: {
            // Four cards to a slot (left, right, ceiling, floor), one card-width deep, the first slot
            // half a width ahead so the mouth of the tunnel is in view.
            const double along = w * 0.5 + double(i / 4) * w + w * 0.5;
            const Vec3 axis = add(camera.eye, scaled(ahead, along));
            switch (i % 4) {
            case 0: // left wall, facing right into the tunnel
                centre = add(axis, scaled(side, -w * 0.5));
                turn = turnFacing(side, worldDown);
                break;
            case 1: // right wall
                centre = add(axis, scaled(side, w * 0.5));
                turn = turnFacing(scaled(side, -1.0), worldDown);
                break;
            case 2: // ceiling, facing down; reads upright when you look up
                centre = add(axis, scaled(worldDown, -h * 0.5));
                turn = turnFacing(worldDown, ahead);
                break;
            default: // floor, facing up; reads upright when you look down
                centre = add(axis, scaled(worldDown, h * 0.5));
                turn = turnFacing(scaled(worldDown, -1.0), scaled(ahead, -1.0));
                break;
            }
            break;
        }
        case Arrangement::Ring: {
            const double radius = std::max(lens, double(n) * w * 1.08 / (2.0 * kPi));
            const Vec3 dir = levelForward(camera.yaw + 360.0 * double(i) / double(n));
            centre = add(camera.eye, scaled(dir, radius));
            turn = turnFacing(scaled(dir, -1.0), worldDown);
            break;
        }
        case Arrangement::Wall: {
            const int cols = std::max(1, int(std::ceil(std::sqrt(double(n)))));
            const int rows = int((n + size_t(cols) - 1) / size_t(cols));
            const double cellW = w * 1.08;
            const double cellH = h * 1.08;
            const double fit = std::max(double(cols) * cellW / std::max(1.0, canvasW),
                                        double(rows) * cellH / std::max(1.0, canvasH));
            const double depth = lens * std::max(1.0, fit * 1.05);
            const double cx = (double(int(i) % cols) - double(cols - 1) * 0.5) * cellW;
            const double cy = (double(int(i) / cols) - double(rows - 1) * 0.5) * cellH;
            centre = add(add(add(camera.eye, scaled(view.forward, depth)), scaled(view.right, cx)),
                         scaled(view.down, cy));
            turn = turnFacing(scaled(view.forward, -1.0), view.down);
            break;
        }
        case Arrangement::Row: {
            centre = add(camera.eye, scaled(view.forward, lens * double(i + 1)));
            turn = turnFacing(scaled(view.forward, -1.0), view.down);
            break;
        }
        }
        out.push_back(turned(withCentre(card, centre), turn));
    }
    return out;
}

double zoomedLens(double zoom, double steps, double height)
{
    // zoom = height / 24 mm * focal, the 36 x 24 mm film back SceneCamera3d uses.
    const double perMm = std::max(1.0, height) / 24.0;
    const double next = zoom * std::pow(1.1, steps);
    return std::clamp(next, 6.0 * perMm, 600.0 * perMm);
}

double cruiseSpeed(double projectHeight)
{
    return std::max(1.0, projectHeight) / 3.0;
}

double lookDegreesPerPixel(double viewportHeight, double fovDeg)
{
    return std::clamp(fovDeg, 1.0, 170.0) / std::max(1.0, viewportHeight);
}

double fovFromZoom(double zoom, double height)
{
    return degrees(2.0 * std::atan(std::max(1.0, height) * 0.5 / std::max(1.0, zoom)));
}

double nextSpeedFactor(double factor, double wheelSteps)
{
    const double next = std::max(1e-6, factor) * std::pow(1.25, wheelSteps);
    return std::clamp(next, 1.0 / 16.0, 16.0);
}

double angleDelta(double from, double to)
{
    double d = std::fmod(to - from, 360.0);
    if (d <= -180.0)
        d += 360.0;
    else if (d > 180.0)
        d -= 360.0;
    return d;
}

double wrapYaw(double yawDeg)
{
    return angleDelta(0.0, yawDeg);
}

double zoomFromFov(double fovDeg, double height)
{
    const double fov = std::clamp(std::isfinite(fovDeg) ? fovDeg : 50.0, 1.0, 170.0);
    return std::max(1.0, height) * 0.5 / std::tan(radians(fov) * 0.5);
}

double horizontalFov(double fovDeg, double width, double height)
{
    const double fov = std::clamp(fovDeg, 1.0, 170.0);
    const double aspect = std::max(1.0, width) / std::max(1.0, height);
    return std::min(359.0, degrees(2.0 * std::atan(std::tan(radians(fov) * 0.5) * aspect)));
}

double mapX(double yawDeg, double spanDeg)
{
    const double span = spanDeg <= 180.0 ? 180.0 : 360.0;
    const double x = 0.5 + wrapYaw(yawDeg) / span;
    return span < 360.0 ? std::clamp(x, 0.0, 1.0) : x;
}

double yawFromMapX(double x, double spanDeg)
{
    const double span = spanDeg <= 180.0 ? 180.0 : 360.0;
    return (std::clamp(x, 0.0, 1.0) - 0.5) * span;
}

double mapY(double pitchDeg)
{
    return std::clamp(0.5 - pitchDeg / 180.0, 0.0, 1.0);
}

double pitchFromMapY(double y)
{
    return std::clamp((0.5 - std::clamp(y, 0.0, 1.0)) * 180.0, -kMaxPitch, kMaxPitch);
}

double padRate(double deflection, double maxDegPerSecond)
{
    constexpr double kDeadZone = 0.08;
    const double d = std::clamp(std::abs(deflection), 0.0, 1.0);
    if (d <= kDeadZone)
        return 0.0;
    const double t = (d - kDeadZone) / (1.0 - kDeadZone);
    return (deflection < 0.0 ? -1.0 : 1.0) * t * t * maxDegPerSecond;
}

const char *headingName(double yawDeg)
{
    const double y = wrapYaw(yawDeg);
    if (y > -45.0 && y <= 45.0)
        return "front";
    if (y > 45.0 && y <= 135.0)
        return "right";
    if (y > -135.0 && y <= -45.0)
        return "left";
    return "behind";
}

void unwrapYaw(std::vector<Sample> &samples)
{
    for (size_t i = 1; i < samples.size(); ++i)
        samples[i].pose.yaw = samples[i - 1].pose.yaw + angleDelta(samples[i - 1].pose.yaw, samples[i].pose.yaw);
}

CameraPose interpolatePose(const Sample &a, const Sample &b, long long timeUs)
{
    const long long span = b.timeUs - a.timeUs;
    const double t = span > 0 ? std::clamp(double(timeUs - a.timeUs) / double(span), 0.0, 1.0) : 1.0;
    CameraPose p;
    p.eye = {lerp(a.pose.eye.x, b.pose.eye.x, t), lerp(a.pose.eye.y, b.pose.eye.y, t),
             lerp(a.pose.eye.z, b.pose.eye.z, t)};
    p.yaw = lerp(a.pose.yaw, b.pose.yaw, t);
    p.pitch = lerp(a.pose.pitch, b.pose.pitch, t);
    p.roll = lerp(a.pose.roll, b.pose.roll, t);
    p.zoom = lerp(a.pose.zoom, b.pose.zoom, t);
    return p;
}

std::vector<Sample> reduceFlight(const std::vector<Sample> &input, double tolerancePx, double toleranceDeg,
                                 int maxKeys)
{
    // Sorted by time, one sample per time (the last one taken there wins).
    std::vector<Sample> samples;
    samples.reserve(input.size());
    for (const Sample &s : input) {
        if (!samples.empty() && s.timeUs <= samples.back().timeUs) {
            if (s.timeUs == samples.back().timeUs)
                samples.back() = s;
            continue;
        }
        samples.push_back(s);
    }
    if (samples.size() <= 2)
        return samples;

    maxKeys = std::max(2, maxKeys);
    double px = std::max(1e-6, tolerancePx);
    double deg = std::max(1e-6, toleranceDeg);
    for (int attempt = 0; attempt < 40; ++attempt) {
        std::vector<bool> keep(samples.size(), false);
        keep.front() = true;
        keep.back() = true;
        simplify(samples, 0, samples.size() - 1, px, deg, keep);
        const int kept = int(std::count(keep.begin(), keep.end(), true));
        if (kept <= maxKeys || attempt == 39) {
            std::vector<Sample> out;
            out.reserve(size_t(kept));
            for (size_t i = 0; i < samples.size(); ++i) {
                if (keep[i])
                    out.push_back(samples[i]);
            }
            return out;
        }
        px *= 2.0;
        deg *= 2.0;
    }
    return {samples.front(), samples.back()};
}

} // namespace drift::pilot
