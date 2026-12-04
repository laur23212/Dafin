#pragma once

#include "core/project/SceneSun.h"

#include <QList>
#include <QMatrix4x4>
#include <QVector3D>

// Dafin: the project sun's shadows, the CPU half. FrameCompositor resolves the project's SceneSun
// into a SunShadowFrame for one frame; GpuCompositor draws one shadow map over every casting model
// with it, then each receiving model and the ground floor read that map. The maths lives here so it
// can be tested without a GPU.
//
// World space is the clips' (ClipTransform3d.h): canvas top-left origin, px, +x right, +y down,
// +z away from the viewer.

namespace drift {

// Unit vector from the scene toward the sun. Azimuth 0 puts the sun on the viewer's side of the
// scene (toward -z) so shadows fall away from the viewer; 90 puts it on the right (+x). Elevation
// is its height above the horizon (the horizon is y = const, up is -y).
QVector3D sunDirection(double azimuthDeg, double elevationDeg);

// One frame's sun, in render-scale world px.
struct SunShadowFrame
{
    bool enabled = false;
    QVector3D toSun{0.f, -1.f, 0.f};
    float strength = 0.f;
    float softness = 0.f;
    SceneSun::Ground ground = SceneSun::Ground::Off;
    float groundY = 0.f; // world px (+ down); Fixed is scaled by renderScale, Auto is resolved later

    bool active() const { return enabled && strength > 0.f; }
};

SunShadowFrame sunShadowFrame(const SceneSun &sun, double renderScale);

// The orthographic view the shadow map is drawn through: world -> GL clip space ([-1, 1] on every
// axis, depth increasing away from the sun), fitted around `points` (the casters' world corners)
// with a margin. `texelWorld` gets how many world px one texel of a `mapSize` map spans, which
// sizes the depth bias and the blur, and `depthRange` how many world px the map's 0..1 depth spans.
// Identity with *ok false when there is nothing to fit.
QMatrix4x4 sunLightViewProjection(const QVector3D &toSun, const QList<QVector3D> &points, int mapSize,
                                  float *texelWorld = nullptr, float *depthRange = nullptr, bool *ok = nullptr);

// GL clip space -> shadow-map texture space ([0, 1] on every axis): what the shaders multiply a
// light-space position by before the depth compare.
QMatrix4x4 shadowTextureBias();

// Where the Auto ground sits: the largest world y (the lowest point, y being down) of `points`.
float autoGroundY(const QList<QVector3D> &points);

// The eight corners of a model's rest box (in its own normalised space) placed by `world`.
QList<QVector3D> worldBoxCorners(const QMatrix4x4 &world, const QVector3D &aabbMin, const QVector3D &aabbMax);

} // namespace drift
