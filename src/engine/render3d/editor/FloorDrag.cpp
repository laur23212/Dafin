#include "engine/render3d/editor/FloorDrag.h"

#include <QVector4D>

#include <cmath>

namespace drift::floordrag {

namespace {

constexpr double kDegToRad = 3.14159265358979323846 / 180.0;

// Two world points on the line of sight through canvas (x, y): one on the near plane, one deeper.
bool lineOfSight(const QMatrix4x4 &view, QPointF canvas, QVector3D *nearPoint, QVector3D *farPoint)
{
    bool invertible = false;
    const QMatrix4x4 inverse = view.inverted(&invertible);
    if (!invertible)
        return false;
    const QVector4D a = inverse.map(QVector4D(float(canvas.x()), float(canvas.y()), -1.f, 1.f));
    const QVector4D b = inverse.map(QVector4D(float(canvas.x()), float(canvas.y()), 0.f, 1.f));
    if (std::abs(a.w()) < 1e-9f || std::abs(b.w()) < 1e-9f)
        return false;
    *nearPoint = a.toVector3DAffine();
    *farPoint = b.toVector3DAffine();
    return (*farPoint - *nearPoint).lengthSquared() > 1e-12f;
}

bool toCanvas(const QMatrix4x4 &view, const QVector3D &world, QPointF *canvas)
{
    const QVector4D h = view.map(QVector4D(world, 1.f));
    if (h.w() <= 1e-6f)
        return false;
    *canvas = QPointF(h.x() / h.w(), h.y() / h.w());
    return true;
}

// Where the line of sight through `canvas` crosses the plane through `point` with `normal`.
std::optional<QVector3D> hitPlane(const QMatrix4x4 &view, QPointF canvas, const QVector3D &point,
                                  const QVector3D &normal)
{
    QVector3D n0;
    QVector3D n1;
    if (!lineOfSight(view, canvas, &n0, &n1))
        return std::nullopt;
    const QVector3D dir = n1 - n0;
    const float along = QVector3D::dotProduct(dir, normal);
    if (std::abs(along) < 1e-9f * dir.length())
        return std::nullopt;
    const float t = QVector3D::dotProduct(point - n0, normal) / along;
    // Behind the near plane is behind the eye.
    if (t < 0.f)
        return std::nullopt;
    return n0 + dir * t;
}

// The line of sight through where `anchor` is drawn, unit length, pointing away from the eye.
std::optional<QVector3D> sightAt(const QMatrix4x4 &view, const QVector3D &anchor)
{
    QPointF at;
    if (!toCanvas(view, anchor, &at))
        return std::nullopt;
    QVector3D n0;
    QVector3D n1;
    if (!lineOfSight(view, at, &n0, &n1))
        return std::nullopt;
    return (n1 - n0).normalized();
}

// The point at the anchor's depth that is drawn at `canvas`.
std::optional<QVector3D> atDepth(const QMatrix4x4 &view, const QVector3D &anchor, QPointF canvas)
{
    const QVector4D h = view.map(QVector4D(anchor, 1.f));
    bool invertible = false;
    const QMatrix4x4 inverse = view.inverted(&invertible);
    if (h.w() <= 1e-6f || !invertible)
        return std::nullopt;
    const QVector4D moved =
        inverse.map(QVector4D(float(canvas.x()) * h.w(), float(canvas.y()) * h.w(), h.z(), h.w()));
    if (std::abs(moved.w()) < 1e-9f)
        return std::nullopt;
    return moved.toVector3DAffine();
}

double snapped(double value, double step)
{
    return std::round(value / step) * step;
}

} // namespace

bool floorVisible(const QMatrix4x4 &worldToCanvas, const QVector3D &anchor, double minDegrees)
{
    const std::optional<QVector3D> sight = sightAt(worldToCanvas, anchor);
    if (!sight)
        return false;
    return std::abs(sight->y()) >= std::sin(minDegrees * kDegToRad);
}

Mode modeFor(const QMatrix4x4 &worldToCanvas, const QVector3D &anchor, bool shift)
{
    if (floorVisible(worldToCanvas, anchor))
        return shift ? Mode::Lift : Mode::Floor;
    return shift ? Mode::Depth : Mode::Screen;
}

std::optional<QVector3D> dragDelta(const QMatrix4x4 &worldToCanvas, const QVector3D &anchor, QPointF press,
                                   QPointF now, Mode mode)
{
    switch (mode) {
    case Mode::Floor: {
        const QVector3D up(0.f, 1.f, 0.f);
        const auto from = hitPlane(worldToCanvas, press, anchor, up);
        const auto to = hitPlane(worldToCanvas, now, anchor, up);
        if (!from || !to)
            return std::nullopt;
        QVector3D d = *to - *from;
        d.setY(0.f);
        return d;
    }
    case Mode::Lift: {
        const auto sight = sightAt(worldToCanvas, anchor);
        if (!sight)
            return std::nullopt;
        QVector3D facing(sight->x(), 0.f, sight->z());
        if (facing.length() < 1e-6f)
            return std::nullopt; // looking straight down: there is no upright plane facing us
        facing.normalize();
        const auto from = hitPlane(worldToCanvas, press, anchor, facing);
        const auto to = hitPlane(worldToCanvas, now, anchor, facing);
        if (!from || !to)
            return std::nullopt;
        return QVector3D(0.f, to->y() - from->y(), 0.f);
    }
    case Mode::Screen: {
        const auto from = atDepth(worldToCanvas, anchor, press);
        const auto to = atDepth(worldToCanvas, anchor, now);
        if (!from || !to)
            return std::nullopt;
        return *to - *from;
    }
    case Mode::Depth: {
        const auto sight = sightAt(worldToCanvas, anchor);
        QPointF at;
        if (!sight || !toCanvas(worldToCanvas, anchor, &at))
            return std::nullopt;
        // World px per canvas px at the anchor's depth, so the object keeps pace with the pointer.
        const auto beside = atDepth(worldToCanvas, anchor, at + QPointF(1.0, 0.0));
        if (!beside)
            return std::nullopt;
        const float perPx = (*beside - anchor).length();
        const float up = float(press.y() - now.y());
        return *sight * (up * perPx);
    }
    }
    return std::nullopt;
}

QVector3D snapDelta(const QVector3D &anchor, const QVector3D &delta, double step, Mode mode)
{
    if (!(step > 0.0))
        return delta;
    const QVector3D to = anchor + delta;
    QVector3D out = delta;
    const auto snapAxis = [&](int axis) {
        out[axis] = float(snapped(to[axis], step) - anchor[axis]);
    };
    switch (mode) {
    case Mode::Floor:
        snapAxis(0);
        snapAxis(2);
        break;
    case Mode::Lift:
        snapAxis(1);
        break;
    case Mode::Screen:
        snapAxis(0);
        snapAxis(1);
        break;
    case Mode::Depth:
        snapAxis(2);
        break;
    }
    return out;
}

} // namespace drift::floordrag
