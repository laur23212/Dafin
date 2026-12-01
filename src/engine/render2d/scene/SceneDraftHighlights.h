// SceneDraftHighlights.h — the Stage 70 v2, 71 and 72 smart highlights (draft1x): one shared
// layout core and one marker per style, as tools/scene-ref/drafts/70/render.py (the Stage 70
// renderer, also the base_renderer.py of the other two), drafts/71/render_new.py and
// drafts/72/render_new.py draw them. The whole text is highlighted, one decoration per wrapped line.
#pragma once

#include "SceneDraftBase.h"
#include "SceneDraftOps.h"

#include <QString>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace drift::scene::draft {

inline constexpr double kHlPi = 3.14159265358979323846;

// ---- Pillow's resampling (Resample.c) on 8-bit planes ----------------------------------------------
namespace resample {
enum class Filter { Bicubic, Lanczos };
inline double filter(Filter f, double x)
{
    if (f == Filter::Bicubic) { // a = −0.5
        const double a = -0.5;
        x = std::fabs(x);
        if (x < 1.0)
            return ((a + 2.0) * x - (a + 3.0)) * x * x + 1;
        if (x < 2.0)
            return (((x - 5) * x + 8) * x - 4) * a;
        return 0.0;
    }
    const auto sinc = [](double v) {
        if (v == 0.0)
            return 1.0;
        v *= kHlPi;
        return std::sin(v) / v;
    };
    return (x > -3.0 && x < 3.0) ? sinc(x) * sinc(x / 3.0) : 0.0;
}
struct Coeffs
{
    std::vector<int> bounds; // xmin, n per output pixel
    std::vector<int> k;      // fixed-point weights, ksize per output pixel
    int ksize = 0;
};
// precompute_coeffs + normalize_coeffs_8bpc (22-bit fixed point)
inline Coeffs coeffs(int inSize, int outSize, Filter f)
{
    const double support0 = f == Filter::Bicubic ? 2.0 : 3.0;
    const double scale = double(inSize) / outSize;
    const double filterscale = std::max(scale, 1.0), support = support0 * filterscale;
    Coeffs c;
    c.ksize = int(std::ceil(support)) * 2 + 1;
    c.bounds.resize(size_t(outSize) * 2);
    c.k.assign(size_t(outSize) * size_t(c.ksize), 0);
    std::vector<double> kk(size_t(c.ksize));
    for (int xx = 0; xx < outSize; ++xx) {
        const double center = (xx + 0.5) * scale, ss = 1.0 / filterscale;
        int xmin = int(center - support + 0.5);
        if (xmin < 0)
            xmin = 0;
        int xmax = int(center + support + 0.5);
        if (xmax > inSize)
            xmax = inSize;
        xmax -= xmin;
        double ww = 0.0;
        for (int x = 0; x < xmax; ++x) {
            const double w = filter(f, (x + xmin - center + 0.5) * ss);
            kk[size_t(x)] = w;
            ww += w;
        }
        for (int x = 0; x < xmax; ++x) {
            const double w = ww != 0.0 ? kk[size_t(x)] / ww : kk[size_t(x)];
            c.k[size_t(xx) * size_t(c.ksize) + size_t(x)] = w < 0 ? int(-0.5 + w * (1 << 22)) : int(0.5 + w * (1 << 22));
        }
        c.bounds[size_t(xx) * 2] = xmin, c.bounds[size_t(xx) * 2 + 1] = xmax;
    }
    return c;
}
inline std::uint8_t clip8(int v)
{
    if (v >= (1 << 22 << 8))
        return 255;
    if (v <= 0)
        return 0;
    return std::uint8_t(v >> 22);
}
// Image.resize((w, h), filter) of `ch` interleaved 8-bit channels: the horizontal pass, then the
// vertical one (each only when the size changes along it).
inline std::vector<std::uint8_t> resize(const std::vector<std::uint8_t> &src, int w, int h, int ch, int ow, int oh, Filter f)
{
    std::vector<std::uint8_t> cur = src;
    int cw = w;
    if (ow != w) {
        const Coeffs c = coeffs(w, ow, f);
        std::vector<std::uint8_t> out(size_t(ow) * size_t(h) * size_t(ch));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < ow; ++x) {
                const int xmin = c.bounds[size_t(x) * 2], n = c.bounds[size_t(x) * 2 + 1];
                const int *k = &c.k[size_t(x) * size_t(c.ksize)];
                for (int q = 0; q < ch; ++q) {
                    int ss = 1 << 21;
                    for (int i = 0; i < n; ++i)
                        ss += int(cur[(size_t(y) * size_t(w) + size_t(xmin + i)) * size_t(ch) + size_t(q)]) * k[i];
                    out[(size_t(y) * size_t(ow) + size_t(x)) * size_t(ch) + size_t(q)] = clip8(ss);
                }
            }
        cur.swap(out);
        cw = ow;
    }
    if (oh != h) {
        const Coeffs c = coeffs(h, oh, f);
        std::vector<std::uint8_t> out(size_t(cw) * size_t(oh) * size_t(ch));
        for (int y = 0; y < oh; ++y) {
            const int ymin = c.bounds[size_t(y) * 2], n = c.bounds[size_t(y) * 2 + 1];
            const int *k = &c.k[size_t(y) * size_t(c.ksize)];
            for (int x = 0; x < cw; ++x)
                for (int q = 0; q < ch; ++q) {
                    int ss = 1 << 21;
                    for (int i = 0; i < n; ++i)
                        ss += int(cur[(size_t(ymin + i) * size_t(cw) + size_t(x)) * size_t(ch) + size_t(q)]) * k[i];
                    out[(size_t(y) * size_t(cw) + size_t(x)) * size_t(ch) + size_t(q)] = clip8(ss);
                }
        }
        cur.swap(out);
    }
    return cur;
}
inline gold::M8 resize(const gold::M8 &m, int ow, int oh, Filter f)
{
    gold::M8 out(ow, oh);
    out.p = resize(m.p, m.w, m.h, 1, ow, oh, f);
    return out;
}
// An RGBA image resized as Pillow does it: premultiplied (RGBa) and back.
inline Rgba resize(const Rgba &im, int ow, int oh, Filter f)
{
    std::vector<std::uint8_t> pm = im.p;
    for (size_t i = 0; i < pm.size(); i += 4) {
        const int a = pm[i + 3];
        if (a == 255)
            continue;
        for (int k = 0; k < 3; ++k) {
            const int tmp = pm[i + size_t(k)] * a + 128;
            pm[i + size_t(k)] = std::uint8_t(((tmp >> 8) + tmp) >> 8);
        }
    }
    Rgba out(ow, oh);
    out.p = resize(pm, im.w, im.h, 4, ow, oh, f);
    for (size_t i = 0; i < out.p.size(); i += 4) {
        const int a = out.p[i + 3];
        if (a == 255 || a == 0)
            continue;
        for (int k = 0; k < 3; ++k)
            out.p[i + size_t(k)] = std::uint8_t(std::min(255, 255 * out.p[i + size_t(k)] / a));
    }
    return out;
}
} // namespace resample

namespace hl {

// numpy helpers on double rows/columns
inline std::vector<double> linspace01(int n)
{
    std::vector<double> v(size_t(std::max(0, n)));
    if (n == 1)
        v[0] = 0.0;
    else if (n > 1) {
        const double step = 1.0 / (n - 1);
        for (int i = 0; i < n; ++i)
            v[size_t(i)] = i * step;
        v.back() = 1.0;
    }
    return v;
}
// np.interp(x, linspace(0, 1, len(fp)), fp)
inline double interp(double x, const std::vector<double> &fp)
{
    const int n = int(fp.size());
    if (x <= 0.0)
        return fp.front();
    if (x >= 1.0)
        return fp.back();
    const std::vector<double> xp = linspace01(n);
    int j = int(std::upper_bound(xp.begin(), xp.end(), x) - xp.begin()) - 1;
    j = std::clamp(j, 0, n - 2);
    const double slope = (fp[size_t(j + 1)] - fp[size_t(j)]) / (xp[size_t(j + 1)] - xp[size_t(j)]);
    return slope * (x - xp[size_t(j)]) + fp[size_t(j)];
}
inline double clip01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
inline float smoothf(float x)
{
    x = x < 0.f ? 0.f : (x > 1.f ? 1.f : x);
    return x * x * (3.f - 2.f * x);
}
inline std::uint8_t u8(double v) // np.uint8() of a value in range: truncation
{
    return std::uint8_t(v <= 0 ? 0 : (v >= 255 ? 255 : int(v)));
}

// layer(mask, colour): the mask as the alpha of a flat colour
inline Rgba layer(const gold::M8 &m, Rgb c)
{
    Rgba out(m.w, m.h);
    for (size_t i = 0; i < m.p.size(); ++i) {
        std::uint8_t *q = &out.p[i * 4];
        q[0] = std::uint8_t(c.r), q[1] = std::uint8_t(c.g), q[2] = std::uint8_t(c.b), q[3] = m.p[i];
    }
    return out;
}

// reveal(m, p, slant): a slanted wipe from the left, rint(m · clip(front − x + .5, 0, 1))
inline gold::M8 reveal(const gold::M8 &m, double p, double slant)
{
    if (p <= 0)
        return gold::M8(m.w, m.h);
    if (p >= 1)
        return m;
    gold::M8 out(m.w, m.h);
    for (int y = 0; y < m.h; ++y) {
        const double front = p * (m.w + std::fabs(slant)) - std::fabs(slant) / 2 + slant * (double(y) / std::max(1, m.h - 1) - .5);
        for (int x = 0; x < m.w; ++x)
            out.at(x, y) = std::uint8_t(std::nearbyint(m.at(x, y) * clip01(front - x + .5)));
    }
    return out;
}

// d.rectangle((x0, y0, x1, y1), fill=v) on a mask, both corners included
inline void rectangle(gold::M8 &m, int x0, int y0, int x1, int y1, int v)
{
    for (int y = std::max(0, y0); y <= std::min(m.h - 1, y1); ++y)
        for (int x = std::max(0, x0); x <= std::min(m.w - 1, x1); ++x)
            m.at(x, y) = std::uint8_t(v);
}
// d.rounded_rectangle((x0, y0, x1, y1), radius, fill=v) on a mask (the rect() approximation)
inline void roundedRectangle(gold::M8 &m, int x0, int y0, int x1, int y1, double radius, int v)
{
    if (x1 < x0 || y1 < y0)
        return;
    const Rgba r = rect(x1 - x0 + 1, y1 - y0 + 1, {255, 255, 255}, radius);
    for (int y = 0; y < r.h; ++y)
        for (int x = 0; x < r.w; ++x)
            if (r.px(x, y)[3] && x0 + x >= 0 && y0 + y >= 0 && x0 + x < m.w && y0 + y < m.h)
                m.at(x0 + x, y0 + y) = std::uint8_t(v);
}
// d.polygon([(round(x·S), round(y·S)), …], fill=v) on a mask (Pillow's polygon_generic)
inline void polygon(gold::M8 &m, const std::vector<std::pair<double, double>> &pts, double S, int v)
{
    std::vector<std::array<int, 2>> q;
    for (const auto &p : pts)
        q.push_back({pyRound(p.first * S), pyRound(p.second * S)});
    pil::polygon(reinterpret_cast<const int(*)[2]>(q.data()), int(q.size()), m.h, [&](int x, int y) {
        if (x >= 0 && y >= 0 && x < m.w && y < m.h)
            m.at(x, y) = std::uint8_t(v);
    });
}

struct Style
{
    Rgb color;
    int opacity, px, py;
};
inline Style styleOf(const QString &s)
{
    static const QHash<QString, Style> t{
        {QStringLiteral("natural"), {{240, 220, 80}, 231, 17, 13}},
        {QStringLiteral("editorial"), {{180, 220, 206}, 255, 16, 14}},
        {QStringLiteral("brush"), {{239, 177, 160}, 255, 20, 15}},
        {QStringLiteral("kinetic"), {{36, 39, 36}, 255, 15, 14}},
        {QStringLiteral("underline"), {{212, 124, 72}, 255, 2, 11}},
        {QStringLiteral("double"), {{234, 214, 78}, 190, 16, 12}},
        {QStringLiteral("chisel"), {{246, 207, 106}, 255, 26, 16}},
        {QStringLiteral("rise"), {{183, 213, 194}, 255, 19, 15}},
        {QStringLiteral("frame"), {{57, 109, 126}, 255, 25, 20}},
        {QStringLiteral("swell"), {{198, 183, 229}, 255, 27, 18}},
        {QStringLiteral("hatch"), {{232, 166, 139}, 255, 20, 17}},
        {QStringLiteral("rails"), {{38, 76, 86}, 255, 24, 20}},
        {QStringLiteral("dry_ink"), {{202, 157, 110}, 245, 28, 23}},
        {QStringLiteral("watercolor"), {{130, 180, 174}, 220, 32, 24}},
        {QStringLiteral("ribbon"), {{50, 91, 108}, 255, 37, 22}},
        {QStringLiteral("pastel"), {{224, 156, 177}, 235, 27, 23}},
        {QStringLiteral("ink_bleed"), {{164, 155, 211}, 235, 28, 23}},
        {QStringLiteral("highlighter_pen"), {{232, 222, 73}, 218, 26, 20}},
    };
    return t.value(s);
}

// noise(rng, w, h, cols, rows): a rows × cols grid of uint8(random·255), resized BICUBIC, as float32/255
inline std::vector<float> noise(gold::NumpyRng &rng, int w, int h, int cols, int rows)
{
    gold::M8 g(cols, rows);
    for (auto &v : g.p)
        v = std::uint8_t(int(rng.nextDouble() * 255));
    const gold::M8 r = resample::resize(g, w, h, resample::Filter::Bicubic);
    std::vector<float> out(r.p.size());
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = float(r.p[i]) / 255.f;
    return out;
}

} // namespace hl

// The highlight title: wrap, measure and draw the text once; each frame draws the markers per line
// box behind it.
class Highlight : public DraftEffect
{
public:
    Highlight(const GoldText &g, const QString &text, const QString &style, int size) : style_(style)
    {
        const hl::Style st = hl::styleOf(style);
        color_ = st.color, opacity_ = st.opacity, px_ = st.px, py_ = st.py;
        const QString R = QStringLiteral("main");
        // wrap(text, font, 1640): at the last whitespace that still fits, per paragraph
        struct Line
        {
            int off;
            QString s;
        };
        std::vector<Line> lines;
        int offset = 0;
        for (const QString &para : text.split(QLatin1Char('\n'))) {
            QString s = para;
            int start = offset;
            offset += para.size() + 1;
            while (g.length(R, size, s) > 1640) {
                int cut = -1;
                for (int i = 1; i < s.size(); ++i)
                    if (s[i].isSpace() && !s[i - 1].isSpace() && g.length(R, size, s.left(i)) <= 1640)
                        cut = i;
                if (cut < 0)
                    return; // an unbreakable word is too wide
                lines.push_back({start, s.left(cut)});
                int n = cut;
                while (n < s.size() && s[n].isSpace())
                    ++n;
                s = s.mid(n);
                start += n;
            }
            lines.push_back({start, s});
        }
        if (lines.size() > 4)
            return;
        const int lh = pyRound(size * 1.48);
        std::vector<TextBox> bbs;
        int top = 1 << 30, bot = -(1 << 30);
        for (size_t i = 0; i < lines.size(); ++i) {
            bbs.push_back(g.bbox(R, size, lines[i].s.isEmpty() ? QStringLiteral("Ag") : lines[i].s));
            top = std::min(top, int(i) * lh + bbs.back().top), bot = std::max(bot, int(i) * lh + bbs.back().bottom);
        }
        const int base = pyRound(FH / 2.0 - (top + bot) / 2.0);
        y0_ = std::max(0, base + top - 110);
        const int roiH = std::min(FH, base + bot + 110) - y0_;
        tm_ = gold::M8(FW, roiH);
        for (size_t i = 0; i < lines.size(); ++i) {
            const QString &line = lines[i].s;
            if (line.isEmpty())
                continue;
            const double len = g.length(R, size, line);
            const int x = pyRound((FW - len) / 2), y = base + int(i) * lh - y0_;
            g.draw(tm_, R, size, line, x, y);
            if (line.trimmed().isEmpty())
                continue;
            const TextBox sb = g.bbox(R, size, line);
            const double left = x, right = x + len;
            Box b;
            b.l = pyRound(left + std::min(0, sb.left) - px_);
            b.r = pyRound(std::max(right, left + sb.right) + px_);
            b.t = y + bbs[i].top - py_, b.b = y + bbs[i].bottom + py_;
            if (!(0 <= b.l && b.l < b.r && b.r <= FW && 0 <= b.t && b.t < b.b && b.b <= roiH))
                return;
            boxes_.push_back(b);
        }
        if (boxes_.empty())
            return;
        const int n = int(boxes_.size());
        for (int k = 0; k < n; ++k)
            prepare(k);
        ok_ = true;
    }

    void draw(Rgba &f, double t) const override
    {
        if (!ok_)
            return;
        // the encode loop repeats the first hold frame (n = 85) through the hold
        int n = pyRound(t * 25);
        if (3.4 <= n / 25.0 && n / 25.0 <= 6.0 - .72)
            n = 85;
        t = n / 25.0;
        const double fade = ease(t, 0, .32) * (1 - ease(t, 6.0 - .72, 6.0 - .2));
        if (fade <= 0)
            return;
        Rgba out(FW, tm_.h);
        gold::M8 cover(FW, tm_.h);
        marker(t, out, cover);
        // the ink: plain, or inverted where an opaque marker covers it (kinetic, rails, ribbon)
        Rgba ink(FW, tm_.h);
        const bool invert = style_ == QLatin1String("kinetic") || style_ == QLatin1String("rails") || style_ == QLatin1String("ribbon");
        const int INK[3] = {36, 36, 36}, ACT[3] = {255, 255, 255};
        for (size_t i = 0; i < tm_.p.size(); ++i) {
            std::uint8_t *q = &ink.p[i * 4];
            for (int k = 0; k < 3; ++k)
                q[k] = invert ? blend8(ACT[k], INK[k], cover.p[i]) : std::uint8_t(INK[k]);
            q[3] = tm_.p[i];
        }
        composite(out, ink, 0, 0);
        if (fade < 1) {
            std::uint8_t lut[256];
            for (int i = 0; i < 256; ++i)
                lut[i] = std::uint8_t(pyRound(i * fade));
            for (size_t i = 3; i < out.p.size(); i += 4)
                out.p[i] = lut[out.p[i]];
        }
        for (int y = 0; y < out.h && y0_ + y < f.h; ++y)
            std::copy_n(out.px(0, y), size_t(FW) * 4, f.px(0, y0_ + y));
    }

private:
    struct Box
    {
        int l = 0, t = 0, r = 0, b = 0;
    };

    bool is(const char *s) const { return style_ == QLatin1String(s); }
    double startOf(int k, double stage70) const
    {
        if (stage70 > 0) // Stage 70: .48 s a line
            return .65 + k * stage70;
        return .64 + k * std::min(.36, 1.0 / std::max(1, int(boxes_.size()) - 1));
    }
    bool stage70() const
    {
        return is("natural") || is("editorial") || is("brush") || is("kinetic") || is("underline") || is("double");
    }
    bool stage71() const { return is("chisel") || is("rise") || is("frame") || is("swell") || is("hatch") || is("rails"); }

    // the per-line textures, fixed for the clip (Stage 70 templates, Stage 71 hatch, Stage 72 plates)
    void prepare(int k)
    {
        const Box &q = boxes_[size_t(k)];
        const int w = q.r - q.l, h = q.b - q.t;
        std::vector<gold::M8> plates;
        std::vector<float> field;
        if (stage70()) {
            if (is("kinetic") || is("underline")) {
                plates_.push_back(plates), fields_.push_back(field);
                return;
            }
            gold::NumpyRng rng(std::uint64_t(7032 + k));
            const std::vector<double> X = hl::linspace01(w), Y = hl::linspace01(h);
            if (is("editorial")) {
                plates.push_back(gold::M8(w, h, std::uint8_t(opacity_)));
            } else if (is("brush")) {
                const std::vector<double> nz = rng.uniform(-1, 1, 42), sv = rng.uniform(0, 1, 64);
                std::vector<double> noise(static_cast<size_t>(h)), strands(static_cast<size_t>(h));
                for (int y = 0; y < h; ++y)
                    noise[size_t(y)] = hl::interp(Y[size_t(y)], nz), strands[size_t(y)] = hl::interp(Y[size_t(y)], sv);
                gold::M8 m(w, h);
                for (int y = 0; y < h; ++y) {
                    const double rolled = noise[size_t(((y - 5) % h + h) % h)];
                    for (int x = 0; x < w; ++x) {
                        const double xx = X[size_t(x)], yy = Y[size_t(y)];
                        const double center = .5 + .025 * std::sin(2 * kHlPi * xx + .8), half = .44 - .035 * std::cos(2 * kHlPi * xx);
                        const bool body = std::fabs(yy - center) <= half && xx >= .005 + .045 * std::fabs(noise[size_t(y)])
                                          && xx <= .994 - .045 * std::fabs(rolled);
                        const double s = strands[size_t(y)];
                        const double edge = hl::clip01((std::fabs(yy - center) - .23) / .22);
                        const double ends = 1 - hl::clip01((xx - .01) / .14) * hl::clip01((.99 - xx) / .14);
                        const double strength = 1 - .52 * edge * (s > .55) - .35 * ends * (s > .48) - .09 * s;
                        m.at(x, y) = hl::u8(std::clamp(body * strength * opacity_, 0.0, 255.0));
                    }
                }
                plates.push_back(gaussianBlur(m, .55f));
            } else { // natural, double: organic()
                const auto organic = [&](bool second) {
                    const std::vector<double> wv = rng.uniform(-.011, .011, 25), fv = rng.uniform(.93, 1, 38);
                    gold::M8 m(w, h);
                    for (int y = 0; y < h; ++y) {
                        const double yy = Y[size_t(y)], fib = hl::interp(yy, fv);
                        for (int x = 0; x < w; ++x) {
                            const double xx = X[size_t(x)];
                            const double center = (is("natural") ? .49 : (second ? .64 : .37)) - .035 * xx + .02 * std::sin(2 * kHlPi * xx + .4 + k);
                            double half = (is("natural") ? .43 : .25) + .023 * std::sin(2 * kHlPi * xx + 1.8 + int(second));
                            half *= .72 + .28 * hl::clip01(std::min(xx, 1 - xx) / .035);
                            const double wav = hl::interp(xx, wv);
                            const bool in = std::fabs(yy - center - wav) <= half && xx >= .007 + .012 * (yy - .5) && xx <= .993 + .008 * (yy - .5);
                            m.at(x, y) = hl::u8(in * fib * opacity_ * (second ? .78 : 1.0));
                        }
                    }
                    return gaussianBlur(m, .65f);
                };
                plates.push_back(organic(false));
                if (is("double"))
                    plates.push_back(organic(true));
            }
        } else if (stage71()) {
            if (is("hatch")) {
                gold::NumpyRng rng(std::uint64_t(7100 + k));
                gold::M8 m(w, h);
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x) {
                        const bool stripe = std::fmod(x + 0.8 * y, 9.0) < 2;
                        double a = (stripe ? 220 : 146) + rng.nextDouble() * 12;
                        const double edge = std::min(std::min(x, w - 1 - x), std::min(y, h - 1 - y));
                        a *= hl::clip01(edge / 2);
                        m.at(x, y) = hl::u8(a * opacity_ / 255);
                    }
                plates.push_back(gaussianBlur(m, .35f));
            }
        } else if (!is("ribbon")) { // Stage 72
            gold::NumpyRng rng(std::uint64_t(7200 + k));
            const std::vector<float> n = hl::noise(rng, w, h, 28, 12);
            std::vector<float> fine(size_t(w) * size_t(h));
            for (float &v : fine)
                v = rng.nextFloat();
            const std::vector<float> coarse = hl::noise(rng, w, h, 9, 5);
            const std::vector<float> strand = is("dry_ink") ? hl::noise(rng, w, h, 13, 65) : std::vector<float>();
            // np.linspace(0, 1, c, dtype=float32): computed in float64, then cast
            const auto lin = [](int i, int c) { return c > 1 ? float(double(i) * (1.0 / double(c - 1))) : 0.f; };
            const float H = float(h), Wf = float(w), PI2 = float(2 * kHlPi);
            gold::M8 m(w, h);
            if (is("ink_bleed"))
                field.resize(size_t(w) * size_t(h));
            for (int yi = 0; yi < h; ++yi)
                for (int xi = 0; xi < w; ++xi) {
                    const size_t i = size_t(yi) * size_t(w) + size_t(xi);
                    const float x = xi == w - 1 ? 1.f : lin(xi, w), y = yi == h - 1 ? 1.f : lin(yi, h);
                    const float center = .5f + .018f * std::sin(PI2 * x + 1.4f);
                    float d = std::fabs(y - center);
                    const float end = std::min(x, 1 - x), nn = n[i], co = coarse[i];
                    float a = 0;
                    if (is("dry_ink")) {
                        const float sd = strand[i];
                        const float half = .45f + .023f * std::sin(13 * x) + .035f * (nn - .5f);
                        const float body = hl::smoothf((half - d) * H / 2), tip = hl::smoothf((end - .008f - .025f * (sd > .65f)) * Wf / 3);
                        const float edge = hl::smoothf((d - .24f) / .20f);
                        const float dry = std::clamp(1 - .75f * edge * (sd > .54f) - .38f * (end < .11f) * (sd > .58f) - .15f * sd, 0.f, 1.f);
                        a = body * tip * dry;
                    } else if (is("watercolor")) {
                        const float half = .425f + .045f * (nn - .5f) + .015f * std::sin(17 * x);
                        const float edge = hl::smoothf((half - d) * H / 7) * hl::smoothf((end - .012f - .009f * (nn - .5f)) * Wf / 12);
                        const float rr = (half - d) / .037f, rim = std::exp(-(rr * rr));
                        a = edge * std::clamp(.43f + .34f * co + .15f * nn + .16f * rim, 0.f, 1.f);
                    } else if (is("pastel")) {
                        const float edge = hl::smoothf((.435f + .035f * (nn - .5f) - d) * H / 5) * hl::smoothf((end - .014f - .01f * (nn - .5f)) * Wf / 8);
                        const float fv = fine[i], grain = fv > .22f ? .84f + .16f * fv : .27f + .25f * fv;
                        a = edge * grain * (.75f + .25f * co);
                    } else if (is("ink_bleed")) {
                        const float radius = .44f + .04f * (nn - .5f);
                        const float body = hl::smoothf((radius - d) * H / 2.5f) * hl::smoothf((end - .006f) * Wf / 4);
                        field[i] = .59f * x + .41f * std::pow(d / .48f, 1.35f) + .035f * (nn - .5f);
                        a = body * (.87f + .13f * co);
                    } else if (is("highlighter_pen")) {
                        const float pressure = .90f + .10f * std::sin(PI2 * x - .9f) + .026f * std::sin(15 * x);
                        const float half = .445f * pressure, c2 = .49f + .024f * std::sin(PI2 * x + .8f);
                        d = std::fabs(y - c2);
                        const float edge = hl::smoothf((half - d) * H / 1.7f);
                        const float ends = hl::smoothf((x - .009f - .018f * (y - .5f)) * Wf / 2) * hl::smoothf((.994f - x + .014f * (y - .5f)) * Wf / 2);
                        const float rq = (d - half + .04f) / .035f;
                        const float rail = .84f + .13f * std::exp(-(rq * rq)) + .035f * std::sin(y * 35);
                        a = edge * ends * rail * (.95f + .05f * co);
                    }
                    m.p[i] = hl::u8(std::clamp(a * float(opacity_), 0.f, 255.f));
                }
            plates.push_back(m);
        }
        plates_.push_back(plates), fields_.push_back(field);
    }

    void marker(double t, Rgba &out, gold::M8 &cover) const
    {
        const int n = int(boxes_.size());
        for (int k = 0; k < n; ++k) {
            const Box &q = boxes_[size_t(k)];
            const int l = q.l, y = q.t, w = q.r - q.l, h = q.b - q.t;
            if (stage70()) {
                const double start = startOf(k, .48);
                if (is("kinetic")) {
                    const double p = ease(t, .65 + k * .48, 1.47 + k * .48);
                    const int r = pyRound(l + (q.r - l) * p);
                    if (r <= l)
                        continue;
                    const int ww = r - l;
                    gold::M8 tmp(ww * 2, h * 2);
                    hl::roundedRectangle(tmp, 0, 0, ww * 2 - 1, h * 2 - 1, std::min({28, ww, h}), opacity_);
                    const gold::M8 m = resample::resize(tmp, ww, h, resample::Filter::Lanczos);
                    paste8(cover, m, l, y);
                    composite(out, hl::layer(m, color_), l, y);
                    continue;
                }
                const double p = ease(t, start, start + .82);
                if (is("underline")) {
                    if (p <= 0)
                        continue;
                    const int cnt = std::max(2, pyRound((q.r - l) * p / 2));
                    std::vector<double> u(static_cast<size_t>(cnt));
                    for (int i = 0; i < cnt; ++i)
                        u[size_t(i)] = cnt > 1 ? (i == cnt - 1 ? p : i * (p / (cnt - 1))) : 0;
                    std::vector<std::pair<double, double>> pts;
                    for (double v : u)
                        pts.push_back({l + (q.r - l - 1) * v, q.b + 6 + 8 * std::sin(kHlPi * v) - 3 * v});
                    const std::uint8_t px[4] = {std::uint8_t(color_.r), std::uint8_t(color_.g), std::uint8_t(color_.b), std::uint8_t(opacity_)};
                    const auto set = [&](int x, int yy) {
                        if (x >= 0 && yy >= 0 && x < out.w && yy < out.h)
                            std::copy_n(px, 4, out.px(x, yy));
                    };
                    for (size_t j = 0; j + 1 < pts.size(); ++j) {
                        const double rad = std::max(1.0, 6.1 * (.45 + .55 * std::pow(std::sin(kHlPi * u[j]), .6)));
                        pil::lines({pts[j], pts[j + 1]}, pyRound(rad * 2), out.h, set);
                        const double x0 = pts[j].first, y0 = pts[j].second;
                        pil::ellipse(int(x0 - rad), int(y0 - rad), int(x0 + rad), int(y0 + rad), true, 1, [&](int a, int b, int yy) {
                            for (int x = a; x <= b; ++x)
                                set(x, yy);
                        });
                    }
                    continue;
                }
                const std::vector<gold::M8> &T = plates_[size_t(k)];
                for (size_t j = 0; j < T.size(); ++j) {
                    const double pp = j == 0 ? p : ease(t, start + .38, start + 1.25);
                    composite(out, hl::layer(hl::reveal(T[j], pp, is("editorial") ? 0 : 18), color_), l, y);
                }
                continue;
            }
            if (stage71()) {
                const double start = startOf(k, 0), p = ease(t, start, start + .82);
                if (p <= 0)
                    continue;
                const int S = 2;
                gold::M8 m(w * S, h * S);
                const auto rect = [&](double x0, double yy0, double x1, double yy1, int a) {
                    if (x1 > x0 && yy1 > yy0)
                        hl::rectangle(m, pyRound(x0 * S), pyRound(yy0 * S), pyRound(x1 * S) - 1, pyRound(yy1 * S) - 1, a);
                };
                if (is("chisel")) {
                    const double sl = std::min(16.0, w * .10);
                    hl::polygon(m, {{sl, 0}, {w - 1.0, 0}, {w - sl - 1, h - 1.0}, {0, h - 1.0}}, S, opacity_);
                } else if (is("rise")) {
                    const double q1 = ease(t, start, start + .48), q2 = ease(t, start + .49, start + 1.05);
                    const double height = 5 + (h - 5) * q2;
                    rect(0, h - height, w * q1, h, opacity_);
                } else if (is("frame")) {
                    const double inset = 2.5;
                    const std::pair<double, double> pts[5] = {{inset, inset}, {w - inset, inset}, {w - inset, h - inset}, {inset, h - inset}, {inset, inset}};
                    double lens[4], sum = 0;
                    for (int i = 0; i < 4; ++i)
                        sum += lens[i] = std::hypot(pts[i + 1].first - pts[i].first, pts[i + 1].second - pts[i].second);
                    double rem = p * sum;
                    const double fill = ease(t, start + .52, start + 1.04);
                    rect(5, 5, w - 5, h - 5, pyRound(opacity_ * .13 * fill));
                    for (int i = 0; i < 4; ++i) {
                        const double fr = std::min(1.0, std::max(0.0, rem / lens[i]));
                        if (fr > 0) {
                            const auto &a = pts[i], &z = pts[i + 1];
                            pil::lines({{double(pyRound(a.first * S)), double(pyRound(a.second * S))},
                                        {double(pyRound((a.first + (z.first - a.first) * fr) * S)), double(pyRound((a.second + (z.second - a.second) * fr) * S))}},
                                       std::max(1, pyRound(4.0 * S)), m.h, [&](int x, int yy) {
                                           if (x >= 0 && yy >= 0 && x < m.w && yy < m.h)
                                               m.at(x, yy) = std::uint8_t(opacity_);
                                       });
                        }
                        rem -= lens[i];
                    }
                } else if (is("swell")) {
                    const double width = w * p, left = (w - width) / 2, right = (w + width) / 2;
                    if (width > 1)
                        hl::roundedRectangle(m, pyRound(left * S), 0, std::max(pyRound(left * S), pyRound(right * S) - 1), h * S - 1,
                                             pyRound(std::min(h * .22, width / 2) * S), opacity_);
                } else if (is("rails")) {
                    const double half = h * .5 * p;
                    rect(0, h * .5 - half, w, h * .5 + half, opacity_);
                }
                gold::M8 m2;
                if (is("hatch"))
                    m2 = hl::reveal(plates_[size_t(k)][0], p, 24);
                else {
                    m2 = resample::resize(m, w, h, resample::Filter::Lanczos);
                    if (is("chisel"))
                        m2 = hl::reveal(m2, p, 22);
                }
                composite(out, hl::layer(m2, color_), l, y);
                if (is("rise")) {
                    gold::M8 accent(w, h);
                    const int end = pyRound(w * ease(t, start, start + .48));
                    if (end > 0)
                        hl::rectangle(accent, 0, h - 5, end - 1, h - 1, opacity_);
                    composite(out, hl::layer(accent, {54, 111, 86}), l, y);
                }
                if (is("rails")) {
                    gold::M8 accent(w, h);
                    const double half = h * .5 * p;
                    const int top = pyRound(h * .5 - half), bottom = pyRound(h * .5 + half) - 1;
                    if (bottom >= top) {
                        hl::rectangle(accent, 0, top, w - 1, std::min(h - 1, top + 2), 255);
                        hl::rectangle(accent, 0, std::max(0, bottom - 2), w - 1, bottom, 255);
                    }
                    composite(out, hl::layer(accent, {143, 206, 197}), l, y);
                    paste8(cover, m2, l, y);
                }
                continue;
            }
            // Stage 72
            const double start = startOf(k, 0), p = ease(t, start, start + 1.02);
            if (p <= 0)
                continue;
            if (is("ribbon")) {
                const int S = 2;
                Rgba im(w * S, h * S);
                const double end = std::min(double(w - 1), std::max(1.0, w * p));
                const double fold = std::min({24.0, h * .23, w * .09, end * .45}), top = 3, bottom = h - 4;
                Rgb light, dark;
                const int cc[3] = {color_.r, color_.g, color_.b};
                int lc[3], dc[3];
                for (int i = 0; i < 3; ++i)
                    lc[i] = pyRound(cc[i] + (255 - cc[i]) * .18), dc[i] = pyRound(cc[i] * .67);
                light = {lc[0], lc[1], lc[2]}, dark = {dc[0], dc[1], dc[2]};
                const auto poly = [&](std::vector<std::pair<double, double>> pts, Rgb c) {
                    gold::M8 mm(im.w, im.h);
                    hl::polygon(mm, pts, S, 255);
                    for (size_t i = 0; i < mm.p.size(); ++i)
                        if (mm.p[i]) {
                            std::uint8_t *d = &im.p[i * 4];
                            d[0] = std::uint8_t(c.r), d[1] = std::uint8_t(c.g), d[2] = std::uint8_t(c.b), d[3] = std::uint8_t(opacity_);
                        }
                };
                poly({{0, top + fold * .33}, {end - fold, top + fold * .33}, {end - fold, bottom}, {0, bottom}}, color_);
                poly({{end - fold, top + fold * .33}, {end, top}, {end, bottom - fold * .6}, {end - fold, bottom}}, light);
                const double tip = std::min(fold * .55, end * .3);
                poly({{0, top + fold * .33}, {tip, top}, {tip, top + fold * .33}}, dark);
                const Rgba m = resample::resize(im, w, h, resample::Filter::Lanczos);
                composite(out, m, l, y);
                gold::M8 a(w, h);
                for (size_t i = 0; i < a.p.size(); ++i)
                    a.p[i] = m.p[i * 4 + 3];
                paste8(cover, a, l, y);
                continue;
            }
            const gold::M8 &plate = plates_[size_t(k)][0];
            gold::M8 m;
            if (is("ink_bleed")) {
                if (p >= 1)
                    m = plate;
                else {
                    m = gold::M8(w, h);
                    const std::vector<float> &fld = fields_[size_t(k)];
                    for (size_t i = 0; i < m.p.size(); ++i)
                        m.p[i] = std::uint8_t(std::nearbyint(float(plate.p[i]) * hl::smoothf((float(p * 1.12) - fld[i]) / .075f)));
                }
            } else if (is("watercolor")) {
                m = hl::reveal(plate, p, 30);
                if (p < 1)
                    for (int yy = 0; yy < h; ++yy)
                        for (int x = 0; x < w; ++x) {
                            double s = hl::clip01((p * (w + 48) - 24 - x + 24) / 48);
                            s = s * s * (3 - 2 * s);
                            m.at(x, yy) = hl::u8(m.at(x, yy) * s);
                        }
            } else {
                m = hl::reveal(plate, p, is("dry_ink") ? 24 : (is("pastel") ? 12 : 32));
            }
            composite(out, hl::layer(m, color_), l, y);
        }
    }

    // cover.paste(m, (x, y)): replace
    static void paste8(gold::M8 &dst, const gold::M8 &m, int x0, int y0)
    {
        for (int y = 0; y < m.h; ++y)
            for (int x = 0; x < m.w; ++x)
                if (x0 + x >= 0 && y0 + y >= 0 && x0 + x < dst.w && y0 + y < dst.h)
                    dst.at(x0 + x, y0 + y) = m.at(x, y);
    }

    bool ok_ = false;
    QString style_;
    Rgb color_;
    int opacity_ = 255, px_ = 0, py_ = 0, y0_ = 0;
    gold::M8 tm_;
    std::vector<Box> boxes_;
    std::vector<std::vector<gold::M8>> plates_;
    std::vector<std::vector<float>> fields_;
};

} // namespace drift::scene::draft
