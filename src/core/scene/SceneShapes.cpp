// Dafin: Scene Title v2 shapes. See SceneShapes.h; mirror of tools/scene-ref/scene_shapes.py.
//
// Every expression below is written in the same order as the reference's, in binary64, and this file
// is compiled without FMA contraction (CMakeLists.txt, -ffp-contract=off; the pragmas cover clang and
// MSVC), so the geometry matches to 1e-9 relative.

#include "core/scene/SceneShapes.h"

#include <QJsonArray>
#include <QJsonValue>

#include <algorithm>
#include <cmath>
#include <utility>

#if defined(__clang__)
#pragma clang fp contract(off)
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#pragma float_control(precise, on, push)
#endif

namespace drift::scene::shapes {
namespace {
constexpr double kEps = 1e-12;
constexpr double kRoundJoinStep = M_PI / 16;

struct Bad
{
    QString message;
};

[[noreturn]] void bad(const QString &m) { throw Bad{m}; }

QPointF vec2(const QJsonValue &v, const QString &where, const QPointF &def, bool hasDefault)
{
    if (v.isUndefined() && hasDefault)
        return def;
    const QJsonArray a = v.toArray();
    if (!v.isArray() || a.size() != 2 || !a[0].isDouble() || !a[1].isDouble())
        bad(QStringLiteral("%1: expected a list of 2 numbers").arg(where));
    return QPointF(a[0].toDouble(), a[1].toDouble());
}

double hyp(const QPointF &a, const QPointF &b) { return std::hypot(b.x() - a.x(), b.y() - a.y()); }

QVector<QPointF> dedupe(const QVector<QPointF> &pts, bool closed)
{
    QVector<int> keep{0};
    for (int i = 1; i < pts.size(); ++i)
        if (hyp(pts[keep.last()], pts[i]) > kEps)
            keep << i;
    if (closed && keep.size() > 1 && hyp(pts[keep.last()], pts[keep.first()]) <= kEps)
        keep.removeLast();
    QVector<QPointF> out;
    for (int i : keep)
        out << pts[i];
    return out;
}

QVector<QPointF> pointList(const Contour &c)
{
    QVector<QPointF> p = c.pts;
    if (c.closed && !p.isEmpty())
        p << p.first();
    return p;
}

// Sub-polyline of an open polyline between arc lengths d0 <= d1; empty when fewer than two points.
QVector<QPointF> sliceByLength(const QVector<QPointF> &pts, double d0, double d1)
{
    QVector<QPointF> out;
    double acc = 0.0;
    for (int i = 0; i + 1 < pts.size(); ++i) {
        const QPointF a = pts[i], b = pts[i + 1];
        const double seg = std::hypot(b.x() - a.x(), b.y() - a.y());
        const double s0 = acc, s1 = acc + seg;
        acc = s1;
        if (seg <= 0 || s1 < d0 || s0 > d1)
            continue;
        const double lo = std::max(d0, s0), hi = std::min(d1, s1);
        if (hi < lo)
            continue;
        const double ka = (lo - s0) / seg, kb = (hi - s0) / seg;
        const QPointF pa(a.x() + (b.x() - a.x()) * ka, a.y() + (b.y() - a.y()) * ka);
        const QPointF pb(a.x() + (b.x() - a.x()) * kb, a.y() + (b.y() - a.y()) * kb);
        if (out.isEmpty())
            out << pa;
        else if (hyp(out.last(), pa) > kEps)
            out << pa;
        if (hyp(out.last(), pb) > kEps || out.size() == 1)
            out << pb;
    }
    if (out.size() < 2)
        out.clear();
    return out;
}

ContourSpec parseContour(const QJsonObject &c, const QString &where)
{
    ContourSpec s;
    s.closed = c.value(QStringLiteral("closed")).toBool(false);
    s.mode = c.contains(QStringLiteral("mode")) ? c.value(QStringLiteral("mode")).toString() : QStringLiteral("add");
    if (c.contains(QStringLiteral("nodes"))) {
        const QJsonArray ns = c.value(QStringLiteral("nodes")).toArray();
        for (int i = 0; i < ns.size(); ++i) {
            const QJsonObject n = ns[i].toObject();
            const QString w = QStringLiteral("%1.nodes[%2]").arg(where).arg(i);
            Node node;
            node.p = vec2(n.value(QStringLiteral("p")), w + QStringLiteral(".p"), {}, false);
            node.in = vec2(n.value(QStringLiteral("in")), w + QStringLiteral(".in"), QPointF(0, 0), true);
            node.out = vec2(n.value(QStringLiteral("out")), w + QStringLiteral(".out"), QPointF(0, 0), true);
            s.nodes << node;
        }
    } else if (c.contains(QStringLiteral("points"))) {
        const QJsonArray ps = c.value(QStringLiteral("points")).toArray();
        for (int i = 0; i < ps.size(); ++i)
            s.nodes << Node{vec2(ps[i], QStringLiteral("%1.points[%2]").arg(where).arg(i), {}, false), QPointF(0, 0), QPointF(0, 0)};
    } else {
        bad(QStringLiteral("%1: a path needs \"nodes\" or \"points\"").arg(where));
    }
    return s;
}

motion::Track trackOf(const QJsonObject &o, const char *key, motion::Track def, const QString &where)
{
    if (!o.contains(QLatin1String(key)))
        return def;
    QString err;
    const auto t = motion::parseTrack(o.value(QLatin1String(key)), where, &err);
    if (!t)
        bad(err);
    return *t;
}

bool inList(const QString &v, std::initializer_list<const char *> l)
{
    for (const char *s : l)
        if (v == QLatin1String(s))
            return true;
    return false;
}
} // namespace

std::optional<PathSpec> parsePath(const QJsonObject &a, int version, QString *error)
{
    try {
        const QString id = a.value(QStringLiteral("id")).toString();
        if (version == 1)
            bad(QStringLiteral("%1: path actors and operators need \"version\": 2").arg(id));
        PathSpec spec;
        if (a.contains(QStringLiteral("stroke")) && !a.value(QStringLiteral("stroke")).isNull()) {
            const QJsonObject st = a.value(QStringLiteral("stroke")).toObject();
            spec.stroke.present = true;
            if (st.contains(QStringLiteral("width")))
                spec.stroke.width = st.value(QStringLiteral("width")).toDouble();
            if (st.contains(QStringLiteral("cap")))
                spec.stroke.cap = st.value(QStringLiteral("cap")).toString();
            if (st.contains(QStringLiteral("join")))
                spec.stroke.join = st.value(QStringLiteral("join")).toString();
            if (st.contains(QStringLiteral("miterLimit")))
                spec.stroke.miterLimit = st.value(QStringLiteral("miterLimit")).toDouble();
            for (const QJsonValue &d : st.value(QStringLiteral("dash")).toArray())
                spec.stroke.dash << d.toDouble();
            spec.stroke.dashOffset = trackOf(st, "dashOffset", spec.stroke.dashOffset, id + QStringLiteral(".stroke.dashOffset"));
            if (!inList(spec.stroke.cap, {"butt", "round", "square"}))
                bad(QStringLiteral("%1: stroke.cap must be one of ('butt', 'round', 'square')").arg(id));
            if (!inList(spec.stroke.join, {"miter", "round", "bevel"}))
                bad(QStringLiteral("%1: stroke.join must be one of ('miter', 'round', 'bevel')").arg(id));
            if (!(spec.stroke.width >= 0))
                bad(QStringLiteral("%1: stroke.width must be >= 0").arg(id));
            if (spec.stroke.miterLimit < 1)
                bad(QStringLiteral("%1: stroke.miterLimit must be >= 1").arg(id));
        }
        spec.hasFill = a.contains(QStringLiteral("fill")) && !a.value(QStringLiteral("fill")).isNull();
        if (a.contains(QStringLiteral("contours"))) {
            const QJsonArray cs = a.value(QStringLiteral("contours")).toArray();
            for (int i = 0; i < cs.size(); ++i)
                spec.contours << parseContour(cs[i].toObject(), QStringLiteral("%1[%2]").arg(id).arg(i));
        } else {
            spec.contours << parseContour(a, QStringLiteral("%1[0]").arg(id));
        }
        for (const ContourSpec &c : std::as_const(spec.contours)) {
            if (c.nodes.size() < 2)
                bad(QStringLiteral("%1: a contour needs at least two nodes").arg(id));
            if (c.closed && c.nodes.size() < 3)
                bad(QStringLiteral("%1: a closed contour needs at least three nodes").arg(id));
            if (!inList(c.mode, {"add", "subtract", "intersect", "exclude"}))
                bad(QStringLiteral("%1: contour mode must be one of ('add', 'subtract', 'intersect', 'exclude')").arg(id));
        }
        const QJsonObject tr = a.value(QStringLiteral("trim")).toObject();
        spec.trimStart = trackOf(tr, "start", spec.trimStart, id + QStringLiteral(".trim.start"));
        spec.trimEnd = trackOf(tr, "end", spec.trimEnd, id + QStringLiteral(".trim.end"));
        spec.trimOffset = trackOf(tr, "offset", spec.trimOffset, id + QStringLiteral(".trim.offset"));
        const QJsonArray ops = a.value(QStringLiteral("operators")).toArray();
        qint64 product = 1;
        for (int i = 0; i < ops.size(); ++i) {
            const QJsonObject o = ops[i].toObject();
            const QString k = o.value(QStringLiteral("type")).toString();
            Operator op;
            if (k == QLatin1String("offsetPath")) {
                op.kind = Operator::OffsetPath;
                op.amount = trackOf(o, "amount", op.amount, id + QStringLiteral(".offsetPath.amount"));
                op.join = o.contains(QStringLiteral("join")) ? o.value(QStringLiteral("join")).toString() : QStringLiteral("miter");
                op.miterLimit = o.contains(QStringLiteral("miterLimit")) ? o.value(QStringLiteral("miterLimit")).toDouble() : 4.0;
                if (!inList(op.join, {"miter", "round", "bevel"}))
                    bad(QStringLiteral("%1: offsetPath.join must be one of ('miter', 'round', 'bevel')").arg(id));
            } else if (k == QLatin1String("mergePaths")) {
                op.kind = Operator::MergePaths;
            } else if (k == QLatin1String("repeater")) {
                op.kind = Operator::Repeater;
                for (int j = i; j < ops.size(); ++j)
                    if (ops[j].toObject().value(QStringLiteral("type")).toString() != QLatin1String("repeater"))
                        bad(QStringLiteral("%1: repeaters must come after offsetPath and mergePaths").arg(id));
                const QJsonValue n = o.contains(QStringLiteral("count")) ? o.value(QStringLiteral("count")) : QJsonValue(1);
                const double nd = n.toDouble(-1);
                if (!n.isDouble() || nd != std::floor(nd) || nd < 1 || nd > kMaxCopies)
                    bad(QStringLiteral("%1: repeater.count must be an integer 1..%2").arg(id).arg(kMaxCopies));
                op.count = int(nd);
                product *= op.count;
                if (o.contains(QStringLiteral("anchor"))) {
                    op.hasAnchor = true;
                    op.anchor = vec2(o.value(QStringLiteral("anchor")), id + QStringLiteral(".repeater.anchor"), {}, false);
                }
                op.positionStep = trackOf(o, "positionStep", op.positionStep, id + QStringLiteral(".repeater.positionStep"));
                op.rotationStepDeg = trackOf(o, "rotationStepDeg", op.rotationStepDeg, id + QStringLiteral(".repeater.rotationStepDeg"));
                op.scaleStep = trackOf(o, "scaleStep", op.scaleStep, id + QStringLiteral(".repeater.scaleStep"));
                op.opacityStep = trackOf(o, "opacityStep", op.opacityStep, id + QStringLiteral(".repeater.opacityStep"));
            } else {
                bad(QStringLiteral("%1: unknown operator '%2'").arg(id, k));
            }
            if (op.kind != Operator::Repeater)
                for (const ContourSpec &c : std::as_const(spec.contours))
                    if (!c.closed)
                        bad(QStringLiteral("%1: %2 needs closed contours").arg(id, k));
            spec.ops << op;
        }
        if (product > kMaxCopies)
            bad(QStringLiteral("%1: the repeaters make %2 copies; the limit is %3").arg(id).arg(product).arg(kMaxCopies));
        if (spec.contours.first().mode != QLatin1String("add"))
            bad(QStringLiteral("%1: the first contour must be \"add\"").arg(id));
        bool anyMerge = false, anyMode = false;
        for (const Operator &o : std::as_const(spec.ops))
            anyMerge |= o.kind == Operator::MergePaths;
        for (int i = 1; i < spec.contours.size(); ++i)
            anyMode |= spec.contours[i].mode != QLatin1String("add");
        if (anyMode && !anyMerge)
            bad(QStringLiteral("%1: contour modes other than \"add\" need a mergePaths operator").arg(id));
        return spec;
    } catch (const Bad &b) {
        if (error)
            *error = b.message;
        return std::nullopt;
    }
}

QVector<QPointF> flatten(const QVector<Node> &nodes, bool closed)
{
    const int n = nodes.size();
    const int segs = closed ? n : n - 1;
    QVector<QPointF> pts{nodes[0].p};
    for (int i = 0; i < segs; ++i) {
        const QPointF p0 = nodes[i].p, o0 = nodes[i].out;
        const QPointF p1 = nodes[(i + 1) % n].p, i1 = nodes[(i + 1) % n].in;
        if (o0.x() == 0.0 && o0.y() == 0.0 && i1.x() == 0.0 && i1.y() == 0.0) {
            pts << p1;
            continue;
        }
        const double c0x = p0.x() + o0.x(), c0y = p0.y() + o0.y();
        const double c1x = p1.x() + i1.x(), c1y = p1.y() + i1.y();
        for (int k = 1; k <= kFlattenSteps; ++k) {
            const double t = double(k) / kFlattenSteps;
            const double u = 1.0 - t;
            const double a0 = u * u * u, a1 = 3.0 * u * u * t, a2 = 3.0 * u * t * t, a3 = t * t * t;
            pts << QPointF(a0 * p0.x() + a1 * c0x + a2 * c1x + a3 * p1.x(), a0 * p0.y() + a1 * c0y + a2 * c1y + a3 * p1.y());
        }
    }
    if (closed && pts.size() > 1)
        pts.removeLast(); // the last point is the first again
    return dedupe(pts, closed);
}

double length(const Contour &c)
{
    if (c.pts.size() < 2)
        return 0.0;
    double sum = 0.0;
    const int n = c.pts.size();
    const int edges = c.closed ? n : n - 1;
    for (int i = 0; i < edges; ++i)
        sum += hyp(c.pts[i], c.pts[(i + 1) % n]);
    return sum;
}

QList<Contour> trim(const Contour &c, double start, double end, double offset)
{
    const double L = length(c);
    if (L <= 0)
        return {};
    double lo = start <= end ? start : end, hi = start <= end ? end : start;
    QList<QVector<QPointF>> parts;
    if (c.closed) {
        lo += offset;
        hi += offset;
        if (hi - lo >= 1.0 - 1e-12)
            return {c};
        const double lo0 = lo - std::floor(lo);
        const double hi0 = lo0 + (hi - lo);
        const QVector<QPointF> pl = pointList(c);
        if (hi0 <= 1.0) {
            parts << sliceByLength(pl, lo0 * L, hi0 * L);
        } else {
            parts << sliceByLength(pl, lo0 * L, L);
            parts << sliceByLength(pl, 0.0, (hi0 - 1.0) * L);
        }
    } else {
        lo = std::max(0.0, std::min(1.0, lo));
        hi = std::max(0.0, std::min(1.0, hi));
        if (hi - lo <= 0 && !(lo == 0.0 && hi == 1.0))
            return {};
        if (lo == 0.0 && hi == 1.0)
            return {c};
        parts << sliceByLength(c.pts, lo * L, hi * L);
    }
    QList<Contour> out;
    for (const auto &p : std::as_const(parts))
        if (!p.isEmpty())
            out << Contour{p, false, c.mode};
    return out;
}

QList<Contour> dash(const Contour &c, const QVector<double> &pattern, double offset, QString *error)
{
    QVector<double> pat = pattern;
    double sum = 0.0;
    bool neg = false;
    for (double v : pat) {
        sum += v;
        neg |= v < 0;
    }
    if (pat.isEmpty() || neg || sum <= 0) {
        if (error)
            *error = QStringLiteral("dash: the pattern needs non-negative lengths with a positive sum");
        return {};
    }
    if (pat.size() % 2)
        pat += pattern;
    const double L = length(c);
    const QVector<QPointF> pl = pointList(c);
    double period = 0.0;
    for (double v : pat)
        period += v;
    double m = std::fmod(offset, period); // Python's float %: the result takes the divisor's sign
    if (m != 0.0 && m < 0.0)
        m += period;
    double pos = -m;
    QList<Contour> out;
    int i = 0;
    while (pos < L) {
        const double ln = pat[i % pat.size()];
        if (i % 2 == 0 && ln > 0) {
            const double d0 = std::max(0.0, pos), d1 = std::min(L, pos + ln);
            if (d1 > d0) {
                const QVector<QPointF> s = sliceByLength(pl, d0, d1);
                if (!s.isEmpty())
                    out << Contour{s, false, c.mode};
            }
        }
        pos += ln;
        ++i;
        if (out.size() > kMaxDashes || i > 4 * kMaxDashes) {
            if (error)
                *error = QStringLiteral("dash: more than %1 dashes; use a longer pattern").arg(kMaxDashes);
            return {};
        }
    }
    return out;
}

double signedArea(const QVector<QPointF> &p)
{
    double s = 0.0;
    const int n = p.size();
    for (int i = 0; i < n; ++i) {
        const QPointF &a = p[i], &b = p[(i + 1) % n];
        s += a.x() * b.y() - b.x() * a.y();
    }
    return 0.5 * s;
}

Contour offsetClosed(const Contour &c, double amount, const QString &join, double miterLimit, QString *error)
{
    const QVector<QPointF> &p = c.pts;
    const int n = p.size();
    if (n < 3 || amount == 0)
        return c;
    const double area = signedArea(p);
    if (std::fabs(area) <= kEps) {
        if (error)
            *error = QStringLiteral("Offset Path: the contour has no area");
        return c;
    }
    const double sgn = area > 0 ? 1.0 : -1.0;
    QVector<QPointF> d(n), nrm(n);
    for (int i = 0; i < n; ++i) {
        const QPointF &a = p[i], &b = p[(i + 1) % n];
        const double dx = b.x() - a.x(), dy = b.y() - a.y();
        const double ln = std::hypot(dx, dy);
        d[i] = QPointF(dx / ln, dy / ln);
        nrm[i] = QPointF(sgn * d[i].y(), -sgn * d[i].x());
    }
    QVector<QPointF> out;
    for (int i = 0; i < n; ++i) {
        const int k0 = (i + n - 1) % n;
        const QPointF n0 = nrm[k0], n1 = nrm[i], P = p[i];
        const double cross = d[k0].x() * d[i].y() - d[k0].y() * d[i].x();
        const double dot = n0.x() * n1.x() + n0.y() * n1.y();
        const bool convex = cross * sgn > 1e-12;
        const bool outer = amount > 0 ? convex : (cross * sgn < -1e-12);
        const double den = 1.0 + dot;
        if (!outer || den < 1e-9) {
            if (den >= 1e-9)
                out << QPointF(P.x() + amount * (n0.x() + n1.x()) / den, P.y() + amount * (n0.y() + n1.y()) / den);
            else
                out << QPointF(P.x() + amount * n0.x(), P.y() + amount * n0.y());
            continue;
        }
        if (join == QLatin1String("miter") && (1.0 / std::sqrt(den / 2.0)) <= miterLimit) {
            out << QPointF(P.x() + amount * (n0.x() + n1.x()) / den, P.y() + amount * (n0.y() + n1.y()) / den);
        } else if (join == QLatin1String("round")) {
            const double cr = n0.x() * n1.y() - n0.y() * n1.x();
            const double ang = std::atan2(std::fabs(cr), dot);
            const int steps = std::max(1, int(std::ceil(ang / kRoundJoinStep - 1e-12)));
            const double sdir = cr > 0 ? 1.0 : -1.0;
            for (int k = 0; k <= steps; ++k) {
                const double th = sdir * ang * k / steps;
                const double cs = std::cos(th), sn = std::sin(th);
                out << QPointF(P.x() + amount * (n0.x() * cs - n0.y() * sn), P.y() + amount * (n0.x() * sn + n0.y() * cs));
            }
        } else { // bevel, or a miter beyond its limit
            out << QPointF(P.x() + amount * n0.x(), P.y() + amount * n0.y());
            out << QPointF(P.x() + amount * n1.x(), P.y() + amount * n1.y());
        }
    }
    return Contour{dedupe(out, true), true, c.mode};
}

QList<Copy> repeaterCopies(const Operator &rep, double baseOpacity, QPointF anchor, double t)
{
    const motion::Vec pos = rep.positionStep.at(t);
    const double px = pos.value(0), py = pos.value(1);
    const double rot = rep.rotationStepDeg.num(t), sc = rep.scaleStep.num(t), op = rep.opacityStep.num(t);
    if (rep.hasAnchor)
        anchor = rep.anchor;
    const double ax = anchor.x(), ay = anchor.y();
    QList<Copy> out;
    for (int i = 0; i < rep.count; ++i) {
        const double s = std::max(0.0, 1.0 + i * sc);
        const double th = (i * rot) * (M_PI / 180.0);
        const double c = std::cos(th), sn = std::sin(th);
        Copy cp;
        cp.A = {s * c, -(s * sn), s * sn, s * c};
        cp.t = QPointF(ax + i * px - (cp.A[0] * ax + cp.A[1] * ay), ay + i * py - (cp.A[2] * ax + cp.A[3] * ay));
        cp.opacity = std::min(1.0, std::max(0.0, baseOpacity * (1.0 + i * op)));
        out << cp;
    }
    return out;
}

QList<Copy> repeaterChain(const QList<Operator> &reps, double baseOpacity, QPointF anchor, double t)
{
    QList<Copy> copies{Copy{}};
    for (const Operator &rep : reps) {
        QList<Copy> next;
        for (const Copy &c2 : repeaterCopies(rep, 1.0, anchor, t))
            for (const Copy &c1 : std::as_const(copies)) {
                Copy m;
                m.A = {c2.A[0] * c1.A[0] + c2.A[1] * c1.A[2], c2.A[0] * c1.A[1] + c2.A[1] * c1.A[3],
                       c2.A[2] * c1.A[0] + c2.A[3] * c1.A[2], c2.A[2] * c1.A[1] + c2.A[3] * c1.A[3]};
                m.t = QPointF(c2.A[0] * c1.t.x() + c2.A[1] * c1.t.y() + c2.t.x(), c2.A[2] * c1.t.x() + c2.A[3] * c1.t.y() + c2.t.y());
                m.opacity = c1.opacity * c2.opacity;
                next << m;
            }
        copies = next;
    }
    for (Copy &c : copies)
        c.opacity = std::min(1.0, std::max(0.0, baseOpacity * c.opacity));
    return copies;
}

static QRectF boundsOf(const QList<Contour> &cs)
{
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool first = true;
    for (const Contour &c : cs)
        for (const QPointF &p : c.pts) {
            if (first) {
                x0 = x1 = p.x();
                y0 = y1 = p.y();
                first = false;
            }
            x0 = std::min(x0, p.x());
            x1 = std::max(x1, p.x());
            y0 = std::min(y0, p.y());
            y1 = std::max(y1, p.y());
        }
    return QRectF(QPointF(x0, y0), QPointF(x1, y1));
}

std::optional<Geometry> geometry(const PathSpec &spec, double t, double progress, double baseOpacity, const MergeFn &merge,
                                 QString *error)
{
    QList<Contour> cs;
    for (const ContourSpec &s : spec.contours)
        cs << Contour{flatten(s.nodes, s.closed), s.closed, s.mode};
    Geometry g;
    QList<Operator> reps;
    for (const Operator &op : spec.ops) {
        if (op.kind == Operator::OffsetPath) {
            const double amt = op.amount.num(t);
            for (Contour &c : cs) {
                QString err;
                c = offsetClosed(c, amt, op.join, op.miterLimit, &err);
                if (!err.isEmpty()) {
                    if (error)
                        *error = err;
                    return std::nullopt;
                }
            }
        } else if (op.kind == Operator::MergePaths) {
            if (merge)
                cs = merge(cs);
            g.merged = true;
        } else {
            reps << op;
        }
    }
    const QRectF box = boundsOf(cs);
    const QPointF centre((box.left() + box.right()) / 2, (box.top() + box.bottom()) / 2);
    if (spec.hasFill)
        for (const Contour &c : cs)
            if (c.closed)
                g.fills << c;
    if (spec.stroke.present && spec.stroke.width > 0) {
        const double a = spec.trimStart.num(t), b = spec.trimEnd.num(t), off = spec.trimOffset.num(t);
        const double lo = a <= b ? a : b, hi = a <= b ? b : a;
        const double s0 = lo, e0 = lo + (hi - lo) * std::max(0.0, std::min(1.0, progress));
        for (const Contour &c : std::as_const(cs)) {
            const QList<Contour> parts = (s0 != 0.0 || e0 != 1.0) ? trim(c, s0, e0, off) : QList<Contour>{c};
            for (const Contour &tc : parts) {
                if (spec.stroke.dash.isEmpty()) {
                    g.strokes << tc;
                } else {
                    QString err;
                    const QList<Contour> ds = dash(tc, spec.stroke.dash, spec.stroke.dashOffset.num(t), &err);
                    if (!err.isEmpty()) {
                        if (error)
                            *error = err;
                        return std::nullopt;
                    }
                    g.strokes << ds;
                }
            }
        }
    }
    g.copies = repeaterChain(reps, baseOpacity, centre, t);
    g.anchor = centre;
    return g;
}

QRectF restBox(const PathSpec &spec)
{
    QList<Contour> cs;
    for (const ContourSpec &s : spec.contours)
        cs << Contour{flatten(s.nodes, s.closed), s.closed, s.mode};
    const QRectF b = boundsOf(cs);
    const double x0 = b.left(), y0 = b.top(), x1 = b.right(), y1 = b.bottom();
    double pad = 2.0;
    if (spec.stroke.present)
        pad += spec.stroke.width * std::max(1.0, spec.stroke.join == QLatin1String("miter") ? spec.stroke.miterLimit : 1.0) / 2;
    QList<Operator> reps;
    for (const Operator &op : spec.ops) {
        if (op.kind == Operator::OffsetPath) {
            double m = 0.0;
            if (op.amount.isKeyed()) {
                for (const motion::Key &k : op.amount.keys)
                    m = std::max(m, std::fabs(k.v.value(0)));
            } else {
                m = std::fabs(op.amount.constant.value(0));
            }
            pad += m;
        } else if (op.kind == Operator::Repeater) {
            reps << op;
        }
    }
    double bx0 = x0 - pad, by0 = y0 - pad, bx1 = x1 + pad, by1 = y1 + pad;
    if (!reps.isEmpty()) {
        const double cx[4] = {bx0, bx1, bx1, bx0}, cy[4] = {by0, by0, by1, by1};
        double rx0 = bx0, ry0 = by0, rx1 = bx1, ry1 = by1;
        for (const Copy &c : repeaterChain(reps, 1.0, QPointF((x0 + x1) / 2, (y0 + y1) / 2), 0.0))
            for (int i = 0; i < 4; ++i) {
                const double X = cx[i] * c.A[0] + cy[i] * c.A[1] + c.t.x(), Y = cx[i] * c.A[2] + cy[i] * c.A[3] + c.t.y();
                rx0 = std::min(rx0, X);
                rx1 = std::max(rx1, X);
                ry0 = std::min(ry0, Y);
                ry1 = std::max(ry1, Y);
            }
        bx0 = rx0;
        by0 = ry0;
        bx1 = rx1;
        by1 = ry1;
    }
    return QRectF(QPointF(bx0, by0), QPointF(bx1, by1));
}

static QJsonArray contoursJson(const QList<Contour> &cs)
{
    QJsonArray out;
    for (const Contour &c : cs) {
        QJsonArray pts;
        for (const QPointF &p : c.pts)
            pts.append(QJsonArray{p.x(), p.y()});
        out.append(QJsonObject{{QStringLiteral("closed"), c.closed}, {QStringLiteral("pts"), pts}});
    }
    return out;
}

QJsonObject dumpGeometry(const PathSpec &spec, double t, double progress, double baseOpacity)
{
    QString err;
    const auto g = geometry(spec, t, progress, baseOpacity, nullptr, &err);
    QJsonObject o;
    if (!g) {
        o.insert(QStringLiteral("error"), err);
        return o;
    }
    QJsonArray copies;
    for (const Copy &c : g->copies)
        copies.append(QJsonObject{{QStringLiteral("A"), QJsonArray{c.A[0], c.A[1], c.A[2], c.A[3]}},
                                  {QStringLiteral("t"), QJsonArray{c.t.x(), c.t.y()}},
                                  {QStringLiteral("opacity"), c.opacity}});
    o.insert(QStringLiteral("progress"), progress);
    o.insert(QStringLiteral("opacity"), baseOpacity);
    o.insert(QStringLiteral("copies"), copies);
    o.insert(QStringLiteral("merged"), g->merged);
    if (!g->merged) {
        o.insert(QStringLiteral("fills"), contoursJson(g->fills));
        o.insert(QStringLiteral("strokes"), contoursJson(g->strokes));
    }
    return o;
}

} // namespace drift::scene::shapes
