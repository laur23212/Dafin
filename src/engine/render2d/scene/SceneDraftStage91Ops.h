// SceneDraftStage91Ops.h — the image steps the Stage 91–103 scripts are made of (draft1x;
// tools/scene-ref/drafts/<ID>/render/render.py, kept verbatim), in plain C++:
//   - their text masks (RAQM-shaped run, or per-character pens from prefix advances when tracked,
//     shrunk to a width cap, cropped to the ink), from the kept shaper (GoldText);
//   - tint + alpha_composite with numpy's float rounding and Pillow's integer arithmetic;
//   - OpenCV 4's bilinear warps (warpAffine, warpPerspective, remap) with their fixed-point tables
//     (5-bit sub-pixel steps, 15-bit weights), GaussianBlur, Sobel, distance transforms, morphology;
//   - Pillow's GaussianBlur, LANCZOS resize and bicubic transforms (from SceneDraftStage77.h).
#pragma once

#include "SceneDraftStage77.h"

#include <QString>

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace drift::scene::draft::s91 {

using gold::M8;
using gold::MF;

constexpr double kDesign = 6.0; // the design length every script was proofed at (its "duration")

// The scripts' smootherstep and phase().
inline double quint(double x)
{
    x = x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x);
    return x * x * x * (x * (x * 6 - 15) + 10);
}
inline double phase(double t, double a, double b) { return quint((t - a) / (b - a)); }
inline int pyRound(double v) { return int(std::nearbyint(v)); } // Python round(): ties to even
inline Rgb mixRgb(Rgb a, Rgb b, double x)
{
    return {pyRound(a.r + (b.r - a.r) * x), pyRound(a.g + (b.g - a.g) * x), pyRound(a.b + (b.b - a.b) * x)};
}
inline Rgb scaled(Rgb c, double k) { return {pyRound(c.r * k), pyRound(c.g * k), pyRound(c.b * k)}; }
inline Rgb rgbOf(const QJsonObject &e, const char *k, Rgb def)
{
    const QJsonArray a = e.value(QLatin1String(k)).toArray();
    return a.size() >= 3 ? Rgb{a.at(0).toInt(), a.at(1).toInt(), a.at(2).toInt()} : def;
}

// Image.getbbox() of a mask: x0, y0, x1, y1 (exclusive), or false when it is empty.
inline bool inkBox(const M8 &m, int &x0, int &y0, int &x1, int &y1)
{
    x0 = m.w, y0 = m.h, x1 = -1, y1 = -1;
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x)
            if (m.at(x, y))
                x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    if (x1 < 0)
        return false;
    ++x1, ++y1;
    return true;
}
inline M8 cropTo(const M8 &m, int x0, int y0, int x1, int y1)
{
    M8 out(std::max(0, x1 - x0), std::max(0, y1 - y0));
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            const int sx = x + x0, sy = y + y0;
            if (sx >= 0 && sy >= 0 && sx < m.w && sy < m.h)
                out.at(x, y) = m.at(sx, sy);
        }
    return out;
}
// im.crop(im.getbbox()) if it has ink, else a 1 × 1 empty mask
inline M8 cropInk(const M8 &m)
{
    int x0, y0, x1, y1;
    return inkBox(m, x0, y0, x1, y1) ? cropTo(m, x0, y0, x1, y1) : M8(1, 1);
}
inline bool hasInk(const M8 &m)
{
    for (std::uint8_t v : m.p)
        if (v)
            return true;
    return false;
}
// Image.paste of an 'L' image into another at (x, y): replaces, clipped.
inline void pasteL(M8 &dst, const M8 &src, int x, int y)
{
    for (int j = 0; j < src.h; ++j)
        for (int i = 0; i < src.w; ++i) {
            const int X = x + i, Y = y + j;
            if (X >= 0 && Y >= 0 && X < dst.w && Y < dst.h)
                dst.at(X, Y) = src.at(i, j);
        }
}
inline M8 padded(const M8 &m, int l, int t, int r, int b)
{
    M8 out(m.w + l + r, m.h + t + b);
    pasteL(out, m, l, t);
    return out;
}

// ---- text --------------------------------------------------------------------------------------
// The shaper the effect keeps (the actor's own when it has one, as SceneDraftStage77.h's s77::Text).
struct Shaper
{
    const GoldText *g = nullptr;
    std::shared_ptr<const GoldText> own;
    void bind(const GoldText &fallback, const DraftActor &a)
    {
        own = a.live;
        g = own ? own.get() : &fallback;
    }
    double length(const QString &f, int px, const QString &s) const { return g->length(f, px, s); }
    // getbbox(s) with the default anchor 'la'
    TextBox la(const QString &f, int px, const QString &s) const
    {
        TextBox b = g->bbox(f, px, s);
        const int a = g->ascender(f, px);
        b.top += a, b.bottom += a;
        return b;
    }
    TextBox ls(const QString &f, int px, const QString &s) const { return g->bbox(f, px, s); }
    int ascender(const QString &f, int px) const { return g->ascender(f, px); }
    // ImageDraw.text((x, y), s, fill=255) (anchor 'la') onto a mask
    void textLA(M8 &m, const QString &f, int px, const QString &s, double x, double y) const
    {
        if (!s.isEmpty())
            g->draw(m, f, px, s, x, y + g->ascender(f, px));
    }
    // ImageDraw.text((x, y), s, fill=255, anchor='ls') onto a mask
    void textLS(M8 &m, const QString &f, int px, const QString &s, double x, double y) const
    {
        if (!s.isEmpty())
            g->draw(m, f, px, s, x, y);
    }
};

// The code points of a string (Python's len(s), s[:i], iteration).
inline std::vector<QString> codePoints(const QString &s)
{
    std::vector<QString> out;
    for (qsizetype i = 0; i < s.size(); ++i) {
        if (s.at(i).isHighSurrogate() && i + 1 < s.size()) {
            out.push_back(s.mid(i, 2));
            ++i;
        } else {
            out.push_back(s.mid(i, 1));
        }
    }
    return out;
}
inline QString joinCodePoints(const std::vector<QString> &cps, size_t n)
{
    QString out;
    for (size_t i = 0; i < n && i < cps.size(); ++i)
        out += cps[i];
    return out;
}
inline bool latinOnly(const std::vector<QString> &cps) // c.isascii() or 'Ā' <= c <= 'ɏ'
{
    for (const QString &c : cps) {
        const char16_t u = c.at(0).unicode();
        if (c.size() > 1 || !(u < 0x80 || (u >= 0x100 && u <= 0x24f)))
            return false;
    }
    return true;
}

// The scripts' mask_text / textmask: shaped whole (tracking 0) or as characters on prefix-advance
// pens plus tracking; shrunk to the cap; cropped to the ink. `ok` is false when the script would
// raise "Text too long" (the title then draws nothing).
//   checkLatin: 98–103 drop the tracking for text outside Latin-1/Latin Extended-A/B.
//   size (in/out): the size the text was set at.
inline M8 textMask(const Shaper &T, const QString &font, int size, const QString &s0, double cap, double tracking, bool checkLatin,
                   bool *ok = nullptr, int *sizeOut = nullptr)
{
    if (ok)
        *ok = true;
    const QString s = s0.normalized(QString::NormalizationForm_C);
    if (s.isEmpty())
        return M8(1, 1);
    const std::vector<QString> cps = codePoints(s);
    if (tracking != 0 && checkLatin && !latinOnly(cps))
        tracking = 0;
    double width = 0;
    for (;;) {
        width = T.length(font, size, s) + std::max(0, int(cps.size()) - 1) * tracking;
        if (width <= cap || size <= 12)
            break;
        size = std::max(12, int(size * cap / width));
    }
    if (sizeOut)
        *sizeOut = size;
    if (width > cap + 1) {
        if (ok)
            *ok = false;
        return M8(1, 1);
    }
    const TextBox b = T.la(font, size, s);
    const int pad = 20;
    M8 im(int(std::ceil(width)) + 2 * pad + std::max(0, -b.left) + 20, b.bottom - b.top + 2 * pad);
    if (tracking == 0) {
        T.textLA(im, font, size, s, pad - b.left, pad - b.top);
    } else {
        for (size_t i = 0; i < cps.size(); ++i) {
            const double x = (i ? T.length(font, size, joinCodePoints(cps, i + 1)) - T.length(font, size, cps[i]) : 0.0) + double(i) * tracking;
            T.textLA(im, font, size, cps[i], pad + x - b.left, pad - b.top);
        }
    }
    return cropInk(im);
}

// ---- compositing -------------------------------------------------------------------------------
// numpy: rint(float32(m) · opacity) as uint8; `wide` when the opacity is a numpy float64 (np.clip)
inline M8 scaleMask(const M8 &m, double op, bool wide = false)
{
    M8 out(m.w, m.h);
    if (wide) {
        for (size_t i = 0; i < m.p.size(); ++i)
            out.p[i] = std::uint8_t(std::nearbyint(double(m.p[i]) * op));
    } else {
        const float o = float(op);
        for (size_t i = 0; i < m.p.size(); ++i)
            out.p[i] = std::uint8_t(std::nearbyintf(float(m.p[i]) * o));
    }
    return out;
}
// im.alpha_composite(actor, (x, y)) where actor = Image.new('RGBA', m.size, color + (0,)) with alpha m
inline void compositeMask(Rgba &im, const M8 &a, int x, int y, Rgb c)
{
    const int x0 = std::max(0, x), y0 = std::max(0, y), x1 = std::min(im.w, x + a.w), y1 = std::min(im.h, y + a.h);
    std::uint8_t s[4] = {std::uint8_t(c.r), std::uint8_t(c.g), std::uint8_t(c.b), 0};
    for (int yy = y0; yy < y1; ++yy)
        for (int xx = x0; xx < x1; ++xx) {
            s[3] = a.at(xx - x, yy - y);
            if (s[3])
                over(im.px(xx, yy), s);
        }
}
// place(im, m, x, y, color, opacity): opacity ≤ 0 draws nothing, else rint(m · min(1, opacity)) at round(x, y)
inline void place(Rgba &im, const M8 &m, double x, double y, Rgb c, double op = 1.0)
{
    if (op <= 0)
        return;
    compositeMask(im, scaleMask(m, std::min(1.0, op)), pyRound(x), pyRound(y), c);
}
inline void center(Rgba &im, const M8 &m, double x, double y, Rgb c, double op = 1.0) { place(im, m, x - m.w / 2.0, y - m.h / 2.0, c, op); }
// Stages 95/97: tint(mask, color, opacity) with np.clip(opacity, 0, 1), composited at round(x, y)
inline void tintAt(Rgba &im, const M8 &m, double x, double y, Rgb c, double op = 1.0)
{
    compositeMask(im, scaleMask(m, std::clamp(op, 0.0, 1.0), true), pyRound(x), pyRound(y), c);
}
// An RGBA actor (straight alpha) composited at (x, y); pixels with zero alpha are left out
inline void compositeRgba(Rgba &im, const Rgba &a, int x, int y) { composite(im, a, x, y); }

// ---- Pillow -------------------------------------------------------------------------------------
// Image.resize((ow, oh), LANCZOS) of an 'L' image (Resample.c's 22-bit weights, horizontal first;
// a pass whose size is unchanged is skipped, as ImagingResample does).
inline M8 resizeLanczos(const M8 &src, int ow, int oh)
{
    const auto taps = [](int xx, int in, int out, std::vector<int> &k, int &xmin) {
        const double scale = double(in) / out, fs = std::max(scale, 1.0), support = 3.0 * fs, center = (xx + 0.5) * scale;
        xmin = std::max(int(center - support + 0.5), 0);
        const int xmax = std::min(int(center + support + 0.5), in), n = xmax - xmin;
        std::vector<double> w(size_t(std::max(0, n)));
        double ww = 0;
        for (int x = 0; x < n; ++x)
            ww += (w[size_t(x)] = lanczos3::filter((x + xmin - center + 0.5) / fs));
        k.resize(size_t(std::max(0, n)));
        for (int x = 0; x < n; ++x) {
            const double v = (ww != 0.0 ? w[size_t(x)] / ww : w[size_t(x)]) * (1 << lanczos3::kBits);
            k[size_t(x)] = int(v < 0 ? v - 0.5 : v + 0.5);
        }
    };
    std::vector<int> k;
    int xmin = 0;
    M8 hz = src;
    if (ow != src.w) {
        hz = M8(ow, src.h);
        for (int x = 0; x < ow; ++x) {
            taps(x, src.w, ow, k, xmin);
            for (int y = 0; y < src.h; ++y) {
                long long ss = 1LL << (lanczos3::kBits - 1);
                for (size_t j = 0; j < k.size(); ++j)
                    ss += (long long)src.at(xmin + int(j), y) * k[j];
                hz.at(x, y) = lanczos3::clip8(ss);
            }
        }
    }
    if (oh == src.h)
        return hz;
    M8 out(ow, oh);
    for (int y = 0; y < oh; ++y) {
        taps(y, src.h, oh, k, xmin);
        for (int x = 0; x < ow; ++x) {
            long long ss = 1LL << (lanczos3::kBits - 1);
            for (size_t j = 0; j < k.size(); ++j)
                ss += (long long)hz.at(x, xmin + int(j)) * k[j];
            out.at(x, y) = lanczos3::clip8(ss);
        }
    }
    return out;
}
// ImageFilter.GaussianBlur(radius) of an 'L' image
inline M8 pilBlur(const M8 &m, double radius) { return gaussianBlur(m, float(radius)); }

// ---- OpenCV --------------------------------------------------------------------------------------
namespace cv {
constexpr int TAB = 32, BITS = 5;
// initInterTab2D for INTER_LINEAR: four 15-bit weights per (y, x) fraction (sum 32768, exact)
inline const std::array<std::array<int, 4>, TAB * TAB> &bilinearTab()
{
    static const auto tab = [] {
        std::array<std::array<int, 4>, TAB * TAB> t{};
        for (int i = 0; i < TAB; ++i)
            for (int j = 0; j < TAB; ++j) {
                const float fy = float(i) / TAB, fx = float(j) / TAB;
                const float vy[2] = {1.f - fy, fy}, vx[2] = {1.f - fx, fx};
                for (int k1 = 0; k1 < 2; ++k1)
                    for (int k2 = 0; k2 < 2; ++k2)
                        t[size_t(i * TAB + j)][size_t(k1 * 2 + k2)] = int(std::nearbyintf(vy[k1] * vx[k2] * 32768.f));
            }
        return t;
    }();
    return tab;
}
// remapBilinear of one pixel at fixed-point (X, Y) (5 fraction bits), BORDER_CONSTANT 0
template <typename Src>
inline int sampleFixed(const Src &s, int X, int Y)
{
    const int sx = X >> BITS, sy = Y >> BITS;
    if (sx >= s.w || sx + 1 < 0 || sy >= s.h || sy + 1 < 0)
        return 0;
    const auto &w = bilinearTab()[size_t((Y & (TAB - 1)) * TAB + (X & (TAB - 1)))];
    const auto px = [&](int x, int y) -> int { return (x >= 0 && y >= 0 && x < s.w && y < s.h) ? int(s.at(x, y)) : 0; };
    const int v = px(sx, sy) * w[0] + px(sx + 1, sy) * w[1] + px(sx, sy + 1) * w[2] + px(sx + 1, sy + 1) * w[3];
    const int r = (v + (1 << 14)) >> 15;
    return r < 0 ? 0 : (r > 255 ? 255 : r);
}
inline int satInt(double v)
{
    const double r = std::nearbyint(v);
    return r <= double(INT_MIN) ? INT_MIN : (r >= double(INT_MAX) ? INT_MAX : int(r));
}
// cv2.warpAffine(src, M, (w, h), INTER_LINEAR, BORDER_CONSTANT): M (forward, as float32) is inverted
inline M8 warpAffine(const M8 &src, const std::array<float, 6> &Mf, int w, int h)
{
    double M[6];
    {
        const double m0 = Mf[0], m1 = Mf[1], m2 = Mf[2], m3 = Mf[3], m4 = Mf[4], m5 = Mf[5];
        double D = m0 * m4 - m1 * m3;
        D = D != 0 ? 1.0 / D : 0.0;
        const double A11 = m4 * D, A22 = m0 * D, A12 = -m1 * D, A21 = -m3 * D;
        M[0] = A11, M[1] = A12, M[2] = -A11 * m2 - A12 * m5, M[3] = A21, M[4] = A22, M[5] = -A21 * m2 - A22 * m5;
    }
    constexpr int AB_BITS = 10, AB_SCALE = 1 << AB_BITS, RD = AB_SCALE / TAB / 2;
    std::vector<int> ad(size_t(std::max(0, w))), bd(size_t(std::max(0, w)));
    for (int x = 0; x < w; ++x)
        ad[size_t(x)] = satInt(M[0] * x * AB_SCALE), bd[size_t(x)] = satInt(M[3] * x * AB_SCALE);
    M8 out(w, h);
    for (int y = 0; y < h; ++y) {
        const int X0 = satInt((M[1] * y + M[2]) * AB_SCALE) + RD, Y0 = satInt((M[4] * y + M[5]) * AB_SCALE) + RD;
        for (int x = 0; x < w; ++x) {
            const int X = (X0 + ad[size_t(x)]) >> (AB_BITS - BITS), Y = (Y0 + bd[size_t(x)]) >> (AB_BITS - BITS);
            out.at(x, y) = std::uint8_t(sampleFixed(src, X, Y));
        }
    }
    return out;
}
// cv2.getPerspectiveTransform(src, dst) from float32 points
inline std::array<double, 9> perspective(const std::array<float, 8> &from, const std::array<float, 8> &to)
{
    double a[8], b[8];
    for (int i = 0; i < 8; ++i)
        a[i] = from[size_t(i)], b[i] = to[size_t(i)];
    return gold::homography(a, b);
}
inline std::array<double, 9> invert3(const std::array<double, 9> &m)
{
    const double d = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
    const double k = d != 0 ? 1.0 / d : 0.0;
    return {(m[4] * m[8] - m[5] * m[7]) * k, (m[2] * m[7] - m[1] * m[8]) * k, (m[1] * m[5] - m[2] * m[4]) * k,
            (m[5] * m[6] - m[3] * m[8]) * k, (m[0] * m[8] - m[2] * m[6]) * k, (m[2] * m[3] - m[0] * m[5]) * k,
            (m[3] * m[7] - m[4] * m[6]) * k, (m[1] * m[6] - m[0] * m[7]) * k, (m[0] * m[4] - m[1] * m[3]) * k};
}
// cv2.warpPerspective(src, M, (w, h), INTER_LINEAR, BORDER_CONSTANT)
inline M8 warpPerspective(const M8 &src, const std::array<double, 9> &fwd, int w, int h)
{
    const std::array<double, 9> M = invert3(fwd);
    M8 out(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double X0 = M[0] * x + M[1] * y + M[2], Y0 = M[3] * x + M[4] * y + M[5], W0 = M[6] * x + M[7] * y + M[8];
            const double W = W0 ? TAB / W0 : 0.0;
            const double fX = std::max(double(INT_MIN), std::min(double(INT_MAX), X0 * W));
            const double fY = std::max(double(INT_MIN), std::min(double(INT_MAX), Y0 * W));
            out.at(x, y) = std::uint8_t(sampleFixed(src, satInt(fX), satInt(fY)));
        }
    return out;
}
// cv2.remap(src, mapx, mapy, INTER_LINEAR, BORDER_CONSTANT) with float32 maps given per pixel
template <typename MapFn>
inline M8 remap(const M8 &src, int w, int h, MapFn &&map)
{
    M8 out(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float mx, my;
            map(x, y, mx, my);
            const int X = int(std::nearbyintf(mx * float(TAB))), Y = int(std::nearbyintf(my * float(TAB)));
            out.at(x, y) = std::uint8_t(sampleFixed(src, X, Y));
        }
    return out;
}
// BORDER_REFLECT_101
inline int reflect101(int p, int n)
{
    if (n == 1)
        return 0;
    while (p < 0 || p >= n)
        p = p < 0 ? -p : 2 * n - 2 - p;
    return p;
}
inline std::vector<double> gaussKernel(double sigma, int k)
{
    std::vector<double> ker(static_cast<size_t>(k));
    const int r = k / 2;
    double sum = 0;
    for (int i = 0; i < k; ++i)
        sum += (ker[size_t(i)] = std::exp(-double(i - r) * (i - r) / (2 * sigma * sigma)));
    for (double &v : ker)
        v /= sum;
    return ker;
}
// cv2.GaussianBlur(uint8, (0, 0), σ): ksize round(6σ + 1) | 1, separable, BORDER_REFLECT_101
inline M8 gaussian8(const M8 &src, double sigma)
{
    const int k = int(std::nearbyint(sigma * 6 + 1)) | 1, r = k / 2;
    const std::vector<double> ker = gaussKernel(sigma, k);
    std::vector<double> tmp(src.p.size());
    for (int y = 0; y < src.h; ++y)
        for (int x = 0; x < src.w; ++x) {
            double s = 0;
            for (int i = 0; i < k; ++i)
                s += ker[size_t(i)] * src.at(reflect101(x + i - r, src.w), y);
            tmp[size_t(y) * size_t(src.w) + size_t(x)] = s;
        }
    M8 out(src.w, src.h);
    for (int y = 0; y < src.h; ++y)
        for (int x = 0; x < src.w; ++x) {
            double s = 0;
            for (int i = 0; i < k; ++i)
                s += ker[size_t(i)] * tmp[size_t(reflect101(y + i - r, src.h)) * size_t(src.w) + size_t(x)];
            out.at(x, y) = std::uint8_t(std::clamp(int(std::nearbyint(s)), 0, 255));
        }
    return out;
}
// cv2.GaussianBlur(float32, (0, 0), σ)
inline MF gaussianF(const MF &src, double sigma) { return gold::gaussian(src, sigma); }
// cv2.Sobel(float32, CV_32F, dx, dy, ksize=3), BORDER_REFLECT_101
inline MF sobel(const MF &s, int dx, int dy)
{
    static const float d[3] = {-1, 0, 1}, sm[3] = {1, 2, 1};
    const float *kx = dx ? d : sm, *ky = dy ? d : sm;
    MF out(s.w, s.h);
    for (int y = 0; y < s.h; ++y)
        for (int x = 0; x < s.w; ++x) {
            float v = 0;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i)
                    v += ky[j + 1] * kx[i + 1] * s.at(reflect101(x + i, s.w), reflect101(y + j, s.h));
            out.at(x, y) = v;
        }
    return out;
}
// cv2.dilate / erode with a structuring element (offsets inside), border: no effect
inline M8 morph(const M8 &m, const std::vector<std::pair<int, int>> &el, bool dilate)
{
    M8 out(m.w, m.h);
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x) {
            int v = dilate ? 0 : 255;
            for (const auto &o : el) {
                const int X = x + o.first, Y = y + o.second;
                if (X < 0 || Y < 0 || X >= m.w || Y >= m.h)
                    continue;
                v = dilate ? std::max<int>(v, m.at(X, Y)) : std::min<int>(v, m.at(X, Y));
            }
            out.at(x, y) = std::uint8_t(v);
        }
    return out;
}
// getStructuringElement(MORPH_ELLIPSE, (n, n)) offsets
inline std::vector<std::pair<int, int>> ellipse(int n)
{
    std::vector<std::pair<int, int>> el;
    const int r = n / 2, c = n / 2;
    const double inv = r > 0 ? 1.0 / (double(r) * r) : 0.0;
    for (int i = 0; i < n; ++i) {
        const int dy = i - r;
        int j1 = 0, j2 = 0;
        if (std::abs(dy) <= r) {
            const int dx = int(std::nearbyint(c * std::sqrt((double(r) * r - dy * dy) * inv)));
            j1 = std::max(c - dx, 0), j2 = std::min(c + dx + 1, n);
        }
        for (int j = j1; j < j2; ++j)
            el.push_back({j - c, dy});
    }
    return el;
}
inline std::vector<std::pair<int, int>> rect(int n)
{
    std::vector<std::pair<int, int>> el;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i)
            el.push_back({i - n / 2, j - n / 2});
    return el;
}
// cv2.connectedComponents(binary, 8): labels 1… in raster order of first pixel, 0 background
inline std::vector<int> components8(const M8 &bin, int &count)
{
    std::vector<int> lab(bin.p.size(), 0);
    count = 1;
    std::vector<int> stack;
    for (int y = 0; y < bin.h; ++y)
        for (int x = 0; x < bin.w; ++x) {
            const size_t i0 = size_t(y) * size_t(bin.w) + size_t(x);
            if (!bin.p[i0] || lab[i0])
                continue;
            lab[i0] = count;
            stack.assign(1, int(i0));
            while (!stack.empty()) {
                const int i = stack.back();
                stack.pop_back();
                const int cx = i % bin.w, cy = i / bin.w;
                for (int j = -1; j <= 1; ++j)
                    for (int k = -1; k <= 1; ++k) {
                        const int X = cx + k, Y = cy + j;
                        if (X < 0 || Y < 0 || X >= bin.w || Y >= bin.h)
                            continue;
                        const size_t n = size_t(Y) * size_t(bin.w) + size_t(X);
                        if (bin.p[n] && !lab[n])
                            lab[n] = count, stack.push_back(int(n));
                    }
            }
            ++count;
        }
    return lab;
}
} // namespace cv

} // namespace drift::scene::draft::s91
