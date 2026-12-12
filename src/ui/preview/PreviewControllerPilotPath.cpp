// Dafin: Draw path, the Pilot's own-path camera move (docs/pilot-keyframe-camera.md, "Draw path").
// The user draws the path in the picture: from the shot itself, or from a view framed round it (top,
// side, front) or flown freely, while the shot's camera (where the path starts) stays put. Points
// are clicked, dragged, inserted on the line or sketched freehand; the planner is CameraMoves'
// DrawnPath (tests/tst_cameramoves.cpp), and the move is written by pilotMoveApply("path").
#include "ui/preview/PreviewController.h"

#include "app/editor/AppController.h"
#include "engine/render3d/scene/CameraMoves.h"
#include "engine/render3d/scene/SceneCamera3d.h"

#include <QVector4D>

#include <algorithm>
#include <cmath>

namespace pl = drift::pilot;

namespace {

pl::Vec3 add(const pl::Vec3 &a, const pl::Vec3 &b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

pl::Vec3 sub(const pl::Vec3 &a, const pl::Vec3 &b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

pl::Vec3 scaled(const pl::Vec3 &v, double s)
{
    return {v.x * s, v.y * s, v.z * s};
}

double dot(const pl::Vec3 &a, const pl::Vec3 &b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

double length(const pl::Vec3 &v)
{
    return std::sqrt(dot(v, v));
}

// Distance from p to the segment a-b (2D).
double segmentDistance(const QPointF &p, const QPointF &a, const QPointF &b)
{
    const QPointF ab = b - a;
    const double l2 = QPointF::dotProduct(ab, ab);
    const double t = l2 > 1e-9 ? std::clamp(QPointF::dotProduct(p - a, ab) / l2, 0.0, 1.0) : 0.0;
    const QPointF d = p - (a + ab * t);
    return std::sqrt(QPointF::dotProduct(d, d));
}

// The look of a drawn path, by name.
int lookFromName(const QString &name)
{
    if (name == QLatin1String("subject"))
        return int(pl::PathLook::Subject);
    if (name == QLatin1String("fixed"))
        return int(pl::PathLook::Fixed);
    if (name == QLatin1String("point") || name == QLatin1String("perPoint"))
        return int(pl::PathLook::PerPoint);
    return int(pl::PathLook::Along);
}

} // namespace

// ---- Views ----------------------------------------------------------------------------------------

pl::CameraPose PreviewController::pilotDisplayCamera() const
{
    if (m_path.viewing && !m_moves.previewing)
        return m_path.viewCamera;
    return pilotMoveStart();
}

void PreviewController::pilotPathSetEditing(bool on)
{
    if (m_path.editing == on)
        return;
    m_path.editing = on;
    m_path.dragIndex = -1;
    if (!on) {
        // Back to the shot; the points stay for when the editor opens again.
        m_path.viewing = false;
        m_path.view = QStringLiteral("shot");
    }
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotPathSetView(const QString &view)
{
    if (!m_pilot.on)
        return;
    const QString v = view.toLower();
    if (v == QLatin1String("shot")) {
        m_path.view = v;
        m_path.viewing = false;
    } else if (v == QLatin1String("free")) {
        // Free starts where the screen is now, a little back and up so the start is in view.
        const pl::CameraPose from = pilotDisplayCamera();
        m_path.viewCamera = from;
        if (!m_path.viewing) {
            const double back = std::max(1.0, from.zoom) * 0.6;
            m_path.viewCamera.eye = add(add(from.eye, scaled(pl::lookDirection(from.yaw, from.pitch), -back)),
                                        scaled(pl::worldUp(), back * 0.4));
            m_path.viewCamera.pitch = std::clamp(from.pitch - 12.0, -pl::kMaxPitch, pl::kMaxPitch);
        }
        m_path.view = v;
        m_path.viewing = true;
    } else if (v == QLatin1String("top") || v == QLatin1String("side") || v == QLatin1String("front")) {
        m_path.view = v;
        m_path.viewing = true;
        pilotPathFrameView();
    } else {
        return;
    }
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotPathFrame()
{
    if (!m_path.viewing)
        return;
    if (m_path.view == QLatin1String("free"))
        m_path.view = QStringLiteral("top");
    pilotPathFrameView();
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotPathFrameView()
{
    const QSizeF canvas = projectSize();
    const pl::CameraPose start = pilotMoveStart();
    // What has to be in view: the start, the points, and the subject when the path looks at it.
    std::vector<pl::Vec3> pts{start.eye};
    for (const pl::PathPoint &p : m_path.points)
        pts.push_back(p.at);
    if (m_path.points.empty())
        pts.push_back(pilotPathReference());
    if (m_path.look == int(pl::PathLook::Subject)) {
        const MoveTarget subject = m_moves.subject.kind != MoveTarget::Kind::None ? m_moves.subject : pilotMoveAutoSubject();
        if (auto fn = pilotMoveTargetFn(subject, m_app.m_playheadUs))
            pts.push_back(fn(0.0));
    }
    pl::Vec3 lo = pts.front();
    pl::Vec3 hi = pts.front();
    for (const pl::Vec3 &p : pts) {
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    const pl::Vec3 centre = scaled(add(lo, hi), 0.5);
    pl::CameraPose cam = start;
    cam.roll = 0.0;
    cam.zoom = pl::zoomFromFov(35.0, canvas.height());
    if (m_path.view == QLatin1String("top")) {
        cam.yaw = start.yaw; // the shot's heading points up the screen
        cam.pitch = -pl::kMaxPitch;
    } else if (m_path.view == QLatin1String("side")) {
        cam.yaw = start.yaw - 90.0; // from the right: the shot's heading points right
        cam.pitch = 0.0;
    } else {
        cam.yaw = start.yaw + 180.0; // from ahead, looking back at the start
        cam.pitch = 0.0;
    }
    // The view's screen axes.
    const pl::ViewBasis basis = pl::viewBasis(cam);
    const pl::Vec3 across = basis.right;
    const pl::Vec3 down = basis.down;
    const pl::Vec3 forward = basis.forward;
    double halfAcross = 0.0;
    double halfDown = 0.0;
    double nearest = 0.0;
    for (const pl::Vec3 &p : pts) {
        const pl::Vec3 d = sub(p, centre);
        halfAcross = std::max(halfAcross, std::abs(dot(d, across)));
        halfDown = std::max(halfDown, std::abs(dot(d, down)));
        nearest = std::min(nearest, dot(d, forward)); // how far toward the camera points stick out
    }
    // The menu covers the picture's right: fit into the left 60% across, 80% down.
    const double minHalf = std::max(1.0, start.zoom) * 0.25;
    halfAcross = std::max(halfAcross, minHalf);
    halfDown = std::max(halfDown, minHalf * 0.6);
    const double distance = std::max(halfAcross * cam.zoom / (canvas.width() * 0.3),
                                     halfDown * cam.zoom / (canvas.height() * 0.4))
                            - nearest;
    // Centred a little left of the middle, clear of the menu.
    const double shift = canvas.width() * 0.18 * distance / cam.zoom;
    const pl::Vec3 look = add(centre, scaled(across, shift));
    cam.eye = sub(look, scaled(forward, distance));
    m_path.viewCamera = cam;
    m_path.viewCentre = look;
    m_path.viewDistance = distance;
}

void PreviewController::pilotPathPanView(double dxCanvas, double dyCanvas)
{
    if (!m_path.viewing || !std::isfinite(dxCanvas) || !std::isfinite(dyCanvas))
        return;
    pl::CameraPose &cam = m_path.viewCamera;
    const pl::ViewBasis b = pl::viewBasis(cam);
    const double depth = m_path.viewDistance > 1.0 ? m_path.viewDistance : std::max(1.0, cam.zoom);
    const double k = depth / std::max(1.0, cam.zoom);
    // Grab the picture: it moves with the pointer, so the camera moves the other way.
    const pl::Vec3 move = add(scaled(b.right, -dxCanvas * k), scaled(b.down, -dyCanvas * k));
    cam.eye = add(cam.eye, move);
    m_path.viewCentre = add(m_path.viewCentre, move);
    pushPilot();
    emit pilotChanged();
}

void PreviewController::pilotPathZoomView(double steps)
{
    if (!m_path.viewing || !std::isfinite(steps) || steps == 0.0)
        return;
    pl::CameraPose &cam = m_path.viewCamera;
    const pl::Vec3 forward = pl::lookDirection(cam.yaw, cam.pitch);
    double depth = m_path.viewDistance > 1.0 ? m_path.viewDistance : std::max(1.0, cam.zoom);
    const pl::Vec3 target = add(cam.eye, scaled(forward, depth));
    depth = std::clamp(depth * std::pow(0.85, steps), 10.0, 1e7);
    cam.eye = sub(target, scaled(forward, depth));
    m_path.viewCentre = target;
    m_path.viewDistance = depth;
    pushPilot();
    emit pilotChanged();
}

// ---- Placing points -------------------------------------------------------------------------------

pl::Vec3 PreviewController::pilotPathReference() const
{
    if (m_path.selected >= 0 && m_path.selected < int(m_path.points.size()))
        return m_path.points[size_t(m_path.selected)].at;
    if (!m_path.points.empty())
        return m_path.points.back().at;
    const pl::CameraPose start = pilotMoveStart();
    return add(start.eye, scaled(pl::lookDirection(start.yaw, start.pitch), std::max(1.0, start.zoom)));
}

pl::Vec3 PreviewController::pilotPathPlanePoint(double canvasX, double canvasY, const pl::Vec3 &ref) const
{
    const QSizeF canvas = projectSize();
    const pl::CameraPose cam = pilotDisplayCamera();
    const pl::Vec3 one = pl::pointOnScreen(cam, canvasX, canvasY, canvas.width(), canvas.height(), 1.0);
    const pl::Vec3 dir = sub(one, cam.eye); // depth 1 along the look
    const double far = 80.0 * std::max(1.0, cam.zoom) + length(sub(ref, cam.eye)) * 4.0;
    // From above the work plane is level through the reference; from anywhere else it stands square
    // to the view through it (drawing on glass at the reference's depth).
    if (m_path.viewing && m_path.view == QLatin1String("top") && std::abs(dir.y) > 1e-6) {
        const double d = (ref.y - cam.eye.y) / dir.y;
        if (d > 1.0 && d < far)
            return add(cam.eye, scaled(dir, d));
    }
    const pl::Vec3 n = pl::lookDirection(cam.yaw, cam.pitch);
    const double denom = dot(n, dir);
    if (std::abs(denom) > 1e-6) {
        const double d = dot(n, sub(ref, cam.eye)) / denom;
        if (d > 1.0 && d < far)
            return add(cam.eye, scaled(dir, d));
    }
    // The reference is behind or level with the eye: a lens-length ahead.
    return pl::pointOnScreen(cam, canvasX, canvasY, canvas.width(), canvas.height(), std::max(1.0, cam.zoom));
}

int PreviewController::pilotPathHandleAt(double canvasX, double canvasY, double tolerance) const
{
    const QSizeF canvas = projectSize();
    const QMatrix4x4 view = drift::cameraViewProjection(pilotSceneCamera(pilotDisplayCamera()), canvas);
    int best = -1;
    double bestDistance = std::max(0.0, tolerance);
    for (size_t i = 0; i < m_path.points.size(); ++i) {
        const pl::Vec3 &p = m_path.points[i].at;
        const QVector4D q = view * QVector4D(float(p.x), float(p.y), float(p.z), 1.f);
        if (q.w() <= 1e-3f)
            continue;
        const double d = std::hypot(double(q.x() / q.w()) - canvasX, double(q.y() / q.w()) - canvasY);
        if (d <= bestDistance) {
            bestDistance = d;
            best = int(i);
        }
    }
    return best;
}

int PreviewController::pilotPathClickAt(double canvasX, double canvasY, double tolerance)
{
    if (!m_pilot.on)
        return -1;
    // On the line between two points (or the start and the first): insert there, where it is.
    if (!m_path.points.empty()) {
        pl::MoveInput in;
        in.start = pilotMoveStart();
        in.frameHeight = projectSize().height();
        in.sampleRate = 30.0;
        in.path = m_path.points;
        in.pathLook = pl::PathLook::Fixed;
        const pl::MovePlan plan = pl::planMove(pl::MoveKind::DrawnPath, pl::defaultMoveSettings(pl::MoveKind::DrawnPath), in);
        if (plan.error.empty()) {
            const QSizeF canvas = projectSize();
            const QMatrix4x4 view = drift::cameraViewProjection(pilotSceneCamera(pilotDisplayCamera()), canvas);
            const QPointF at(canvasX, canvasY);
            double best = std::max(0.0, tolerance);
            int bestSample = -1;
            QPointF last;
            bool haveLast = false;
            for (size_t i = 0; i < plan.samples.size(); ++i) {
                const pl::Vec3 &e = plan.samples[i].pose.eye;
                const QVector4D q = view * QVector4D(float(e.x), float(e.y), float(e.z), 1.f);
                if (q.w() <= 1e-3f) {
                    haveLast = false;
                    continue;
                }
                const QPointF pt(double(q.x() / q.w()), double(q.y() / q.w()));
                if (haveLast) {
                    const double d = segmentDistance(at, last, pt);
                    if (d <= best) {
                        best = d;
                        bestSample = int(i);
                    }
                }
                last = pt;
                haveLast = true;
            }
            if (bestSample > 0) {
                const long long t = plan.samples[size_t(bestSample)].timeUs;
                // Before the first point the camera passes after `t`.
                size_t index = 0;
                while (index < plan.pointTimesUs.size() && plan.pointTimesUs[index] < t)
                    ++index;
                if (index < m_path.points.size()) {
                    pl::PathPoint point;
                    point.at = plan.samples[size_t(bestSample)].pose.eye;
                    m_path.points.insert(m_path.points.begin() + std::ptrdiff_t(index), point);
                    m_path.selected = int(index);
                    emit pilotChanged();
                    return int(index);
                }
            }
        }
    }
    pl::PathPoint point;
    point.at = pilotPathPlanePoint(canvasX, canvasY, m_path.points.empty() ? pilotPathReference() : m_path.points.back().at);
    m_path.points.push_back(point);
    m_path.selected = int(m_path.points.size()) - 1;
    emit pilotChanged();
    return m_path.selected;
}

int PreviewController::pilotPathAddWorld(double x, double y, double z)
{
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
        return -1;
    pl::PathPoint point;
    point.at = {x, y, z};
    m_path.points.push_back(point);
    m_path.selected = int(m_path.points.size()) - 1;
    emit pilotChanged();
    return m_path.selected;
}

void PreviewController::pilotPathSelect(int index)
{
    m_path.selected = index >= 0 && index < int(m_path.points.size()) ? index : -1;
    emit pilotChanged();
}

void PreviewController::pilotPathDelete(int index)
{
    if (index < 0)
        index = m_path.selected;
    if (index < 0 || index >= int(m_path.points.size()))
        return;
    m_path.points.erase(m_path.points.begin() + index);
    m_path.selected = m_path.points.empty() ? -1 : std::min(index, int(m_path.points.size()) - 1);
    emit pilotChanged();
}

void PreviewController::pilotPathClear()
{
    m_path.points.clear();
    m_path.selected = -1;
    m_path.dragIndex = -1;
    emit pilotChanged();
}

void PreviewController::pilotPathBeginDrag(int index, double canvasX, double canvasY)
{
    if (index < 0 || index >= int(m_path.points.size()))
        return;
    m_path.dragIndex = index;
    m_path.selected = index;
    m_path.dragRef = m_path.points[size_t(index)].at;
    m_path.dragLast = QPointF(canvasX, canvasY);
    emit pilotChanged();
}

void PreviewController::pilotPathDragTo(double canvasX, double canvasY, bool vertical)
{
    const int i = m_path.dragIndex;
    if (i < 0 || i >= int(m_path.points.size()) || !std::isfinite(canvasX) || !std::isfinite(canvasY))
        return;
    pl::Vec3 &at = m_path.points[size_t(i)].at;
    if (vertical) {
        // Straight up and down: the pointer's rise, at the point's depth.
        const pl::CameraPose cam = pilotDisplayCamera();
        const double depth = std::max(1.0, pl::depthOf(cam, at));
        at.y += (canvasY - m_path.dragLast.y()) * depth / std::max(1.0, cam.zoom);
        m_path.dragRef = at;
    } else {
        at = pilotPathPlanePoint(canvasX, canvasY, m_path.dragRef);
    }
    m_path.dragLast = QPointF(canvasX, canvasY);
    emit pilotChanged();
}

void PreviewController::pilotPathEndDrag()
{
    m_path.dragIndex = -1;
    emit pilotChanged();
}

int PreviewController::pilotPathStroke(const QVariantList &canvasPoints)
{
    if (canvasPoints.size() < 2)
        return 0;
    const pl::Vec3 ref = m_path.points.empty() ? pilotPathReference() : m_path.points.back().at;
    std::vector<pl::Vec3> stroke;
    double strokeLength = 0.0;
    for (const QVariant &v : canvasPoints) {
        const QVariantMap m = v.toMap();
        stroke.push_back(pilotPathPlanePoint(m.value(QStringLiteral("x")).toDouble(), m.value(QStringLiteral("y")).toDouble(), ref));
        if (stroke.size() > 1)
            strokeLength += length(sub(stroke.back(), stroke[stroke.size() - 2]));
    }
    // Kept within a fiftieth of the stroke: its shape, not the hand's tremor.
    const std::vector<pl::Vec3> kept = pl::simplifyStroke(stroke, std::max(2.0, strokeLength * 0.02), 24);
    int added = 0;
    for (size_t i = 0; i < kept.size(); ++i) {
        // A stroke begun on the last point carries on from it.
        if (i == 0 && !m_path.points.empty() && length(sub(kept[0], m_path.points.back().at)) < strokeLength * 0.03)
            continue;
        pl::PathPoint point;
        point.at = kept[i];
        m_path.points.push_back(point);
        ++added;
    }
    if (added > 0)
        m_path.selected = int(m_path.points.size()) - 1;
    emit pilotChanged();
    return added;
}

// ---- Looks and heights ----------------------------------------------------------------------------

void PreviewController::pilotPathSetLook(const QString &look)
{
    m_path.look = lookFromName(look);
    emit pilotChanged();
}

void PreviewController::pilotPathSetPointLook(int index, double yaw, double pitch)
{
    if (index < 0)
        index = m_path.selected;
    if (index < 0 || index >= int(m_path.points.size()) || !std::isfinite(yaw) || !std::isfinite(pitch))
        return;
    pl::PathPoint &p = m_path.points[size_t(index)];
    p.ownLook = true;
    p.yaw = yaw;
    p.pitch = std::clamp(pitch, -pl::kMaxPitch, pl::kMaxPitch);
    m_path.look = int(pl::PathLook::PerPoint);
    emit pilotChanged();
}

void PreviewController::pilotPathClearPointLook(int index)
{
    if (index < 0)
        index = m_path.selected;
    if (index < 0 || index >= int(m_path.points.size()))
        return;
    m_path.points[size_t(index)].ownLook = false;
    emit pilotChanged();
}

bool PreviewController::pilotPathAimAt(double canvasX, double canvasY)
{
    const int i = m_path.selected;
    if (i < 0 || i >= int(m_path.points.size())) {
        emit pilotMessage(tr("Pick a point of the path first"));
        return false;
    }
    pl::Vec3 target;
    QString clipId;
    if (!pilotWorldPointAt(canvasX, canvasY, &target, &clipId))
        return false;
    const pl::Vec3 d = sub(target, m_path.points[size_t(i)].at);
    if (length(d) < 1.0)
        return false;
    double yaw = 0.0;
    double pitch = 0.0;
    pl::headingOf(d, &yaw, &pitch);
    pilotPathSetPointLook(i, yaw, pitch);
    emit pilotMessage(tr("Point %1 looks there now").arg(i + 1));
    return true;
}

void PreviewController::pilotPathSetHeight(int index, double metresAboveStart)
{
    if (index < 0)
        index = m_path.selected;
    if (index < 0 || index >= int(m_path.points.size()) || !std::isfinite(metresAboveStart))
        return;
    m_path.points[size_t(index)].at.y = pilotMoveStart().eye.y - metresAboveStart * 100.0;
    emit pilotChanged();
}
