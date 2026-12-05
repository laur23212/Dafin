// SceneDraftStage77.h — the Stage 77–88 titles (draft1x), drawn as their scripts draw them
// (tools/scene-ref/drafts/78, 80, 81, 84 …): ImageDraw shapes written straight into RGBA images
// (no blending, as ImageDraw does on RGBA), text masks from the kept shaper, ImageDraw.text with
// Pillow's alpha-aware mask fill, alpha_composite with Pillow's integer arithmetic.
//
// Native so far: 78A Bookend, 78B Silk, 78C Dial, 80A Beacon, 80C Stackmark, 80D Orbit,
// 81A Gateway, 81B Shear, 81C Segment, 84A Pecete, 84B Chenar, 84C Trilob, 84D Psalm.
// The others (77A, 80B, 82*, 83*, 86*, 87*, 88C) are drawn by the reference only, and their
// scenes wait in tools/scene-ref/scenes-pending until they are ported (docs/scene-titles.md).
#pragma once

#include "SceneDraftBase.h"
#include "SceneDraftOps.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace drift::scene::draft {

namespace s77 {

using Pt = std::pair<double, double>;

struct Ink
{
    int r = 0, g = 0, b = 0, a = 255;
};
inline Ink ink(Rgb c, int a = 255) { return {c.r, c.g, c.b, a}; }
inline Ink hexInk(const char *h, int a = 255) // "#rrggbb"
{
    const auto v = [&](int i) { return int(std::strtol(std::string(h + 1 + i * 2, 2).c_str(), nullptr, 16)); };
    return {v(0), v(1), v(2), a};
}
inline double smooth(double x)
{
    x = clamp01(x);
    return x * x * (3 - 2 * x);
}
inline double cue(double t, double a, double b) { return smooth((t - a) / (b - a)); }

// ImageDraw on an RGBA image: every drawn pixel becomes the ink, alpha included.
inline void set(Rgba &im, int x, int y, const Ink &c)
{
    if (x < 0 || y < 0 || x >= im.w || y >= im.h)
        return;
    std::uint8_t *q = im.px(x, y);
    q[0] = std::uint8_t(c.r), q[1] = std::uint8_t(c.g), q[2] = std::uint8_t(c.b), q[3] = std::uint8_t(c.a);
}
inline void set(gold::M8 &m, int x, int y, int v)
{
    if (x >= 0 && y >= 0 && x < m.w && y < m.h)
        m.at(x, y) = std::uint8_t(v);
}

// ImageDraw.line(pts, fill, width, joint='curve'): segments (wide lines, or Bresenham at width ≤ 1),
// plus Pillow's joint discs at interior points when width > 4.
template <typename Img, typename C>
void line(Img &im, const std::vector<Pt> &pts, int width, const C &c, bool curve = false)
{
    if (pts.size() < 2)
        return;
    const auto s = [&](int x, int y) { set(im, x, y, c); };
    pil::lines(pts, width, im.h, s);
    if (curve && width > 4)
        for (size_t i = 1; i + 1 < pts.size(); ++i) {
            const double r = width / 2.0 - 1; // Draw3x::line: the joints as discs of diameter width − 2
            const double l = pts[i].first - r, t = pts[i].second - r, rr = pts[i].first + r, b = pts[i].second + r;
            const double cx = (l + rr) / 2, cy = (t + b) / 2, rx = (rr - l + 1) / 2, ry = (b - t + 1) / 2;
            for (int y = int(std::ceil(t - 0.5)); y <= int(std::floor(b + 0.5)); ++y)
                for (int x = int(std::ceil(l - 0.5)); x <= int(std::floor(rr + 0.5)); ++x) {
                    const double dx = (x - cx) / rx, dy = (y - cy) / ry;
                    if (dx * dx + dy * dy <= 1)
                        s(x, y);
                }
        }
}

// ImageDraw.polygon(pts, fill): _draw_polygon truncates the points to ints.
template <typename Img, typename C>
void polygon(Img &im, const std::vector<Pt> &pts, const C &c)
{
    if (pts.size() < 2)
        return;
    std::vector<std::array<int, 2>> v;
    for (const Pt &p : pts)
        v.push_back({int(p.first), int(p.second)});
    pil::polygon(reinterpret_cast<const int(*)[2]>(v.data()), int(v.size()), im.h, [&](int x, int y) { set(im, x, y, c); });
}

// ImageDraw.rectangle((x0, y0, x1, y1), fill): ints, both ends included.
template <typename Img, typename C>
void rectangle(Img &im, double x0, double y0, double x1, double y1, const C &c)
{
    for (int y = int(y0); y <= int(y1); ++y)
        for (int x = int(x0); x <= int(x1); ++x)
            set(im, x, y, c);
}

// ImageDraw.rounded_rectangle((x0, y0, x1, y1), radius, fill), corners truncated to ints.
inline void roundedRectangle(Rgba &im, double x0, double y0, double x1, double y1, double radius, const Ink &c)
{
    const int l = int(x0), t = int(y0), r = int(x1), b = int(y1);
    if (r < l || b < t)
        return;
    const Rgba shape = rect(r - l + 1, b - t + 1, Rgb{c.r, c.g, c.b}, radius);
    for (int y = 0; y < shape.h; ++y)
        for (int x = 0; x < shape.w; ++x)
            if (shape.px(x, y)[3])
                set(im, l + x, t + y, c);
}

// ImageDraw.ellipse(box, fill): Draw.c's ellipse walker (pil::ellipse), corners truncated to ints.
template <typename Img, typename C>
void ellipse(Img &im, double l, double t, double r, double b, const C &c)
{
    if (r < l || b < t)
        return;
    pil::ellipse(int(l), int(t), int(r), int(b), true, 1, [&](int xl, int xr, int y) {
        for (int x = xl; x <= xr; ++x)
            set(im, x, y, c);
    });
}

// ImageDraw.arc(box, start, end, fill, width): the ring is Pillow's own (Draw.c's ellipse walker,
// pil::ellipse with an outline width); the ends are cut by the angle of each pixel centre from
// `start` to `end` degrees clockwise from three o'clock (Pillow's clip lines through the centre).
template <typename Img, typename C>
void arc(Img &im, double l, double t, double r, double b, double start, double end, const C &c, int width = 1)
{
    if (end - start <= 0)
        return;
    const bool full = end - start >= 360;
    double s0 = std::fmod(start, 360.0);
    if (s0 < 0)
        s0 += 360;
    const double span = end - start;
    const int x0 = int(l), y0 = int(t), x1 = int(r), y1 = int(b);
    const double cx = (x0 + x1) / 2.0, cy = (y0 + y1) / 2.0;
    pil::ellipse(x0, y0, x1, y1, false, width, [&](int xl, int xr, int y) {
        for (int x = xl; x <= xr; ++x) {
            if (!full) {
                double a = std::atan2(y - cy, x - cx) * 180 / kPi;
                if (a < 0)
                    a += 360;
                double dd = a - s0;
                if (dd < 0)
                    dd += 360;
                if (dd > span)
                    continue;
            }
            set(im, x, y, c);
        }
    });
}

// The scripts' partial polyline: the first p of its length (trace(), drawpath(), path()).
inline std::vector<Pt> partial(const std::vector<Pt> &pts, double p)
{
    std::vector<Pt> out;
    if (pts.size() < 2 || p <= 0)
        return out;
    p = std::min(1.0, p);
    double total = 0;
    for (size_t i = 0; i + 1 < pts.size(); ++i)
        total += std::hypot(pts[i + 1].first - pts[i].first, pts[i + 1].second - pts[i].second);
    double rem = total * p;
    out.push_back(pts[0]);
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const Pt &a = pts[i], &b = pts[i + 1];
        const double l = std::hypot(b.first - a.first, b.second - a.second);
        if (rem >= l) {
            out.push_back(b);
            rem -= l;
        } else {
            if (l > 0)
                out.push_back({a.first + (b.first - a.first) * rem / l, a.second + (b.second - a.second) * rem / l});
            break;
        }
    }
    return out;
}

// Pillow's ImageDraw.text on an RGBA image with an RGBA ink: Paste.c fill_mask_L, whose colour
// channels see the coverage raised where the image is transparent (255 − (255 − m)·a/255).
inline void fillMask(Rgba &im, const gold::M8 &m, int ox, int oy, const Ink &c)
{
    const auto blend = [](int mask, int in1, int in2) {
        const int tmp = in1 * (255 - mask) + in2 * mask + 128;
        return ((tmp >> 8) + tmp) >> 8;
    };
    const int ink[4] = {c.r, c.g, c.b, c.a};
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x) {
            const int X = ox + x, Y = oy + y;
            if (X < 0 || Y < 0 || X >= im.w || Y >= im.h)
                continue;
            const int v = m.at(x, y);
            if (!v)
                continue;
            std::uint8_t *q = im.px(X, Y);
            for (int i = 0; i < 4; ++i) {
                int cm = v;
                if (i != 3)
                    cm = 255 - (255 - cm) * q[3] / 255;
                q[i] = std::uint8_t(blend(cm, q[i], ink[i]));
            }
        }
}

// A layer of one colour whose alpha is m, through the scripts' table [round(i·a)] when a < 1.
inline Rgba layer(const gold::M8 &m, const Ink &c, double a = 1.0)
{
    Rgba out(m.w, m.h);
    std::uint8_t lut[256];
    for (int i = 0; i < 256; ++i)
        lut[i] = std::uint8_t(a >= 1 ? i : pyRound(i * std::max(0.0, a)));
    for (size_t i = 0; i < m.p.size(); ++i) {
        std::uint8_t *q = &out.p[i * 4];
        q[0] = std::uint8_t(c.r), q[1] = std::uint8_t(c.g), q[2] = std::uint8_t(c.b), q[3] = std::uint8_t(c.a == 255 ? lut[m.p[i]] : pyRound(lut[m.p[i]] * c.a / 255.0));
    }
    return out;
}

// im.putalpha(im.getchannel('A').point(lambda a: round(a·k))) (the scripts' fade()/opacity()).
inline void fade(Rgba &im, double k)
{
    if (k >= 1)
        return;
    k = std::max(0.0, k);
    std::uint8_t lut[256];
    for (int i = 0; i < 256; ++i)
        lut[i] = std::uint8_t(pyRound(i * k));
    for (size_t i = 3; i < im.p.size(); i += 4)
        im.p[i] = lut[im.p[i]];
}

// Image.paste(src, (x, y)): an exact copy, transparent pixels included.
inline void copyInto(Rgba &dst, const Rgba &src, int x, int y)
{
    for (int yy = 0; yy < src.h; ++yy)
        for (int xx = 0; xx < src.w; ++xx) {
            const int X = x + xx, Y = y + yy;
            if (X >= 0 && Y >= 0 && X < dst.w && Y < dst.h)
                std::copy_n(src.px(xx, yy), 4, dst.px(X, Y));
        }
}

// Text through the kept shaper, the way PIL lays it out.
struct Text
{
    const GoldText *g = nullptr;
    // getbbox(text, anchor='ls')
    TextBox ls(const QString &f, int px, const QString &s) const { return g->bbox(f, px, s); }
    // getbbox(text) (anchor 'la')
    TextBox la(const QString &f, int px, const QString &s) const
    {
        TextBox b = g->bbox(f, px, s);
        const int a = g->ascender(f, px);
        b.top += a, b.bottom += a;
        return b;
    }
    double length(const QString &f, int px, const QString &s) const { return g->length(f, px, s); }
    // a mask w × h with the text drawn at baseline (x, y)
    gold::M8 mask(int w, int h, const QString &f, int px, const QString &s, double x, double y) const
    {
        gold::M8 m(std::max(1, w), std::max(1, h));
        if (!s.isEmpty())
            g->draw(m, f, px, s, x, y);
        return m;
    }
    // the 'mm' anchor's baseline below the given middle: PIXEL((ascender + descender) / 2)
    int middle(const QString &f, int px) const
    {
        const int a = g->ascender(f, px), d = g->descender(f, px);
        return int(std::floor((a + d) / 2.0 + 0.5));
    }
    // ImageDraw.text((x, y), s, fill, anchor='mm') onto an RGBA image
    void drawMM(Rgba &im, const QString &f, int px, const QString &s, double x, double y, const Ink &c) const
    {
        if (s.isEmpty() || c.a == 0)
            return;
        const TextBox b = ls(f, px, s);
        const double adv = length(f, px, s);
        const double bx = x - adv / 2, by = y + middle(f, px);
        // draw into a mask covering the ink, then fill
        const int ox = int(std::floor(bx)) + b.left - 2, oy = int(std::floor(by)) + b.top - 2;
        gold::M8 m = mask(b.right - b.left + 6, b.bottom - b.top + 6, f, px, s, bx - ox, by - oy);
        fillMask(im, m, ox, oy, c);
    }
    // ImageDraw.textbbox((x, y), s, anchor='mm')
    std::array<double, 4> bboxMM(const QString &f, int px, const QString &s, double x, double y) const
    {
        const TextBox b = ls(f, px, s);
        const double adv = length(f, px, s);
        const int mid = middle(f, px);
        return {x + std::floor(b.left - adv / 2 + 0.5), y + b.top + mid, x + std::floor(b.right - adv / 2 + 0.5), y + b.bottom + mid};
    }
};

inline QString effectString(const DraftActor &a, const char *k, const QString &def)
{
    const QJsonValue v = a.effect.value(QLatin1String(k));
    return v.isString() ? v.toString() : def;
}

} // namespace s77

// ---------------------------------------------------------------------------------------------
// Stage 78 and 80 (shared skeleton): one ROI image, the title's motion, one opacity, pasted.
class Stage78 : public DraftEffect
{
public:
    Stage78(const GoldText &g, const DraftActor &a, const char *kind) : kind_(QString::fromLatin1(kind)), g_(a.live ? a.live.get() : &g)
    {
        text_.g = g_;
        const bool is80 = kind_ == QLatin1String("beacon") || kind_ == QLatin1String("stackmark") || kind_ == QLatin1String("orbit");
        roi_ = is80 ? std::array<int, 4>{160, 100, 1760, 980} : std::array<int, 4>{192, 168, 1728, 912};
        struct D { const char *k, *title, *sec; Rgb ink, acc; };
        static const D defs[] = {
            {"bookend", "The world is still\nfull of wonder.", "A FIELD NOTE", {247, 242, 225}, {219, 178, 111}},
            {"silk", "LET THE LIGHT IN", "A NEW WAY TO SEE", {244, 241, 231}, {162, 201, 211}},
            {"dial", "Project completed", "THE NEXT MILESTONE IS IN SIGHT", {28, 49, 43}, {38, 122, 101}},
            {"beacon", "FIND THE WAY", "A CLEARER DIRECTION", {248, 239, 219}, {232, 188, 119}},
            {"stackmark", "BUILD THE", "ONE STEP AT A TIME", {25, 32, 40}, {100, 153, 181}},
            {"orbit", "AROUND THE MOMENT", "EVERY DETAIL COUNTS", {248, 244, 234}, {221, 183, 120}},
        };
        for (const D &d : defs)
            if (kind_ == QLatin1String(d.k)) {
                title_ = a.text ? *a.text : QString::fromUtf8(d.title);
                sec_ = a.secondary ? *a.secondary : QString::fromUtf8(d.sec);
                inkC_ = d.ink, acc_ = d.acc;
            }
        second_ = s77::effectString(a, "second", QStringLiteral("IDEA"));
        bool ok = true;
        value_ = s77::effectString(a, "value", QStringLiteral("72")).toDouble(&ok);
        ok_ = prepare() && (kind_ != QLatin1String("dial") || (ok && value_ >= 0 && value_ <= 100));
        freeze(2.2, 6 - 0.6 - 1e-9);
    }

    void draw(Rgba &f, double t) const override
    {
        if (!ok_)
            return;
        const int RW = roi_[2] - roi_[0], RH = roi_[3] - roi_[1];
        Rgba im(RW, RH);
        const double D = 6, p = s77::cue(t, 0, kind_ == QLatin1String("beacon") || kind_ == QLatin1String("stackmark") || kind_ == QLatin1String("orbit") ? .32 : .40);
        const double ex = 1 - s77::cue(t, D - .6, D - 1 / 25.0);
        if (kind_ == QLatin1String("bookend"))
            bookend(im, t);
        else if (kind_ == QLatin1String("silk"))
            silk(im, t);
        else if (kind_ == QLatin1String("dial"))
            dial(im, t);
        else if (kind_ == QLatin1String("beacon"))
            beacon(im, t);
        else if (kind_ == QLatin1String("stackmark"))
            stackmark(im, t);
        else
            orbit(im, t);
        s77::fade(im, p * ex);
        s77::copyInto(f, im, roi_[0], roi_[1]);
    }

private:
    struct Mask
    {
        gold::M8 m;
        int size = 0;
    };
    // mask(text, role, size): getbbox(anchor='ls'), drawn at (−l, −t)
    gold::M8 mask(const QString &s, const QString &role, int size) const
    {
        const TextBox b = text_.ls(role, size, s);
        return text_.mask(b.right - b.left, b.bottom - b.top, role, size, s, -b.left, -b.top);
    }
    int maskWidth(const QString &s, const QString &role, int size) const
    {
        const TextBox b = text_.ls(role, size, s);
        return std::max(1, b.right - b.left);
    }
    // fitted(): 1 px smaller until the mask fits (not below 20); -1 when it never does
    int fitted(const QString &s, const QString &role, int size, double w) const
    {
        while (maskWidth(s, role, size) > w && size > 20)
            --size;
        return maskWidth(s, role, size) > w ? -1 : size;
    }
    void put(Rgba &im, const gold::M8 &m, double x, double y, Rgb c, double a = 1) const
    {
        if (a <= 0)
            return;
        composite(im, s77::layer(m, s77::ink(c), a), pyRound(x - roi_[0]), pyRound(y - roi_[1]));
    }
    void center(Rgba &im, const QString &s, const QString &role, int size, double x, double y, Rgb c, double a = 1) const
    {
        const gold::M8 m = mask(s, role, size);
        put(im, m, x - m.w / 2.0, y - m.h / 2.0, c, a);
    }
    void line(Rgba &im, std::vector<s77::Pt> pts, s77::Ink c, int width) const
    {
        for (auto &p : pts)
            p = {double(pyRound(p.first - roi_[0])), double(pyRound(p.second - roi_[1]))};
        s77::line(im, pts, width, c);
    }
    int caption(Rgba &im, double t, double cy, double limit) const
    {
        const int sz = fitted(sec_, QStringLiteral("small"), 39, limit);
        if (sz < 0)
            return -1;
        center(im, sec_, QStringLiteral("small"), sz, 960, cy, acc_, s77::cue(t, 1.30, 2.1));
        return sz;
    }

    bool prepare()
    {
        if (title_.trimmed().isEmpty())
            return false;
        const bool is80 = roi_[0] == 160;
        if (is80 && title_.contains(QLatin1Char('\n')))
            return false;
        if (kind_ == QLatin1String("bookend")) {
            lines_ = title_.split(QLatin1Char('\n'));
            if (lines_.size() < 1 || lines_.size() > 3)
                return false;
            size_ = 1 << 30;
            for (const QString &l : lines_) {
                if (l.trimmed().isEmpty())
                    return false;
                const int s = fitted(l, QStringLiteral("serif"), 124, 1120);
                if (s < 0)
                    return false;
                size_ = std::min(size_, s);
            }
        } else if (kind_ == QLatin1String("silk")) {
            size_ = fitted(title_, QStringLiteral("sans"), 170, 1430);
        } else if (kind_ == QLatin1String("dial")) {
            size_ = fitted(title_, QStringLiteral("small"), 40, 400);
        } else if (kind_ == QLatin1String("beacon")) {
            size_ = fitted(title_, QStringLiteral("serif"), 164, 1390);
        } else if (kind_ == QLatin1String("orbit")) {
            size_ = fitted(title_, QStringLiteral("regular"), 118, 1430);
            if (fitted(sec_, QStringLiteral("small"), 39, 1200) < 0)
                return false;
        } else if (kind_ == QLatin1String("stackmark")) {
            if (second_.trimmed().isEmpty() || second_.contains(QLatin1Char('\n')))
                return false;
            sizes_ = {fitted(title_, QStringLiteral("sans"), 154, 1160), fitted(second_, QStringLiteral("sans"), 240, 1100),
                      fitted(sec_, QStringLiteral("small"), 38, 1060)};
            for (int s : sizes_)
                if (s < 0)
                    return false;
            size_ = sizes_[0];
        }
        if (size_ < 0)
            return false;
        if (is80 && kind_ != QLatin1String("stackmark") && kind_ != QLatin1String("orbit")) {
            const double limit = kind_ == QLatin1String("beacon") ? 1200 : 1080;
            if (fitted(sec_, QStringLiteral("small"), 39, limit) < 0)
                return false;
        }
        return true;
    }

    // --- 78A Bookend ----------------------------------------------------------------------
    void bookend(Rgba &im, double t) const
    {
        const QString serif = QStringLiteral("serif"), small = QStringLiteral("small");
        std::vector<gold::M8> ms;
        int maxw = 0;
        for (const QString &l : lines_) {
            ms.push_back(mask(l, serif, size_));
            maxw = std::max(maxw, ms.back().w);
        }
        const int gap = pyRound(size_ * 1.14);
        const double top = 500 - (int(ms.size()) - 1) * gap / 2.0, left = 960 - maxw / 2.0, right = 1920 - left;
        const double q = s77::cue(t, .08, .72);
        const gold::M8 opening = mask(QStringLiteral("\u201C"), serif, 220), closing = mask(QStringLiteral("\u201D"), serif, 220);
        const struct { const gold::M8 *m; double x, y; int sgn; } qs[2] = {
            {&opening, left - 90, top - 83, -1}, {&closing, right + 90, top + (int(ms.size()) - 1) * gap + 38, 1}};
        for (const auto &o : qs)
            put(im, *o.m, o.x - o.m->w / 2.0 - o.sgn * 45 * (1 - q), o.y - o.m->h / 2.0 + 25 * (1 - q), acc_, q);
        for (size_t i = 0; i < ms.size(); ++i) {
            const double z = s77::cue(t, .54 + i * .19, 1.34 + i * .19);
            put(im, ms[i], 960 - ms[i].w / 2.0, top + double(i) * gap - ms[i].h / 2.0 + 25 * (1 - z), inkC_, z);
        }
        const double y = top + (int(ms.size()) - 1) * gap + 100, z = s77::cue(t, 1.53, 2.1);
        line(im, {{902, y}, {902 + 116 * z, y}}, s77::ink(acc_, pyRound(255 * z)), 3);
        center(im, sec_, small, 27, 960, y + 43, acc_, z);
    }

    // --- 78B Silk: cv2.remap (INTER_LINEAR, OpenCV 4's 5-bit fixed point) of the padded mask --
    void silk(Rgba &im, double t) const
    {
        const gold::M8 m = mask(title_, QStringLiteral("sans"), size_);
        const int pad = 95, h = m.h + 2 * pad, w = m.w;
        const double q = s77::cue(t, .12, 1.86), phase = 1.65 * q - .32, env = std::sin(kPi * q);
        gold::M8 warped(w, h);
        std::vector<float> dy(static_cast<size_t>(w));
        for (int x = 0; x < w; ++x) {
            const float u = float(x) / float(std::max(1, w - 1));
            const double d = double(u) - phase;
            dy[size_t(x)] = float(72 * env * std::exp(-(d / .28) * (d / .28)) * std::cos(d * kPi * 2.1));
        }
        const auto src = [&](int x, int y) -> int { return (x < 0 || x >= w || y < pad || y >= pad + m.h) ? 0 : m.at(x, y - pad); };
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const float fy = float(y) - dy[size_t(x)];
                const int X = int(std::nearbyint(double(float(x) * 32.f))), Y = int(std::nearbyint(double(fy * 32.f)));
                const int xi = X >> 5, yi = Y >> 5, ax = X & 31, ay = Y & 31;
                const int w00 = (32 - ax) * (32 - ay) * 32, w01 = ax * (32 - ay) * 32, w10 = (32 - ax) * ay * 32, w11 = ax * ay * 32;
                const int v = src(xi, yi) * w00 + src(xi + 1, yi) * w01 + src(xi, yi + 1) * w10 + src(xi + 1, yi + 1) * w11;
                warped.at(x, y) = std::uint8_t(std::clamp((v + (1 << 14)) >> 15, 0, 255));
            }
        put(im, warped, 960 - m.w / 2.0, 495 - m.h / 2.0 - pad, inkC_, s77::cue(t, .02, .48));
        const double z = s77::cue(t, 1.65, 2.15);
        line(im, {{960 - 68 * z, 640}, {960 + 68 * z, 640}}, s77::ink(acc_, pyRound(z * 255)), 4);
        center(im, sec_, QStringLiteral("small"), 30, 960, 694, acc_, z);
    }

    // --- 78C Dial -------------------------------------------------------------------------
    void dial(Rgba &im, double t) const
    {
        const double q = s77::cue(t, .22, 1.95), live = value_ * q;
        const double cx = 960, cy = 482, r = 244, start = 135, span = 270;
        const double l = cx - r - roi_[0], tp = cy - r - roi_[1], rr = cx + r - roi_[0], b = cy + r - roi_[1];
        s77::arc(im, l, tp, rr, b, start, start + span, s77::Ink{139, 156, 145, 255}, 10);
        if (live > 0)
            s77::arc(im, l, tp, rr, b, start, start + span * live / 100, s77::ink(acc_), 18);
        for (double a : {start, start + span}) {
            const double x = cx + r * std::cos(a * kPi / 180), y = cy + r * std::sin(a * kPi / 180);
            s77::ellipse(im, x - roi_[0] - 5, y - roi_[1] - 5, x - roi_[0] + 5, y - roi_[1] + 5, s77::ink(inkC_));
        }
        QString label;
        if (value_ == std::floor(value_))
            label = QString::number(int(std::floor(live + .5))) + QLatin1Char('%');
        else
            label = QString::number(live, 'f', 1) + QLatin1Char('%');
        center(im, label, QStringLiteral("sans"), 130, cx, cy - 7, inkC_);
        center(im, title_, QStringLiteral("small"), size_, cx, cy + 96, inkC_);
        center(im, sec_, QStringLiteral("small"), 24, cx, 784, acc_, s77::cue(t, 1.65, 2.15));
    }

    // --- 80A Beacon -----------------------------------------------------------------------
    void beacon(Rgba &im, double t) const
    {
        const gold::M8 m = mask(title_, QStringLiteral("serif"), size_);
        const double x = 960 - m.w / 2.0, y = 500 - m.h / 2.0, q = s77::cue(t, .05, 1.7), beam = -95 + (m.w + 190) * q;
        const double glowK = 1 - s77::cue(t, 1.45, 1.95);
        Rgba tl(m.w, m.h);
        for (int xx = 0; xx < m.w; ++xx) {
            const double dx = xx - beam, reveal = std::clamp((35 - dx) / 70, 0.0, 1.0), glow = std::exp(-.5 * (dx / 42) * (dx / 42)) * glowK;
            const int add[3] = {24, 13, -8}, base[3] = {inkC_.r, inkC_.g, inkC_.b};
            std::uint8_t c[3];
            for (int k = 0; k < 3; ++k)
                c[k] = std::uint8_t(std::clamp(base[k] + glow * add[k], 0.0, 255.0)); // astype(uint8) truncates
            for (int yy = 0; yy < m.h; ++yy) {
                std::uint8_t *p = tl.px(xx, yy);
                p[0] = c[0], p[1] = c[1], p[2] = c[2];
                p[3] = std::uint8_t(std::nearbyint(double(float(m.at(xx, yy))) * reveal));
            }
        }
        composite(im, tl, pyRound(x - roi_[0]), pyRound(y - roi_[1]));
        const double strength = s77::cue(t, 0, .25) * (1 - s77::cue(t, 1.40, 1.95));
        if (strength > 0) {
            const int h = m.h + 150;
            gold::M8 am(181, h);
            for (int yy = 0; yy < h; ++yy) {
                const double v = std::pow(std::max(0.0, 1 - std::fabs(yy - (h - 1) / 2.0) / (h / 2.0)), .9);
                for (int xx = 0; xx < 181; ++xx) {
                    const double d = xx - 90.0, b = std::exp(-.5 * (d / 15) * (d / 15)) * .24 + std::exp(-.5 * (d / 1.6) * (d / 1.6)) * .75;
                    am.at(xx, yy) = std::uint8_t(std::nearbyint(255 * strength * v * b));
                }
            }
            put(im, am, x + beam - 90, 500 - h / 2.0, acc_);
        }
        const double z = s77::cue(t, .72, 1.85);
        line(im, {{960 - m.w * .5 * z, 611}, {960 + m.w * .5 * z, 611}}, s77::ink(acc_, pyRound(190 * z)), 3);
        caption(im, t, 676, 1200);
    }

    // --- 80C Stackmark --------------------------------------------------------------------
    void stackmark(Rgba &im, double t) const
    {
        const QString texts[3] = {title_, second_, sec_}, roles[3] = {QStringLiteral("sans"), QStringLiteral("sans"), QStringLiteral("small")};
        const double pads[3] = {50, 62, 34}, hs[3] = {166, 210, 76}, starts[3] = {.08, .44, 1.07}, ends[3] = {.92, 1.40, 1.92};
        const int signs[3] = {-1, 1, -1};
        const Rgb cols[3] = {{245, 242, 231}, {20, 44, 74}, {245, 242, 231}}, inks[3] = {{24, 30, 37}, {251, 248, 238}, {24, 30, 37}};
        gold::M8 ms[3];
        double widths[3], heights[3];
        for (int i = 0; i < 3; ++i) {
            ms[i] = mask(texts[i], roles[i], sizes_[size_t(i)]);
            widths[i] = ms[i].w + 2 * pads[i];
            heights[i] = std::max(hs[i], double(ms[i].h + 40));
        }
        widths[1] = std::max(widths[1], .86 * widths[0]);
        widths[2] = std::max(widths[2], .90 * std::max(widths[0], widths[1]));
        const double total = heights[0] + heights[1] + heights[2] + 12, topY = 535 - total / 2;
        const double ys[3] = {topY + heights[0] / 2, topY + heights[0] - 4 + heights[1] / 2, topY + heights[0] + heights[1] + 12 + heights[2] / 2};
        for (int i : {1, 0, 2}) {
            const double h = heights[i], w = widths[i], q = s77::cue(t, starts[i], ends[i]);
            const double cx = 960 + signs[i] * 230 * (1 - q), x = cx - w / 2, y = ys[i] - h / 2, alpha = s77::cue(t, starts[i], starts[i] + .23);
            Rgba actor(pyRound(w + 148), pyRound(h + 40));
            const int left = 74, top = 12;
            if (i < 2) {
                const double tx = i == 0 ? left - 60 : left + w - 2;
                s77::rectangle(actor, pyRound(tx), pyRound(top + h * .32), pyRound(tx + 62), pyRound(top + h * .78), s77::ink(acc_));
            }
            gold::M8 shadow(actor.w, actor.h);
            s77::rectangle(shadow, left + 3, top + 7, pyRound(left + w + 3), pyRound(top + h + 7), 115);
            shadow = gaussianBlur(shadow, 6);
            composite(actor, s77::layer(shadow, s77::Ink{10, 20, 30, 255}), 0, 0);
            s77::rectangle(actor, left, top, pyRound(left + w), pyRound(top + h), s77::ink(cols[i]));
            composite(actor, s77::layer(ms[i], s77::ink(inks[i])), pyRound(left + (w - ms[i].w) / 2), pyRound(top + (h - ms[i].h) / 2));
            s77::fade(actor, alpha);
            composite(im, actor, pyRound(x - left - roi_[0]), pyRound(y - top - roi_[1]));
        }
    }

    // --- 80D Orbit ------------------------------------------------------------------------
    void orbit(Rgba &im, double t) const
    {
        const gold::M8 m = mask(title_, QStringLiteral("regular"), size_);
        const double x = 960 - m.w / 2.0, y = 505 - m.h / 2.0, r = 340, cx = 960, cy = 520, q = s77::cue(t, .08, 1.65);
        if (q > 0) {
            const double l = cx - r - roi_[0], tp = cy - r - roi_[1], rr = cx + r - roi_[0], b = cy + r - roi_[1];
            for (const auto &sg : {std::pair<double, double>{205, 335}, {25, 155}})
                s77::arc(im, l, tp, rr, b, sg.first, sg.first + (sg.second - sg.first) * q, s77::ink(acc_, pyRound(220 * s77::cue(t, .08, .32))), 3);
            const double th = (205 + 130 * q) * kPi / 180, nx = cx + r * std::cos(th), ny = cy + r * std::sin(th), rr2 = 5 + 4 * (1 - q);
            gold::M8 gm(61, 61);
            s77::ellipse(gm, 25, 25, 35, 35, 220);
            gm = gaussianBlur(gm, 5);
            put(im, gm, nx - 30, ny - 30, acc_, 1 - q * .65);
            s77::ellipse(im, pyRound(nx - rr2 - roi_[0]), pyRound(ny - rr2 - roi_[1]), pyRound(nx + rr2 - roi_[0]), pyRound(ny + rr2 - roi_[1]), s77::ink(acc_));
        }
        const double z = s77::cue(t, .58, 1.64);
        put(im, m, x, y + 18 * (1 - z), inkC_, z);
        caption(im, t, 618, 1200);
    }

    QString kind_, title_, sec_, second_;
    QStringList lines_;
    const GoldText *g_;
    s77::Text text_;
    std::array<int, 4> roi_{};
    Rgb inkC_, acc_;
    double value_ = 72;
    int size_ = 0;
    std::array<int, 3> sizes_{};
    bool ok_ = false;
};

// ---------------------------------------------------------------------------------------------
// Stage 81 (recovered logic; the historical defects kept, docs/scene-titles.md): frame index n.
class Stage81 : public DraftEffect
{
public:
    Stage81(const GoldText &g, const DraftActor &a, const char *kind) : kind_(QString::fromLatin1(kind))
    {
        text_.g = a.live ? a.live.get() : &g;
        if (kind_ == QLatin1String("gateway"))
            title_ = QStringLiteral("A PLACE TO BEGIN"), sub_ = QStringLiteral("NEW CHAPTER");
        else if (kind_ == QLatin1String("shear"))
            title_ = QStringLiteral("MAKE IT CLEAR"), sub_ = QStringLiteral("FOCUS ON THE MESSAGE");
        else
            title_ = QStringLiteral("Completion"), sub_ = QStringLiteral("PROJECT STATUS");
        if (a.text)
            title_ = *a.text;
        if (a.secondary)
            sub_ = *a.secondary;
        bool ok = true;
        value_ = s77::effectString(a, "value", QStringLiteral("72")).toDouble(&ok);
        ok_ = kind_ != QLatin1String("segment") || (ok && value_ >= 0 && value_ <= 100);
    }
    void draw(Rgba &f, double t) const override
    {
        if (!ok_)
            return;
        const int i = pyRound(t * 25);
        Rgba img(FW, FH);
        if (kind_ == QLatin1String("gateway"))
            frameA(img, i);
        else if (kind_ == QLatin1String("shear"))
            img = frameB(i);
        else
            frameC(img, i);
        s77::copyInto(f, img, 0, 0);
    }

private:
    static double eoc(double t)
    {
        t = clamp01(t);
        return 1 - (1 - t) * (1 - t) * (1 - t);
    }
    static double eio(double t)
    {
        t = clamp01(t);
        return .5 * (1 - std::cos(kPi * t));
    }
    static double tail(int i) { return i > 150 - 12 ? clamp01((149 - i) / 12.0) : 1; }

    void frameA(Rgba &img, int i) const
    {
        const double p = eoc((i - 8) / 28.0);
        const int titleAlpha = int(255 * eoc((i - 10) / 18.0) * tail(i));
        const double yMain = FH / 2 - 34 + (1 - eoc((i - 8) / 20.0)) * 18, ySub = FH / 2 + 70;
        text_.drawMM(img, QStringLiteral("serif_bold"), 106, title_, FW / 2, yMain, {34, 52, 47, titleAlpha});
        const int subAlpha = int(230 * eoc((i - 18) / 18.0) * tail(i));
        text_.drawMM(img, QStringLiteral("regular"), 32, sub_, FW / 2, ySub, {144, 119, 74, subAlpha});
        const double ruleW = 340 * eoc((i - 22) / 18.0);
        if (ruleW > 0)
            s77::roundedRectangle(img, FW / 2 - ruleW / 2, ySub + 32, FW / 2 + ruleW / 2, ySub + 36, 2, {144, 119, 74, int(subAlpha * .9)});
        const double gap = 1260 * p;
        const s77::Ink panel{63, 92, 86, 255};
        s77::rectangle(img, 0, 0, FW / 2 - gap / 2, FH, panel);
        s77::rectangle(img, FW / 2 + gap / 2, 0, FW, FH, panel);
        const int edge = int(140 * (1 - p));
        s77::rectangle(img, FW / 2 - gap / 2 - 4, 0, FW / 2 - gap / 2, FH, s77::Ink{255, 255, 255, edge});
        s77::rectangle(img, FW / 2 + gap / 2, 0, FW / 2 + gap / 2 + 4, FH, s77::Ink{255, 255, 255, edge});
    }

    static std::vector<s77::Pt> slanted(double x, double y, double w, double h, double s)
    {
        return {{x + s, y}, {x + w + s, y}, {x + w - s, y + h}, {x - s, y + h}};
    }

    Rgba frameB(int i) const
    {
        const QString sans = QStringLiteral("sans");
        const double tx = FW / 2, ty = FH / 2 - 28;
        Rgba tmp(FW, FH);
        text_.drawMM(tmp, sans, 122, title_, tx, ty, {248, 245, 238, 255});
        const std::array<double, 4> tb = text_.bboxMM(sans, 122, title_, tx, ty);
        Rgba img(FW, FH);
        const int ghost = int(70 * clamp01((i - 5) / 12.0) * tail(i));
        text_.drawMM(img, sans, 122, title_, tx, ty + 4, {0, 0, 0, ghost});
        const double p = eio((i - 10) / 34.0), wipe = mix(tb[0] - 220, tb[2] + 220, p);
        gold::M8 mask(FW, FH);
        s77::polygon(mask, slanted(tb[0] - 60, tb[1] - 40, wipe - (tb[0] - 60), (tb[3] - tb[1]) + 80, 85), 255);
        const int stripe = int(220 * clamp01((i - 10) / 8.0) * (i < 150 - 12 ? 1 : clamp01((149 - i) / 12.0)));
        if (p > 0)
            s77::polygon(img, slanted(wipe - 18, tb[1] - 35, 30, (tb[3] - tb[1]) + 70, 12), s77::Ink{220, 176, 102, stripe});
        // Image.composite(title_layer, img, mask): the mask is 0 or 255 here
        for (int y = 0; y < FH; ++y)
            for (int x = 0; x < FW; ++x)
                if (mask.at(x, y))
                    std::copy_n(tmp.px(x, y), 4, img.px(x, y));
        // the historical bug: the bar and the subtitle went to the old image, so they never show
        return img;
    }

    void frameC(Rgba &img, int i) const
    {
        const double cx = FW / 2, cy = FH / 2 - 18, r = 220;
        const int segs = 24;
        const double p = eoc((i - 8) / 40.0), current = value_ * p, filled = current / 100 * segs;
        const s77::Ink grey{205, 210, 206, 180}, green{70, 118, 108, 255};
        for (int s = 0; s < segs; ++s) {
            const double a0 = -90 + s * (360.0 / segs) + 2, a1 = a0 + (360.0 / segs) - 4;
            if (s + 1 <= filled)
                s77::arc(img, cx - r, cy - r, cx + r, cy + r, a0, a1, green, 22);
            else if (s < filled && filled < s + 1) {
                const double part = a0 + (a1 - a0) * (filled - s);
                s77::arc(img, cx - r, cy - r, cx + r, cy + r, a0, part, green, 22);
                s77::arc(img, cx - r, cy - r, cx + r, cy + r, part, a1, grey, 22);
            } else
                s77::arc(img, cx - r, cy - r, cx + r, cy + r, a0, a1, grey, 22);
        }
        const int alpha = int(255 * std::max(0.0, std::min(1.0, (i - 10) / 16.0)) * (i < 138 ? 1 : std::max(0.0, (149 - i) / 11.0)));
        const int num = int(std::nearbyint(current)); // Python round(): ties to even
        text_.drawMM(img, QStringLiteral("sans"), 138, QString::number(num) + QLatin1Char('%'), cx, cy, {37, 54, 49, alpha});
        text_.drawMM(img, QStringLiteral("serif"), 46, title_, cx, cy + 110, {96, 111, 106, alpha});
        text_.drawMM(img, QStringLiteral("regular"), 28, sub_, cx, cy + 160, {96, 111, 106, alpha});
    }

    QString kind_, title_, sub_;
    s77::Text text_;
    double value_ = 72;
    bool ok_ = true;
};

// ---------------------------------------------------------------------------------------------
// Stage 84 (provisional Noto Serif Display renderer, as approved): PECETE, CHENAR, TRILOB, PSALM.
class Stage84 : public DraftEffect
{
public:
    Stage84(const GoldText &g, const DraftActor &a, const char *kind) : kind_(QString::fromLatin1(kind))
    {
        text_.g = a.live ? a.live.get() : &g;
        struct D { const char *k, *title, *sub, *ink, *acc, *sec; int size; };
        static const D defs[] = {
            {"pecete", "SF\xC3\x82NTUL NICOLAE", "Ierarh al Mirelor Lichiei", "#e8ca85", "#bc8b46", "#f3e7cb", 144},
            {"chenar", "Acatistul Bunei Vestiri", "Rug\xC4\x83" "ciune \xC8\x99i n\xC4\x83" "dejde", "#70262a", "#9b713a", "#44372b", 134},
            {"trilob", "M\xC4\x83n\xC4\x83stirea Horezu", "Tradi\xC8\x9Bie \xC8\x99i credin\xC8\x9B\xC4\x83", "#f5e7cc", "#bb9460", "#e0cba6", 137},
            {"psalm", "Doamne, miluie\xC8\x99te", "Rug\xC4\x83" "ciunea inimii", "#f8edd5", "#cfa965", "#e2c99d", 154},
        };
        for (const D &d : defs)
            if (kind_ == QLatin1String(d.k)) {
                title_ = QString::fromUtf8(d.title), sub_ = QString::fromUtf8(d.sub);
                ink_ = s77::hexInk(d.ink), acc_ = s77::hexInk(d.acc), sec_ = s77::hexInk(d.sec), size_ = d.size;
            }
        if (a.text)
            title_ = *a.text;
        if (a.secondary)
            sub_ = *a.secondary;
        ok_ = layer(title_, size_, 1400, ink_, title) && layer(sub_, 48, 1240, sec_, sub);
    }
    void draw(Rgba &f, double t) const override
    {
        if (!ok_)
            return;
        const double end = 149 / 25.0, x = 960;
        Rgba im(FW, FH);
        const double half = std::max(220.0, std::min(730.0, title.w / 2.0 + 74));
        if (kind_ == QLatin1String("pecete")) {
            for (int s : {-1, 1}) {
                trace(im, arcPts(x, 301, 53, 53, s == 1 ? -90 : 90, s == 1 ? 90 : 270), s77::cue(t, .10, .95), acc_, 3);
                trace(im, arcPts(x, 301, 44, 44, s == 1 ? 90 : -90, s == 1 ? 270 : 90), s77::cue(t, .24, 1.08), acc_, 2);
            }
            double p = s77::cue(t, .50, 1.10);
            if (p > 0) {
                s77::line(im, {{x - 19 * p, 301}, {x + 19 * p, 301}}, 6, acc_);
                s77::line(im, {{x, 301 - 19 * p}, {x, 301 + 19 * p}}, 6, acc_);
            }
            const double q = s77::cue(t, .40, 1.55);
            put(im, reveal(title, q, false, true), x, 506, q);
            p = s77::cue(t, 1.13, 1.85);
            for (int s : {-1, 1}) {
                trace(im, {{x + s * 18, 637}, {x + s * half, 637}}, p, acc_, 2);
                if (p == 1)
                    diamond(im, x + s * half, 637, 7, acc_);
            }
            put(im, sub, x, 709, s77::cue(t, 1.35, 2.0));
        } else if (kind_ == QLatin1String("chenar")) {
            for (double y : {330.0, 729.0}) {
                const double p = s77::cue(t, .10, 1.38), length = 2 * half;
                for (double phase : {0.0, kPi}) {
                    std::vector<s77::Pt> pts;
                    for (int i = 0; i <= 280; ++i)
                        pts.push_back({x - half + length * i / 280, y + 13 * std::sin(phase + 2 * kPi * 7 * i / 280)});
                    if (phase != 0)
                        std::reverse(pts.begin(), pts.end());
                    trace(im, pts, p, phase == 0 ? acc_ : ink_, 3);
                }
                if (p == 1)
                    for (int s : {-1, 1})
                        diamond(im, x + s * (half + 12), y, 8, acc_);
            }
            const double q = s77::cue(t, .47, 1.62);
            put(im, reveal(title, q, true, true), x, 481);
            put(im, sub, x, 612, s77::cue(t, 1.32, 2.0));
        } else if (kind_ == QLatin1String("trilob")) {
            const double r = std::min(half, 690.0), cy = 417;
            std::vector<s77::Pt> pts = {{x - r, 676}, {x - r, cy}};
            for (int i = 0; i <= 160; ++i) {
                const double s3 = std::sin(3 * kPi * i / 160);
                pts.push_back({x - r * std::cos(kPi * i / 160), cy - 128 * std::sin(kPi * i / 160) - 35 * s3 * s3});
            }
            pts.push_back({x + r, 676});
            const size_t mid = pts.size() / 2;
            const double p = s77::cue(t, .12, 1.50);
            trace(im, {pts.begin(), pts.begin() + long(mid) + 1}, p, acc_, 4);
            trace(im, reversed({pts.begin() + long(mid), pts.end()}), p, acc_, 4);
            std::vector<s77::Pt> inset;
            for (const auto &pt : pts)
                inset.push_back({x + (pt.first - x) * .965, pt.second + 12});
            const double pi = s77::cue(t, .34, 1.70);
            trace(im, {inset.begin(), inset.begin() + long(mid) + 1}, pi, acc_, 2);
            trace(im, reversed({inset.begin() + long(mid), inset.end()}), pi, acc_, 2);
            const double q = s77::cue(t, .55, 1.72);
            put(im, title, x, 500 + pyRound(22 * (1 - q)), q);
            put(im, sub, x, 625, s77::cue(t, 1.36, 2.0));
        } else {
            const double p = s77::cue(t, .12, 1.04);
            for (int s : {-1, 1})
                trace(im, {{x + s * 15, 373}, {x + s * half, 373}}, p, acc_, 2);
            if (p > 0)
                diamond(im, x, 373, 9 * p, acc_);
            const double q = s77::cue(t, .40, 1.78);
            put(im, reveal(title, q, true, false), x, 510);
            const double sq = s77::cue(t, 1.37, 2.0);
            put(im, sub, x, 660 + pyRound(12 * (1 - sq)), sq);
        }
        s77::fade(im, s77::cue(t, 0, .2) * s77::cue(end - t, 0, .64));
        s77::copyInto(f, im, 0, 0);
    }

private:
    static std::vector<s77::Pt> reversed(std::vector<s77::Pt> v)
    {
        std::reverse(v.begin(), v.end());
        return v;
    }
    // mask(): getbbox (anchor 'la') fits max(getlength, ink width) into maxw, a 6 px margin
    bool layer(const QString &s, int size, double maxw, const s77::Ink &c, Rgba &out) const
    {
        const QString f = QStringLiteral("main");
        if (s.trimmed().isEmpty()) {
            out = Rgba(1, 1);
            return true;
        }
        TextBox b;
        for (;; --size) {
            if (size < 14)
                return false;
            b = text_.la(f, size, s);
            if (std::max(text_.length(f, size, s), double(b.right - b.left)) <= maxw)
                break;
        }
        const int asc = text_.g->ascender(f, size);
        const gold::M8 m = text_.mask(b.right - b.left + 12, b.bottom - b.top + 12, f, size, s, 6 - b.left, 6 - b.top + asc);
        out = s77::layer(m, c);
        return true;
    }
    static void put(Rgba &im, const Rgba &l, double x, double y, double p = 1)
    {
        if (p <= 0)
            return;
        Rgba c = l;
        s77::fade(c, p);
        composite(im, c, pyRound(x - l.w / 2.0), pyRound(y - l.h / 2.0));
    }
    static Rgba reveal(const Rgba &l, double p, bool axisX, bool center)
    {
        Rgba out = l;
        const int w = l.w, h = l.h;
        const int n = pyRound((axisX ? w : h) * p), o = center ? ((axisX ? w : h) - n) / 2 : 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int k = axisX ? x : y;
                if (n <= 0 || k < o || k > o + n - 1)
                    out.px(x, y)[3] = 0;
            }
        return out;
    }
    static void trace(Rgba &im, const std::vector<s77::Pt> &pts, double p, const s77::Ink &c, int width)
    {
        const std::vector<s77::Pt> out = s77::partial(pts, p);
        if (out.size() > 1)
            s77::line(im, out, width, c, true);
    }
    static void diamond(Rgba &im, double x, double y, double r, const s77::Ink &c)
    {
        s77::polygon(im, {{x, y - r}, {x + r * .65, y}, {x, y + r}, {x - r * .65, y}}, c);
    }
    static std::vector<s77::Pt> arcPts(double cx, double cy, double rx, double ry, double a, double b)
    {
        std::vector<s77::Pt> out;
        for (int i = 0; i <= 120; ++i) {
            const double ang = (a + (b - a) * i / 120) * kPi / 180;
            out.push_back({cx + rx * std::cos(ang), cy + ry * std::sin(ang)});
        }
        return out;
    }

    QString kind_, title_, sub_;
    s77::Text text_;
    s77::Ink ink_, acc_, sec_;
    int size_ = 144;
    Rgba title, sub;
    bool ok_ = false;
};

// ---------------------------------------------------------------------------------------------
inline const QStringList &stage77Kinds()
{
    static const QStringList k = {QStringLiteral("bookend"), QStringLiteral("silk"), QStringLiteral("dial"),
                                  QStringLiteral("beacon"), QStringLiteral("stackmark"), QStringLiteral("orbit"),
                                  QStringLiteral("gateway"), QStringLiteral("shear"), QStringLiteral("segment"),
                                  QStringLiteral("pecete"), QStringLiteral("chenar"), QStringLiteral("trilob"),
                                  QStringLiteral("psalm")};
    return k;
}

inline std::shared_ptr<const DraftEffect> makeStage77(const GoldText &g, const DraftActor &a)
{
    const QByteArray k = a.kind.toUtf8();
    for (const char *s : {"bookend", "silk", "dial", "beacon", "stackmark", "orbit"})
        if (k == s)
            return std::make_shared<Stage78>(g, a, s);
    for (const char *s : {"gateway", "shear", "segment"})
        if (k == s)
            return std::make_shared<Stage81>(g, a, s);
    for (const char *s : {"pecete", "chenar", "trilob", "psalm"})
        if (k == s)
            return std::make_shared<Stage84>(g, a, s);
    return nullptr;
}

} // namespace drift::scene::draft
