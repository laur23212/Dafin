// SceneDraftStage91Paper.h — the cut-paper titles of the 2026-12-12 handoff: 92B Christmas Evergreen,
// 93C Paschal Vigil, 94C Lily Annunciation (tools/scene-ref/drafts/<ID>/render/render.py, verbatim).
// Every piece is drawn as the scripts draw it, at 2× with ImageDraw (no blending on RGBA), given its
// paper grain from numpy's PCG64 stream of the same seed (uniform coarse field upscaled with Pillow's
// bicubic, plus ziggurat normals), its own soft shadow (Pillow's box-blur Gaussian), reduced with
// LANCZOS, then placed per frame by Pillow's premultiplied bicubic affine transform about its pivot.
// The art is built once per title (it depends only on seeds); the texts are paper too and follow
// edits. Nothing is a bitmap asset.
#pragma once

#include "SceneDraftStage91Ops.h"
#include "SceneNumpyNormal.h"

#include <QString>

#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace drift::scene::draft::s91::paper {

constexpr int S = 2;
using Pt = s77::Pt;

inline Pt operator+(Pt a, Pt b) { return {a.first + b.first, a.second + b.second}; }
inline Pt operator-(Pt a, Pt b) { return {a.first - b.first, a.second - b.second}; }
inline Pt operator*(Pt a, double k) { return {a.first * k, a.second * k}; }
inline double norm(Pt a) { return std::hypot(a.first, a.second); }
inline std::vector<double> linspace(double a, double b, int n)
{
    std::vector<double> v(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
        v[size_t(i)] = n == 1 ? a : a + (b - a) * i / (n - 1);
    if (n > 1)
        v.back() = b;
    return v;
}
// pts(): coordinates at 2×, Python-rounded
inline std::vector<Pt> pts(const std::vector<Pt> &seq)
{
    std::vector<Pt> out;
    for (const Pt &p : seq)
        out.push_back({double(pyRound(p.first * S)), double(pyRound(p.second * S))});
    return out;
}
inline Rgb tint(Rgb c, double k) // clampcolor(np.array(c) * k): int() of the clipped product
{
    const auto f = [&](int v) { return int(std::clamp(v * k, 0.0, 255.0)); };
    return {f(c.r), f(c.g), f(c.b)};
}
inline s77::Ink ink(Rgb c, int a = 255) { return {c.r, c.g, c.b, a}; }
inline Rgba opaque(const M8 &m, Rgb c)
{
    Rgba im(m.w, m.h);
    for (size_t i = 0; i < m.p.size(); ++i) {
        std::uint8_t *q = &im.p[i * 4];
        q[0] = std::uint8_t(c.r), q[1] = std::uint8_t(c.g), q[2] = std::uint8_t(c.b), q[3] = m.p[i];
    }
    return im;
}
inline M8 alphaOf(const Rgba &im)
{
    M8 m(im.w, im.h);
    for (size_t i = 0; i < m.p.size(); ++i)
        m.p[i] = im.p[i * 4 + 3];
    return m;
}
inline void putAlpha(Rgba &im, const M8 &m)
{
    for (size_t i = 0; i < m.p.size(); ++i)
        im.p[i * 4 + 3] = m.p[i];
}
inline M8 pointRound(const M8 &m, double k)
{
    std::uint8_t lut[256];
    for (int i = 0; i < 256; ++i)
        lut[i] = std::uint8_t(pyRound(i * k));
    M8 o(m.w, m.h);
    for (size_t i = 0; i < m.p.size(); ++i)
        o.p[i] = lut[m.p[i]];
    return o;
}
inline Rgba alpha(const Rgba &im, double v)
{
    if (v >= 1)
        return im;
    Rgba o = im;
    putAlpha(o, pointRound(alphaOf(im), v));
    return o;
}
// shadow(im, offset, blur, opacity, color): the alpha moved, blurred, scaled, in one colour
inline Rgba shadow(const Rgba &im, double ox, double oy, double blur, double opacity, Rgb color = {7, 20, 16})
{
    M8 m(im.w, im.h);
    pasteL(m, alphaOf(im), pyRound(ox * S), pyRound(oy * S));
    return opaque(pointRound(pilBlur(m, blur * S), opacity), color);
}

// Image.resize((w, h), BICUBIC) of an 'L' image (Resample.c, a = −0.5, the 22-bit fixed point)
inline M8 resizeBicubic(const M8 &src, int ow, int oh)
{
    const auto filt = [](double x) {
        const double a = -0.5;
        x = std::fabs(x);
        if (x < 1.0)
            return ((a + 2.0) * x - (a + 3.0)) * x * x + 1;
        if (x < 2.0)
            return (((x - 5) * x + 8) * x - 4) * a;
        return 0.0;
    };
    const auto taps = [&](int xx, int in, int out, std::vector<int> &k, int &xmin) {
        const double scale = double(in) / out, fs = std::max(scale, 1.0), support = 2.0 * fs, center = (xx + 0.5) * scale;
        xmin = std::max(int(center - support + 0.5), 0);
        const int xmax = std::min(int(center + support + 0.5), in), n = xmax - xmin;
        std::vector<double> w(size_t(std::max(0, n)));
        double ww = 0;
        for (int x = 0; x < n; ++x)
            ww += (w[size_t(x)] = filt((x + xmin - center + 0.5) / fs));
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

// texture(im, seed, strength): paper pulp, a coarse tonal field plus fine grain; alpha kept
inline Rgba texture(const Rgba &src, std::uint64_t seed, double strength)
{
    gold::NumpyRng r(seed);
    Rgba a = src;
    const int h = a.h, w = a.w, ch = std::max(2, h / 22), cw = std::max(2, w / 7);
    M8 coarse(cw, ch);
    for (size_t i = 0; i < coarse.p.size(); ++i)
        coarse.p[i] = std::uint8_t(255.0 * r.nextDouble());
    const M8 up = resizeBicubic(coarse, w, h);
    const float k = float(strength);
    for (size_t i = 0; i < size_t(w) * size_t(h); ++i) {
        const float n = float(gold::standardNormal(r));
        const float g = (float(up.p[i]) - 127.f) / 48.f + n * .65f;
        std::uint8_t *q = &a.p[i * 4];
        for (int c = 0; c < 3; ++c)
            q[c] = std::uint8_t(std::clamp(float(q[c]) + g * k, 0.f, 255.f));
    }
    return a;
}

// Image.transform(size, AFFINE, c, BICUBIC) of an RGBA image (through RGBa)
inline Rgba affineRgba(const Rgba &src, int ow, int oh, const double c[6])
{
    Rgba in = src;
    premultiply(in);
    Rgba out(ow, oh);
    for (int k = 0; k < 4; ++k) {
        M8 chn(src.w, src.h);
        for (size_t i = 0; i < chn.p.size(); ++i)
            chn.p[i] = in.p[i * 4 + size_t(k)];
        const M8 o = s77::affineBicubic(chn, ow, oh, c);
        for (size_t i = 0; i < o.p.size(); ++i)
            out.p[i * 4 + size_t(k)] = o.p[i];
    }
    unpremultiply(out);
    return out;
}
// Image.rotate(angle, BICUBIC, expand=True) of an RGBA image
inline Rgba rotateExpand(const Rgba &src, double angleDeg)
{
    const int w = src.w, h = src.h;
    const double a = -(std::fmod(std::fmod(angleDeg, 360.0) + 360.0, 360.0)) * kPi / 180.0;
    const auto r15 = [](double v) { return std::nearbyint(v * 1e15) / 1e15; };
    double m[6] = {r15(std::cos(a)), r15(std::sin(a)), 0.0, r15(-std::sin(a)), r15(std::cos(a)), 0.0};
    const auto tr = [&](double x, double y, double &ox, double &oy) { ox = m[0] * x + m[1] * y + m[2], oy = m[3] * x + m[4] * y + m[5]; };
    tr(-w / 2.0, -h / 2.0, m[2], m[5]);
    m[2] += w / 2.0, m[5] += h / 2.0;
    double lx = 1e18, ly = 1e18, hx = -1e18, hy = -1e18;
    for (const auto &c : {Pt{0, 0}, Pt{double(w), 0}, Pt{double(w), double(h)}, Pt{0, double(h)}}) {
        double ox, oy;
        tr(c.first, c.second, ox, oy);
        lx = std::min(lx, ox), ly = std::min(ly, oy), hx = std::max(hx, ox), hy = std::max(hy, oy);
    }
    const int nw = int(std::ceil(hx) - std::floor(lx)), nh = int(std::ceil(hy) - std::floor(ly));
    double t2, t5;
    tr(-(nw - w) / 2.0, -(nh - h) / 2.0, t2, t5);
    m[2] = t2, m[5] = t5;
    return affineRgba(src, nw, nh, m);
}

struct Asset
{
    Rgba im;
    Pt pivot;
};

// place(im, asset, pivot, xy, angle, scale, opacity): one inverse affine about the pivot
inline void place(Rgba &im, const Rgba &asset, Pt pivot, Pt xy, double angle = 0, double scale = 1, double opacity = 1)
{
    if (opacity < .001 || scale < .02)
        return;
    const double w = asset.w, h = asset.h, th = angle * kPi / 180, c = std::cos(th) * scale, s = std::sin(th) * scale;
    const double x = xy.first, y = xy.second, px = pivot.first, py = pivot.second;
    double lx = 1e18, ly = 1e18, hx = -1e18, hy = -1e18;
    for (const Pt &uv : {Pt{0, 0}, Pt{w, 0}, Pt{w, h}, Pt{0, h}}) {
        const double cx = x + c * (uv.first - px) - s * (uv.second - py), cy = y + s * (uv.first - px) + c * (uv.second - py);
        lx = std::min(lx, cx), ly = std::min(ly, cy), hx = std::max(hx, cx), hy = std::max(hy, cy);
    }
    const int l = int(std::floor(lx)) - 2, r = int(std::ceil(hx)) + 2, t = int(std::floor(ly)) - 2, b = int(std::ceil(hy)) + 2;
    const double den = scale * scale, cs = c / den, sn = s / den;
    const double tr[6] = {cs, sn, px + cs * (l - x) + sn * (t - y), -sn, cs, py - sn * (l - x) + cs * (t - y)};
    composite(im, alpha(affineRgba(asset, r - l, b - t, tr), opacity), l, t);
}

// A tapered paper blade: two planes on a curved ridge, its own shadow and grain (draw_leaf).
inline void drawLeaf(Rgba &canvas, Pt base, Pt tip, double width, double bend, Rgb c, std::uint64_t seed)
{
    const Pt delta = tip - base;
    const double L = norm(delta);
    const Pt n{-delta.second / L, delta.first / L};
    std::vector<Pt> ridge, left, right;
    for (double t : linspace(0, 1, 13)) {
        const Pt r = base + delta * t + n * (bend * std::sin(kPi * t));
        const double wd = width * std::pow(std::sin(kPi * t), .77) * (.92 + .20 * t);
        ridge.push_back(r), left.push_back(r + n * (wd * .53)), right.push_back(r - n * (wd * .47));
    }
    std::vector<Pt> outline = left;
    outline.insert(outline.end(), right.rbegin(), right.rend());
    double mx = 1e18, my = 1e18, Mx = -1e18, My = -1e18;
    for (const Pt &p : outline)
        mx = std::min(mx, p.first), my = std::min(my, p.second), Mx = std::max(Mx, p.first), My = std::max(My, p.second);
    const int x0 = int(std::floor(mx - 13)), y0 = int(std::floor(my - 13)), x1 = int(std::ceil(Mx + 15)), y1 = int(std::ceil(My + 15));
    if (x1 <= x0 || y1 <= y0)
        return;
    const auto lp = [&](const std::vector<Pt> &seq) {
        std::vector<Pt> v;
        for (const Pt &p : seq)
            v.push_back({p.first - x0, p.second - y0});
        return pts(v);
    };
    M8 mask((x1 - x0) * S, (y1 - y0) * S);
    s77::polygon(mask, lp(outline), 255);
    M8 shade(mask.w, mask.h);
    pasteL(shade, mask, 3 * S, 4 * S);
    shade = pointRound(pilBlur(shade, 2.1 * S), .56);
    composite(canvas, opaque(shade, {9, 24, 17}), x0 * S, y0 * S);
    Rgba piece(mask.w, mask.h);
    s77::polygon(piece, lp(outline), ink(tint(c, .73)));
    std::vector<Pt> lr = left, rr = right;
    lr.insert(lr.end(), ridge.rbegin(), ridge.rend());
    rr.insert(rr.end(), ridge.rbegin(), ridge.rend());
    s77::polygon(piece, lp(lr), ink(tint(c, 1.14)));
    s77::polygon(piece, lp(rr), ink(tint(c, .87)));
    s77::line(piece, lp(ridge), 1 * S, ink(tint(c, 1.31), 225));
    s77::line(piece, lp(std::vector<Pt>(left.begin() + 1, left.end() - 1)), 1 * S, ink(tint(c, 1.22), 235));
    putAlpha(piece, mask);
    composite(canvas, texture(piece, seed, 2.1), x0 * S, y0 * S);
}

inline Rgba resized(const Rgba &im, int w, int h) { return s77::resizeLanczos(im, w, h); }

// ---------------------------------------------------------------------------------------------
// 93C / 94C: a polygon of paper with a deeper cut edge and a soft shadow (paper, maskpaper)
inline Rgba maskpaper(const M8 &m, Rgb c, std::uint64_t seed, double depth = 4)
{
    const Rgba face = texture(opaque(m, c), seed, 2.4);
    Rgba im(m.w, m.h);
    composite(im, shadow(face, 3, 6, 4, .55, {18, 15, 12}), 0, 0);
    for (const Pt &d : {Pt{depth * .55, depth}, Pt{depth * .3, depth * .5}})
        composite(im, opaque(m, tint(c, .57)), pyRound(d.first * S), pyRound(d.second * S));
    composite(im, face, 0, 0);
    return im;
}
inline Rgba paper(int w, int h, const std::vector<Pt> &points, Rgb c, std::uint64_t seed, double depth = 4)
{
    M8 m(w * S, h * S);
    s77::polygon(m, pts(points), 255);
    return maskpaper(m, c, seed, depth);
}
// paper_text(text, i): the text cut from paper at 2×, reduced (93C, 94C)
inline Rgba paperText(const Shaper &T, const QString &font, const QString &text, int size, double cap, Rgb color, std::uint64_t seed)
{
    if (text.trimmed().isEmpty())
        return Rgba(1, 1);
    int px = size * S;
    const double width = T.length(font, px, text);
    if (width > cap * S)
        px = std::max(1, int(px * cap * S / width));
    const TextBox bb = T.la(font, px, text);
    const int pad = 25 * S, w = bb.right - bb.left + 2 * pad, h = bb.bottom - bb.top + 2 * pad;
    M8 m(w, h);
    T.textLA(m, font, px, text, pad - bb.left, pad - bb.top);
    return resized(maskpaper(m, color, seed, 4), pyRound(w / double(S)), pyRound(h / double(S)));
}

// A lily petal: 32 × 24 shaded paper facets, a highlight on one edge, its shadow and grain.
inline void petal(Rgba &canvas, Pt center, double ang, double L, double width, double curve, std::uint64_t seed, Rgb baseColor)
{
    const Pt v{std::cos(ang), std::sin(ang)}, n{-v.second, v.first};
    const auto point = [&](double u, double q) {
        const Pt ridge = center + v * (L * u) + n * (curve * std::sin(kPi * u) + L * .07 * u * u);
        const double w = width * std::pow(std::sin(kPi * u), .73) * (.58 + .48 * u);
        return ridge + n * (q * w);
    };
    std::vector<Pt> outline;
    for (double u : linspace(0, 1, 41))
        outline.push_back(point(u, -1));
    for (double u : linspace(1, 0, 41))
        outline.push_back(point(u, 1));
    double mx = 1e18, my = 1e18, Mx = -1e18, My = -1e18;
    for (const Pt &p : outline)
        mx = std::min(mx, p.first), my = std::min(my, p.second), Mx = std::max(Mx, p.first), My = std::max(My, p.second);
    const int x0 = int(std::floor(mx - 18)), y0 = int(std::floor(my - 18)), x1 = int(std::ceil(Mx + 20)), y1 = int(std::ceil(My + 20));
    const int sw = (x1 - x0) * S, sh = (y1 - y0) * S;
    const auto pp = [&](const std::vector<Pt> &z) {
        std::vector<Pt> o;
        for (const Pt &q : z)
            o.push_back({q.first - x0, q.second - y0});
        return pts(o);
    };
    M8 mask(sw, sh);
    s77::polygon(mask, pp(outline), 255);
    M8 shade(sw, sh);
    pasteL(shade, mask, 4 * S, 6 * S);
    shade = pointRound(pilBlur(shade, 4 * S), .55);
    composite(canvas, opaque(shade, {25, 20, 13}), x0 * S, y0 * S);
    Rgba face(sw, sh);
    const std::vector<double> us = linspace(0, 1, 33), qs = linspace(-1, 1, 25);
    for (size_t i = 0; i + 1 < us.size(); ++i) {
        const double u = (us[i] + us[i + 1]) / 2;
        for (size_t j = 0; j + 1 < qs.size(); ++j) {
            const double q = (qs[j] + qs[j + 1]) / 2;
            const double warm = std::exp(-u * 5);
            const double sh2 = 1 + .055 * std::exp(-std::pow((q + .35) / .48, 2)) - .13 * std::pow(std::max(0.0, q), 1.2)
                               - .08 * std::exp(-std::pow(q / .14, 2)) - .07 * std::pow(u, 4);
            const auto cc = [&](int b, double w) { return int(std::clamp(b * sh2 + w * warm, 0.0, 255.0)); };
            const Rgb col{cc(baseColor.r, -8), cc(baseColor.g, -20), cc(baseColor.b, -35)};
            s77::polygon(face, pp({point(us[i], qs[j]), point(us[i + 1], qs[j]), point(us[i + 1], qs[j + 1]), point(us[i], qs[j + 1])}), ink(col));
        }
    }
    std::vector<Pt> hl;
    for (double u : linspace(.10, .97, 40))
        hl.push_back(point(u, -.98));
    s77::line(face, pp(hl), 1 * S, s77::Ink{255, 249, 230, 255});
    putAlpha(face, mask);
    composite(canvas, texture(face, seed, 1.65), x0 * S, y0 * S);
}

// ---------------------------------------------------------------------------------------------
class PaperBase : public DraftEffect
{
public:
    PaperBase(const GoldText &g, const DraftActor &a)
    {
        T.bind(g, a);
        title = a.text.value_or(QString());
        second = a.secondary.value_or(QString());
    }

protected:
    Shaper T;
    QString title, second;
    const QString F1 = QStringLiteral("main"), F2 = QStringLiteral("second");
};

// 92B Christmas Evergreen: paper sprigs of needles, holly with berries, two cones, paper type.
class Stage92B : public PaperBase
{
public:
    static constexpr std::uint64_t SEED = 921303;
    struct Spr { double x, y, a, L; int seed; double delay, opening; };
    static const std::array<Spr, 8> &sprigs()
    {
        static const std::array<Spr, 8> s = {{{565, 687, 199, 398, 1, .05, -32}, {552, 695, 240, 335, 2, .19, 32}, {562, 694, 151, 350, 3, .32, -34},
                                              {582, 708, 113, 265, 4, .46, -30}, {1380, 390, -18, 408, 5, .10, 34}, {1403, 402, 26, 330, 6, .22, -30},
                                              {1388, 395, -63, 308, 7, .38, 26}, {1376, 396, 76, 275, 8, .50, 30}}};
        return s;
    }
    Stage92B(const GoldText &g, const DraftActor &a) : PaperBase(g, a)
    {
        for (const Spr &s : sprigs())
            sprigAssets.push_back(sprig(s.L, SEED + std::uint64_t(s.seed)));
        for (int i = 0; i < 2; ++i)
            holly.push_back(makeHolly(SEED + 60 + std::uint64_t(i)));
        for (int i = 0; i < 2; ++i)
            cones.push_back(cone(SEED + 90 + std::uint64_t(i)));
        text[0] = typepaper(title, 0);
        text[1] = typepaper(second, 1);
    }
    static Asset sprig(double length, std::uint64_t seed)
    {
        gold::NumpyRng r(seed);
        const int pad = 150, sw = pyRound(length + 2 * pad), shh = 2 * pad + 30;
        const Pt pivot{double(pad), double(pad + 15)};
        Rgba im(sw * S, shh * S);
        static const Rgb palette[5] = {{38, 85, 72}, {46, 103, 84}, {71, 122, 91}, {94, 142, 104}, {115, 153, 108}};
        const auto stem = [&](double u) { return Pt{pivot.first + length * u, pivot.second + 17 * std::sin(u * kPi) - 17 * u}; };
        std::vector<Pt> spine, spine2;
        for (double u : linspace(0, 1, 25))
            spine.push_back(stem(u)), spine2.push_back(stem(u) + Pt{0, -1.7});
        s77::line(im, pts(spine), 8 * S, s77::Ink{34, 55, 36, 255});
        s77::line(im, pts(spine2), 3 * S, s77::Ink{121, 130, 76, 255});
        const int n = pyRound(length / 13);
        const auto uni = [&](double lo, double hi) { return lo + (hi - lo) * r.nextDouble(); };
        for (int row : {0, 1})
            for (int i = n - 1; i >= 0; --i) {
                const double u = .055 + i * (.89 / std::max(1, n - 1));
                const Pt xy = stem(u);
                const double factor = std::pow(1 - u, .68);
                for (int side : {-1, 1}) {
                    const double L = (44 + 70 * factor) * uni(.82, 1.12) * (row == 0 ? 1 : .65);
                    const double a = row == 0 ? side * uni(.67, 1.17) : side * uni(.34, .69);
                    const double bx = xy.first + uni(-4, 4) + row * 8, by = xy.second + uni(-3, 3);
                    const Pt b{bx, by}, tip{bx + std::cos(a) * L, by + std::sin(a) * L};
                    const double w = (8.5 + 7 * factor) * uni(.77, 1.22) * (row == 0 ? 1 : .82);
                    Rgb c = palette[r.integers(0, 5, 1)[0]];
                    c = tint(c, row ? 1 : .87);
                    const double bend = side * uni(-5, 7);
                    const std::uint64_t ls = std::uint64_t(r.integers(1, 1LL << 30, 1)[0]);
                    drawLeaf(im, b, tip, w, bend, c, ls);
                }
            }
        drawLeaf(im, stem(.91), stem(1) + Pt{20, -5}, 13, 3, palette[3], seed + 3);
        Rgba out(im.w, im.h);
        composite(out, shadow(im, 4, 8, 5, .45), 0, 0);
        composite(out, im, 0, 0);
        return {resized(out, sw, shh), pivot};
    }
    static Asset makeHolly(std::uint64_t seed)
    {
        const int w0 = 240, h0 = 220;
        const Pt p{120, 110};
        Rgba im(w0 * S, h0 * S);
        struct Lf { double deg, L, w; Rgb c; };
        for (const Lf &f : {Lf{-145, 89, 44, {70, 117, 73}}, Lf{-33, 100, 47, {79, 132, 83}}, Lf{73, 78, 37, {46, 91, 67}}}) {
            const double a = f.deg * kPi / 180;
            const Pt v{std::cos(a), std::sin(a)}, n{-v.second, v.first};
            std::vector<Pt> ridge, left, right;
            const std::vector<double> ts = linspace(0, 1, 19);
            for (size_t i = 0; i < ts.size(); ++i) {
                const double t = ts[i];
                const Pt r = p + v * (f.L * t) + n * (5 * std::sin(t * kPi));
                const double x = f.w * .5 * std::pow(std::sin(t * kPi), .72) * (i % 3 == 0 ? 1 : .68);
                ridge.push_back(r), left.push_back(r + n * x), right.push_back(r - n * x);
            }
            Rgba lay(im.w, im.h);
            std::vector<Pt> o = left, lr = left;
            o.insert(o.end(), right.rbegin(), right.rend());
            lr.insert(lr.end(), ridge.rbegin(), ridge.rend());
            s77::polygon(lay, pts(o), ink(tint(f.c, .78)));
            s77::polygon(lay, pts(lr), ink(tint(f.c, 1.22)));
            s77::line(lay, pts(ridge), 2 * S, ink(tint(f.c, 1.5)));
            s77::line(lay, pts(left), S, ink(tint(f.c, 1.30)));
            for (int i : {3, 6, 9, 12, 15})
                s77::line(lay, pts({ridge[size_t(i)], left[size_t(i)]}), S, ink(tint(f.c, 1.09)));
            composite(im, shadow(lay, 4, 5, 3, .55), 0, 0);
            composite(im, texture(lay, std::uint64_t(std::int64_t(seed) + std::int64_t(f.deg)), 2), 0, 0);
        }
        const double berries[3][3] = {{115, 105, 19}, {142, 116, 17}, {122, 138, 20}};
        for (int i = 0; i < 3; ++i) {
            const double x = berries[i][0], y = berries[i][1], rad = berries[i][2];
            Rgba lay(im.w, im.h);
            const auto box = [&](double l, double t, double r, double b) { return pts({{l, t}, {r, b}}); };
            auto bb = box(x - rad, y - rad, x + rad, y + rad);
            s77::ellipse(lay, bb[0].first, bb[0].second, bb[1].first, bb[1].second, s77::Ink{116, 39, 43, 255});
            bb = box(x - rad, y - rad - 3, x + rad - 2, y + rad - 3);
            s77::ellipse(lay, bb[0].first, bb[0].second, bb[1].first, bb[1].second, s77::Ink{172 + 8 * i, 59 + 5 * i, 58, 255});
            bb = box(x - rad + 3, y - rad, x + rad - 5, y + rad - 5);
            s77::arc(lay, bb[0].first, bb[0].second, bb[1].first, bb[1].second, 190, 285, s77::Ink{222, 119, 99, 255}, 2 * S);
            bb = box(x - 3, y - 2, x + 2, y + 3);
            s77::ellipse(lay, bb[0].first, bb[0].second, bb[1].first, bb[1].second, s77::Ink{109, 43, 40, 255});
            composite(im, shadow(lay, 3, 6, 3, .60), 0, 0);
            composite(im, texture(lay, seed + std::uint64_t(i), 2.9), 0, 0);
        }
        return {resized(im, w0, h0), p};
    }
    static Asset cone(std::uint64_t seed)
    {
        const int w0 = 170, h0 = 230;
        const Pt p{85, 70};
        Rgba im(w0 * S, h0 * S);
        gold::NumpyRng r(seed);
        const auto uni = [&](double lo, double hi) { return lo + (hi - lo) * r.nextDouble(); };
        for (int j = 7; j >= 0; --j) {
            const double y = 46 + j * 17, half = 47 * std::pow(std::sin(kPi * (j + 1) / 10), .7);
            const int count = half > 35 ? 3 : 2;
            for (double x : linspace(85 - half * .63, 85 + half * .63, count)) {
                x += uni(-3, 3);
                const double w = 25 + uni(-3, 4), h = 29;
                const std::vector<Pt> o = {{x - w, y}, {x - w * .65, y + 12}, {x, y + h}, {x + w * .65, y + 12}, {x + w, y}, {x, y - 8}};
                Rgba lay(im.w, im.h);
                const int cr = 147 + int(r.integers(-15, 16, 1)[0]);
                const int cg = 91 + int(r.integers(-10, 10, 1)[0]);
                const Rgb c{cr, cg, 49};
                s77::polygon(lay, pts(o), ink(tint(c, .72)));
                s77::polygon(lay, pts({o[0], o[1], o[2], {x, y + 1}, o[5]}), ink(tint(c, 1.23)));
                s77::line(lay, pts({o[0], o[5], o[4]}), S, ink(tint(c, 1.43)));
                composite(im, shadow(lay, 2, 4, 2, .5), 0, 0);
                composite(im, texture(lay, std::uint64_t(r.integers(0, 100000, 1)[0]), 2.5), 0, 0);
            }
        }
        return {resized(im, w0, h0), p};
    }
    Rgba typepaper(const QString &text, int i) const
    {
        if (text.trimmed().isEmpty())
            return Rgba(1, 1);
        const QString &f = i == 0 ? F1 : F2;
        int px = (i == 0 ? 174 : 140) * S;
        const double adv = T.length(f, px, text);
        if (adv > 690 * S)
            px = std::max(1, int(px * 690.0 * S / adv));
        const TextBox bb = T.la(f, px, text);
        const int pad = 26 * S, w = bb.right - bb.left + 2 * pad, h = bb.bottom - bb.top + 2 * pad;
        M8 m(w, h);
        T.textLA(m, f, px, text, pad - bb.left, pad - bb.top);
        const Rgba face = opaque(m, i == 0 ? Rgb{246, 229, 193} : Rgb{225, 185, 118});
        Rgba im(w, h);
        composite(im, shadow(face, 5, 9, 6, .57, {10, 12, 10}), 0, 0);
        for (const Pt &d : {Pt{3, 6}, Pt{2, 4}, Pt{1, 2}})
            composite(im, opaque(m, i == 0 ? Rgb{144, 106, 62} : Rgb{113, 76, 37}), int(d.first) * S, int(d.second) * S);
        composite(im, texture(face, SEED + std::uint64_t(i) + 234, 2.8), 0, 0);
        return resized(im, pyRound(w / double(S)), pyRound(h / double(S)));
    }
    void draw(Rgba &im, double t) const override
    {
        const double d = kDesign, e = phase(t, d - .92, d - .04), tail = 1 - e;
        if (t <= 0 || tail <= 1e-8)
            return;
        for (size_t k = 0; k < sprigs().size(); ++k) {
            const Spr &s = sprigs()[k];
            const double g = phase(t, s.delay, s.delay + 1.23), o = phase(t, s.delay, s.delay + .50) * tail;
            const double dx = (1 - g) * (s.x < 960 ? 35 : -35), dy = (1 - g) * (s.y > 540 ? -18 : 18);
            place(im, sprigAssets[k].im, sprigAssets[k].pivot, {s.x + dx, s.y + dy}, s.a + s.opening * (1 - g) - s.opening * .5 * e,
                  (.63 + .37 * g) * (1 - .18 * e), o);
        }
        const double cxy[2][3] = {{541, 719, -23}, {1416, 385, 141}}, hxy[2][3] = {{567, 683, -18}, {1385, 411, 159}};
        for (int i = 0; i < 2; ++i) {
            const double g = phase(t, .46 + i * .1, 1.55 + i * .1);
            place(im, cones[size_t(i)].im, cones[size_t(i)].pivot, {cxy[i][0], cxy[i][1] - 14 * (1 - g)}, cxy[i][2] + 20 * (1 - g), .65 * (.72 + .28 * g), g * tail);
        }
        for (int i = 0; i < 2; ++i) {
            const double g = phase(t, .67 + i * .13, 1.79 + i * .09);
            place(im, holly[size_t(i)].im, holly[size_t(i)].pivot, {hxy[i][0], hxy[i][1]}, hxy[i][2] + 18 * (1 - g), .94 * (.68 + .32 * g), g * tail);
        }
        const double centers[2][2] = {{960, 466}, {960, 645}};
        for (int i = 0; i < 2; ++i) {
            const Rgba &a = text[i];
            const double g = phase(t, .27 + i * .21, 1.54 + i * .2);
            place(im, a, {a.w / 2.0, a.h / 2.0}, {centers[i][0], centers[i][1] + 28 * (1 - g) - 14 * e}, 0, .96 + .04 * g,
                  phase(t, .27 + i * .21, .92 + i * .21) * tail);
        }
    }

private:
    std::vector<Asset> sprigAssets, holly, cones;
    Rgba text[2];
};

// 93C Paschal Vigil: a paper candle, foliage and three lilies; title and line in paper.
class Stage93C : public PaperBase
{
public:
    static constexpr std::uint64_t SEED = 930301;
    Stage93C(const GoldText &g, const DraftActor &a) : PaperBase(g, a)
    {
        text[0] = paperText(T, F1, title, 150, 940, {246, 235, 213}, SEED + 0 + 23);
        text[1] = paperText(T, F2, second, 209, 940, {231, 194, 125}, SEED + 1 + 23);
        parts.push_back({candle(SEED + 5), {485, 643}, 0, 1.0, .03, 0});
        parts.push_back({foliage(SEED + 1), {465, 831}, 0, 1.0, .10, -7});
        parts.push_back({lily(SEED + 2, -17), {405, 435}, -12, .87, .27, -22});
        parts.push_back({lily(SEED + 3, 17), {283, 626}, 9, .62, .44, 18});
        parts.push_back({lily(SEED + 4, 42), {584, 611}, 7, .67, .53, -18});
    }
    static Asset lily(std::uint64_t seed, double tilt = 0, double ratio = 1)
    {
        const Pt p{210, 210};
        Rgba im(420 * S, 420 * S);
        gold::NumpyRng rng(seed);
        const auto uni = [&](double lo, double hi) { return lo + (hi - lo) * rng.nextDouble(); };
        int order = 0;
        for (int i : {0, 2, 4, 1, 3, 5}) {
            const double a = (tilt - 90 + i * 60 + uni(-7, 7)) * kPi / 180;
            const double L = uni(136, 169) * (i % 2 ? 1 : .93), w = uni(43, 54) * ratio, curve = uni(-14, 14);
            petal(im, p, a, L, w, curve, seed + std::uint64_t(order * 31), i % 2 == 0 ? Rgb{237, 232, 210} : Rgb{248, 241, 222});
            ++order;
        }
        for (int i = 0; i < 6; ++i) {
            const double a = (tilt + 15 + i * 60) * kPi / 180;
            const Pt v{std::cos(a), std::sin(a)}, n{-v.second, v.first}, p0 = p + v * 6;
            const double L = uni(39, 59);
            std::vector<Pt> line, line2;
            for (double u : linspace(0, 1, 22))
                line.push_back(p0 + v * (L * u) + n * (7 * std::sin(kPi * u)));
            for (const Pt &x : line)
                line2.push_back(x + Pt{-1, -1});
            s77::line(im, pts(line), 4 * S, s77::Ink{161, 138, 76, 255});
            s77::line(im, pts(line2), S, s77::Ink{233, 216, 150, 255});
            const Pt tip = line.back();
            M8 mask(26 * S, 15 * S);
            s77::ellipse(mask, 3 * S, 3 * S, 23 * S, 11 * S, 255);
            const Rgba an = rotateExpand(maskpaper(mask, {170, 116, 46}, seed + 600 + std::uint64_t(i), 2), -a * 180 / kPi);
            composite(im, an, pyRound(tip.first * S - an.w / 2.0), pyRound(tip.second * S - an.h / 2.0));
        }
        const auto c = pts({{205, 205}, {215, 215}});
        s77::ellipse(im, c[0].first, c[0].second, c[1].first, c[1].second, s77::Ink{194, 181, 106, 255});
        return {resized(im, 420, 420), p};
    }
    static Asset foliage(std::uint64_t seed)
    {
        const Pt p{315, 630};
        Rgba im(660 * S, 710 * S);
        gold::NumpyRng rng(seed);
        const auto uni = [&](double lo, double hi) { return lo + (hi - lo) * rng.nextDouble(); };
        const double ends[3][3] = {{255, 234, -40}, {434, 410, 42}, {133, 425, -55}};
        static const Rgb cols[3] = {{61, 106, 74}, {83, 123, 83}, {111, 137, 86}};
        for (int j = 0; j < 3; ++j) {
            const Pt end{ends[j][0], ends[j][1]}, base = p, delta = end - base;
            const double curve = ends[j][2], nl = norm(delta);
            const Pt nn{-delta.second / nl, delta.first / nl};
            const auto stem = [&](double u) { return base + delta * u + nn * (curve * std::sin(kPi * u)); };
            std::vector<Pt> line, line2;
            for (double u : linspace(0, 1, 90))
                line.push_back(stem(u)), line2.push_back(stem(u) + Pt{-2, -1});
            Rgba layer(im.w, im.h);
            s77::line(layer, pts(line), 9 * S, s77::Ink{69, 101, 70, 255});
            s77::line(layer, pts(line2), 2 * S, s77::Ink{144, 158, 104, 255});
            composite(im, shadow(layer, 4, 6, 4, .55), 0, 0);
            composite(im, texture(layer, seed + std::uint64_t(j), 2), 0, 0);
            const double us[7] = {.10, .24, .38, .52, .65, .78, .87};
            for (int i = 0; i < 7; ++i) {
                const double u = us[i];
                const Pt b = stem(u), dl = stem(u + .015) - stem(u - .015);
                const double ang = std::atan2(dl.second, dl.first);
                const int side = (i + j) % 2 ? -1 : 1;
                const double a = ang + side * uni(.66, 1.22), L = uni(130, 210) * (1 - .32 * u);
                const Pt tip = b + Pt{std::cos(a), std::sin(a)} * L;
                const double w = uni(27, 44), bend = side * uni(8, 28);
                drawLeaf(im, b, tip, w, bend, cols[(i + j) % 3], seed + std::uint64_t(j * 100 + i));
            }
        }
        return {resized(im, 660, 710), p};
    }
    static Asset candle(std::uint64_t seed)
    {
        const Pt p{75, 468};
        Rgba im(150 * S, 510 * S);
        M8 m(im.w, im.h);
        s77::polygon(m, pts({{52, 111}, {98, 111}, {105, 465}, {47, 465}}), 255);
        composite(im, maskpaper(m, {217, 186, 121}, seed, 5), 0, 0);
        s77::polygon(im, pts({{53, 119}, {63, 112}, {61, 462}, {49, 458}}), s77::Ink{244, 221, 167, 255});
        s77::polygon(im, pts({{88, 116}, {98, 122}, {104, 459}, {92, 464}}), s77::Ink{174, 130, 67, 255});
        const auto e = pts({{48, 102}, {103, 120}});
        s77::ellipse(im, e[0].first, e[0].second, e[1].first, e[1].second, s77::Ink{247, 226, 179, 255});
        s77::line(im, pts({{75, 109}, {76, 87}}), 5 * S, s77::Ink{76, 53, 35, 255});
        drawLeaf(im, {76, 91}, {87, 14}, 25, -11, {218, 137, 53}, seed + 99);
        drawLeaf(im, {76, 87}, {80, 43}, 13, 4, {250, 220, 127}, seed + 100);
        return {resized(texture(im, seed + 511, 1.7), 150, 510), p};
    }
    void draw(Rgba &im, double t) const override
    {
        const double d = kDesign, e = phase(t, d - .92, d - .04), tail = 1 - e;
        if (t <= 0 || tail <= 1e-8)
            return;
        for (const Part &P : parts) {
            const double g = phase(t, P.delay, P.delay + 1.35), o = phase(t, P.delay, P.delay + .62) * tail;
            place(im, P.a.im, P.a.pivot, {P.xy.first, P.xy.second + 28 * (1 - g) - 14 * e}, P.angle + P.opening * (1 - g) - P.opening * .28 * e,
                  P.scale * (.86 + .14 * g) * (1 - .06 * e), o);
        }
        const double centers[2][2] = {{1170, 447}, {1170, 626}};
        for (int i = 0; i < 2; ++i) {
            const Rgba &a = text[i];
            const double start = .33 + i * .26, g = phase(t, start, start + 1.17);
            place(im, a, {a.w / 2.0, a.h / 2.0}, {centers[i][0], centers[i][1] + 26 * (1 - g) - 13 * e}, 0, .985 + .015 * g,
                  phase(t, start, start + .74) * tail);
        }
    }

private:
    struct Part { Asset a; Pt xy; double angle, scale, delay, opening; };
    std::vector<Part> parts;
    Rgba text[2];
};

// 94C Lily Annunciation: paper stems, six articulated petals that unfold by affine foreshortening,
// a stamen centre; title and line in paper.
class Stage94C : public PaperBase
{
public:
    static constexpr std::uint64_t SEED = 940301;
    Stage94C(const GoldText &g, const DraftActor &a) : PaperBase(g, a)
    {
        text[0] = paperText(T, F1, title, 143, 970, {246, 237, 217}, SEED + 0 + 23);
        text[1] = paperText(T, F2, second, 184, 970, {230, 199, 139}, SEED + 1 + 23);
        stem = stems();
        gold::NumpyRng rng(SEED);
        const auto uni = [&](double lo, double hi) { return lo + (hi - lo) * rng.nextDouble(); };
        for (int i : {0, 2, 4, 1, 3, 5}) {
            const double ang = (-102 + i * 60) * kPi / 180;
            const Pt p{230, 230};
            Rgba im(920, 920);
            const double w = 45 + uni(-5, 5), curve = uni(-20, 20);
            petal(im, p, ang, i % 2 ? 174 : 160, w, curve, SEED + std::uint64_t(i * 31), i % 2 ? Rgb{248, 242, 219} : Rgb{231, 229, 204});
            petals.push_back({{resized(im, 460, 460), p}, ang});
        }
        const Pt p{90, 90};
        Rgba im(360, 360);
        for (int i = 0; i < 6; ++i) {
            const double a = (-80 + i * 60) * kPi / 180;
            const Pt v{std::cos(a), std::sin(a)}, n{-v.second, v.first}, p0 = p + v * 5;
            std::vector<Pt> line;
            for (double u : linspace(0, 1, 30))
                line.push_back(p0 + v * (60 * u) + n * (7 * std::sin(kPi * u)));
            s77::line(im, pts(line), 4 * S, s77::Ink{176, 155, 88, 255});
            const Pt tip = line.back();
            auto e = pts({tip - Pt{7, 7}, tip + Pt{7, 7}});
            s77::ellipse(im, e[0].first, e[0].second, e[1].first, e[1].second, s77::Ink{187, 121, 48, 255});
            e = pts({tip - Pt{4, 4}, tip + Pt{2, 2}});
            s77::ellipse(im, e[0].first, e[0].second, e[1].first, e[1].second, s77::Ink{230, 170, 76, 255});
        }
        center = {resized(im, 180, 180), p};
    }
    static Asset stems()
    {
        const Pt p{245, 552};
        Rgba im(1040, 1240);
        std::vector<Pt> line, line2;
        for (double u : linspace(0, 1, 100)) {
            const Pt q{245 - 32 * u + 38 * std::sin(u * kPi), 552 - 415 * u};
            line.push_back(q), line2.push_back(q + Pt{-2, 0});
        }
        s77::line(im, pts(line), 10 * S, s77::Ink{87, 119, 81, 255});
        s77::line(im, pts(line2), 2 * S, s77::Ink{159, 171, 109, 255});
        const double L[5][6] = {{248, 505, 75, 338, 42, 35}, {256, 466, 429, 315, 38, -34}, {252, 386, 91, 244, 34, 24}, {244, 310, 384, 172, 29, -23}, {228, 239, 133, 122, 24, 21}};
        for (int i = 0; i < 5; ++i)
            drawLeaf(im, {L[i][0], L[i][1]}, {L[i][2], L[i][3]}, L[i][4], L[i][5], {81 + 7 * i, 121 + 4 * i, 84 + 2 * i}, SEED + 33 + std::uint64_t(i));
        return {resized(im, 520, 620), p};
    }
    // place_pet: foreshortening along the petal's own radial axis, separate from its rotation
    static void placePet(Rgba &im, const Asset &a, Pt xy, double ang, double g, double scale, double op)
    {
        const double f = .15 + .85 * g, ca = std::cos(ang), sa = std::sin(ang);
        const double sx = f, sy = .52 + .48 * g;
        // R diag(sx, sy) Rᵀ
        double M[4] = {ca * ca * sx + sa * sa * sy, ca * sa * sx - sa * ca * sy, sa * ca * sx - ca * sa * sy, sa * sa * sx + ca * ca * sy};
        const double rot = (1 - g) * 36 * kPi / 180, qc = std::cos(rot), qs = std::sin(rot);
        const double Q[4] = {qc * M[0] - qs * M[2], qc * M[1] - qs * M[3], qs * M[0] + qc * M[2], qs * M[1] + qc * M[3]};
        for (int i = 0; i < 4; ++i)
            M[i] = scale * Q[i];
        const double det = M[0] * M[3] - M[1] * M[2];
        const double inv[4] = {M[3] / det, -M[1] / det, -M[2] / det, M[0] / det};
        const double w = a.im.w, h = a.im.h;
        double lx = 1e18, ly = 1e18, hx = -1e18, hy = -1e18;
        for (const Pt &c : {Pt{0, 0}, Pt{w, 0}, Pt{w, h}, Pt{0, h}}) {
            const Pt d = c - a.pivot;
            const double X = xy.first + M[0] * d.first + M[1] * d.second, Y = xy.second + M[2] * d.first + M[3] * d.second;
            lx = std::min(lx, X), ly = std::min(ly, Y), hx = std::max(hx, X), hy = std::max(hy, Y);
        }
        const int l0 = int(std::floor(lx - 2)), t0 = int(std::floor(ly - 2)), r0 = int(std::ceil(hx + 2)), b0 = int(std::ceil(hy + 2));
        const Pt o{l0 - xy.first, t0 - xy.second};
        const double off0 = a.pivot.first + inv[0] * o.first + inv[1] * o.second, off1 = a.pivot.second + inv[2] * o.first + inv[3] * o.second;
        const double c[6] = {inv[0], inv[1], off0, inv[2], inv[3], off1};
        composite(im, alpha(affineRgba(a.im, r0 - l0, b0 - t0, c), op), l0, t0);
    }
    void draw(Rgba &im, double t) const override
    {
        const double d = kDesign, e = phase(t, d - 1, d - .04), tail = 1 - e;
        if (t <= 0 || tail <= 1e-8)
            return;
        const double g0 = phase(t, .05, 1.32);
        place(im, stem.im, stem.pivot, {1422, 870}, -7 * (1 - g0) + 5 * e, 1.1, tail * phase(t, .02, .67));
        const Pt xy{1393, 417};
        for (size_t i = 0; i < petals.size(); ++i) {
            const double z = phase(t, .2 + i * .13, 1.24 + i * .13) * (1 - .83 * e);
            placePet(im, petals[i].a, xy, petals[i].ang, z, 1.55, tail * phase(t, .15 + i * .13, .54 + i * .13));
        }
        place(im, center.im, center.pivot, xy, 0, 1.55, tail * phase(t, 1.05, 1.86));
        const double centers[2][2] = {{650, 462}, {650, 625}};
        for (int i = 0; i < 2; ++i) {
            const Rgba &a = text[i];
            const double g = phase(t, .36 + i * .21, 1.92 + i * .19), op = tail * phase(t, .55 + i * .22, 1.7 + i * .22);
            place(im, a, {a.w / 2.0, a.h / 2.0}, {centers[i][0], centers[i][1] + 9 * (1 - g) - 7 * e}, 0, 1, op);
        }
    }

private:
    struct Petal { Asset a; double ang; };
    Asset stem, center;
    std::vector<Petal> petals;
    Rgba text[2];
};

} // namespace drift::scene::draft::s91::paper
