#include "engine/render3d/scene/SunShadow.h"

#include <algorithm>
#include <cmath>

namespace drift {

namespace {

constexpr double kDegToRad = 3.14159265358979323846 / 180.0;

} // namespace

QVector3D sunDirection(double azimuthDeg, double elevationDeg)
{
    const double az = azimuthDeg * kDegToRad;
    const double el = std::clamp(elevationDeg, 0.5, 90.0) * kDegToRad;
    const QVector3D d(float(std::cos(el) * std::sin(az)), float(-std::sin(el)),
                      float(-std::cos(el) * std::cos(az)));
    return d.normalized();
}

SunShadowFrame sunShadowFrame(const SceneSun &sun, double renderScale)
{
    SunShadowFrame frame;
    frame.enabled = sun.enabled;
    frame.toSun = sunDirection(sun.azimuth, sun.elevation);
    frame.strength = float(std::clamp(sun.strength, 0.0, 1.0));
    frame.softness = float(std::clamp(sun.softness, 0.0, 1.0));
    frame.ground = sun.ground;
    frame.groundY = float(sun.groundY * renderScale);
    return frame;
}

QMatrix4x4 sunLightViewProjection(const QVector3D &toSun, const QList<QVector3D> &points, int mapSize,
                                  float *texelWorld, float *depthRange, bool *ok)
{
    if (ok)
        *ok = false;
    if (points.isEmpty() || mapSize <= 0)
        return {};
    QVector3D centre;
    for (const QVector3D &p : points)
        centre += p;
    centre /= float(points.size());

    // Looking along -toSun (the way the light travels). Any up not parallel to it will do; world
    // up (-y) unless the sun is overhead, then +z.
    const QVector3D forward = (-toSun).normalized();
    QVector3D up(0.f, -1.f, 0.f);
    if (std::abs(QVector3D::dotProduct(up, forward)) > 0.98f)
        up = QVector3D(0.f, 0.f, 1.f);
    QMatrix4x4 view;
    view.lookAt(centre - forward * 10.f, centre, up);

    float minX = 1e30f, minY = 1e30f, minZ = 1e30f;
    float maxX = -1e30f, maxY = -1e30f, maxZ = -1e30f;
    for (const QVector3D &p : points) {
        const QVector3D v = view.map(p);
        minX = std::min(minX, v.x());
        maxX = std::max(maxX, v.x());
        minY = std::min(minY, v.y());
        maxY = std::max(maxY, v.y());
        minZ = std::min(minZ, v.z());
        maxZ = std::max(maxZ, v.z());
    }
    const float spanX = std::max(maxX - minX, 1.f);
    const float spanY = std::max(maxY - minY, 1.f);
    // A margin around the casters so the blur at their edges stays inside the map, and depth
    // room on both sides so nothing is clipped by the near or far plane.
    const float margin = 0.04f * std::max(spanX, spanY) + 2.f;
    const float depthMargin = 0.05f * std::max(maxZ - minZ, 1.f) + 4.f;
    QMatrix4x4 projection;
    // lookAt looks down -z, so the visible depth is -z: near = -maxZ, far = -minZ.
    projection.ortho(minX - margin, maxX + margin, minY - margin, maxY + margin, -maxZ - depthMargin,
                     -minZ + depthMargin);
    if (texelWorld)
        *texelWorld = (std::max(spanX, spanY) + 2.f * margin) / float(mapSize);
    if (depthRange)
        *depthRange = (maxZ - minZ) + 2.f * depthMargin;
    if (ok)
        *ok = true;
    return projection * view;
}

QMatrix4x4 shadowTextureBias()
{
    QMatrix4x4 bias;
    bias.translate(0.5f, 0.5f, 0.5f);
    bias.scale(0.5f, 0.5f, 0.5f);
    return bias;
}

float autoGroundY(const QList<QVector3D> &points)
{
    float ground = -1e30f;
    for (const QVector3D &p : points)
        ground = std::max(ground, p.y());
    return points.isEmpty() ? 0.f : ground;
}

QList<QVector3D> worldBoxCorners(const QMatrix4x4 &world, const QVector3D &aabbMin, const QVector3D &aabbMax)
{
    QList<QVector3D> out;
    out.reserve(8);
    for (int i = 0; i < 8; ++i) {
        const QVector3D corner((i & 1) ? aabbMax.x() : aabbMin.x(), (i & 2) ? aabbMax.y() : aabbMin.y(),
                               (i & 4) ? aabbMax.z() : aabbMin.z());
        out.append(world.map(corner));
    }
    return out;
}

} // namespace drift
