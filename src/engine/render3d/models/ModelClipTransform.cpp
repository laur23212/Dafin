#include "engine/render3d/models/ModelClipTransform.h"

#include <algorithm>
#include <cmath>

namespace drift {

namespace {

// Rest extents with a floor, so a model that is flat along an axis still scales sanely along it.
QVector3D flooredExtent(const QVector3D &aabbMin, const QVector3D &aabbMax)
{
    const QVector3D extent = aabbMax - aabbMin;
    const float largest = std::max({extent.x(), extent.y(), extent.z()});
    // Nothing probed (or a single point): a unit cube, so there is still a box to place.
    if (largest <= 1e-6f)
        return QVector3D(1.f, 1.f, 1.f);
    const float floor = largest * 1e-3f;
    return QVector3D(std::max(extent.x(), floor), std::max(extent.y(), floor),
                     std::max(extent.z(), floor));
}

} // namespace

ModelClipParams modelClipParamsFromSource(const Model3dSource &source)
{
    ModelClipParams p;
    p.lights = source.lights;
    p.ambient = source.ambient;
    p.scale = source.modelScale;
    p.scaleZ = source.modelScaleZ;
    return p;
}

QVector3D ModelLightFrame::toWorld(const QVector3D &light) const
{
    return origin + QVector3D(float(light.x() * width), float(light.y() * height), float(light.z() * height));
}

QVector3D ModelLightFrame::fromWorld(const QVector3D &world) const
{
    const QVector3D d = world - origin;
    return QVector3D(float(d.x() / std::max(1e-6, width)), float(d.y() / std::max(1e-6, height)),
                     float(d.z() / std::max(1e-6, height)));
}

ModelLightFrame modelLightFrame(const QRectF &rect, const ClipPose3d &pose, const QSizeF &)
{
    ModelLightFrame frame;
    frame.origin = QVector3D(float(rect.x()), float(rect.y()), float(pose.positionZ));
    frame.width = rect.width();
    frame.height = rect.height();
    return frame;
}

QMatrix4x4 modelClipWorld(const QRectF &rect, double rotation, const ClipPose3d &pose,
                          const QVector3D &aabbMin, const QVector3D &aabbMax, const QSizeF &,
                          double scale, double scaleZ)
{
    const QVector3D extent = flooredExtent(aabbMin, aabbMax);
    const double sx = rect.width() / double(extent.x());
    const double sy = rect.height() / double(extent.y());
    const QVector3D anchor = pose.anchorIn(rect);
    const QVector3D centre(float(rect.width() * 0.5), float(rect.height() * 0.5), 0.f);
    QMatrix4x4 m;
    // The same placement clipQuadToWorld gives a flat clip, so the overlay's box, the gizmo and the
    // model all turn about one point.
    m.translate(pose.pivot(rect));
    m.rotate(float(pose.rotationX), 1.f, 0.f, 0.f);
    m.rotate(float(pose.rotationY), 0.f, 1.f, 0.f);
    m.rotate(float(rotation), 0.f, 0.f, 1.f);
    if (scale != 1.0 || scaleZ != 1.0)
        m.scale(float(scale), float(scale), float(scale * scaleZ));
    if (anchor != centre)
        m.translate(centre - anchor);
    // glTF is y-up and z toward the viewer; world is y-down and z away. Flipping both keeps the
    // model the right way up on screen, and is a half turn, so the winding is kept.
    m.scale(float(sx), float(-sy), float(-std::sqrt(sx * sy)));
    m.translate(-(aabbMin + aabbMax) * 0.5f);
    return m;
}

QMatrix4x4 modelClipFrame(const QRectF &rect, double rotation, const ClipPose3d &pose, double scale,
                          double scaleZ)
{
    const QVector3D anchor = pose.anchorIn(rect);
    const QVector3D centre(float(rect.width() * 0.5), float(rect.height() * 0.5), 0.f);
    QMatrix4x4 m;
    m.translate(pose.pivot(rect));
    m.rotate(float(pose.rotationX), 1.f, 0.f, 0.f);
    m.rotate(float(pose.rotationY), 0.f, 1.f, 0.f);
    m.rotate(float(rotation), 0.f, 0.f, 1.f);
    if (scale != 1.0 || scaleZ != 1.0)
        m.scale(float(scale), float(scale), float(scale * scaleZ));
    if (anchor != centre)
        m.translate(centre - anchor);
    return m;
}

namespace {

QVector3D objectBase(const QVector3D &aabbMin, const QVector3D &aabbMax)
{
    const QVector3D c = (aabbMin + aabbMax) * 0.5f;
    return QVector3D(c.x(), aabbMin.y(), c.z());
}

constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;

} // namespace

QMatrix4x4 modelObjectWorld(const QMatrix4x4 &frame, const Model3dObject &object, double pxPerMetre,
                            double unitsPerNormalised, const QVector3D &aabbMin, const QVector3D &aabbMax)
{
    const float u = float(std::max(1e-9, pxPerMetre * object.scale * unitsPerNormalised));
    QMatrix4x4 m = frame;
    m.translate(float(object.x), float(object.y), float(object.z));
    m.rotate(float(object.rotationX), 1.f, 0.f, 0.f);
    m.rotate(float(object.rotationY), 0.f, 1.f, 0.f);
    m.rotate(float(object.rotationZ), 0.f, 0.f, 1.f);
    // glTF is y-up and z toward the viewer; world is y-down and z away (see modelClipWorld).
    m.scale(u, -u, -u);
    m.translate(-objectBase(aabbMin, aabbMax));
    return m;
}

bool modelObjectFromWorld(const QMatrix4x4 &frame, const QMatrix4x4 &world, double pxPerMetre,
                          double unitsPerNormalised, const QVector3D &aabbMin, const QVector3D &aabbMax,
                          Model3dObject *object, double *stretch)
{
    bool invertible = false;
    const QMatrix4x4 frameInverse = frame.inverted(&invertible);
    if (!invertible || !object)
        return false;
    const QMatrix4x4 local = frameInverse * world;
    const QVector3D base = local.map(objectBase(aabbMin, aabbMax));
    // The linear part with the glTF flip taken back out: R · diag(ux, uy, uz).
    QVector3D cols[3];
    for (int c = 0; c < 3; ++c) {
        const QVector4D col = local.column(c);
        cols[c] = QVector3D(col.x(), col.y(), col.z()) * (c == 0 ? 1.f : -1.f);
    }
    const float ux = cols[0].length();
    const float uy = cols[1].length();
    const float uz = cols[2].length();
    if (!(ux > 1e-9f && uy > 1e-9f && uz > 1e-9f))
        return false;
    // Orthonormalise (Gram-Schmidt): a sheared matrix still gives the nearest turn.
    QVector3D x = cols[0] / ux;
    QVector3D y = cols[1] - x * QVector3D::dotProduct(x, cols[1]);
    if (y.length() < 1e-9f)
        return false;
    y.normalize();
    QVector3D z = QVector3D::crossProduct(x, y);
    if (QVector3D::dotProduct(z, cols[2]) < 0.f)
        return false; // a mirrored model cannot be an object's turn
    // R = Rx(a) · Ry(b) · Rz(c), columns x, y, z: R02 = sin b, R12 = -sin a cos b, R22 = cos a cos b,
    // R01 = -cos b sin c, R00 = cos b cos c.
    const double r02 = std::clamp(double(z.x()), -1.0, 1.0);
    const double b = std::asin(r02);
    double a = 0.0;
    double c = 0.0;
    if (std::abs(r02) < 0.999999) {
        a = std::atan2(-double(z.y()), double(z.z()));
        c = std::atan2(-double(y.x()), double(x.x()));
    } else {
        // Gimbal lock: put the whole turn in X.
        a = std::atan2(double(y.z()), double(y.y()));
        c = 0.0;
    }
    const double u = std::cbrt(double(ux) * double(uy) * double(uz));
    if (stretch)
        *stretch = double(std::max({ux, uy, uz})) / double(std::min({ux, uy, uz}));
    object->x = base.x();
    object->y = base.y();
    object->z = base.z();
    object->rotationX = a * kRadToDeg;
    object->rotationY = b * kRadToDeg;
    object->rotationZ = c * kRadToDeg;
    object->scale = u / std::max(1e-12, pxPerMetre * unitsPerNormalised);
    return true;
}

QSizeF modelClipFaceSize(const QVector3D &aabbMin, const QVector3D &aabbMax, double span)
{
    const QVector3D extent = flooredExtent(aabbMin, aabbMax);
    const double largest = std::max({double(extent.x()), double(extent.y()), double(extent.z())});
    return QSizeF(span * extent.x() / largest, span * extent.y() / largest);
}

} // namespace drift
