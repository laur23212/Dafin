#include "engine/render3d/scene/CardBend.h"

#include <algorithm>
#include <cmath>

namespace drift::bend {

namespace {

constexpr double kPi = 3.14159265358979323846;
// Below this a bend or twist is no bend at all: the card draws as the plain quad it always was.
constexpr double kInactiveDegrees = 1e-6;

double toRadians(double degrees)
{
    return degrees * kPi / 180.0;
}

} // namespace

bool CardBend::isActive() const
{
    return std::abs(bendH) > kInactiveDegrees || std::abs(bendV) > kInactiveDegrees
           || std::abs(twist) > kInactiveDegrees;
}

double clampBend(double degrees)
{
    if (!std::isfinite(degrees))
        return 0.0;
    return std::clamp(degrees, -kMaxBend, kMaxBend);
}

double clampTwist(double degrees)
{
    if (!std::isfinite(degrees))
        return 0.0;
    return std::clamp(degrees, -kMaxTwist, kMaxTwist);
}

double sinc(double a)
{
    // The series below this is exact to double precision (the next term is a^4 / 120).
    if (std::abs(a) < 1e-4)
        return 1.0 - a * a / 6.0;
    return std::sin(a) / a;
}

double versinc(double a)
{
    if (std::abs(a) < 1e-4)
        return a * 0.5 - a * a * a / 24.0;
    return (1.0 - std::cos(a)) / a;
}

Point3 bendCardPoint(const CardBend &bend, double x, double y, double halfWidth, double halfHeight)
{
    Point3 p{x, y, 0.0};
    const double w = std::max(1e-9, 2.0 * halfWidth);
    const double h = std::max(1e-9, 2.0 * halfHeight);

    // Round a vertical axis `R = w / angle` px toward the viewer: the point `x` along the arc is at
    // angle phi = x / R. Written with sinc/versinc so a nearly flat card has no huge radius in it,
    // and so a point already off the surface (z) rides on the surface's normal.
    const double phi = toRadians(clampBend(bend.bendH)) * p.x / w;
    {
        const double nx = p.x * sinc(phi) + p.z * std::sin(phi);
        const double nz = -p.x * versinc(phi) + p.z * std::cos(phi);
        p.x = nx;
        p.z = nz;
    }

    // Each row turned about the vertical centre line, the bottom by +twist/2 and the top by -twist/2.
    const double alpha = toRadians(clampTwist(bend.twist)) * p.y / h;
    {
        const double c = std::cos(alpha);
        const double s = std::sin(alpha);
        const double nx = p.x * c - p.z * s;
        const double nz = p.x * s + p.z * c;
        p.x = nx;
        p.z = nz;
    }

    // The same arc round a horizontal axis, along the height.
    const double psi = toRadians(clampBend(bend.bendV)) * p.y / h;
    {
        const double ny = p.y * sinc(psi) + p.z * std::sin(psi);
        const double nz = -p.y * versinc(psi) + p.z * std::cos(psi);
        p.y = ny;
        p.z = nz;
    }
    return p;
}

void bendGridSize(const CardBend &bend, int *columns, int *rows)
{
    if (!bend.isActive()) {
        *columns = 1;
        *rows = 1;
        return;
    }
    const double h = std::abs(clampBend(bend.bendH));
    const double v = std::abs(clampBend(bend.bendV));
    const double t = std::abs(clampTwist(bend.twist));
    // A twisted card is a saddle, so it needs columns as well as rows.
    *columns = std::clamp(2 + int(std::ceil(h / 3.0 + t / 6.0)), 2, 160);
    *rows = std::clamp(2 + int(std::ceil(v / 3.0 + t / 3.0)), 2, 160);
}

} // namespace drift::bend
