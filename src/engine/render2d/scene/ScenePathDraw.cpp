// Dafin: Skia drawing of the v2 path actor. See ScenePathDraw.h.

#include "engine/render2d/scene/ScenePathDraw.h"

#include "include/core/SkCanvas.h"
#include "include/core/SkMatrix.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkPathTypes.h"
#include "include/pathops/SkPathOps.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace drift::scene::pathdraw {
namespace {
SkPath polygon(const shapes::Contour &c, SkPathFillType fill)
{
    std::vector<SkPoint> pts;
    pts.reserve(size_t(c.pts.size()));
    for (const QPointF &p : c.pts)
        pts.push_back(SkPoint::Make(SkScalar(p.x()), SkScalar(p.y())));
    return SkPath::Polygon(pts, c.closed, fill);
}

SkColor withOpacity(SkColor c, double opacity)
{
    const double a = std::clamp(double(SkColorGetA(c)) * opacity, 0.0, 255.0);
    return SkColorSetA(c, U8CPU(std::lround(a)));
}
} // namespace

QList<shapes::Contour> mergeContours(const QList<shapes::Contour> &contours)
{
    std::optional<SkPath> acc;
    for (int i = 0; i < contours.size(); ++i) {
        const SkPath p = polygon(contours[i], SkPathFillType::kEvenOdd);
        if (i == 0) {
            acc = p;
            continue;
        }
        const QString &m = contours[i].mode;
        const SkPathOp op = m == QLatin1String("subtract")    ? kDifference_SkPathOp
                            : m == QLatin1String("intersect") ? kIntersect_SkPathOp
                            : m == QLatin1String("exclude")   ? kXOR_SkPathOp
                                                              : kUnion_SkPathOp;
        const std::optional<SkPath> r = Op(*acc, p, op);
        if (!r)
            return {};
        acc = *r;
    }
    QList<shapes::Contour> out;
    if (!acc)
        return out;
    SkPath::Iter it(*acc, true);
    SkPoint pts[4];
    shapes::Contour cur;
    for (SkPath::Verb v = it.next(pts); v != SkPath::kDone_Verb; v = it.next(pts)) {
        switch (v) {
        case SkPath::kMove_Verb:
            cur = shapes::Contour();
            cur.closed = true;
            cur.pts << QPointF(pts[0].x(), pts[0].y());
            break;
        case SkPath::kLine_Verb:
            cur.pts << QPointF(pts[1].x(), pts[1].y());
            break;
        case SkPath::kClose_Verb:
            // forceClose repeats the first point as the last line; a closed contour does not
            if (cur.pts.size() > 1 && cur.pts.first() == cur.pts.last())
                cur.pts.removeLast();
            if (cur.pts.size() >= 3)
                out << cur;
            cur = shapes::Contour();
            break;
        default: // quads and cubics cannot come out of line-only inputs
            break;
        }
    }
    return out;
}

void draw(SkCanvas &canvas, const shapes::Geometry &g, const shapes::StrokeSpec &stroke, const Paints &paints,
          double dx, double dy)
{
    SkPath fillPath;
    bool haveFill = false;
    if (paints.hasFill && !g.fills.isEmpty()) {
        SkPathBuilder b(SkPathFillType::kEvenOdd);
        for (const shapes::Contour &c : g.fills) {
            if (c.pts.size() < 3)
                continue;
            b.addPath(polygon(c, SkPathFillType::kEvenOdd));
        }
        fillPath = b.detach();
        haveFill = !fillPath.isEmpty();
    }
    std::vector<SkPath> strokePaths;
    for (const shapes::Contour &c : g.strokes)
        if (c.pts.size() >= 2)
            strokePaths.push_back(polygon(c, SkPathFillType::kWinding));

    for (const shapes::Copy &cp : g.copies) {
        if (cp.opacity <= 0.0)
            continue;
        canvas.save();
        canvas.concat(SkMatrix::MakeAll(SkScalar(cp.A[0]), SkScalar(cp.A[1]), SkScalar(cp.t.x() + dx),
                                        SkScalar(cp.A[2]), SkScalar(cp.A[3]), SkScalar(cp.t.y() + dy), 0, 0, 1));
        SkPaint paint;
        paint.setAntiAlias(true);
        if (haveFill) {
            paint.setStyle(SkPaint::kFill_Style);
            paint.setColor(withOpacity(paints.fill, cp.opacity));
            canvas.drawPath(fillPath, paint);
        }
        if (stroke.present && stroke.width > 0 && !strokePaths.empty()) {
            paint.setStyle(SkPaint::kStroke_Style);
            paint.setColor(withOpacity(paints.stroke, cp.opacity));
            paint.setStrokeWidth(SkScalar(stroke.width));
            paint.setStrokeCap(stroke.cap == QLatin1String("round")    ? SkPaint::kRound_Cap
                               : stroke.cap == QLatin1String("square") ? SkPaint::kSquare_Cap
                                                                       : SkPaint::kButt_Cap);
            paint.setStrokeJoin(stroke.join == QLatin1String("round")   ? SkPaint::kRound_Join
                                : stroke.join == QLatin1String("bevel") ? SkPaint::kBevel_Join
                                                                        : SkPaint::kMiter_Join);
            paint.setStrokeMiter(SkScalar(stroke.miterLimit));
            for (const SkPath &p : strokePaths)
                canvas.drawPath(p, paint);
        }
        canvas.restore();
    }
}

} // namespace drift::scene::pathdraw
