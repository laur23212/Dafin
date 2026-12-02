// SceneGoldOps.h — image operations for the gold1x scene profile (the Golden Run 18 effects,
// docs/scene-titles.md "gold1x"). Plain C++ (no Qt, no Skia) so they can be tested on their own:
// the reference renderer (tools/scene-ref/golden.py) runs the same steps with OpenCV and numpy.
//
// The masks are 8-bit or float images; a Frame is a 1920 × 1080 RGB image that starts black.
// Close to cv2 where the effects lean on it: resize (area / linear / cubic, half-pixel centres),
// remap and warpAffine (bilinear / bicubic, constant 0 border), warpPerspective (bilinear),
// distanceTransform (L2 chamfer 3 × 3 and 5 × 5, and exact), and numpy's default_rng (PCG64 with
// SeedSequence, uniform, bounded integers) bit for bit, so seeded particles land where they did.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace drift::scene::gold {

constexpr int FW = 1920, FH = 1080;

inline double clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }
inline double smooth(double v) { v = clamp01(v); return v * v * (3.0 - 2.0 * v); }
inline double outc(double v) { v = clamp01(v); return 1.0 - (1.0 - v) * (1.0 - v) * (1.0 - v); }
inline double quint(double v) { v = clamp01(v); return v * v * v * (v * (v * 6.0 - 15.0) + 10.0); }
inline double roundEven(double v) { return std::nearbyint(v); } // Python round(), under FE_TONEAREST
inline std::uint8_t sat8(double v) { return std::uint8_t(v <= 0.0 ? 0.0 : (v >= 255.0 ? 255.0 : v)); } // astype: trunc
inline std::uint8_t sat8r(double v) { return std::uint8_t(v <= 0.0 ? 0 : (v >= 255.0 ? 255 : int(std::lround(v)))); } // cv2 saturate_cast

template <typename T>
struct Img
{
    int w = 0, h = 0;
    std::vector<T> p;
    Img() = default;
    Img(int w_, int h_, T fill = T(0)) : w(std::max(0, w_)), h(std::max(0, h_)), p(size_t(w) * size_t(h), fill) {}
    bool empty() const { return w <= 0 || h <= 0; }
    T &at(int x, int y) { return p[size_t(y) * size_t(w) + size_t(x)]; }
    T at(int x, int y) const { return p[size_t(y) * size_t(w) + size_t(x)]; }
    T get(int x, int y) const { return (x < 0 || y < 0 || x >= w || y >= h) ? T(0) : at(x, y); }
};
using M8 = Img<std::uint8_t>;
using MF = Img<float>;

struct Frame
{
    std::vector<std::uint8_t> p = std::vector<std::uint8_t>(size_t(FW) * FH * 3, 0);
    std::uint8_t *px(int x, int y) { return &p[(size_t(y) * FW + size_t(x)) * 3]; }
    const std::uint8_t *px(int x, int y) const { return &p[(size_t(y) * FW + size_t(x)) * 3]; }
};

// ---- the black-keyed layer ScenePainter makes of a frame ---------------------------------------
// The box of the lit pixels (any channel above 0), corners inclusive; false when all is black.
// Same answer as testing every pixel; black runs are skipped eight bytes at a time, since most
// of a 1920 × 1080 frame is black and this runs on every frame.
inline bool litBounds(const Frame &f, int &x0, int &y0, int &x1, int &y1)
{
    constexpr int rowBytes = FW * 3;
    static_assert(rowBytes % 8 == 0, "rows are scanned in 8-byte words");
    x0 = FW;
    y0 = -1;
    x1 = -1;
    y1 = -1;
    for (int y = 0; y < FH; ++y) {
        const std::uint8_t *row = f.p.data() + size_t(y) * size_t(rowBytes);
        int first = -1;
        for (int i = 0; i < rowBytes && first < 0; i += 8) {
            std::uint64_t w;
            std::memcpy(&w, row + i, 8);
            if (w)
                for (int j = i; j < i + 8; ++j)
                    if (row[j]) {
                        first = j;
                        break;
                    }
        }
        if (first < 0)
            continue;
        int last = first;
        for (int i = rowBytes - 8; i >= first - first % 8; i -= 8) {
            std::uint64_t w;
            std::memcpy(&w, row + i, 8);
            if (!w)
                continue;
            for (int j = i + 7; j >= i; --j)
                if (row[j]) {
                    last = j;
                    break;
                }
            break;
        }
        if (y0 < 0)
            y0 = y;
        y1 = y;
        x0 = std::min(x0, first / 3);
        x1 = std::max(x1, last / 3);
    }
    return y0 >= 0;
}

// `n` pixels of a frame row as straight RGBA: alpha = the brightest channel, colour =
// channel · 255 / alpha in integer maths (black stays 0). The divisions come from a table built
// once, with the same integer result.
inline void blackKeyedRow(const std::uint8_t *src, int n, std::uint8_t *dst)
{
    static const std::vector<std::uint8_t> quotient = [] {
        std::vector<std::uint8_t> q(256 * 256, 0);
        for (int a = 1; a < 256; ++a)
            for (int v = 0; v < 256; ++v)
                q[size_t(a) * 256 + size_t(v)] = std::uint8_t(std::min(255, v * 255 / a));
        return q;
    }();
    for (int x = 0; x < n; ++x, src += 3, dst += 4) {
        const int a = std::max(int(src[0]), std::max(int(src[1]), int(src[2])));
        const std::uint8_t *q = quotient.data() + size_t(a) * 256;
        dst[0] = q[src[0]];
        dst[1] = q[src[1]];
        dst[2] = q[src[2]];
        dst[3] = std::uint8_t(a);
    }
}

// ---- crops, borders ---------------------------------------------------------------------------
// numpy m[max(0, ys.min() - before):ys.max() + after, …] of the pixels above `thr`.
inline M8 cropInk(const M8 &m, int before, int after, int thr = 0)
{
    int x0 = m.w, y0 = m.h, x1 = -1, y1 = -1;
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x)
            if (m.at(x, y) > thr) {
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
    if (x1 < 0)
        return m;
    const int l = std::max(0, x0 - before), t = std::max(0, y0 - before);
    const int r = std::min(m.w, x1 + after), b = std::min(m.h, y1 + after);
    M8 out(r - l, b - t);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x)
            out.at(x, y) = m.at(l + x, t + y);
    return out;
}

inline M8 border(const M8 &m, int top, int bottom, int left, int right)
{
    M8 out(m.w + left + right, m.h + top + bottom);
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x)
            out.at(x + left, y + top) = m.at(x, y);
    return out;
}

inline M8 centred(const M8 &m, int w, int h)
{
    M8 out(w, h);
    const int oy = (h - m.h) / 2, ox = (w - m.w) / 2;
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x)
            if (ox + x >= 0 && oy + y >= 0 && ox + x < w && oy + y < h)
                out.at(ox + x, oy + y) = m.at(x, y);
    return out;
}

inline M8 flipV(const M8 &m)
{
    M8 out(m.w, m.h);
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x)
            out.at(x, m.h - 1 - y) = m.at(x, y);
    return out;
}

// ---- resize (cv2.resize) ------------------------------------------------------------------------
// One axis at a time, half-pixel centres, edge pixels repeated (cv2's border for resize).
template <typename T>
Img<float> resizeAxisLinear(const Img<T> &src, int nw, int nh)
{
    Img<float> tmp(nw, src.h), out(nw, nh);
    const double sx = double(src.w) / nw, sy = double(src.h) / nh;
    for (int x = 0; x < nw; ++x) {
        double fx = (x + 0.5) * sx - 0.5;
        int x0 = int(std::floor(fx));
        double a = fx - x0;
        if (x0 < 0) { x0 = 0; a = 0; }
        const int x1 = std::min(src.w - 1, x0 + 1);
        if (x0 >= src.w - 1) { x0 = src.w - 1; a = 0; }
        for (int y = 0; y < src.h; ++y)
            tmp.at(x, y) = float(src.at(x0, y) * (1 - a) + src.at(x1, y) * a);
    }
    for (int y = 0; y < nh; ++y) {
        double fy = (y + 0.5) * sy - 0.5;
        int y0 = int(std::floor(fy));
        double a = fy - y0;
        if (y0 < 0) { y0 = 0; a = 0; }
        const int y1 = std::min(tmp.h - 1, y0 + 1);
        if (y0 >= tmp.h - 1) { y0 = tmp.h - 1; a = 0; }
        for (int x = 0; x < nw; ++x)
            out.at(x, y) = float(tmp.at(x, y0) * (1 - a) + tmp.at(x, y1) * a);
    }
    return out;
}

inline double cubicW(double x)
{
    const double A = -0.75;
    x = std::fabs(x);
    if (x <= 1.0)
        return ((A + 2) * x - (A + 3)) * x * x + 1;
    if (x < 2.0)
        return ((A * x - 5 * A) * x + 8 * A) * x - 4 * A;
    return 0.0;
}

template <typename T>
Img<float> resizeCubicF(const Img<T> &src, int nw, int nh)
{
    Img<float> tmp(nw, src.h), out(nw, nh);
    const double sx = double(src.w) / nw, sy = double(src.h) / nh;
    for (int x = 0; x < nw; ++x) {
        const double fx = (x + 0.5) * sx - 0.5;
        const int ix = int(std::floor(fx));
        const double a = fx - ix;
        for (int y = 0; y < src.h; ++y) {
            double s = 0;
            for (int k = -1; k <= 2; ++k)
                s += cubicW(k - a) * src.at(std::clamp(ix + k, 0, src.w - 1), y);
            tmp.at(x, y) = float(s);
        }
    }
    for (int y = 0; y < nh; ++y) {
        const double fy = (y + 0.5) * sy - 0.5;
        const int iy = int(std::floor(fy));
        const double a = fy - iy;
        for (int x = 0; x < nw; ++x) {
            double s = 0;
            for (int k = -1; k <= 2; ++k)
                s += cubicW(k - a) * tmp.at(x, std::clamp(iy + k, 0, tmp.h - 1));
            out.at(x, y) = float(s);
        }
    }
    return out;
}

// INTER_AREA when shrinking: each output pixel is the area-weighted mean of the source it covers.
template <typename T>
Img<float> resizeAreaF(const Img<T> &src, int nw, int nh)
{
    const auto axis = [](int n, int m) { // weights of source cells for each of m outputs
        std::vector<std::vector<std::pair<int, double>>> w(static_cast<size_t>(m));
        const double s = double(n) / m;
        for (int i = 0; i < m; ++i) {
            const double a = i * s, b = (i + 1) * s;
            for (int k = int(std::floor(a)); k < int(std::ceil(b)) && k < n; ++k) {
                const double o = std::min(b, double(k + 1)) - std::max(a, double(k));
                if (o > 1e-9)
                    w[size_t(i)].push_back({k, o / s});
            }
        }
        return w;
    };
    const auto wx = axis(src.w, nw), wy = axis(src.h, nh);
    Img<float> tmp(nw, src.h), out(nw, nh);
    for (int y = 0; y < src.h; ++y)
        for (int x = 0; x < nw; ++x) {
            double s = 0;
            for (const auto &[k, c] : wx[size_t(x)])
                s += c * src.at(k, y);
            tmp.at(x, y) = float(s);
        }
    for (int y = 0; y < nh; ++y)
        for (int x = 0; x < nw; ++x) {
            double s = 0;
            for (const auto &[k, c] : wy[size_t(y)])
                s += c * tmp.at(x, k);
            out.at(x, y) = float(s);
        }
    return out;
}

inline M8 to8(const MF &m)
{
    M8 out(m.w, m.h);
    for (size_t i = 0; i < m.p.size(); ++i)
        out.p[i] = sat8r(m.p[i]);
    return out;
}

enum class Interp { Area, Linear, Cubic };
// cv2.resize of an 8-bit mask: INTER_AREA when either side shrinks (as the scripts chose), else the
// interpolation asked for.
inline M8 resize8(const M8 &m, int nw, int nh, Interp how)
{
    nw = std::max(1, nw);
    nh = std::max(1, nh);
    if (m.empty())
        return M8(nw, nh);
    if (how == Interp::Area && (nw < m.w || nh < m.h))
        return to8(resizeAreaF(m, nw, nh));
    if (how == Interp::Cubic)
        return to8(resizeCubicF(m, nw, nh));
    return to8(resizeAxisLinear(m, nw, nh));
}

// ---- warps ---------------------------------------------------------------------------------------
template <typename T>
inline double bilinear(const Img<T> &s, double x, double y)
{
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const double a = x - x0, b = y - y0;
    return (s.get(x0, y0) * (1 - a) + s.get(x0 + 1, y0) * a) * (1 - b) + (s.get(x0, y0 + 1) * (1 - a) + s.get(x0 + 1, y0 + 1) * a) * b;
}

inline double bicubic(const M8 &s, double x, double y)
{
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    const double a = x - ix, b = y - iy;
    // The column weights are the same for all four rows: worked out once, used in the same
    // order, so the sum is bit for bit what it was.
    const double wx[4] = {cubicW(-1 - a), cubicW(0 - a), cubicW(1 - a), cubicW(2 - a)};
    double v = 0;
    if (ix >= 1 && iy >= 1 && ix + 2 < s.w && iy + 2 < s.h) {
        // All 16 taps inside: read the rows directly (get() would return the same values).
        for (int j = -1; j <= 2; ++j) {
            const std::uint8_t *p = &s.p[size_t(iy + j) * size_t(s.w) + size_t(ix - 1)];
            double row = 0;
            for (int i = 0; i < 4; ++i)
                row += wx[i] * p[i];
            v += cubicW(j - b) * row;
        }
        return v;
    }
    for (int j = -1; j <= 2; ++j) {
        double row = 0;
        for (int i = -1; i <= 2; ++i)
            row += wx[i + 1] * s.get(ix + i, iy + j);
        v += cubicW(j - b) * row;
    }
    return v;
}

// cv2.getRotationMatrix2D: [[α, β, (1−α)cx − β cy], [−β, α, β cx + (1−α) cy]], angle in degrees.
inline std::array<double, 6> rotationMatrix(double cx, double cy, double angleDeg)
{
    const double r = angleDeg * 3.14159265358979323846 / 180.0;
    const double al = std::cos(r), be = std::sin(r);
    return {al, be, (1 - al) * cx - be * cy, -be, al, be * cx + (1 - al) * cy};
}

// cv2.warpAffine(src, M, (w, h)): dst(x, y) = src(M⁻¹ (x, y)), constant 0 outside.
inline M8 warpAffine(const M8 &src, const std::array<double, 6> &M, int w, int h, bool cubic)
{
    const double det = M[0] * M[4] - M[1] * M[3];
    const double i0 = M[4] / det, i1 = -M[1] / det, i3 = -M[3] / det, i4 = M[0] / det;
    const double i2 = -(i0 * M[2] + i1 * M[5]), i5 = -(i3 * M[2] + i4 * M[5]);
    M8 out(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double sx = i0 * x + i1 * y + i2, sy = i3 * x + i4 * y + i5;
            if (sx < -1 || sy < -1 || sx > src.w || sy > src.h)
                continue;
            out.at(x, y) = sat8r(cubic ? bicubic(src, sx, sy) : bilinear(src, sx, sy));
        }
    return out;
}

// The homography taking the four `from` points to the four `to` points (cv2.getPerspectiveTransform).
inline std::array<double, 9> homography(const double from[8], const double to[8])
{
    double A[8][9] = {};
    for (int i = 0; i < 4; ++i) {
        const double x = from[2 * i], y = from[2 * i + 1], u = to[2 * i], v = to[2 * i + 1];
        double *r0 = A[2 * i], *r1 = A[2 * i + 1];
        r0[0] = x; r0[1] = y; r0[2] = 1; r0[6] = -x * u; r0[7] = -y * u; r0[8] = u;
        r1[3] = x; r1[4] = y; r1[5] = 1; r1[6] = -x * v; r1[7] = -y * v; r1[8] = v;
    }
    for (int c = 0; c < 8; ++c) {
        int piv = c;
        for (int r = c + 1; r < 8; ++r)
            if (std::fabs(A[r][c]) > std::fabs(A[piv][c]))
                piv = r;
        for (int k = 0; k < 9; ++k)
            std::swap(A[c][k], A[piv][k]);
        const double d = A[c][c] == 0 ? 1e-12 : A[c][c];
        for (int k = c; k < 9; ++k)
            A[c][k] /= d;
        for (int r = 0; r < 8; ++r)
            if (r != c && A[r][c] != 0) {
                const double f = A[r][c];
                for (int k = c; k < 9; ++k)
                    A[r][k] -= f * A[c][k];
            }
    }
    return {A[0][8], A[1][8], A[2][8], A[3][8], A[4][8], A[5][8], A[6][8], A[7][8], 1.0};
}

// cv2.warpPerspective(src, H, (FW, FH)) with H mapping src → dst: sample through dst → src.
inline M8 warpPerspectiveToFrame(const M8 &src, const double srcPts[8], const double dstPts[8])
{
    const std::array<double, 9> Hi = homography(dstPts, srcPts);
    M8 out(FW, FH);
    for (int y = 0; y < FH; ++y)
        for (int x = 0; x < FW; ++x) {
            const double z = Hi[6] * x + Hi[7] * y + Hi[8];
            if (std::fabs(z) < 1e-12)
                continue;
            const double sx = (Hi[0] * x + Hi[1] * y + Hi[2]) / z, sy = (Hi[3] * x + Hi[4] * y + Hi[5]) / z;
            if (sx < -1 || sy < -1 || sx > src.w || sy > src.h)
                continue;
            out.at(x, y) = sat8r(bilinear(src, sx, sy));
        }
    return out;
}

// cv2.remap(src, mapx, mapy, INTER_LINEAR, BORDER_CONSTANT 0), maps given as a function.
template <typename T, typename Map>
Img<float> remapLinear(const Img<T> &src, int w, int h, Map map)
{
    Img<float> out(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            double sx, sy;
            map(x, y, sx, sy);
            if (sx < -1 || sy < -1 || sx > src.w || sy > src.h)
                continue;
            out.at(x, y) = float(bilinear(src, sx, sy));
        }
    return out;
}

// ---- distance transforms ----------------------------------------------------------------------
// cv2.distanceTransform(src, DIST_L2, 3 or 5): for each nonzero pixel the chamfer distance to the
// nearest zero pixel (outside the image is not zero). mask 3: a 0.955, b 1.3693; mask 5: a 1,
// b 1.4, c 2.1969.
inline MF chamfer(const M8 &src, int mask)
{
    const float INF = 1e9f;
    const float a = mask == 5 ? 1.0f : 0.955f, b = mask == 5 ? 1.4f : 1.3693f, c = 2.1969f;
    MF d(src.w, src.h);
    for (size_t i = 0; i < src.p.size(); ++i)
        d.p[i] = src.p[i] ? INF : 0.0f;
    const auto relax = [&](int x, int y, int dx, int dy, float wgt) {
        const int nx = x + dx, ny = y + dy;
        if (nx < 0 || ny < 0 || nx >= d.w || ny >= d.h)
            return;
        d.at(x, y) = std::min(d.at(x, y), d.at(nx, ny) + wgt);
    };
    for (int y = 0; y < d.h; ++y)
        for (int x = 0; x < d.w; ++x) {
            if (d.at(x, y) == 0.0f)
                continue;
            relax(x, y, -1, 0, a); relax(x, y, 0, -1, a); relax(x, y, -1, -1, b); relax(x, y, 1, -1, b);
            if (mask == 5) {
                relax(x, y, -2, -1, c); relax(x, y, -1, -2, c); relax(x, y, 1, -2, c); relax(x, y, 2, -1, c);
            }
        }
    for (int y = d.h - 1; y >= 0; --y)
        for (int x = d.w - 1; x >= 0; --x) {
            if (d.at(x, y) == 0.0f)
                continue;
            relax(x, y, 1, 0, a); relax(x, y, 0, 1, a); relax(x, y, 1, 1, b); relax(x, y, -1, 1, b);
            if (mask == 5) {
                relax(x, y, 2, 1, c); relax(x, y, 1, 2, c); relax(x, y, -1, 2, c); relax(x, y, -2, 1, c);
            }
        }
    for (float &v : d.p)
        if (v >= INF)
            v = 0.0f; // no zero pixel at all: cv2 leaves a huge value; nothing in the titles needs it
    return d;
}

// Exact Euclidean distance (DIST_MASK_PRECISE / scipy edt): Felzenszwalb & Huttenlocher.
inline MF exactDistance(const M8 &src)
{
    const double inf = 1e20;
    const int w = src.w, h = src.h, n = std::max(w, h);
    std::vector<double> g(size_t(w) * size_t(h)), f(static_cast<size_t>(n)), d(static_cast<size_t>(n)), z(static_cast<size_t>(n) + 1);
    std::vector<int> v(static_cast<size_t>(n));
    const auto pass = [&](int len) {
        int k = 0;
        v[0] = 0;
        z[0] = -inf;
        z[1] = inf;
        for (int q = 1; q < len; ++q) {
            double s;
            while (true) {
                const int vk = v[size_t(k)];
                s = ((f[size_t(q)] + double(q) * q) - (f[size_t(vk)] + double(vk) * vk)) / (2.0 * q - 2.0 * vk);
                if (s > z[size_t(k)] || k == 0)
                    break;
                --k;
            }
            if (s <= z[size_t(k)]) { // k == 0 and still not past: replace the first parabola
                v[0] = q;
                z[0] = -inf;
                z[1] = inf;
                continue;
            }
            ++k;
            v[size_t(k)] = q;
            z[size_t(k)] = s;
            z[size_t(k) + 1] = inf;
        }
        k = 0;
        for (int q = 0; q < len; ++q) {
            while (z[size_t(k) + 1] < q)
                ++k;
            const double r = q - v[size_t(k)];
            d[size_t(q)] = r * r + f[size_t(v[size_t(k)])];
        }
    };
    for (int x = 0; x < w; ++x) {
        for (int y = 0; y < h; ++y)
            f[size_t(y)] = src.at(x, y) ? inf : 0.0;
        pass(h);
        for (int y = 0; y < h; ++y)
            g[size_t(y) * size_t(w) + size_t(x)] = d[size_t(y)];
    }
    MF out(w, h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x)
            f[size_t(x)] = g[size_t(y) * size_t(w) + size_t(x)];
        pass(w);
        for (int x = 0; x < w; ++x)
            out.at(x, y) = float(d[size_t(x)] >= inf * 0.5 ? 0.0 : std::sqrt(d[size_t(x)]));
    }
    return out;
}

// inside − outside of a thresholded mask; mask 0 = exact.
inline MF signedField(const M8 &m, int thr, int mask)
{
    M8 in(m.w, m.h), out(m.w, m.h);
    for (size_t i = 0; i < m.p.size(); ++i) {
        in.p[i] = m.p[i] > thr ? 1 : 0;
        out.p[i] = in.p[i] ? 0 : 1;
    }
    const MF a = mask ? chamfer(in, mask) : exactDistance(in);
    const MF b = mask ? chamfer(out, mask) : exactDistance(out);
    MF s(m.w, m.h);
    for (size_t i = 0; i < s.p.size(); ++i)
        s.p[i] = a.p[i] - b.p[i];
    return s;
}


// ---- more cv2 / numpy pieces (the later stages) ------------------------------------------------
// cv2.GaussianBlur(float, (0, 0), σ): kernel round(8σ + 1) | 1, BORDER_REFLECT_101.
inline MF gaussian(const MF &src, double sigma)
{
    const int k = int(std::lround(sigma * 8.0 + 1.0)) | 1, r = k / 2;
    std::vector<double> ker(static_cast<size_t>(k));
    double sum = 0.0;
    for (int i = 0; i < k; ++i) {
        ker[size_t(i)] = std::exp(-double(i - r) * (i - r) / (2.0 * sigma * sigma));
        sum += ker[size_t(i)];
    }
    for (double &v : ker)
        v /= sum;
    const auto refl = [](int i, int n) {
        if (n == 1)
            return 0;
        while (i < 0 || i >= n)
            i = i < 0 ? -i : 2 * n - 2 - i;
        return i;
    };
    MF tmp(src.w, src.h), out(src.w, src.h);
    for (int y = 0; y < src.h; ++y)
        for (int x = 0; x < src.w; ++x) {
            double v = 0;
            for (int i = 0; i < k; ++i)
                v += ker[size_t(i)] * src.at(refl(x + i - r, src.w), y);
            tmp.at(x, y) = float(v);
        }
    for (int y = 0; y < src.h; ++y)
        for (int x = 0; x < src.w; ++x) {
            double v = 0;
            for (int i = 0; i < k; ++i)
                v += ker[size_t(i)] * tmp.at(x, refl(y + i - r, src.h));
            out.at(x, y) = float(v);
        }
    return out;
}

// np.gradient: central differences inside, one-sided at the edges.
inline void gradient(const MF &m, MF &gx, MF &gy)
{
    gx = MF(m.w, m.h);
    gy = MF(m.w, m.h);
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x) {
            gx.at(x, y) = m.w < 2 ? 0.f : (x == 0 ? m.at(1, y) - m.at(0, y) : x == m.w - 1 ? m.at(x, y) - m.at(x - 1, y) : (m.at(x + 1, y) - m.at(x - 1, y)) * 0.5f);
            gy.at(x, y) = m.h < 2 ? 0.f : (y == 0 ? m.at(x, 1) - m.at(x, 0) : y == m.h - 1 ? m.at(x, y) - m.at(x, y - 1) : (m.at(x, y + 1) - m.at(x, y - 1)) * 0.5f);
        }
}

// cv2.morphologyEx(MORPH_GRADIENT) with the 5 × 5 ellipse: dilation − erosion.
inline M8 morphGradient5(const M8 &m)
{
    static const int k[5][5] = {{0, 0, 1, 0, 0}, {1, 1, 1, 1, 1}, {1, 1, 1, 1, 1}, {1, 1, 1, 1, 1}, {0, 0, 1, 0, 0}};
    M8 out(m.w, m.h);
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x) {
            int hi = 0, lo = 255;
            for (int j = 0; j < 5; ++j)
                for (int i = 0; i < 5; ++i) {
                    if (!k[j][i])
                        continue;
                    const int xx = std::clamp(x + i - 2, 0, m.w - 1), yy = std::clamp(y + j - 2, 0, m.h - 1);
                    hi = std::max(hi, int(m.at(xx, yy)));
                    lo = std::min(lo, int(m.at(xx, yy)));
                }
            out.at(x, y) = std::uint8_t(hi - lo);
        }
    return out;
}

// cv2.polylines(…, thickness 2, LINE_AA) segment, max into a 0..1 layer (about 3.4 px across).
inline void strokeAA(MF &m, double x0, double y0, double x1, double y1)
{
    const double dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
    for (int y = int(std::min(y0, y1)) - 3; y <= int(std::max(y0, y1)) + 3; ++y)
        for (int x = int(std::min(x0, x1)) - 3; x <= int(std::max(x0, x1)) + 3; ++x) {
            if (x < 0 || y < 0 || x >= m.w || y >= m.h)
                continue;
            const double u = len2 > 0 ? std::clamp(((x - x0) * dx + (y - y0) * dy) / len2, 0.0, 1.0) : 0.0;
            const double d = std::hypot(x - (x0 + u * dx), y - (y0 + u * dy));
            m.at(x, y) = std::max(m.at(x, y), float(clamp01(2.2 - d)));
        }
}

// ---- cv2.polylines(img, [pts], False, 255, thickness, cv2.LINE_AA) on a uint8 mask -----------------
// OpenCV's drawing.cpp (PolyLine → ThickLine → FillConvexPoly + LineAA, round caps as EllipseEx
// polygons), for one channel and an integer polyline. Every segment's quad and cap blends over what
// the earlier segments drew, so a contour's pixels build up the way cv2's did.
namespace cv2aa {
inline constexpr int XY_SHIFT = 16;
inline constexpr std::int64_t XY_ONE = std::int64_t(1) << XY_SHIFT;
struct P
{
    std::int64_t x = 0, y = 0;
};
inline int cvRound(double v) { return int(std::nearbyint(v)); } // half to even, as cvRound under the default FP mode

inline bool clipLine(std::int64_t width, std::int64_t height, P &pt1, P &pt2)
{
    const std::int64_t right = width - 1, bottom = height - 1;
    if (width <= 0 || height <= 0)
        return false;
    std::int64_t &x1 = pt1.x, &y1 = pt1.y, &x2 = pt2.x, &y2 = pt2.y;
    int c1 = (x1 < 0) + (x1 > right) * 2 + (y1 < 0) * 4 + (y1 > bottom) * 8;
    int c2 = (x2 < 0) + (x2 > right) * 2 + (y2 < 0) * 4 + (y2 > bottom) * 8;
    if ((c1 & c2) == 0 && (c1 | c2) != 0) {
        std::int64_t a;
        if (c1 & 12) {
            a = c1 < 8 ? 0 : bottom;
            x1 += std::int64_t(double(a - y1) * double(x2 - x1) / double(y2 - y1));
            y1 = a;
            c1 = (x1 < 0) + (x1 > right) * 2;
        }
        if (c2 & 12) {
            a = c2 < 8 ? 0 : bottom;
            x2 += std::int64_t(double(a - y2) * double(x2 - x1) / double(y2 - y1));
            y2 = a;
            c2 = (x2 < 0) + (x2 > right) * 2;
        }
        if ((c1 & c2) == 0 && (c1 | c2) != 0) {
            if (c1) {
                a = c1 == 1 ? 0 : right;
                y1 += std::int64_t(double(a - x1) * double(y2 - y1) / double(x2 - x1));
                x1 = a;
                c1 = 0;
            }
            if (c2) {
                a = c2 == 1 ? 0 : right;
                y2 += std::int64_t(double(a - x2) * double(y2 - y1) / double(x2 - x1));
                x2 = a;
                c2 = 0;
            }
        }
    }
    return (c1 | c2) == 0;
}

inline void lineAA(M8 &img, P pt1, P pt2, int cb)
{
    static const std::uint8_t SlopeCorrTable[] = {181, 181, 181, 182, 182, 183, 184, 185, 187, 188, 190, 192, 194, 196, 198, 201,
                                                  203, 206, 209, 211, 214, 218, 221, 224, 227, 231, 235, 238, 242, 246, 250, 254};
    static const int FilterTable[] = {168, 177, 185, 194, 202, 210, 218, 224, 231, 236, 241, 246, 249, 252, 254, 254,
                                      254, 254, 252, 249, 246, 241, 236, 231, 224, 218, 210, 202, 194, 185, 177, 168,
                                      158, 149, 140, 131, 122, 114, 105, 97,  89,  82,  75,  68,  62,  56,  50,  45,
                                      40,  36,  32,  28,  25,  22,  19,  16,  14,  12,  11,  9,   8,   7,   5,   5};
    const std::int64_t W = img.w, H = img.h;
    if (!clipLine(W << XY_SHIFT, H << XY_SHIFT, pt1, pt2))
        return;
    std::int64_t dx = pt2.x - pt1.x, dy = pt2.y - pt1.y;
    std::int64_t j = dx < 0 ? -1 : 0, i = dy < 0 ? -1 : 0;
    const std::int64_t ax = (dx ^ j) - j, ay = (dy ^ i) - i;
    std::int64_t x_step, y_step;
    int ecount, scount = 0, slope;
    const auto swapIf = [](P &a, P &b, std::int64_t m) {
        a.x ^= b.x & m, b.x ^= a.x & m, a.x ^= b.x & m;
        a.y ^= b.y & m, b.y ^= a.y & m, a.y ^= b.y & m;
    };
    if (ax > ay) {
        dy = (dy ^ j) - j;
        swapIf(pt1, pt2, j);
        x_step = XY_ONE;
        y_step = std::int64_t(std::uint64_t(dy) << XY_SHIFT) / (ax | 1);
        pt2.x += XY_ONE;
        ecount = int((pt2.x >> XY_SHIFT) - (pt1.x >> XY_SHIFT));
        j = -(pt1.x & (XY_ONE - 1));
        pt1.y += ((y_step * j) >> XY_SHIFT) + (XY_ONE >> 1);
        slope = int((y_step >> (XY_SHIFT - 5)) & 0x3f);
        slope ^= (y_step < 0 ? 0x3f : 0);
        i = (pt1.x >> (XY_SHIFT - 7)) & 0x78;
        j = (pt2.x >> (XY_SHIFT - 7)) & 0x78;
    } else {
        dx = (dx ^ i) - i;
        swapIf(pt1, pt2, i);
        x_step = std::int64_t(std::uint64_t(dx) << XY_SHIFT) / (ay | 1);
        y_step = XY_ONE;
        pt2.y += XY_ONE;
        ecount = int((pt2.y >> XY_SHIFT) - (pt1.y >> XY_SHIFT));
        j = -(pt1.y & (XY_ONE - 1));
        pt1.x += ((x_step * j) >> XY_SHIFT) + (XY_ONE >> 1);
        slope = int((x_step >> (XY_SHIFT - 5)) & 0x3f);
        slope ^= (x_step < 0 ? 0x3f : 0);
        i = (pt1.y >> (XY_SHIFT - 7)) & 0x78;
        j = (pt2.y >> (XY_SHIFT - 7)) & 0x78;
    }
    slope = (slope & 0x20) ? 0x100 : SlopeCorrTable[slope];
    int ep_table[9];
    {
        const int t0 = slope << 7, t1 = ((0x78 - int(i)) | 4) * slope, t2 = (int(j) | 4) * slope;
        ep_table[0] = 0;
        ep_table[8] = slope;
        ep_table[1] = ep_table[3] = (((int((j - i) & 0x78) | 4) * slope) >> 8) & 0x1ff;
        ep_table[2] = (t1 >> 8) & 0x1ff;
        ep_table[4] = (((int((j - i) + 0x80) | 4) * slope) >> 8) & 0x1ff;
        ep_table[5] = ((t1 + t0) >> 8) & 0x1ff;
        ep_table[6] = (t2 >> 8) & 0x1ff;
        ep_table[7] = ((t2 + t0) >> 8) & 0x1ff;
    }
    const auto put = [&](int x, int y, int a) {
        std::uint8_t &t = img.at(x, y);
        int c = t;
        c += ((cb - c) * a + 127) >> 8;
        c += ((cb - c) * a + 127) >> 8;
        t = std::uint8_t(c);
    };
    if (ax > ay) {
        for (int x = int(pt1.x >> XY_SHIFT); ecount >= 0; x++, pt1.y += y_step, scount++, ecount--) {
            if (unsigned(x) >= unsigned(W))
                continue;
            const int y = int((pt1.y >> XY_SHIFT) - 1);
            const int ep_corr = ep_table[(((scount >= 2) + 1) & (scount | 2)) * 3 + (((ecount >= 2) + 1) & (ecount | 2))];
            const int dist = int((pt1.y >> (XY_SHIFT - 5)) & 31);
            if (unsigned(y) < unsigned(H))
                put(x, y, (ep_corr * FilterTable[dist + 32] >> 8) & 0xff);
            if (unsigned(y + 1) < unsigned(H))
                put(x, y + 1, (ep_corr * FilterTable[dist] >> 8) & 0xff);
            if (unsigned(y + 2) < unsigned(H))
                put(x, y + 2, (ep_corr * FilterTable[63 - dist] >> 8) & 0xff);
        }
    } else {
        for (int y = int(pt1.y >> XY_SHIFT); ecount >= 0; y++, pt1.x += x_step, scount++, ecount--) {
            if (unsigned(y) >= unsigned(H))
                continue;
            const int x = int((pt1.x >> XY_SHIFT) - 1);
            const int ep_corr = ep_table[(((scount >= 2) + 1) & (scount | 2)) * 3 + (((ecount >= 2) + 1) & (ecount | 2))];
            const int dist = int((pt1.x >> (XY_SHIFT - 5)) & 31);
            if (unsigned(x) < unsigned(W))
                put(x, y, (ep_corr * FilterTable[dist + 32] >> 8) & 0xff);
            if (unsigned(x + 1) < unsigned(W))
                put(x + 1, y, (ep_corr * FilterTable[dist] >> 8) & 0xff);
            if (unsigned(x + 2) < unsigned(W))
                put(x + 2, y, (ep_corr * FilterTable[63 - dist] >> 8) & 0xff);
        }
    }
}

// FillConvexPoly(…, LINE_AA, shift = XY_SHIFT): the edges anti-aliased, the inside filled solid.
inline void fillConvexPolyAA(M8 &img, const P *v, int npts, int color)
{
    struct Edge
    {
        int idx, di;
        std::int64_t x, dx;
        int ye;
    } edge[2];
    const int shift = XY_SHIFT;
    const std::int64_t delta = std::int64_t(1) << shift >> 1, delta1 = XY_ONE - 1, delta2 = 0;
    int imin = 0, edges = npts;
    std::int64_t xmin = v[0].x, xmax = v[0].x, ymin = v[0].y, ymax = v[0].y;
    P p0 = v[npts - 1];
    for (int i = 0; i < npts; i++) {
        const P p = v[i];
        if (p.y < ymin) {
            ymin = p.y;
            imin = i;
        }
        ymax = std::max(ymax, p.y);
        xmax = std::max(xmax, p.x);
        xmin = std::min(xmin, p.x);
        lineAA(img, p0, p, color);
        p0 = p;
    }
    xmin = (xmin + delta) >> shift;
    xmax = (xmax + delta) >> shift;
    ymin = (ymin + delta) >> shift;
    ymax = (ymax + delta) >> shift;
    if (npts < 3 || int(xmax) < 0 || int(ymax) < 0 || int(xmin) >= img.w || int(ymin) >= img.h)
        return;
    ymax = std::min<std::int64_t>(ymax, img.h - 1);
    edge[0].idx = edge[1].idx = imin;
    int y = int(ymin);
    edge[0].ye = edge[1].ye = y;
    edge[0].di = 1;
    edge[1].di = npts - 1;
    edge[0].x = edge[1].x = -XY_ONE;
    edge[0].dx = edge[1].dx = 0;
    do {
        if (y < int(ymax) || y == int(ymin)) {
            for (int i = 0; i < 2; i++) {
                if (y >= edge[i].ye) {
                    int idx0 = edge[i].idx, di = edge[i].di;
                    int idx = idx0 + di;
                    if (idx >= npts)
                        idx -= npts;
                    for (; edges-- > 0;) {
                        const int ty = int((v[idx].y + delta) >> shift);
                        if (ty > y) {
                            const std::int64_t xs = v[idx0].x, xe = v[idx].x;
                            edge[i].ye = ty;
                            edge[i].dx = ((xe - xs) * 2 + (std::int64_t(ty) - y)) / (2 * (std::int64_t(ty) - y));
                            edge[i].x = xs;
                            edge[i].idx = idx;
                            break;
                        }
                        idx0 = idx;
                        idx += di;
                        if (idx >= npts)
                            idx -= npts;
                    }
                }
            }
        }
        if (edges < 0)
            break;
        if (y >= 0) {
            int left = 0, right = 1;
            if (edge[0].x > edge[1].x)
                left = 1, right = 0;
            int xx1 = int((edge[left].x + delta1) >> XY_SHIFT), xx2 = int((edge[right].x + delta2) >> XY_SHIFT);
            if (xx2 >= 0 && xx1 < img.w) {
                xx1 = std::max(xx1, 0);
                xx2 = std::min(xx2, img.w - 1);
                for (int x = xx1; x <= xx2; ++x)
                    img.at(x, y) = std::uint8_t(color);
            }
        }
        edge[0].x += edge[0].dx;
        edge[1].x += edge[1].dx;
    } while (++y <= int(ymax));
}

// EllipseEx(img, center, (r, r), 0, 0, 360, color, -1, LINE_AA): the filled cap.
inline void capAA(M8 &img, P c, std::int64_t r, int color)
{
    int delta = int((r + (XY_ONE >> 1)) >> XY_SHIFT);
    delta = delta < 3 ? 90 : delta < 10 ? 30 : delta < 15 ? 18 : 5;
    std::vector<P> v;
    P prev{std::int64_t(0xFFFFFFFFFFFFFFFFull), std::int64_t(0xFFFFFFFFFFFFFFFFull)};
    for (int a = 0; a < 360 + delta; a += delta) {
        const int ang = std::min(a, 360);
        // ellipse2Poly's SinTable at whole degrees (single precision)
        const double s = double(float(std::sin(double(ang) * 3.14159265358979323846 / 180.0))), co = double(float(std::cos(double(ang) * 3.14159265358979323846 / 180.0)));
        const double fx = double(c.x) + double(r) * co, fy = double(c.y) + double(r) * s;
        P pt;
        pt.x = std::int64_t(cvRound(fx / double(XY_ONE))) << XY_SHIFT;
        pt.y = std::int64_t(cvRound(fy / double(XY_ONE))) << XY_SHIFT;
        pt.x += cvRound(fx - double(pt.x));
        pt.y += cvRound(fy - double(pt.y));
        if (pt.x != prev.x || pt.y != prev.y) {
            v.push_back(pt);
            prev = pt;
        }
    }
    if (v.size() <= 1)
        v.assign(2, c);
    fillConvexPolyAA(img, v.data(), int(v.size()), color);
}

inline void thickLineAA(M8 &img, P p0, P p1, int color, int thickness, int flags)
{
    p0.x <<= XY_SHIFT, p0.y <<= XY_SHIFT, p1.x <<= XY_SHIFT, p1.y <<= XY_SHIFT;
    if (thickness <= 1) {
        lineAA(img, p0, p1, color);
        return;
    }
    const double dx = double(p0.x - p1.x) / double(XY_ONE), dy = double(p1.y - p0.y) / double(XY_ONE);
    double r = dx * dx + dy * dy;
    const int odd = thickness & 1;
    const std::int64_t th = std::int64_t(thickness) << (XY_SHIFT - 1);
    if (std::fabs(r) > 2.220446049250313e-16) {
        r = (double(th) + odd * double(XY_ONE) * 0.5) / std::sqrt(r);
        const std::int64_t dpx = cvRound(dy * r), dpy = cvRound(dx * r);
        const P pt[4] = {{p0.x + dpx, p0.y + dpy}, {p0.x - dpx, p0.y - dpy}, {p1.x - dpx, p1.y - dpy}, {p1.x + dpx, p1.y + dpy}};
        fillConvexPolyAA(img, pt, 4, color);
    }
    for (int i = 0; i < 2; i++) {
        if (flags & (i + 1))
            capAA(img, p0, th, color);
        p0 = p1;
    }
}
} // namespace cv2aa

// cv2.polylines(img, [pts[:count]], False, color, thickness, cv2.LINE_AA), all points inside img.
template <typename Pt>
void polylineAA(M8 &img, const std::vector<Pt> &pts, size_t count, int color, int thickness)
{
    count = std::min(count, pts.size());
    if (!count)
        return;
    int flags = 3;
    cv2aa::P p0{pts[0].first, pts[0].second};
    for (size_t i = 1; i < count; ++i) {
        const cv2aa::P p{pts[i].first, pts[i].second};
        cv2aa::thickLineAA(img, p0, p, color, thickness, flags);
        p0 = p;
        flags = 2;
    }
}

// ---- cv2.findContours(mask, RETR_LIST, CHAIN_APPROX_NONE) and cv2.arcLength(c, True) -------------
// OpenCV's Suzuki border following (contours_new.cpp, the "simple" mode): the image padded by one
// zero pixel, scanned row by row; an outer border starts at a 0→1 step, a hole border at a 1→0
// step whose left pixel is not yet a right border. Each border's every pixel is listed (direct
// mode), and the list comes out newest border first, as the contour tree returns RETR_LIST.
using Contour = std::vector<std::pair<int, int>>;
inline std::vector<Contour> findContoursList(const Img<std::uint8_t> &bin)
{
    const int W = bin.w + 2, H = bin.h + 2;
    std::vector<std::int8_t> im(size_t(W) * size_t(H), 0);
    for (int y = 0; y < bin.h; ++y)
        for (int x = 0; x < bin.w; ++x)
            im[size_t(y + 1) * size_t(W) + size_t(x + 1)] = bin.at(x, y) ? 1 : 0;
    static const int dx8[8] = {1, 1, 0, -1, -1, -1, 0, 1}, dy8[8] = {0, -1, -1, -1, 0, 1, 1, 1};
    const auto delta = [&](int s) { return dx8[s % 8] + dy8[s % 8] * W; };
    constexpr std::int8_t RIGHT = std::int8_t(0x82), NEWF = 2;
    std::vector<Contour> found;
    const auto fetch = [&](int sx, int sy, bool hole) {
        Contour c;
        int px = sx - 1, py = sy - 1; // origin + offset(-1, -1)
        const std::ptrdiff_t i0 = std::ptrdiff_t(sy) * W + sx;
        std::ptrdiff_t i1 = 0, i3, i4 = 0;
        int s_end = hole ? 0 : 4, s = s_end;
        do {
            s = (s - 1) & 7;
            i1 = i0 + delta(s);
        } while (!im[size_t(i1)] && s != s_end);
        if (s == s_end) {
            im[size_t(i0)] = RIGHT;
            c.push_back({px, py});
        } else {
            i3 = i0;
            for (;;) {
                s_end = s;
                s = std::min(s, 15);
                while (s < 15) {
                    ++s;
                    i4 = i3 + delta(s);
                    if (im[size_t(i4)])
                        break;
                }
                s &= 7;
                if (unsigned(s - 1) < unsigned(s_end))
                    im[size_t(i3)] = RIGHT;
                else if (im[size_t(i3)] == 1)
                    im[size_t(i3)] = NEWF;
                c.push_back({px, py});
                px += dx8[s], py += dy8[s];
                if (i4 == i0 && i3 == i1)
                    break;
                i3 = i4;
                s = (s + 4) & 7;
            }
        }
        found.push_back(std::move(c));
    };
    for (int y = 1; y < H - 1; ++y) {
        int prev = 0;
        for (int x = 1; x < W - 1; ++x) {
            const int p = im[size_t(y) * size_t(W) + size_t(x)];
            if (p == prev)
                continue;
            if (prev == 0 && p == 1)
                fetch(x, y, false);
            else if (p == 0 && prev >= 1)
                fetch(x - 1, y, true);
            else {
                prev = p;
                continue;
            }
            // the scan goes on from x + 1, reading its left neighbour again
            prev = im[size_t(y) * size_t(W) + size_t(x)];
        }
    }
    std::reverse(found.begin(), found.end());
    return found;
}
inline double arcLengthClosed(const Contour &c)
{
    if (c.size() <= 1)
        return 0.0;
    double perimeter = 0.0;
    std::pair<int, int> prev = c.back();
    for (const auto &p : c) {
        const float dx = float(p.first - prev.first), dy = float(p.second - prev.second);
        perimeter += double(std::sqrt(dx * dx + dy * dy));
        prev = p;
    }
    return perimeter;
}

// ---- composites into the frame ------------------------------------------------------------------
// render_stage25.put(): lighten.
inline void putMax(Frame &f, const M8 &m, double xf, double yf, const double col[3], double opacity)
{
    if (opacity <= 0 || m.empty())
        return;
    const int x = int(roundEven(xf)), y = int(roundEven(yf));
    const float k = float(clamp01(opacity) / 255.0);
    for (int j = std::max(0, y); j < std::min(FH, y + m.h); ++j)
        for (int i = std::max(0, x); i < std::min(FW, x + m.w); ++i) {
            const float a = float(m.at(i - x, j - y)) * k;
            std::uint8_t *p = f.px(i, j);
            for (int c = 0; c < 3; ++c)
                p[c] = std::max(p[c], sat8(double(a * float(col[c]))));
        }
}

// The stage26–29 blend(): normal alpha over what is there, truncated to uint8.
template <typename T>
void blendOver(Frame &f, const Img<T> &m, double xf, double yf, const double col[3], double opacity, double scale = 1.0 / 255.0)
{
    if (opacity <= 0 || m.empty())
        return;
    const int x = int(roundEven(xf)), y = int(roundEven(yf));
    const float k = float(clamp01(opacity) * scale);
    for (int j = std::max(0, y); j < std::min(FH, y + m.h); ++j)
        for (int i = std::max(0, x); i < std::min(FW, x + m.w); ++i) {
            const float a = float(m.at(i - x, j - y)) * k;
            if (a <= 0.0f)
                continue;
            std::uint8_t *p = f.px(i, j);
            for (int c = 0; c < 3; ++c)
                p[c] = sat8(double(float(p[c]) * (1.0f - a) + float(col[c]) * a));
        }
}

// ---- numpy's default_rng (PCG64 + SeedSequence) ------------------------------------------------
struct U128
{
    std::uint64_t hi = 0, lo = 0;
};
inline U128 add128(U128 a, U128 b)
{
    U128 r{a.hi + b.hi, a.lo + b.lo};
    if (r.lo < a.lo)
        ++r.hi;
    return r;
}
inline U128 mul128(U128 a, U128 b)
{
    const std::uint64_t a0 = a.lo & 0xffffffffu, a1 = a.lo >> 32, b0 = b.lo & 0xffffffffu, b1 = b.lo >> 32;
    const std::uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
    const std::uint64_t mid = (p00 >> 32) + (p01 & 0xffffffffu) + (p10 & 0xffffffffu);
    U128 r;
    r.lo = (mid << 32) | (p00 & 0xffffffffu);
    r.hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32) + a.hi * b.lo + a.lo * b.hi;
    return r;
}

class NumpyRng
{
public:
    explicit NumpyRng(std::uint64_t seed)
    {
        const std::array<std::uint64_t, 4> s = seedState(seed);
        const U128 initstate{s[0], s[1]}, initseq{s[2], s[3]};
        inc_ = U128{(initseq.hi << 1) | (initseq.lo >> 63), (initseq.lo << 1) | 1u};
        state_ = U128{};
        step();
        state_ = add128(state_, initstate);
        step();
    }
    std::uint64_t next64()
    {
        step();
        const std::uint64_t x = state_.hi ^ state_.lo;
        const unsigned r = unsigned(state_.hi >> 58);
        return (x >> r) | (x << ((64u - r) & 63u));
    }
    double nextDouble() { return double(next64() >> 11) * (1.0 / 9007199254740992.0); }
    // pcg64_next32: the high half of a 64-bit draw waits for the next call
    std::uint32_t next32()
    {
        if (hasHalf_) {
            hasHalf_ = false;
            return half_;
        }
        const std::uint64_t v = next64();
        hasHalf_ = true;
        half_ = std::uint32_t(v >> 32);
        return std::uint32_t(v);
    }
    // rng.random(dtype=np.float32)
    float nextFloat() { return float(next32() >> 8) * (1.0f / 16777216.0f); }
    // rng.uniform(lo, hi, n)
    std::vector<double> uniform(double lo, double hi, int n)
    {
        std::vector<double> v(size_t(std::max(0, n)));
        for (double &x : v)
            x = lo + (hi - lo) * nextDouble();
        return v;
    }
    // rng.integers(lo, hi, n) for a range below 2³²: Lemire on 32-bit draws, whose high halves the
    // generator keeps for the next 32-bit draw, as numpy's PCG64 does.
    std::vector<std::int64_t> integers(std::int64_t lo, std::int64_t hi, int n)
    {
        std::vector<std::int64_t> v(size_t(std::max(0, n)), lo);
        const std::uint64_t rng = std::uint64_t(hi - lo - 1);
        if (rng == 0)
            return v;
        const auto n32 = [this]() { return next32(); };
        const std::uint32_t ex = std::uint32_t(rng + 1);
        for (auto &x : v) {
            std::uint64_t m = std::uint64_t(n32()) * ex;
            std::uint32_t left = std::uint32_t(m);
            if (left < ex) {
                const std::uint32_t th = std::uint32_t((0xffffffffu - std::uint32_t(rng)) % ex);
                while (left < th) {
                    m = std::uint64_t(n32()) * ex;
                    left = std::uint32_t(m);
                }
            }
            x = lo + std::int64_t(m >> 32);
        }
        return v;
    }

private:
    void step()
    {
        static const U128 mult{0x2360ED051FC65DA4ull, 0x4385DF649FCCF645ull};
        state_ = add128(mul128(state_, mult), inc_);
    }
    static std::array<std::uint64_t, 4> seedState(std::uint64_t seed)
    {
        const std::uint32_t INIT_A = 0x43b0d7e5u, MULT_A = 0x931e8875u, INIT_B = 0x8b51f9ddu, MULT_B = 0x58f38dedu;
        const std::uint32_t MIX_L = 0xca01f9ddu, MIX_R = 0x4973f715u;
        std::vector<std::uint32_t> ent{std::uint32_t(seed)};
        if (seed >> 32)
            ent.push_back(std::uint32_t(seed >> 32));
        std::uint32_t hc = INIT_A;
        const auto hashmix = [&](std::uint32_t v) {
            v ^= hc;
            hc *= MULT_A;
            v *= hc;
            v ^= v >> 16;
            return v;
        };
        const auto mix = [&](std::uint32_t x, std::uint32_t y) {
            std::uint32_t r = MIX_L * x - MIX_R * y;
            r ^= r >> 16;
            return r;
        };
        std::array<std::uint32_t, 4> pool{};
        for (size_t i = 0; i < 4; ++i)
            pool[i] = hashmix(i < ent.size() ? ent[i] : 0u);
        for (size_t s = 0; s < 4; ++s)
            for (size_t d = 0; d < 4; ++d)
                if (s != d)
                    pool[d] = mix(pool[d], hashmix(pool[s]));
        for (size_t s = 4; s < ent.size(); ++s)
            for (size_t d = 0; d < 4; ++d)
                pool[d] = mix(pool[d], hashmix(ent[s]));
        std::uint32_t hb = INIT_B;
        std::array<std::uint32_t, 8> w{};
        for (size_t i = 0; i < 8; ++i) {
            std::uint32_t v = pool[i % 4];
            v ^= hb;
            hb *= MULT_B;
            v *= hb;
            v ^= v >> 16;
            w[i] = v;
        }
        std::array<std::uint64_t, 4> out{};
        for (size_t i = 0; i < 4; ++i)
            out[i] = std::uint64_t(w[2 * i]) | (std::uint64_t(w[2 * i + 1]) << 32);
        return out;
    }
    U128 state_, inc_;
    bool hasHalf_ = false;
    std::uint32_t half_ = 0;
};

} // namespace drift::scene::gold
