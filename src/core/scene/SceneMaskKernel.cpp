#include "core/scene/SceneMaskKernel.h"

// FMA contraction would change the last bit of sums the reference does in separate steps.
#if defined(__clang__)
#pragma clang fp contract(off)
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#endif

#include <algorithm>
#include <cmath>

namespace drift::scene::maskkernel {

namespace {
constexpr double kPi = 3.14159265358979323846;
}

Poly flatten(const Mask &m)
{
    if (m.shape == Shape::Path)
        return m.points;
    Poly p;
    Pt c{};
    if (m.shape == Shape::Rect) {
        const double x0 = m.box[0], y0 = m.box[1], x1 = m.box[2], y1 = m.box[3];
        c = {(x0 + x1) / 2.0, (y0 + y1) / 2.0};
        p = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
    } else {
        c = m.center;
        const double step = 2.0 * kPi / kEllipseSegments;
        p.reserve(kEllipseSegments);
        for (int k = 0; k < kEllipseSegments; ++k) {
            const double a = step * double(k);
            p.push_back({c[0] + m.radii[0] * std::cos(a), c[1] + m.radii[1] * std::sin(a)});
        }
    }
    const double rot = m.rotationDeg * (kPi / 180.0); // math.radians
    if (rot != 0.0) {
        const double cs = std::cos(rot), sn = std::sin(rot);
        for (Pt &q : p) {
            const double dx = q[0] - c[0], dy = q[1] - c[1];
            q = {c[0] + cs * dx - sn * dy, c[1] + sn * dx + cs * dy};
        }
    }
    return p;
}

bool project(const Poly &poly, const Mat3 &H, Poly *out)
{
    out->clear();
    if (poly.empty())
        return false;
    struct P3 { double x, y, w; };
    std::vector<P3> P;
    P.reserve(poly.size());
    for (const Pt &q : poly)
        P.push_back({H[0] * q[0] + H[1] * q[1] + H[2], H[3] * q[0] + H[4] * q[1] + H[5], H[6] * q[0] + H[7] * q[1] + H[8]});
    std::vector<P3> clipped;
    const size_t n = P.size();
    for (size_t i = 0; i < n; ++i) {
        const P3 &p = P[i], &q = P[(i + 1) % n];
        const bool pin = p.w >= kWClip, qin = q.w >= kWClip;
        if (pin)
            clipped.push_back(p);
        if (pin != qin) {
            const double s = (kWClip - p.w) / (q.w - p.w);
            clipped.push_back({p.x + (q.x - p.x) * s, p.y + (q.y - p.y) * s, p.w + (q.w - p.w) * s});
        }
    }
    if (clipped.size() < 3)
        return false;
    out->reserve(clipped.size());
    for (const P3 &p : clipped)
        out->push_back({p.x / p.w, p.y / p.w});
    return true;
}

double signedArea(const Poly &p)
{
    double s = 0.0;
    const size_t n = p.size();
    for (size_t i = 0; i < n; ++i) {
        const Pt &a = p[i], &b = p[(i + 1) % n];
        s += a[0] * b[1] - b[0] * a[1];
    }
    return 0.5 * s;
}

namespace {

Poly dedupe(const Poly &p)
{
    std::vector<size_t> keep{0};
    for (size_t i = 1; i < p.size(); ++i)
        if (std::hypot(p[i][0] - p[keep.back()][0], p[i][1] - p[keep.back()][1]) > 1e-9)
            keep.push_back(i);
    while (keep.size() > 1 && std::hypot(p[keep.front()][0] - p[keep.back()][0], p[keep.front()][1] - p[keep.back()][1]) <= 1e-9)
        keep.pop_back();
    Poly out;
    out.reserve(keep.size());
    for (size_t i : keep)
        out.push_back(p[i]);
    return out;
}

} // namespace

bool offset(const Poly &in, double e, Poly *out)
{
    if (e == 0.0) {
        *out = in;
        return !in.empty();
    }
    out->clear();
    if (in.empty())
        return false;
    const Poly p = dedupe(in);
    const size_t n = p.size();
    if (n < 3)
        return false;
    const double a0 = signedArea(p);
    if (a0 == 0.0)
        return false;
    const double sgn = a0 > 0 ? 1.0 : -1.0;
    std::vector<Pt> nrm(n);
    for (size_t i = 0; i < n; ++i) {
        const Pt &a = p[i], &b = p[(i + 1) % n];
        const double dx = b[0] - a[0], dy = b[1] - a[1];
        const double ln = std::hypot(dx, dy);
        nrm[i] = {dy / ln * sgn, -dx / ln * sgn};
    }
    Poly q(n);
    const double lim = kMiterLimit * std::abs(e);
    for (size_t i = 0; i < n; ++i) {
        const Pt &np = nrm[(i + n - 1) % n], &nn = nrm[i];
        const double sx = np[0] + nn[0], sy = np[1] + nn[1];
        double den = 1.0 + (np[0] * nn[0] + np[1] * nn[1]);
        den = std::max(den, 1e-12);
        const double vx = sx / den * e, vy = sy / den * e;
        const double mag = std::hypot(vx, vy);
        const double scale = mag > lim ? lim / std::max(mag, 1e-300) : 1.0;
        q[i] = {p[i][0] + vx * scale, p[i][1] + vy * scale};
    }
    const double a1 = signedArea(q);
    if (a1 == 0.0 || (a1 > 0) != (a0 > 0))
        return false;
    *out = std::move(q);
    return true;
}

void rasterize(const Poly &p, int width, int height, std::vector<double> *covOut)
{
    std::vector<double> &cov = *covOut;
    cov.assign(size_t(width) * size_t(height), 0.0);
    const size_t n = p.size();
    if (n < 3)
        return;
    struct Edge { double x0, y0, x1, y1, ylo, yhi; int dir; bool horizontal; };
    std::vector<Edge> edges(n);
    double ymin = p[0][1], ymax = p[0][1];
    for (size_t i = 0; i < n; ++i) {
        const Pt &a = p[i], &b = p[(i + 1) % n];
        const bool up = a[1] <= b[1];
        edges[i] = {a[0], a[1], b[0], b[1], up ? a[1] : b[1], up ? b[1] : a[1], up ? 1 : -1, a[1] == b[1]};
        ymin = std::min(ymin, a[1]);
        ymax = std::max(ymax, a[1]);
    }
    const int rowLo = std::max(0, int(std::floor(ymin)));
    const int rowHi = std::min(height - 1, int(std::floor(ymax)));
    if (rowLo > rowHi)
        return;
    const double inv = 1.0 / kSubscanlines;
    std::vector<double> part(width), diff(width + 1);
    struct Cross { double x; int dir; };
    std::vector<Cross> xs;
    for (int row = rowLo; row <= rowHi; ++row) {
        std::fill(part.begin(), part.end(), 0.0);
        std::fill(diff.begin(), diff.end(), 0.0);
        for (int j = 0; j < kSubscanlines; ++j) {
            const double ys = double(row) + (double(j) + 0.5) * inv;
            xs.clear();
            for (const Edge &e : edges) {
                if (e.horizontal || !(e.ylo <= ys && ys < e.yhi))
                    continue;
                xs.push_back({e.x0 + (ys - e.y0) * (e.x1 - e.x0) / (e.y1 - e.y0), e.dir});
            }
            if (xs.empty())
                continue;
            std::stable_sort(xs.begin(), xs.end(), [](const Cross &a, const Cross &b) { return a.x < b.x; });
            int wind = 0;
            for (size_t k = 0; k + 1 < xs.size(); ++k) {
                wind += xs[k].dir;
                if (wind == 0)
                    continue;
                double xa = std::max(xs[k].x, 0.0);
                double xb = std::min(xs[k + 1].x, double(width));
                if (xb <= xa)
                    continue;
                const int ia = int(std::floor(xa)), ib = int(std::floor(xb));
                if (ia == ib) {
                    part[ia] += (xb - xa) * inv;
                } else {
                    part[ia] += (double(ia + 1) - xa) * inv;
                    if (ib < width)
                        part[ib] += (xb - double(ib)) * inv;
                    diff[ia + 1] += inv;
                    diff[ib] -= inv;
                }
            }
        }
        double run = 0.0;
        double *dst = &cov[size_t(row) * size_t(width)];
        for (int x = 0; x < width; ++x) {
            run += diff[x];
            dst[x] = std::min(1.0, part[x] + run);
        }
    }
}

void feather(std::vector<double> *covp, int width, int height, double f)
{
    if (f <= 0.0)
        return;
    std::vector<double> &cov = *covp;
    const double sigma = f / 2.0;
    const int r = int(std::ceil(3.0 * sigma));
    std::vector<double> k(2 * size_t(r) + 1);
    double sum = 0.0;
    for (int i = -r; i <= r; ++i) {
        k[size_t(i + r)] = std::exp(-(double(i) * double(i)) / (2.0 * sigma * sigma));
    }
    for (double v : k)
        sum += v;
    for (double &v : k)
        v /= sum;
    int ys0 = height, ys1 = -1, xs0 = width, xs1 = -1;
    for (int y = 0; y < height; ++y) {
        const double *row = &cov[size_t(y) * size_t(width)];
        for (int x = 0; x < width; ++x) {
            if (row[x] != 0.0) {
                ys0 = std::min(ys0, y);
                ys1 = std::max(ys1, y);
                xs0 = std::min(xs0, x);
                xs1 = std::max(xs1, x);
            }
        }
    }
    if (ys1 < 0)
        return;
    const int y0 = std::max(0, ys0 - r), y1 = std::min(height, ys1 + r + 1);
    const int x0 = std::max(0, xs0 - r), x1 = std::min(width, xs1 + r + 1);
    const int bw = x1 - x0, bh = y1 - y0;
    auto at = [&](int y, int x) { return cov[size_t(y0 + y) * size_t(width) + size_t(x0 + x)]; };
    std::vector<double> tmp(size_t(bw) * size_t(bh), 0.0), res(size_t(bw) * size_t(bh), 0.0);
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            double s = 0.0;
            for (int i = 0; i <= 2 * r; ++i) {
                const int xx = std::min(std::max(x + i - r, 0), bw - 1); // edge padding of the box
                s += k[size_t(i)] * at(y, xx);
            }
            tmp[size_t(y) * size_t(bw) + size_t(x)] = s;
        }
    }
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            double s = 0.0;
            for (int i = 0; i <= 2 * r; ++i) {
                const int yy = std::min(std::max(y + i - r, 0), bh - 1);
                s += k[size_t(i)] * tmp[size_t(yy) * size_t(bw) + size_t(x)];
            }
            res[size_t(y) * size_t(bw) + size_t(x)] = s;
        }
    }
    for (int y = 0; y < bh; ++y)
        for (int x = 0; x < bw; ++x)
            cov[size_t(y0 + y) * size_t(width) + size_t(x0 + x)] = res[size_t(y) * size_t(bw) + size_t(x)];
}

std::vector<double> maskPlane(const Mask &m, const Mat3 &H, int width, int height, Poly *finalOutline)
{
    Poly proj, out;
    bool ok = project(flatten(m), H, &proj);
    if (ok)
        ok = offset(proj, m.expansion, &out);
    if (finalOutline)
        *finalOutline = ok ? out : Poly();
    std::vector<double> cov;
    rasterize(ok ? out : Poly(), width, height, &cov);
    feather(&cov, width, height, m.feather);
    if (m.invert)
        for (double &v : cov)
            v = 1.0 - v;
    return cov;
}

bool combine(const std::vector<Plane> &planes, std::vector<double> *outp)
{
    if (planes.empty())
        return false;
    std::vector<double> &acc = *outp;
    acc.assign(planes[0].cov.size(), 0.0);
    for (size_t i = 0; i < planes.size(); ++i) {
        const Plane &pl = planes[i];
        const double o = pl.opacity;
        for (size_t k = 0; k < acc.size(); ++k) {
            const double c = pl.cov[k];
            if (i == 0)
                acc[k] = c * o;
            else if (pl.mode == Mode::Add) {
                const double e = c * o;
                acc[k] = acc[k] + e - acc[k] * e;
            } else if (pl.mode == Mode::Subtract)
                acc[k] = acc[k] * (1.0 - c * o);
            else
                acc[k] = acc[k] * ((1.0 - o) + o * c);
        }
    }
    return true;
}

std::vector<double> mattePlane(const float *rgba, int width, int height, MatteMode mode, bool invert)
{
    std::vector<double> m(size_t(width) * size_t(height));
    for (size_t i = 0; i < m.size(); ++i) {
        const double a = double(rgba[i * 4 + 3]);
        double v = a;
        if (mode == MatteMode::Luma) {
            double r = 0.0, g = 0.0, b = 0.0;
            if (a > 0.0) {
                const double d = std::max(a, 1e-12);
                r = double(rgba[i * 4 + 0]) / d;
                g = double(rgba[i * 4 + 1]) / d;
                b = double(rgba[i * 4 + 2]) / d;
            }
            v = a * (kLumaR * r + kLumaG * g + kLumaB * b);
        }
        v = std::min(1.0, std::max(0.0, v));
        m[i] = invert ? 1.0 - v : v;
    }
    return m;
}

} // namespace drift::scene::maskkernel
