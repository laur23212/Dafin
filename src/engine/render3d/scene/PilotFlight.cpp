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
