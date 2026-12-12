#include "engine/render3d/scene/CameraMoves.h"

#include <algorithm>
#include <cmath>

namespace drift::pilot {

namespace {

Vec3 add(const Vec3 &a, const Vec3 &b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

Vec3 sub(const Vec3 &a, const Vec3 &b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

Vec3 scaled(const Vec3 &v, double s)
{
    return {v.x * s, v.y * s, v.z * s};
}

double length(const Vec3 &v)
{
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

Vec3 lerp3(const Vec3 &a, const Vec3 &b, double t)
{
    return add(a, scaled(sub(b, a), t));
}

// The level part of a vector (y dropped), unit, or `fallback` when it has none.
Vec3 levelUnit(const Vec3 &v, const Vec3 &fallback)
{
    const Vec3 h{v.x, 0.0, v.z};
    const double l = length(h);
    return l > 1e-9 ? scaled(h, 1.0 / l) : fallback;
}

double levelLength(const Vec3 &v)
{
    return std::sqrt(v.x * v.x + v.z * v.z);
}

double clamp01(double v)
{
    return std::clamp(v, 0.0, 1.0);
}

double smoothstep(double edge0, double edge1, double x)
{
    if (edge1 <= edge0)
        return x < edge0 ? 0.0 : 1.0;
    const double t = clamp01((x - edge0) / (edge1 - edge0));
    return t * t * (3.0 - 2.0 * t);
}

double clampPitch(double pitch)
{
    return std::clamp(pitch, -kMaxPitch, kMaxPitch);
}

// The lens limits SceneCamera3d's film back gives, 6 mm .. 600 mm (PilotFlight's zoomedLens).
double lensMin(double height)
{
    return 6.0 * std::max(1.0, height) / 24.0;
}

double lensMax(double height)
{
    return 600.0 * std::max(1.0, height) / 24.0;
}

// A pose looking from `eye` at `target`; when the two meet, the previous heading is kept.
void aim(CameraPose &pose, const Vec3 &target, double fallbackYaw, double fallbackPitch)
{
    const Vec3 d = sub(target, pose.eye);
    if (length(d) < 1e-6) {
        pose.yaw = fallbackYaw;
        pose.pitch = fallbackPitch;
        return;
    }
    headingOf(d, &pose.yaw, &pose.pitch);
    pose.pitch = clampPitch(pose.pitch);
}

// The heading (yaw, pitch) of a direction, pitch clamped.
void headingClamped(const Vec3 &d, double *yaw, double *pitch)
{
    headingOf(d, yaw, pitch);
    *pitch = clampPitch(*pitch);
}

// ---- A smooth path through points: centripetal Catmull-Rom, walked by arc length --------------

class RoutePath
{
public:
    explicit RoutePath(std::vector<Vec3> points)
    {
        // Points closer than a px to the one before add nothing and would divide by zero. Each
        // given point remembers which kept point it is (a dropped one: the one before it).
        std::vector<Vec3> p;
        std::vector<size_t> keptAs;
        for (const Vec3 &q : points) {
            if (p.empty() || pilot_length(sub(q, p.back())) > 1.0)
                p.push_back(q);
            keptAs.push_back(p.size() - 1);
        }
        if (p.size() < 2) {
            m_poly = p;
            m_cum.assign(p.size(), 0.0);
            m_knots.assign(points.size(), 0.0);
            return;
        }
        // Ends extended by reflection, so the path leaves the first point toward the second.
        std::vector<Vec3> ext;
        ext.push_back(sub(scaled(p[0], 2.0), p[1]));
        ext.insert(ext.end(), p.begin(), p.end());
        ext.push_back(sub(scaled(p.back(), 2.0), p[p.size() - 2]));
        constexpr int kSteps = 96;
        for (size_t i = 1; i + 2 < ext.size(); ++i) {
            for (int s = 0; s < kSteps; ++s)
                m_poly.push_back(segment(ext[i - 1], ext[i], ext[i + 1], ext[i + 2], double(s) / kSteps));
        }
        m_poly.push_back(p.back());
        m_cum.assign(m_poly.size(), 0.0);
        for (size_t i = 1; i < m_poly.size(); ++i)
            m_cum[i] = m_cum[i - 1] + pilot_length(sub(m_poly[i], m_poly[i - 1]));
        // Kept point k starts segment k, kSteps polyline points each.
        for (size_t i = 0; i < points.size(); ++i)
            m_knots.push_back(m_cum[std::min(m_cum.size() - 1, keptAs[i] * size_t(kSteps))]);
    }

    // How far along the path each given point is, px.
    const std::vector<double> &knots() const { return m_knots; }

    double total() const { return m_cum.empty() ? 0.0 : m_cum.back(); }

    // The point `s` px along the path (clamped to its ends).
    Vec3 at(double s) const
    {
        if (m_poly.empty())
            return {};
        if (m_poly.size() == 1 || s <= 0.0)
            return m_poly.front();
        if (s >= m_cum.back())
            return m_poly.back();
        const auto it = std::upper_bound(m_cum.begin(), m_cum.end(), s);
        const size_t i = size_t(it - m_cum.begin());
        const double span = m_cum[i] - m_cum[i - 1];
        const double t = span > 1e-12 ? (s - m_cum[i - 1]) / span : 0.0;
        return lerp3(m_poly[i - 1], m_poly[i], t);
    }

    // The direction of travel at `s` (unit), from a short chord.
    Vec3 tangent(double s) const
    {
        const double len = total();
        const double h = std::max(1.0, len * 0.004);
        const double a = std::clamp(s - h, 0.0, len);
        const double b = std::clamp(s + h, 0.0, len);
        const Vec3 d = sub(at(b), at(a));
        const double l = pilot_length(d);
        return l > 1e-9 ? scaled(d, 1.0 / l) : Vec3{0.0, 0.0, 1.0};
    }

private:
    static double pilot_length(const Vec3 &v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

    // Barry and Goldman's pyramid, alpha 0.5 (centripetal: no cusps, no loops).
    static Vec3 segment(const Vec3 &p0, const Vec3 &p1, const Vec3 &p2, const Vec3 &p3, double u)
    {
        const auto knot = [](double t, const Vec3 &a, const Vec3 &b) {
            return t + std::max(1e-6, std::sqrt(pilot_length(sub(b, a))));
        };
        const double t0 = 0.0;
        const double t1 = knot(t0, p0, p1);
        const double t2 = knot(t1, p1, p2);
        const double t3 = knot(t2, p2, p3);
        const double t = t1 + (t2 - t1) * u;
        const auto mix = [](const Vec3 &a, const Vec3 &b, double ta, double tb, double tt) {
            return add(scaled(a, (tb - tt) / (tb - ta)), scaled(b, (tt - ta) / (tb - ta)));
        };
        const Vec3 a1 = mix(p0, p1, t0, t1, t);
        const Vec3 a2 = mix(p1, p2, t1, t2, t);
        const Vec3 a3 = mix(p2, p3, t2, t3, t);
        const Vec3 b1 = mix(a1, a2, t0, t2, t);
        const Vec3 b2 = mix(a2, a3, t1, t3, t);
        return mix(b1, b2, t1, t2, t);
    }

    std::vector<Vec3> m_poly;
    std::vector<double> m_cum;
    std::vector<double> m_knots;
};

// The FPV bank: roll follows how fast the heading turns (a right turn dips the right side, roll +),
// smoothed, as a quad leans into a turn.
void bankIntoTurns(std::vector<Sample> &samples, double amount, double rate)
{
    const size_t n = samples.size();
    if (n < 3 || amount == 0.0)
        return;
    const int half = std::max(1, int(std::lround(0.15 * rate)));
    std::vector<double> roll(n, 0.0);
    for (size_t i = 0; i < n; ++i) {
        const size_t a = i >= size_t(half) ? i - size_t(half) : 0;
        const size_t b = std::min(n - 1, i + size_t(half));
        const double dt = double(samples[b].timeUs - samples[a].timeUs) / 1e6;
        const double yawRate = dt > 1e-9 ? (samples[b].pose.yaw - samples[a].pose.yaw) / dt : 0.0;
        roll[i] = std::clamp(amount * 0.3 * yawRate, -55.0, 55.0);
    }
    // A short moving average, so the bank settles in rather than snapping.
    const int smooth = std::max(1, int(std::lround(0.1 * rate)));
    for (size_t i = 0; i < n; ++i) {
        const size_t a = i >= size_t(smooth) ? i - size_t(smooth) : 0;
        const size_t b = std::min(n - 1, i + size_t(smooth));
        double sum = 0.0;
        for (size_t j = a; j <= b; ++j)
            sum += roll[j];
        samples[i].pose.roll += sum / double(b - a + 1);
    }
}

} // namespace

double moveEase(MoveEase ease, double fraction)
{
    const double t = clamp01(fraction);
    switch (ease) {
    case MoveEase::Linear:
        return t;
    case MoveEase::EaseIn:
        return t * t;
    case MoveEase::EaseOut:
        return 1.0 - (1.0 - t) * (1.0 - t);
    case MoveEase::Smooth:
        break;
    }
    // Sine in-out: no jolt at either end, the speed peaks in the middle.
    return 0.5 - 0.5 * std::cos(kPi * t);
}

std::vector<Vec3> simplifyStroke(const std::vector<Vec3> &stroke, double tolerance, int maxPoints)
{
    std::vector<Vec3> p;
    for (const Vec3 &q : stroke) {
        if (!std::isfinite(q.x) || !std::isfinite(q.y) || !std::isfinite(q.z))
            continue;
        if (p.empty() || length(sub(q, p.back())) > 1.0)
            p.push_back(q);
    }
    if (p.size() <= 2)
        return p;
    maxPoints = std::max(2, maxPoints);
    // Distance of `q` from the segment a-b.
    const auto off = [](const Vec3 &a, const Vec3 &b, const Vec3 &q) {
        const Vec3 ab = sub(b, a);
        const double l2 = ab.x * ab.x + ab.y * ab.y + ab.z * ab.z;
        double t = 0.0;
        if (l2 > 1e-12)
            t = std::clamp((sub(q, a).x * ab.x + sub(q, a).y * ab.y + sub(q, a).z * ab.z) / l2, 0.0, 1.0);
        return length(sub(q, add(a, scaled(ab, t))));
    };
    double tol = std::max(1e-6, tolerance);
    for (int attempt = 0; attempt < 40; ++attempt) {
        std::vector<bool> keep(p.size(), false);
        keep.front() = true;
        keep.back() = true;
        std::vector<std::pair<size_t, size_t>> spans{{0, p.size() - 1}};
        while (!spans.empty()) {
            const auto [a, b] = spans.back();
            spans.pop_back();
            size_t worst = 0;
            double worstOff = 0.0;
            for (size_t i = a + 1; i < b; ++i) {
                const double d = off(p[a], p[b], p[i]);
                if (d > worstOff) {
                    worstOff = d;
                    worst = i;
                }
            }
            if (worstOff > tol) {
                keep[worst] = true;
                spans.push_back({a, worst});
                spans.push_back({worst, b});
            }
        }
        if (int(std::count(keep.begin(), keep.end(), true)) <= maxPoints || attempt == 39) {
            std::vector<Vec3> out;
            for (size_t i = 0; i < p.size(); ++i) {
                if (keep[i])
                    out.push_back(p[i]);
            }
            return out;
        }
        tol *= 1.5;
    }
    return {p.front(), p.back()};
}

MovePlan planMove(MoveKind kind, const MoveSettings &s, const MoveInput &in)
{
    MovePlan plan;
    const CameraPose start = in.start;
    const double T = std::clamp(std::isfinite(s.seconds) ? s.seconds : 5.0, 0.05, 600.0);
    const double rate = std::clamp(std::isfinite(in.sampleRate) ? in.sampleRate : 60.0, 4.0, 240.0);
    const double lens = std::max(1.0, start.zoom);

    // The subject, and the distance every "how far" is measured against.
    const auto subjectAt = [&](double t) -> Vec3 {
        if (in.subject)
            return in.subject(t);
        return add(start.eye, scaled(lookDirection(start.yaw, start.pitch), lens));
    };
    const Vec3 S0 = subjectAt(0.0);
    const Vec3 rel0 = sub(start.eye, S0);
    double D = length(rel0);
    if (!(D > 1.0))
        D = lens;
    plan.distance = D;

    if (kind == MoveKind::OrbitHandoff && !in.second) {
        plan.error = "Pick a second subject for the orbit to hand off to";
        return plan;
    }
    if (kind == MoveKind::DrawnPath && in.path.empty()) {
        plan.error = "Add points: click in the picture (the Top view is easiest), or sketch with Freehand";
        return plan;
    }
    if (kind == MoveKind::FpvRoute && in.route.empty() && !in.subject) {
        plan.error = "Click route points in the picture, or pick a subject to fly past";
        return plan;
    }

    const Vec3 up = worldUp();
    const Vec3 heading = levelForward(start.yaw);
    const Vec3 headingRight = levelRight(start.yaw);
    const double side = s.side < 0.0 ? -1.0 : 1.0;

    // The orbit's start: the level radius, the height (y offset, - above the subject) and the angle
    // round the subject, rel = (r sin a, h, r cos a). A camera right over its subject has no level
    // radius: it starts half the distance back along its heading.
    double r0 = levelLength(rel0);
    const double h0 = rel0.y;
    double a0 = std::atan2(rel0.x, rel0.z);
    if (r0 < 0.05 * D) {
        r0 = 0.5 * D;
        a0 = std::atan2(-heading.x, -heading.z);
    }
    const auto orbitPoint = [](const Vec3 &centre, double r, double a, double h) {
        return Vec3{centre.x + r * std::sin(a), centre.y + h, centre.z + r * std::cos(a)};
    };
    // Moving right round the subject turns the angle down (rel's derivative is minus the view's right).
    const double turnRad = -side * radians(s.angle);

    const int count = std::max(2, int(std::ceil(T * rate))) + 1;
    std::vector<Sample> samples(static_cast<size_t>(count));
    double tilt = std::clamp(s.tilt, -kMaxPitch, kMaxPitch);

    for (int i = 0; i < count; ++i) {
        const double f = double(i) / double(count - 1); // time fraction
        const double t = f * T;                          // seconds
        const double u = moveEase(s.ease, f);            // eased progress
        const Vec3 S = subjectAt(t);
        CameraPose p = start;
        bool aimed = false;
        switch (kind) {
        case MoveKind::Orbit:
            p.eye = orbitPoint(S, r0, a0 + turnRad * u, h0);
            aimed = true;
            break;
        case MoveKind::OrbitHandoff: {
            // The centre slides from one subject to the other through the middle of the move while
            // the angle keeps turning, so one orbit flows into the next without a stop.
            const double w = smoothstep(0.2, 0.8, f);
            const Vec3 C = lerp3(S, in.second(t), w);
            p.eye = orbitPoint(C, r0, a0 + turnRad * u, h0);
            aim(p, C, start.yaw, start.pitch);
            break;
        }
        case MoveKind::Spiral:
            p.eye = orbitPoint(S, r0, a0 + turnRad * u, h0 - s.rise * D * u);
            aimed = true;
            break;
        case MoveKind::Arc:
            p.eye = orbitPoint(S, r0 * (1.0 - std::clamp(s.travel, 0.0, 0.9) * u), a0 + turnRad * u, h0);
            aimed = true;
            break;
        case MoveKind::Parallax: {
            // Sideways on the line square to the subject: the distance changes a little, which is
            // what makes near and far slide against each other.
            const Vec3 across = levelRight(std::atan2(-rel0.x, -rel0.z) * 180.0 / kPi);
            p.eye = add(start.eye, scaled(levelLength(rel0) > 1e-6 ? across : headingRight, side * s.travel * D * u));
            aimed = true;
            break;
        }
        case MoveKind::Dronie: {
            const Vec3 away = levelUnit(rel0, scaled(heading, -1.0));
            p.eye = add(start.eye, add(scaled(away, s.travel * D * u), scaled(up, s.rise * D * u)));
            aimed = true;
            break;
        }
        case MoveKind::ReverseReveal:
            p.eye = add(start.eye, add(scaled(heading, -s.travel * D * u), scaled(up, s.rise * D * u)));
            break;
        case MoveKind::ForwardTiltUp:
            p.eye = add(start.eye, scaled(heading, s.travel * D * u));
            p.pitch = clampPitch(tilt + (0.0 - tilt) * u);
            break;
        case MoveKind::PanReveal:
            p.eye = add(start.eye, scaled(heading, s.travel * D * u));
            p.yaw = start.yaw + side * s.angle * u;
            break;
        case MoveKind::Track:
            // The offset to the subject is kept as it moves, plus a slide alongside.
            p.eye = add(add(start.eye, sub(S, S0)), scaled(headingRight, side * s.travel * D * u));
            aimed = true;
            break;
        case MoveKind::FlyOver:
            break; // below: it needs to know where it passes the subject
        case MoveKind::TopDownRise: {
            const double above = std::max(S0.y - start.eye.y, 0.6 * D);
            p.eye = add(S, scaled(up, above + s.rise * D * u));
            p.yaw = start.yaw + side * s.angle * u;
            p.pitch = -kMaxPitch;
            break;
        }
        case MoveKind::Boom:
            p.eye = add(start.eye, scaled(up, side * s.rise * D * u));
            aimed = true;
            break;
        case MoveKind::PushIn: {
            const Vec3 toward = scaled(sub(S0, start.eye), 1.0 / D);
            p.eye = add(add(start.eye, sub(S, S0)), scaled(toward, std::clamp(s.travel, 0.0, 0.95) * D * u));
            aimed = true;
            break;
        }
        case MoveKind::PullOut: {
            const Vec3 toward = scaled(sub(S0, start.eye), 1.0 / D);
            p.eye = add(add(start.eye, sub(S, S0)), scaled(toward, -std::max(0.0, s.travel) * D * u));
            aimed = true;
            break;
        }
        case MoveKind::DollyZoom: {
            // In (+): forward and zoom out; out (-): back and zoom in. The lens follows the distance
            // exactly (lens / distance stays the same), so the subject keeps its size on screen.
            const double ratioLo = lensMin(in.frameHeight) / lens;
            const double ratioHi = lensMax(in.frameHeight) / lens;
            double travel = std::max(0.0, s.travel);
            travel = side > 0.0 ? std::min({travel, 0.9, 1.0 - ratioLo}) : std::min(travel, ratioHi - 1.0);
            travel = std::max(0.0, travel);
            const double dist = D * (1.0 - side * travel * u);
            const Vec3 toward = scaled(sub(S0, start.eye), 1.0 / D);
            p.eye = sub(S, scaled(toward, dist));
            p.zoom = std::clamp(lens * dist / D, lensMin(in.frameHeight), lensMax(in.frameHeight));
            aimed = true;
            break;
        }
        case MoveKind::FpvRoute:
        case MoveKind::FpvDive:
        case MoveKind::DrawnPath:
            break; // below: along a path
        case MoveKind::NinjaWalk: {
            const double walked = std::max(0.0, s.metres) * 100.0;
            // Steps at 1.8 a second, softened: a centimetre or so of float that breathes in and out
            // with the walk, never at its ends.
            const double env = smoothstep(0.0, 0.12, f) * smoothstep(0.0, 0.12, 1.0 - f);
            const double a = std::max(0.0, s.amount) * env;
            const double w = 2.0 * kPi * 1.8 * t;
            p.eye = add(start.eye, scaled(heading, walked * u));
            p.eye = add(p.eye, scaled(up, a * 1.2 * std::sin(w)));
            p.eye = add(p.eye, scaled(headingRight, a * 0.8 * std::sin(0.5 * w)));
            p.roll = start.roll + a * 0.35 * std::sin(0.5 * w + 0.6);
            p.yaw = start.yaw + a * 0.25 * std::sin(2.0 * kPi * 0.23 * t);
            p.pitch = clampPitch(start.pitch + a * 0.15 * std::sin(w + 1.1));
            break;
        }
        case MoveKind::WhipPan: {
            // Twice-smoothed: still at both ends, a blur of speed in the middle.
            const double whip = smoothstep(0.0, 1.0, smoothstep(0.0, 1.0, f));
            p.yaw = start.yaw + side * s.angle * whip;
            break;
        }
        }
        if (aimed)
            aim(p, S, start.yaw, start.pitch);
        samples[size_t(i)].timeUs = (long long)std::llround(t * 1e6);
        samples[size_t(i)].pose = p;
    }

    if (kind == MoveKind::FlyOver) {
        // Straight at the subject on the level, as far past it as asked, rising to pass over it
        // by the middle; the camera looks at it until it is right below, then tilts up to show what
        // lies beyond.
        const Vec3 toward = levelUnit(sub(S0, start.eye), heading);
        const double before = std::max(levelLength(sub(S0, start.eye)), 0.0);
        const double beyond = std::max(0.0, s.travel) * std::max(before, 0.3 * D);
        const double passY = std::min(start.eye.y, S0.y - std::max(0.05, s.rise) * D);
        double flyYaw = 0.0;
        double unused = 0.0;
        headingOf(toward, &flyYaw, &unused);
        flyYaw = start.yaw + angleDelta(start.yaw, flyYaw);
        int passed = -1;
        for (int i = 0; i < count; ++i) {
            const double f = double(i) / double(count - 1);
            const double u = moveEase(s.ease, f);
            CameraPose &p = samples[size_t(i)].pose;
            p.eye = add(start.eye, scaled(toward, (before + beyond) * u));
            p.eye.y = start.eye.y + (passY - start.eye.y) * smoothstep(0.0, 0.5, u);
            p.yaw = flyYaw;
            const Vec3 S = subjectAt(f * T);
            const Vec3 d = sub(S, p.eye);
            const double ahead = d.x * toward.x + d.z * toward.z;
            if (passed < 0 && ahead > 1e-6) {
                double y = 0.0;
                headingClamped(d, &y, &p.pitch);
            } else {
                if (passed < 0)
                    passed = i;
                p.pitch = -kMaxPitch;
            }
        }
        if (passed >= 0 && passed < count - 1) {
            for (int i = passed; i < count; ++i) {
                const double g = smoothstep(0.0, 1.0, double(i - passed) / double(count - 1 - passed));
                samples[size_t(i)].pose.pitch = clampPitch(-kMaxPitch + (start.pitch + kMaxPitch) * g);
            }
        }
    }

    if (kind == MoveKind::FpvDive) {
        // Off the edge: level at first, steepest in the middle, pulled out level at the bottom. The
        // path is exact, so the look follows its true slope (level at both ends).
        const double run = std::max(0.05, s.travel) * D;
        const double drop = std::max(0.0, s.rise) * D;
        for (int i = 0; i < count; ++i) {
            const double g = moveEase(s.ease, double(i) / double(count - 1));
            CameraPose &p = samples[size_t(i)].pose;
            p.eye = add(start.eye, scaled(heading, run * g));
            p.eye.y = start.eye.y + drop * smoothstep(0.0, 1.0, g);
            const Vec3 slope = add(scaled(heading, run), Vec3{0.0, drop * 6.0 * g * (1.0 - g), 0.0});
            double yaw = 0.0;
            headingClamped(slope, &yaw, &p.pitch);
            p.yaw = start.yaw;
        }
    }

    if (kind == MoveKind::FpvRoute) {
        std::vector<Vec3> points{start.eye};
        if (!in.route.empty()) {
            points.insert(points.end(), in.route.begin(), in.route.end());
        } else {
            // No route: a swoop past the subject's side and on beyond it.
            const Vec3 toward = levelUnit(sub(S0, start.eye), heading);
            const Vec3 across{toward.z, 0.0, -toward.x}; // the level right of `toward`
            points.push_back(add(add(S0, scaled(across, side * 0.5 * D)), scaled(up, 0.1 * D)));
            points.push_back(add(add(S0, scaled(toward, 0.7 * D)), scaled(up, 0.25 * D)));
        }
        const RoutePath path(points);
        const double L = path.total();
        if (!(L > 1.0)) {
            plan.error = "The route is too short to fly";
            return plan;
        }
        for (int i = 0; i < count; ++i) {
            const double f = double(i) / double(count - 1);
            const double along = L * moveEase(s.ease, f);
            CameraPose &p = samples[size_t(i)].pose;
            p.eye = path.at(along);
            double yaw = 0.0;
            double pitch = 0.0;
            headingClamped(path.tangent(along), &yaw, &pitch);
            p.yaw = yaw;
            // An FPV camera is mounted tilted; the look leads the path a little less steeply.
            p.pitch = clampPitch(pitch * 0.85 + tilt);
            p.roll = start.roll;
        }
    }

    if (kind == MoveKind::DrawnPath) {
        std::vector<Vec3> points{start.eye};
        for (const PathPoint &q : in.path)
            points.push_back(q.at);
        const RoutePath path(points);
        const double L = path.total();
        if (!(L > 1.0)) {
            plan.error = "The path is too short to fly: add a point farther away";
            return plan;
        }
        const std::vector<double> &knots = path.knots();
        // Each knot's look for PerPoint: the start's own, a point's own, else along the path there.
        std::vector<double> knotYaw(points.size(), start.yaw);
        std::vector<double> knotPitch(points.size(), start.pitch);
        for (size_t k = 1; k < points.size(); ++k) {
            const PathPoint &q = in.path[k - 1];
            if (q.ownLook) {
                knotYaw[k] = q.yaw;
                knotPitch[k] = clampPitch(q.pitch);
            } else {
                headingClamped(path.tangent(knots[k]), &knotYaw[k], &knotPitch[k]);
            }
            // Turn the short way from the knot before.
            knotYaw[k] = knotYaw[k - 1] + angleDelta(knotYaw[k - 1], knotYaw[k]);
        }
        for (int i = 0; i < count; ++i) {
            const double f = double(i) / double(count - 1);
            const double along = L * moveEase(s.ease, f);
            CameraPose &p = samples[size_t(i)].pose;
            p.eye = path.at(along);
            p.roll = start.roll;
            switch (in.pathLook) {
            case PathLook::Along: {
                double yaw = 0.0;
                double pitch = 0.0;
                headingClamped(path.tangent(along), &yaw, &pitch);
                p.yaw = yaw;
                p.pitch = clampPitch(pitch * 0.85 + tilt);
                break;
            }
            case PathLook::Subject:
                aim(p, subjectAt(f * T), start.yaw, start.pitch);
                break;
            case PathLook::Fixed:
                p.yaw = start.yaw;
                p.pitch = start.pitch;
                break;
            case PathLook::PerPoint: {
                size_t k = 0;
                while (k + 2 < knots.size() && knots[k + 1] <= along)
                    ++k;
                const double span = knots[k + 1] - knots[k];
                const double g = span > 1e-9 ? smoothstep(0.0, 1.0, (along - knots[k]) / span) : 1.0;
                p.yaw = knotYaw[k] + (knotYaw[k + 1] - knotYaw[k]) * g;
                p.pitch = clampPitch(knotPitch[k] + (knotPitch[k + 1] - knotPitch[k]) * g);
                break;
            }
            }
        }
        // When the camera passes each point: the eased progress inverted, by halving.
        for (size_t k = 1; k < knots.size(); ++k) {
            const double target = knots[k] / L;
            double lo = 0.0;
            double hi = 1.0;
            for (int it = 0; it < 60; ++it) {
                const double mid = 0.5 * (lo + hi);
                if (moveEase(s.ease, mid) < target)
                    lo = mid;
                else
                    hi = mid;
            }
            plan.pointTimesUs.push_back((long long)std::llround(0.5 * (lo + hi) * T * 1e6));
        }
    }

    // Continuous turns: the first heading nearest the start's, then no jumps of a whole turn.
    samples[0].pose.yaw = start.yaw + angleDelta(start.yaw, samples[0].pose.yaw);
    unwrapYaw(samples);

    const bool banks = kind == MoveKind::FpvRoute || (kind == MoveKind::DrawnPath && in.pathLook == PathLook::Along);
    if (banks)
        bankIntoTurns(samples, std::max(0.0, s.amount), rate);

    plan.aimsAtSubject = kind != MoveKind::OrbitHandoff && kind != MoveKind::ReverseReveal && kind != MoveKind::ForwardTiltUp
                         && kind != MoveKind::PanReveal && kind != MoveKind::TopDownRise
                         && kind != MoveKind::FpvRoute && kind != MoveKind::FpvDive && kind != MoveKind::NinjaWalk
                         && kind != MoveKind::WhipPan && kind != MoveKind::FlyOver
                         && (kind != MoveKind::DrawnPath || in.pathLook == PathLook::Subject);
    plan.usesRoll = banks || kind == MoveKind::NinjaWalk;
    plan.usesLens = kind == MoveKind::DollyZoom;

    double tolPx = 1.0;
    double tolDeg = 0.25;
    int maxKeys = 240;
    if (kind == MoveKind::NinjaWalk) {
        // The float is a few px: finer keys, and room for them on a long walk (20 a second).
        tolPx = 0.15;
        tolDeg = 0.03;
        maxKeys = std::max(240, int(std::ceil(20.0 * T)));
    } else if (kind == MoveKind::WhipPan) {
        tolDeg = 0.2;
    }
    plan.keys = reduceFlight(samples, tolPx, tolDeg, maxKeys);
    plan.samples = std::move(samples);
    return plan;
}

// ---- The move's map ------------------------------------------------------------------------------

MoveMap moveMap(const MovePlan &plan, const CameraPose &start, const std::vector<Vec3> &marks, int maxPoints)
{
    const Vec3 forward = levelForward(start.yaw);
    const Vec3 right = levelRight(start.yaw);
    // From above: right across, the heading up. From the side: the heading across, up up.
    const auto topOf = [&](const Vec3 &p) {
        const Vec3 d = sub(p, start.eye);
        return MapPoint{d.x * right.x + d.z * right.z, -(d.x * forward.x + d.z * forward.z)};
    };
    const auto sideOf = [&](const Vec3 &p) {
        const Vec3 d = sub(p, start.eye);
        return MapPoint{d.x * forward.x + d.z * forward.z, d.y};
    };
    MoveMap map;
    const size_t n = plan.samples.size();
    const size_t gaps = size_t(std::max(2, maxPoints) - 1);
    const size_t step = std::max<size_t>(1, (n + gaps - 1) / gaps); // at most maxPoints with the last
    std::vector<size_t> picks;
    for (size_t i = 0; i < n; i += step)
        picks.push_back(i);
    if (n > 0 && (picks.empty() || picks.back() != n - 1))
        picks.push_back(n - 1);

    const auto build = [&](MoveMapView &view, const auto &to) {
        std::vector<MapPoint *> all;
        for (size_t i : picks)
            view.path.push_back(to(plan.samples[i].pose.eye));
        for (const Sample &k : plan.keys)
            view.keys.push_back(to(k.pose.eye));
        for (const Vec3 &m : marks)
            view.marks.push_back(to(m));
        view.start = to(start.eye);
        for (MapPoint &p : view.path)
            all.push_back(&p);
        for (MapPoint &p : view.keys)
            all.push_back(&p);
        for (MapPoint &p : view.marks)
            all.push_back(&p);
        all.push_back(&view.start);
        double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
        for (const MapPoint *p : all) {
            x0 = std::min(x0, p->x);
            x1 = std::max(x1, p->x);
            y0 = std::min(y0, p->y);
            y1 = std::max(y1, p->y);
        }
        // One scale for both axes, never so small that a still camera fills the box; centred, with
        // a margin for the marks drawn round the points.
        const double span = std::max({x1 - x0, y1 - y0, 1.0, 0.05 * std::max(1.0, plan.distance)});
        const double k = 0.84 / span;
        const double cx = 0.5 * (x0 + x1);
        const double cy = 0.5 * (y0 + y1);
        for (MapPoint *p : all) {
            p->x = 0.5 + (p->x - cx) * k;
            p->y = 0.5 + (p->y - cy) * k;
        }
    };
    build(map.top, topOf);
    build(map.side, sideOf);
    return map;
}

// ---- The catalogue ------------------------------------------------------------------------------

namespace {

MoveParam secondsParam(double value)
{
    return {"seconds", "Length", 0.2, 60.0, value, 0.1, "s"};
}

std::vector<MoveInfo> buildCatalogue()
{
    const MoveParam leftRight{"side", "Direction", -1.0, 1.0, 1.0, 2.0, "", "Left", "Right"};
    std::vector<MoveInfo> c;
    // Drone
    c.push_back({MoveKind::Orbit, "orbit", "Orbit", "drone",
                 "Circle the subject at the same distance and height, always looking at it",
                 true, false, false, MoveEase::Smooth,
                 {secondsParam(8.0), {"angle", "Turn", 10.0, 720.0, 120.0, 5.0, "°"}, leftRight}});
    c.push_back({MoveKind::OrbitHandoff, "orbit-handoff", "Orbit hand-off", "drone",
                 "Orbit one subject and flow straight into an orbit of a second one (the infinite orbit)",
                 true, true, false, MoveEase::Linear,
                 {secondsParam(12.0), {"angle", "Turn", 90.0, 1080.0, 360.0, 15.0, "°"}, leftRight}});
    c.push_back({MoveKind::Spiral, "spiral", "Spiral up", "drone",
                 "Orbit while rising: a helix that climbs round the subject",
                 true, false, false, MoveEase::Smooth,
                 {secondsParam(10.0), {"angle", "Turn", 30.0, 1080.0, 270.0, 15.0, "°"},
                  {"rise", "Climb", 0.0, 3.0, 0.8, 0.05, "×"}, leftRight}});
    c.push_back({MoveKind::Parallax, "parallax", "Parallax", "drone",
                 "Slide sideways while turning to keep the subject centred: the background slides past it",
                 true, false, false, MoveEase::Smooth,
                 {secondsParam(6.0), {"travel", "Slide", 0.05, 2.0, 0.6, 0.05, "×"}, leftRight}});
    c.push_back({MoveKind::Dronie, "dronie", "Dronie", "drone",
                 "Fly back and up away from the subject, keeping it framed",
                 true, false, false, MoveEase::Smooth,
                 {secondsParam(6.0), {"travel", "Back", 0.1, 5.0, 1.5, 0.05, "×"},
                  {"rise", "Up", 0.0, 3.0, 0.8, 0.05, "×"}}});
    c.push_back({MoveKind::ReverseReveal, "reverse-reveal", "Reverse reveal", "drone",
                 "Fly backward and up on the same heading, uncovering the landscape behind the subject",
                 false, false, false, MoveEase::Smooth,
                 {secondsParam(6.0), {"travel", "Back", 0.1, 5.0, 1.2, 0.05, "×"},
                  {"rise", "Up", 0.0, 3.0, 0.6, 0.05, "×"}}});
    c.push_back({MoveKind::ForwardTiltUp, "forward-tilt-up", "Forward, tilt up", "drone",
                 "Fly forward looking down, then tilt up to the horizon to reveal the view",
                 false, false, false, MoveEase::Smooth,
                 {secondsParam(6.0), {"travel", "Forward", 0.05, 5.0, 1.0, 0.05, "×"},
                  {"tilt", "Start looking down", -89.0, 0.0, -60.0, 1.0, "°"}}});
    c.push_back({MoveKind::PanReveal, "pan-reveal", "Pan reveal", "drone",
                 "Turn slowly on the spot to reveal the scene, with an optional drift forward",
                 false, false, false, MoveEase::Smooth,
                 {secondsParam(6.0), {"angle", "Turn", 10.0, 360.0, 90.0, 5.0, "°"},
                  {"travel", "Drift forward", 0.0, 1.0, 0.1, 0.01, "×"}, leftRight}});
    c.push_back({MoveKind::Track, "track", "Tracking shot", "drone",
                 "Follow a moving subject at the same offset, sliding alongside it if you like",
                 true, false, false, MoveEase::Linear,
                 {secondsParam(6.0), {"travel", "Slide alongside", 0.0, 2.0, 0.0, 0.05, "×"}, leftRight}});
    c.push_back({MoveKind::FlyOver, "fly-over", "Fly over", "drone",
                 "Fly at the subject and over it, looking down on it, then tilt up to what lies beyond",
                 true, false, false, MoveEase::Smooth,
                 {secondsParam(7.0), {"travel", "Past it", 0.0, 3.0, 0.8, 0.05, "×"},
                  {"rise", "Above it", 0.05, 2.0, 0.35, 0.05, "×"}}});
    c.push_back({MoveKind::TopDownRise, "top-down-rise", "Top-down rise", "drone",
                 "Straight down over the subject, rising and slowly turning (the rocket)",
                 true, false, false, MoveEase::Smooth,
                 {secondsParam(8.0), {"rise", "Climb", 0.0, 5.0, 1.5, 0.05, "×"},
                  {"angle", "Spin", 0.0, 360.0, 45.0, 5.0, "°"}, leftRight}});
    c.push_back({MoveKind::Boom, "boom", "Boom (crane)", "drone",
                 "Straight up or down, tilting to keep the subject in frame",
                 true, false, false, MoveEase::Smooth,
                 {secondsParam(5.0), {"rise", "Height", 0.05, 3.0, 0.6, 0.05, "×"},
                  {"side", "Direction", -1.0, 1.0, 1.0, 2.0, "", "Down", "Up"}}});
    c.push_back({MoveKind::PushIn, "push-in", "Push in", "drone",
                 "Fly toward the subject along the line of sight",
                 true, false, false, MoveEase::Smooth,
                 {secondsParam(5.0), {"travel", "Closer by", 0.05, 0.95, 0.5, 0.05, "×"}}});
    c.push_back({MoveKind::PullOut, "pull-out", "Pull out", "drone",
                 "Fly away from the subject along the line of sight",
                 true, false, false, MoveEase::Smooth,
                 {secondsParam(5.0), {"travel", "Farther by", 0.05, 5.0, 1.0, 0.05, "×"}}});
    c.push_back({MoveKind::DollyZoom, "dolly-zoom", "Dolly zoom", "drone",
                 "Move and zoom against each other: the subject keeps its size while the world stretches behind it",
                 true, false, false, MoveEase::Smooth,
                 {secondsParam(5.0), {"travel", "Move by", 0.05, 3.0, 0.5, 0.05, "×"},
                  {"side", "Direction", -1.0, 1.0, 1.0, 2.0, "", "Back + zoom in", "Forward + zoom out"}}});
    // FPV
    c.push_back({MoveKind::FpvRoute, "fpv-route", "FPV route", "fpv",
                 "A fast, banked flight along a smooth path through the points you click (or past the subject)",
                 true, false, true, MoveEase::Linear,
                 {secondsParam(8.0), {"amount", "Bank", 0.0, 3.0, 1.0, 0.05, "x"},
                  {"tilt", "Camera tilt", -45.0, 30.0, -5.0, 1.0, "°"}, leftRight}});
    c.push_back({MoveKind::FpvDive, "fpv-dive", "FPV dive", "fpv",
                 "Dive down off an edge and pull out level at the bottom",
                 false, false, false, MoveEase::Linear,
                 {secondsParam(4.0), {"travel", "Forward", 0.1, 5.0, 1.2, 0.05, "×"},
                  {"rise", "Drop", 0.1, 5.0, 1.2, 0.05, "×"}}});
    // Handheld and gimbal
    c.push_back({MoveKind::NinjaWalk, "ninja-walk", "Ninja walk", "handheld",
                 "A slow, gliding handheld walk forward: knees bent, heel to toe, only a breath of float",
                 false, false, false, MoveEase::Smooth,
                 {secondsParam(6.0), {"metres", "Distance", 0.2, 30.0, 3.0, 0.1, "m"},
                  {"amount", "Float", 0.0, 4.0, 1.0, 0.05, "x"}}});
    c.push_back({MoveKind::Arc, "arc", "Arc", "handheld",
                 "A short gimbal arc round the subject with a gentle push in",
                 true, false, false, MoveEase::Smooth,
                 {secondsParam(5.0), {"angle", "Arc", 5.0, 120.0, 30.0, 1.0, "°"},
                  {"travel", "Push in", 0.0, 0.8, 0.15, 0.01, "×"}, leftRight}});
    // Draw your own
    c.push_back({MoveKind::DrawnPath, "path", "Draw path", "draw",
                 "Your own flight: click or sketch points in the picture, from the shot or from above, the side or the front",
                 false, false, false, MoveEase::Smooth,
                 {secondsParam(8.0), {"amount", "Bank", 0.0, 3.0, 1.0, 0.05, "x"},
                  {"tilt", "Camera tilt", -45.0, 30.0, 0.0, 1.0, "°"}}});
    c.push_back({MoveKind::WhipPan, "whip-pan", "Whip pan", "handheld",
                 "A very fast turn, still at both ends: cut on the blur to the next shot",
                 false, false, false, MoveEase::Smooth,
                 {secondsParam(0.5), {"angle", "Turn", 30.0, 270.0, 90.0, 5.0, "°"}, leftRight}});
    return c;
}

} // namespace

const std::vector<MoveInfo> &moveCatalogue()
{
    static const std::vector<MoveInfo> catalogue = buildCatalogue();
    return catalogue;
}

const MoveInfo *moveInfo(const std::string &id)
{
    for (const MoveInfo &info : moveCatalogue()) {
        if (id == info.id)
            return &info;
    }
    return nullptr;
}

const MoveInfo *moveInfo(MoveKind kind)
{
    for (const MoveInfo &info : moveCatalogue()) {
        if (info.kind == kind)
            return &info;
    }
    return nullptr;
}

MoveSettings defaultMoveSettings(MoveKind kind)
{
    MoveSettings s;
    const MoveInfo *info = moveInfo(kind);
    if (!info)
        return s;
    s.ease = info->ease;
    for (const MoveParam &p : info->params) {
        const std::string key = p.key;
        if (key == "seconds")
            s.seconds = p.value;
        else if (key == "angle")
            s.angle = p.value;
        else if (key == "travel")
            s.travel = p.value;
        else if (key == "rise")
            s.rise = p.value;
        else if (key == "tilt")
            s.tilt = p.value;
        else if (key == "side")
            s.side = p.value;
        else if (key == "amount")
            s.amount = p.value;
        else if (key == "metres")
            s.metres = p.value;
    }
    return s;
}

MoveEase moveEaseFromName(const std::string &name, MoveEase fallback)
{
    if (name == "smooth")
        return MoveEase::Smooth;
    if (name == "linear")
        return MoveEase::Linear;
    if (name == "in")
        return MoveEase::EaseIn;
    if (name == "out")
        return MoveEase::EaseOut;
    return fallback;
}

const char *moveEaseName(MoveEase ease)
{
    switch (ease) {
    case MoveEase::Linear:
        return "linear";
    case MoveEase::EaseIn:
        return "in";
    case MoveEase::EaseOut:
        return "out";
    case MoveEase::Smooth:
        break;
    }
    return "smooth";
}

} // namespace drift::pilot
