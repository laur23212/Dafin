#pragma once

#include <QMatrix4x4>
#include <QPointF>
#include <QVector3D>
#include <QVector4D>

// Dafin: a 360° sky (Clip::sky), the CPU half. A sky clip's picture is an equirectangular
// panorama around the whole world, infinitely far away: for each canvas pixel the view ray's
// direction alone picks the texel, so moving the camera never moves the sky and turning it does.
// GpuCompositor's sky pass does the same sums per pixel; they live here so they can be tested
// without a GPU.
//
// World space is the clips' (ClipTransform3d.h): +x right, +y down, +z away from the viewer.

namespace drift {

// The viewpoint's eye in homogeneous world coordinates, read off its world -> homogeneous canvas
// px matrix: the point the projection sends to infinity. w is 0 for a parallel (orthographic)
// view, where xyz is then the viewing direction (either way along it).
QVector4D viewEyeHomogeneous(const QMatrix4x4 &view);

// The world direction (unit) of the ray through canvas pixel `px` of `view`, away from the eye.
QVector3D skyRayDirection(const QMatrix4x4 &view, const QPointF &px);
// The same with the inverse and the eye already worked out (what the shader is given).
QVector3D skyRayDirection(const QMatrix4x4 &inverseView, const QVector4D &eye, const QPointF &px);

// Where `direction` lands on an equirectangular picture: u across (0..1, 0.5 straight ahead at
// +z, increasing to the right), v down (0 at the zenith, 0.5 on the horizon, 1 at the nadir).
// `headingDeg` turns the sky clockwise seen from above (to the right).
QPointF equirectUv(const QVector3D &direction, double headingDeg);

} // namespace drift
