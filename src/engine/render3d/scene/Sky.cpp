#include "engine/render3d/scene/Sky.h"

#include <algorithm>
#include <cmath>

namespace drift {

namespace {

constexpr double kPi = 3.14159265358979323846;

} // namespace

QVector4D viewEyeHomogeneous(const QMatrix4x4 &view)
{
    // The eye is the one point a perspective sends to w = 0 with x = y = 0 on the canvas, i.e. the
    // canvas-space direction (0, 0, 1, 0) taken back into the world.
    bool invertible = false;
    const QMatrix4x4 inverse = view.inverted(&invertible);
    if (!invertible)
        return QVector4D(0.f, 0.f, 1.f, 0.f);
    return inverse * QVector4D(0.f, 0.f, 1.f, 0.f);
}

QVector3D skyRayDirection(const QMatrix4x4 &inverseView, const QVector4D &eye, const QPointF &px)
{
    const QVector4D x = inverseView * QVector4D(float(px.x()), float(px.y()), 0.f, 1.f);
    if (std::abs(eye.w()) > 1e-9f) {
        // X.w * (P - E) for the world point P = X / X.w on the ray: forward whatever the sign of
        // X.w (a point behind the eye has X.w < 0, and then P - E points backward), times eye.w
        // to keep it free of a division; the sign of eye.w is folded back in.
        QVector3D d = x.toVector3D() * eye.w() - eye.toVector3D() * x.w();
        if (eye.w() < 0.f)
            d = -d;
        return d.normalized();
    }
    // Parallel view: every ray has the eye's direction. Take the one that points into the scene
    // (the side a point with a larger depth lies on).
    const QVector4D far = inverseView * QVector4D(float(px.x()), float(px.y()), 0.5f, 1.f);
    QVector3D d = eye.toVector3D().normalized();
    const QVector3D step = far.toVector3D() / std::max(1e-9f, std::abs(far.w()))
                           - x.toVector3D() / std::max(1e-9f, std::abs(x.w()));
    if (QVector3D::dotProduct(d, step) < 0.f)
        d = -d;
    return d;
}

QVector3D skyRayDirection(const QMatrix4x4 &view, const QPointF &px)
{
    bool invertible = false;
    const QMatrix4x4 inverse = view.inverted(&invertible);
    if (!invertible)
        return QVector3D(0.f, 0.f, 1.f);
    return skyRayDirection(inverse, viewEyeHomogeneous(view), px);
}

QPointF equirectUv(const QVector3D &direction, double headingDeg)
{
    const QVector3D d = direction.normalized();
    const double longitude = std::atan2(double(d.x()), double(d.z())) - headingDeg * kPi / 180.0;
    const double latitude = std::asin(std::clamp(double(-d.y()), -1.0, 1.0));
    double u = 0.5 + longitude / (2.0 * kPi);
    u -= std::floor(u);
    const double v = 0.5 - latitude / kPi;
    return QPointF(u, v);
}

} // namespace drift
