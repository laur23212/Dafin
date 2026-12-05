// SceneDraftStage77.h — the Stage 77–88 titles (draft1x), drawn as their scripts draw them
// (tools/scene-ref/drafts/78, 80, 81, 84 …): ImageDraw shapes written straight into RGBA images
// (no blending, as ImageDraw does on RGBA), text masks from the kept shaper, ImageDraw.text with
// Pillow's alpha-aware mask fill, alpha_composite with Pillow's integer arithmetic.
//
// Native: 77A Now Playing, 78A Bookend, 78B Silk, 78C Dial, 80A Beacon, 80B Foldline, 80C Stackmark,
// 80D Orbit, 81A Gateway, 81B Shear, 81C Segment, 82A Evergreen, 82B Frost, 82C Giftwrap, 82D Nativity
// Star, 83A Aurum, 83B Rubric, 83C Kandela, 84A Pecete, 84B Chenar, 84C Trilob, 84D Psalm, 87A Datina,
// 87B Tricolor, 87C Unire, 88C Lut. 86A Vecernie and 86B Pascha (SVG ornaments through cairosvg) are
// drawn by the reference only; their scenes wait in tools/scene-ref/scenes-pending.
#pragma once

#include "SceneDraftBase.h"
#include "SceneDraftOps.h"
#include "SceneNumpyNormal.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <array>
#include <tuple>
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
    // The actor's text engine lives as long as the effect does (the actor itself is gone once the
    // effect is built), so the effect keeps it alive here.
    std::shared_ptr<const GoldText> own;
    void bind(const GoldText &fallback, const DraftActor &a)
    {
        own = a.live;
        g = own ? own.get() : &fallback;
    }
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
        text_.bind(g, a);
        const bool is80 = kind_ == QLatin1String("beacon") || kind_ == QLatin1String("stackmark") || kind_ == QLatin1String("orbit") || kind_ == QLatin1String("foldline");
        roi_ = is80 ? std::array<int, 4>{160, 100, 1760, 980} : std::array<int, 4>{192, 168, 1728, 912};
        struct D { const char *k, *title, *sec; Rgb ink, acc; };
        static const D defs[] = {
            {"bookend", "The world is still\nfull of wonder.", "A FIELD NOTE", {247, 242, 225}, {219, 178, 111}},
            {"silk", "LET THE LIGHT IN", "A NEW WAY TO SEE", {244, 241, 231}, {162, 201, 211}},
            {"dial", "Project completed", "THE NEXT MILESTONE IS IN SIGHT", {28, 49, 43}, {38, 122, 101}},
            {"beacon", "FIND THE WAY", "A CLEARER DIRECTION", {248, 239, 219}, {232, 188, 119}},
            {"stackmark", "BUILD THE", "ONE STEP AT A TIME", {25, 32, 40}, {100, 153, 181}},
            {"orbit", "AROUND THE MOMENT", "EVERY DETAIL COUNTS", {248, 244, 234}, {221, 183, 120}},
            {"foldline", "TURN THE PAGE", "STORIES IN MOTION", {75, 46, 26}, {135, 91, 56}},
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
        const double D = 6, p = s77::cue(t, 0, roi_[0] == 160 ? .32 : .40);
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
        else if (kind_ == QLatin1String("foldline"))
            foldline(im, t);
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
        } else if (kind_ == QLatin1String("foldline")) {
            size_ = fitted(title_, QStringLiteral("serif"), 196, 1470);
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


    // --- 80B Foldline v2: one continuous screen-space crease (float32 as numpy), cv2.remap ---
    void foldline(Rgba &im, double t) const
    {
        const gold::M8 m = mask(title_, QStringLiteral("serif"), size_);
        const double x = 960 - m.w / 2.0, y = 500 - m.h / 2.0;
        const int seam = pyRound(y + .61 * m.h);
        const double depth = .48, peak = .65;
        const float radius = 24.f, shear = 13.f, mag = .024f;
        const double q = s77::cue(t, .22, 1.68), settle = s77::cue(t, 1.68, 2.12), target = peak + (depth - peak) * settle;
        const int pad = 64, ww = m.w + 2 * pad, hh = m.h + 16;
        const double front = -.30 + 1.60 * q;
        const float wf = float(std::max(1, m.w)), half = float(m.w / 2.0), amountK = float(std::max(peak, 1e-6));
        const float ink[3] = {float(inkC_.r), float(inkC_.g), float(inkC_.b)}, light[3] = {173, 122, 70}, dark[3] = {33, 20, 13};
        const double alpha = s77::cue(t, 0, .36);
        Rgba tl(ww, hh);
        const auto src = [&](int sx, int sy) -> int { return (sx < 0 || sy < 0 || sx >= m.w || sy >= m.h) ? 0 : m.at(sx, sy); };
        for (int gy = 0; gy < hh; ++gy)
            for (int gx = 0; gx < ww; ++gx) {
                const float xx = float(gx) - float(pad);
                const float v = ((float(gy) - 8.f) + float(y)) - float(seam);
                float local = std::clamp(((float(front) - xx / wf) + .10f) / .20f, 0.f, 1.f);
                local = local * local * (3.f - 2.f * local);
                local = local * float(target);
                float u = v;
                for (int it = 0; it < 12; ++it) {
                    const float th = std::tanh(u / radius);
                    u -= (u - local * radius * th - v) / (1.f - local * (1.f - th * th));
                }
                const float r1 = u / float(radius * 1.35);
                const float ridge = std::exp(-.5f * (r1 * r1));
                const float amount = local / amountK;
                const float shift = shear * amount * std::tanh(u / radius);
                const float scale = 1.f + mag * amount * ridge;
                const float sx = (xx - half - shift) / scale + half, sy = u + float(seam) - float(y);
                const int X = int(std::nearbyint(double(sx * 32.f))), Y = int(std::nearbyint(double(sy * 32.f)));
                const int xi = X >> 5, yi = Y >> 5, ax = X & 31, ay = Y & 31;
                const int val = src(xi, yi) * (32 - ax) * (32 - ay) * 32 + src(xi + 1, yi) * ax * (32 - ay) * 32 + src(xi, yi + 1) * (32 - ax) * ay * 32 + src(xi + 1, yi + 1) * ax * ay * 32;
                const float warped = float(std::clamp((val + (1 << 14)) >> 15, 0, 255));
                const float upper = (1.f - std::tanh(u / 2.5f)) * .5f;
                const float l1 = (u + 5.f) / 11.f;
                const float lip = std::exp(-.5f * (l1 * l1));
                const float shadow = std::exp(-std::max(u, 0.f) / 20.f) * (1.f - upper);
                const float kl = (.52f * upper + .34f * lip) * amount, ks = .60f * shadow * amount;
                std::uint8_t *o = tl.px(gx, gy);
                for (int c = 0; c < 3; ++c) {
                    float lit = ink[c] + kl * (light[c] - ink[c]);
                    lit += ks * (dark[c] - ink[c]);
                    o[c] = std::uint8_t(std::clamp(std::nearbyint(lit), 0.f, 255.f));
                }
                o[3] = std::uint8_t(std::nearbyint(warped * float(alpha)));
            }
        if (q > 0) {
            const int RW = roi_[2] - roi_[0];
            const int cw = std::min(RW, m.w + 180), ch = 100;
            const double cx = 960 - cw / 2.0, cy = seam - 34;
            gold::M8 cast(cw, ch), hl(cw, ch);
            std::vector<double> strength(static_cast<size_t>(cw));
            for (int i = 0; i < cw; ++i) {
                const double ax = double(i) / std::max(1, cw - 1);
                double edge = std::clamp(std::min(ax, 1 - ax) / .075, 0.0, 1.0);
                edge = edge * edge * (3 - 2 * edge);
                const double fx = (i + cx - x) / std::max(1, m.w);
                double fm = std::clamp((front - fx + .10) / .20, 0.0, 1.0);
                fm = fm * fm * (3 - 2 * fm);
                strength[size_t(i)] = edge * fm * target / peak * .78;
            }
            for (int j = 0; j < ch; ++j) {
                const int yy = j - 34;
                const double h = std::exp(-.5 * std::pow((yy + 1.3) / 1.8, 2)) * .75 + std::exp(-.5 * std::pow((yy + 7) / 8.0, 2)) * .17;
                const double c = yy >= 0 ? std::exp(-std::max(yy, 0) / 15.0) * .64 : 0;
                for (int i = 0; i < cw; ++i) {
                    cast.at(i, j) = std::uint8_t(std::nearbyint(255 * c * strength[size_t(i)]));
                    hl.at(i, j) = std::uint8_t(std::nearbyint(255 * std::clamp(h * strength[size_t(i)], 0.0, 1.0)));
                }
            }
            put(im, cast, cx, cy, {108, 65, 33});
            put(im, hl, cx, cy, {255, 248, 225});
        }
        composite(im, tl, pyRound(x - pad - roi_[0]), pyRound(y - 8 - roi_[1]));
        const int ss = caption(im, t, 686, 1080);
        if (ss < 0)
            return;
        const double sw = maskWidth(sec_, QStringLiteral("small"), ss), z = s77::cue(t, 1.4, 2.1);
        for (int sign : {-1, 1})
            line(im, {{960 + sign * (sw / 2 + 32), 686}, {960 + sign * (sw / 2 + 32 + 110 * z), 686}}, s77::ink(acc_, pyRound(z * 255)), 2);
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
        text_.bind(g, a);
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
        text_.bind(g, a);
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
// Stage 82 (Christmas): a 1600 × 800 canvas placed at (160, 140); the entrance ends by 2.2 s.
namespace s77 {
// 82's textmask(): 1 px smaller while getlength > maxw (not below 12), getbbox (anchor 'la'),
// drawn on a tile `margin` px larger each side. 83/84/87 fit the ink width too (inkFit).
inline Rgba textLayer(const Text &tx, const QString &f, const QString &s, int size, double maxw, const Ink &c, int margin,
                      bool inkFit = false, int minSize = 12, int *used = nullptr)
{
    if (inkFit) {
        for (;; --size) {
            const TextBox b = tx.la(f, size, s);
            if (std::max(tx.length(f, size, s), double(b.right - b.left)) <= maxw || size <= minSize)
                break;
        }
    } else
        while (tx.length(f, size, s) > maxw && size > minSize)
            --size;
    if (used)
        *used = size;
    const TextBox b = tx.la(f, size, s);
    const int asc = tx.g->ascender(f, size);
    const gold::M8 m = tx.mask(std::max(1, b.right - b.left + 2 * margin), std::max(1, b.bottom - b.top + 2 * margin), f, size, s,
                               margin - b.left, margin - b.top + asc);
    return layer(m, c);
}
// center(): composite (faded by k) at (round(x − w/2), round(y − h/2))
inline void center(Rgba &im, const Rgba &l, double x, double y, double k = 1)
{
    if (k <= 0)
        return;
    Rgba c = l;
    fade(c, k);
    composite(im, c, pyRound(x - l.w / 2.0), pyRound(y - l.h / 2.0));
}
// np.linspace(0, 1, n) and the scripts' cubic Bézier (82's term order)
inline std::vector<Pt> bez82(Pt a, Pt b, Pt c, Pt d, int n = 100)
{
    std::vector<Pt> out;
    const double step = 1.0 / (n - 1);
    for (int i = 0; i < n; ++i) {
        const double u = i == n - 1 ? 1.0 : i * step;
        const auto f = [&](double p0, double p1, double p2, double p3) {
            return std::pow(1 - u, 3) * p0 + 3 * std::pow(1 - u, 2) * u * p1 + 3 * (1 - u) * u * u * p2 + std::pow(u, 3) * p3;
        };
        out.push_back({f(a.first, b.first, c.first, d.first), f(a.second, b.second, c.second, d.second)});
    }
    return out;
}
// ImageDraw.rounded_rectangle(box, radius, fill, outline, width)
inline void roundedRectangleOutline(Rgba &im, int l, int t, int r, int b, double radius, const Ink &fill, const Ink &outline, int w)
{
    const Rgba outer = rect(r - l + 1, b - t + 1, Rgb{}, radius), inner = rect(r - l + 1 - 2 * w, b - t + 1 - 2 * w, Rgb{}, std::max(0.0, radius - w));
    for (int y = 0; y < outer.h; ++y)
        for (int x = 0; x < outer.w; ++x) {
            if (!outer.px(x, y)[3])
                continue;
            const int ix = x - w, iy = y - w;
            const bool in = ix >= 0 && iy >= 0 && ix < inner.w && iy < inner.h && inner.px(ix, iy)[3];
            set(im, l + x, t + y, in ? fill : outline);
        }
}
} // namespace s77

class Stage82 : public DraftEffect
{
public:
    Stage82(const GoldText &g, const DraftActor &a, const char *kind) : kind_(QString::fromLatin1(kind))
    {
        text_.bind(g, a);
        struct D { const char *k, *title, *sub; s77::Ink ink, acc, sec; };
        static const D defs[] = {
            {"evergreen", "Merry Christmas", "May your days be merry and bright", {246, 237, 214, 255}, {215, 183, 116, 255}, {96, 146, 112, 255}},
            {"frost", "Winter wishes", "WARM HEARTS  \xC2\xB7  SNOWY NIGHTS", {227, 243, 250, 255}, {145, 194, 221, 255}, {0, 0, 0, 255}},
            {"giftwrap", "Merry & bright", "Wishing you a joyful Christmas", {255, 244, 221, 255}, {226, 188, 121, 255}, {165, 48, 62, 255}},
            {"nativitystar", "Christ is born!", "Glorify Him!", {249, 240, 217, 255}, {223, 183, 99, 255}, {0, 0, 0, 255}},
        };
        for (const D &d : defs)
            if (kind_ == QLatin1String(d.k))
                title_ = QString::fromUtf8(d.title), sub_ = QString::fromUtf8(d.sub), ink_ = d.ink, acc_ = d.acc, sec_ = d.sec;
        if (a.text)
            title_ = *a.text;
        if (a.secondary)
            sub_ = *a.secondary;
        const auto L = [&](const char *f, int size, double maxw, const s77::Ink &c) { return s77::textLayer(text_, QString::fromLatin1(f), title_, size, maxw, c, 4); };
        const auto S = [&](const char *f, int size, double maxw, const s77::Ink &c) { return s77::textLayer(text_, QString::fromLatin1(f), sub_, size, maxw, c, 4); };
        if (kind_ == QLatin1String("evergreen"))
            title = L("italic", 148, 1370, ink_), sub = S("sans", 37, 1300, acc_);
        else if (kind_ == QLatin1String("frost"))
            frostData(), sub = S("sans", 37, 1220, acc_);
        else if (kind_ == QLatin1String("giftwrap"))
            title = L("bold", 116, 1250, ink_), sub = S("italic", 44, 1290, acc_);
        else
            title = L("serif", 142, 1360, ink_), sub = S("italic", 57, 1180, acc_);
    }
    void draw(Rgba &f, double t) const override
    {
        const double local = std::min(t, 2.2);
        Rgba im(W, H);
        if (kind_ == QLatin1String("evergreen"))
            evergreen(im, local);
        else if (kind_ == QLatin1String("frost"))
            frost(im, local);
        else if (kind_ == QLatin1String("giftwrap"))
            giftwrap(im, local);
        else
            star(im, local);
        s77::fade(im, s77::cue(t, 0, .24) * (1 - s77::cue(t, 6 - .64, 6 - 1 / 25.0)));
        s77::copyInto(f, im, 160, 140);
    }

private:
    static constexpr int W = 1600, H = 800;
    static void drawPath(Rgba &im, const std::vector<s77::Pt> &p, const s77::Ink &c, int w, double k)
    {
        const std::vector<s77::Pt> pp = s77::partial(p, clamp01(k));
        if (pp.size() > 1)
            s77::line(im, pp, w, c, true);
    }
    static void diamond(Rgba &im, double x, double y, double r, const s77::Ink &c, double ratio = 1)
    {
        s77::polygon(im, {{x, y - r}, {x + r * .34 * ratio, y}, {x, y + r}, {x - r * .34 * ratio, y}}, c);
    }

    void evergreen(Rgba &im, double t) const
    {
        const s77::Ink berry{179, 66, 59, 255}, light{134, 172, 140, 255};
        const double p = s77::cue(t, .12, 1.72);
        gold::NumpyRng rng(8204);
        for (int side : {-1, 1}) {
            const std::vector<s77::Pt> pts = s77::bez82({800, 537}, {800.0 + side * 155, 565}, {800.0 + side * 365, 572}, {800.0 + side * 560, 464});
            drawPath(im, pts, acc_, 3, p);
            for (int j = 4; j < 96; j += 3) {
                const double u = j / 99.0, q = s77::cue(p, u, std::min(1.0, u + .13));
                const double x = pts[size_t(j)].first, y = pts[size_t(j)].second;
                for (int k : {-1, 1}) {
                    const double dx = side * (21 + 19 * (1 - u) + (-8 + 16 * rng.nextDouble()));
                    const double dy = k * (25 + 34 * (1 - u) + (-8 + 16 * rng.nextDouble()));
                    if (q > 0)
                        s77::line(im, {{x, y}, {x + dx * q, y + dy * q}}, 3, (j + k) % 3 ? sec_ : light);
                }
                if (j == 19 || j == 43 || j == 70)
                    for (int a = 0; a < 3; ++a) {
                        const double ang = a * 2.15 + side * .4, rr = 7 * q, xx = x + std::cos(ang) * 13, yy = y + std::sin(ang) * 13 - 10;
                        if (rr > 0)
                            s77::ellipse(im, xx - rr, yy - rr, xx + rr, yy + rr, berry);
                    }
            }
        }
        const double tq = s77::cue(t, .38, 1.48);
        s77::center(im, title, 800, 330 + 18 * (1 - tq), tq);
        s77::center(im, sub, 800, 438, s77::cue(t, 1.12, 1.9));
        const double q = s77::cue(t, 1.32, 1.9);
        if (q > 0)
            diamond(im, 800, 537, 13 * q, acc_);
    }

    // frost_data(): seeded Voronoi crystal cells over the title mask (float32 distances, as numpy)
    void frostData()
    {
        const Rgba t = s77::textLayer(text_, QStringLiteral("serif"), title_, 150, 1380, s77::Ink{255, 255, 255, 255}, 4);
        const int w = t.w, h = t.h, step = 38;
        fa_ = gold::M8(w, h);
        for (size_t i = 0; i < fa_.p.size(); ++i)
            fa_.p[i] = t.p[i * 4 + 3];
        gold::NumpyRng rng(8204);
        std::vector<std::pair<double, double>> seeds;
        for (int y = -step; y < h + step; y += step)
            for (int x = -step; x < w + step; x += step) {
                const double sx = x + (-13 + 26 * rng.nextDouble()), sy = y + (-13 + 26 * rng.nextDouble());
                seeds.push_back({sx, sy});
            }
        std::vector<float> best(size_t(w) * h, 1e9f), second(size_t(w) * h, 1e9f);
        std::vector<int> ids(size_t(w) * h, 0);
        for (size_t i = 0; i < seeds.size(); ++i) {
            const double x = seeds[i].first, y = seeds[i].second;
            const int l = std::max(0, int(x - 3 * step)), r = std::min(w, int(x + 3 * step + 1));
            const int top = std::max(0, int(y - 3 * step)), bot = std::min(h, int(y + 3 * step + 1));
            if (l >= r || top >= bot)
                continue;
            for (int yy = top; yy < bot; ++yy)
                for (int xx = l; xx < r; ++xx) {
                    const size_t k = size_t(yy) * w + xx;
                    const double dist = (xx - x) * (xx - x) + (yy - y) * (yy - y);
                    const float b = best[k], sec = second[k];
                    const bool nw = dist < double(b);
                    second[k] = float(nw ? double(b) : std::min(double(sec), dist));
                    best[k] = float(std::min(double(b), dist));
                    if (nw)
                        ids[k] = int(i);
                }
        }
        std::vector<double> fac(seeds.size());
        for (double &v : fac)
            v = -.13 + (.09 - -.13) * rng.nextDouble();
        std::vector<double> order(seeds.size());
        for (size_t i = 0; i < seeds.size(); ++i)
            order[i] = .78 * seeds[i].first / std::max(w, 1) + .22 * seeds[i].second / std::max(h, 1) + (-.055 + .11 * rng.nextDouble());
        frgb_ = Rgba(w, h);
        forder_.assign(size_t(w) * h, 0);
        const double base[3] = {double(ink_.r), double(ink_.g), double(ink_.b)}, ac[3] = {double(acc_.r), double(acc_.g), double(acc_.b)};
        for (size_t k = 0; k < ids.size(); ++k) {
            const double f = fac[size_t(ids[k])];
            const bool seam = std::sqrt(second[k]) - std::sqrt(best[k]) < 1.6f;
            for (int c = 0; c < 3; ++c) {
                double v = std::clamp(base[c] + f * (base[c] - ac[c]) * 3, 0.0, 255.0);
                if (seam)
                    v = std::clamp(v * .88 + ac[c] * .12, 0.0, 255.0);
                frgb_.p[k * 4 + size_t(c)] = std::uint8_t(v);
            }
            forder_[k] = order[size_t(ids[k])];
        }
    }
    void frost(Rgba &im, double t) const
    {
        const double q = s77::cue(t, .12, 1.86) * 1.24 - .12;
        Rgba l = frgb_;
        for (size_t k = 0; k < forder_.size(); ++k) {
            double wgt = std::clamp((q - forder_[k]) / .115, 0.0, 1.0);
            wgt = wgt * wgt * (3 - 2 * wgt);
            l.p[k * 4 + 3] = std::uint8_t(std::nearbyint(fa_.p[k] * wgt));
        }
        s77::center(im, l, 800, 355);
        s77::center(im, sub, 800, 473, s77::cue(t, 1.22, 2.0));
        const double cx = 800, cy = 198, p = s77::cue(t, .2, 1.15);
        for (int j = 0; j < 6; ++j) {
            const double a0 = kPi * j / 3 - kPi / 2, dx = std::cos(a0), dy = std::sin(a0);
            s77::line(im, {{cx, cy}, {cx + dx * 49 * p, cy + dy * 49 * p}}, 3, acc_);
            for (double z : {.55, .78}) {
                const double k = clamp01((p - z) / .20), x = cx + 49 * z * dx, y = cy + 49 * z * dy;
                for (int s : {-1, 1}) {
                    const double a1 = a0 + kPi + s * kPi / 3;
                    if (k != 0)
                        s77::line(im, {{x, y}, {x + 18 * k * std::cos(a1), y + 18 * k * std::sin(a1)}}, 2, acc_);
                }
            }
        }
    }

    void giftwrap(Rgba &im, double t) const
    {
        const s77::Ink &red = sec_;
        const double half = std::max(310.0, title.w / 2.0 + 68), y = 374, height = 152, p = s77::cue(t, .28, 1.36), q = s77::cue(t, .05, .95);
        const double left = 800 - half * p, right = 800 + half * p, tail = 65 * p;
        if (p > 0) {
            for (int s : {-1, 1}) {
                const double edge = 800 + s * half * p, x2 = edge + s * tail;
                s77::polygon(im, {{edge, y - 45}, {x2, y - 31}, {x2 - s * 22, y}, {x2, y + 55}, {edge, y + 70}}, s77::Ink{111, 33, 45, 255});
                s77::polygon(im, {{edge, y - 45}, {edge - s * 19, y - 63}, {edge - s * 19, y + 63}, {edge, y + 70}}, s77::Ink{83, 24, 34, 255});
            }
            for (int j = 0; j < int(height); ++j) {
                const double u = j / (height - 1), k = .89 + .16 * std::sin(kPi * u) + .05 * std::cos(2 * kPi * u);
                const s77::Ink c{std::min(255, pyRound(red.r * k)), std::min(255, pyRound(red.g * k)), std::min(255, pyRound(red.b * k)), 255};
                s77::line(im, {{left, y - height / 2 + j}, {right, y - height / 2 + j}}, 1, c);
            }
            s77::line(im, {{left + 3, y - 65}, {right - 3, y - 65}}, 2, acc_);
            s77::line(im, {{left + 3, y + 65}, {right - 3, y + 65}}, 2, acc_);
        }
        for (int s : {-1, 1}) {
            const std::vector<s77::Pt> outer = s77::bez82({800, y - 77}, {800.0 + s * 67, y - 182}, {800.0 + s * 230, y - 214}, {800.0 + s * 216, y - 120}, 65);
            const std::vector<s77::Pt> back = s77::bez82(outer.back(), {800.0 + s * 195, y - 68}, {800.0 + s * 66, y - 78}, {800, y - 77}, 65);
            std::vector<s77::Pt> loop = outer;
            loop.insert(loop.end(), back.begin() + 1, back.end());
            std::vector<s77::Pt> inner = s77::bez82({800, y - 77}, {800.0 + s * 100, y - 149}, {800.0 + s * 196, y - 167}, {800.0 + s * 184, y - 123}, 65);
            const std::vector<s77::Pt> innerback = s77::bez82(inner.back(), {800.0 + s * 158, y - 101}, {800.0 + s * 55, y - 93}, {800, y - 77}, 65);
            inner.insert(inner.end(), innerback.begin() + 1, innerback.end());
            Rgba full(W, H);
            s77::polygon(full, loop, red);
            s77::polygon(full, inner, s77::Ink{96, 24, 38, 255});
            s77::line(full, outer, 3, s77::Ink{229, 145, 145, 255}, true);
            s77::line(full, back, 4, s77::Ink{102, 30, 44, 255}, true);
            s77::polygon(full, {{800, y - 79}, {800.0 + s * 90, y - 119}, {800.0 + s * 57, y - 78}}, s77::Ink{194, 77, 88, 255});
            s77::polygon(full, {{800, y - 76}, {800.0 + s * 18, y - 99}, {800.0 + s * 104, y - 111}, {800.0 + s * 153, y - 83}, {800.0 + s * 128, y - 88}, {800.0 + s * 138, y - 68}, {800.0 + s * 80, y - 81}},
                         s77::Ink{139, 36, 51, 255});
            const double edge = 800 + s * 240 * q;
            gold::M8 crop(W, H);
            s77::rectangle(crop, std::min(edge, 800.0), y - 245, std::max(edge, 800.0), y - 55, 255);
            for (size_t k = 0; k < crop.p.size(); ++k)
                full.p[k * 4 + 3] = std::uint8_t(full.p[k * 4 + 3] * crop.p[k] / 255);
            composite(im, full, 0, 0);
        }
        if (q > 0)
            s77::roundedRectangleOutline(im, 780, int(y - 96), 820, int(y - 61), 11, red, acc_, 2);
        const int tx = pyRound(800 - title.w / 2.0), ty = pyRound(y - title.h / 2.0);
        gold::M8 mask(title.w, title.h);
        s77::rectangle(mask, std::max(0.0, left - tx), 0, std::min(double(title.w), right - tx), title.h, 255);
        Rgba temp = title;
        for (size_t k = 0; k < mask.p.size(); ++k)
            temp.p[k * 4 + 3] = std::uint8_t(temp.p[k * 4 + 3] * mask.p[k] / 255);
        const double k = s77::cue(t, .68, 1.5);
        if (k > 0) {
            s77::fade(temp, k);
            composite(im, temp, tx, ty);
        }
        s77::center(im, sub, 800, 519, s77::cue(t, 1.3, 1.93));
    }

    void star(Rgba &im, double t) const
    {
        const double p = s77::cue(t, .08, 1.48);
        const std::vector<s77::Pt> pp = s77::partial(s77::bez82({230, 260}, {510, 48}, {990, 80}, {800, 205}, 150), p);
        if (pp.size() > 1)
            for (size_t i = 1; i < pp.size(); ++i) {
                const double u = double(i) / double(pp.size() - 1);
                const int a = pyRound(180 * u * s77::cue(t, .08, .42) * (1 - s77::cue(t, 1.45, 2.04)));
                s77::line(im, {pp[i - 1], pp[i]}, std::max(1, pyRound(4 * u)), s77::Ink{acc_.r, acc_.g, acc_.b, a});
            }
        if (!pp.empty()) {
            const double x = pp.back().first, y = pp.back().second, k = s77::cue(t, .08, .5), size = (28 + 28 * s77::cue(t, .88, 1.48)) * k;
            std::vector<s77::Pt> pts;
            for (int j = 0; j < 16; ++j) {
                const double a = j * kPi / 8 - kPi / 2;
                const double r = j % 2 == 0 ? size * (j % 8 == 0 ? 1.55 : (j % 4 == 0 ? .9 : .48)) : size * .17;
                pts.push_back({x + std::cos(a) * r, y + std::sin(a) * r});
            }
            s77::polygon(im, pts, acc_);
            s77::ellipse(im, x - 5 * k, y - 5 * k, x + 5 * k, y + 5 * k, ink_);
        }
        const double p2 = s77::cue(t, .72, 1.72);
        const int x0 = pyRound(800 - title.w / 2.0), y0 = pyRound(365 - title.h / 2.0), dy = pyRound(36 * (1 - p2));
        if (p2 > 0) {
            Rgba clip(title.w, title.h), tl = title;
            s77::fade(tl, p2);
            composite(clip, tl, 0, dy);
            composite(im, clip, x0, y0);
        }
        s77::center(im, sub, 800, 487, s77::cue(t, 1.36, 2.08));
        const double q = s77::cue(t, 1.5, 2.05), tw = std::min(455.0, sub.w / 2.0 + 90);
        if (q > 0)
            for (int s : {-1, 1})
                s77::line(im, {{800 + s * tw, 487}, {800 + s * (tw + 120 * q), 487}}, 2, acc_);
    }

    QString kind_, title_, sub_;
    s77::Text text_;
    s77::Ink ink_, acc_, sec_;
    Rgba title, sub, frgb_;
    gold::M8 fa_;
    std::vector<double> forder_;
};


// ---------------------------------------------------------------------------------------------
// Stage 83 (Orthodox): AURUM, RUBRIC, KANDELA on the 1600 × 800 canvas at (160, 140).
namespace s77 {
// 83's bez(): (1−u)³a + 3u(1−u)²b + 3u²(1−u)c + u³d over np.linspace(0, 1, n)
inline std::vector<Pt> bez83(Pt a, Pt b, Pt c, Pt d, int n = 65)
{
    std::vector<Pt> out;
    const double step = 1.0 / (n - 1);
    for (int i = 0; i < n; ++i) {
        const double u = i == n - 1 ? 1.0 : i * step;
        const auto f = [&](double p0, double p1, double p2, double p3) {
            return std::pow(1 - u, 3) * p0 + 3 * u * std::pow(1 - u, 2) * p1 + 3 * u * u * (1 - u) * p2 + std::pow(u, 3) * p3;
        };
        out.push_back({f(a.first, b.first, c.first, d.first), f(a.second, b.second, c.second, d.second)});
    }
    return out;
}
// Image.resize((ow, oh), LANCZOS) of an RGBA image: premultiplied, horizontal pass then vertical,
// Pillow's 22-bit fixed-point weights.
inline Rgba resizeLanczos(const Rgba &src, int ow, int oh)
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
    Rgba pre = src;
    for (size_t i = 0; i < pre.p.size(); i += 4)
        for (int c = 0; c < 3; ++c) {
            const int tmp = pre.p[i + size_t(c)] * pre.p[i + 3] + 128;
            pre.p[i + size_t(c)] = std::uint8_t(((tmp >> 8) + tmp) >> 8);
        }
    Rgba hz(ow, src.h);
    std::vector<int> k;
    int xmin = 0;
    for (int x = 0; x < ow; ++x) {
        taps(x, src.w, ow, k, xmin);
        for (int y = 0; y < src.h; ++y)
            for (int c = 0; c < 4; ++c) {
                long long ss = 1LL << (lanczos3::kBits - 1);
                for (size_t j = 0; j < k.size(); ++j)
                    ss += (long long)pre.px(xmin + int(j), y)[c] * k[j];
                hz.px(x, y)[c] = lanczos3::clip8(ss);
            }
    }
    Rgba out(ow, oh);
    for (int y = 0; y < oh; ++y) {
        taps(y, src.h, oh, k, xmin);
        for (int x = 0; x < ow; ++x)
            for (int c = 0; c < 4; ++c) {
                long long ss = 1LL << (lanczos3::kBits - 1);
                for (size_t j = 0; j < k.size(); ++j)
                    ss += (long long)hz.px(x, xmin + int(j))[c] * k[j];
                out.px(x, y)[c] = lanczos3::clip8(ss);
            }
    }
    for (size_t i = 0; i < out.p.size(); i += 4) {
        const int a = out.p[i + 3];
        if (a == 0 || a == 255)
            continue;
        for (int c = 0; c < 3; ++c)
            out.p[i + size_t(c)] = std::uint8_t(std::min(255, 255 * out.p[i + size_t(c)] / a));
    }
    return out;
}
// Image.transform(size, AFFINE, c, BICUBIC) of an 8-bit plane (Geometry.c's bicubic filter; the
// same as SceneDraftCreative.h's cr::affineBicubic, kept here so this header stands alone)
inline gold::M8 affineBicubic(const gold::M8 &in, int ow, int oh, const double c[6])
{
    gold::M8 out(ow, oh);
    const auto cubic = [](double v1, double v2, double v3, double v4, double d) {
        const double p1 = v2, p2 = -v1 + v3, p3 = 2 * (v1 - v2) + v3 - v4, p4 = -v1 + v2 - v3 + v4;
        return p1 + d * (p2 + d * (p3 + d * p4));
    };
    for (int y = 0; y < oh; ++y)
        for (int x = 0; x < ow; ++x) {
            const double xo = x + 0.5, yo = y + 0.5;
            double xin = c[0] * xo + c[1] * yo + c[2], yin = c[3] * xo + c[4] * yo + c[5];
            if (xin < 0.0 || xin >= in.w || yin < 0.0 || yin >= in.h)
                continue;
            xin -= 0.5, yin -= 0.5;
            int xi = int(std::floor(xin)), yi = int(std::floor(yin));
            const double dx = xin - xi, dy = yin - yi;
            --xi, --yi;
            int xs[4];
            for (int k = 0; k < 4; ++k)
                xs[k] = std::clamp(xi + k, 0, in.w - 1);
            const auto row = [&](int yy) { return cubic(in.at(xs[0], yy), in.at(xs[1], yy), in.at(xs[2], yy), in.at(xs[3], yy), dx); };
            const double v1 = row(std::clamp(yi, 0, in.h - 1));
            const double v2 = yi + 1 >= 0 && yi + 1 < in.h ? row(yi + 1) : v1;
            const double v3 = yi + 2 >= 0 && yi + 2 < in.h ? row(yi + 2) : v2;
            const double v4 = yi + 3 >= 0 && yi + 3 < in.h ? row(yi + 3) : v3;
            const double v = cubic(v1, v2, v3, v4, dy);
            out.at(x, y) = v <= 0 ? 0 : (v >= 255 ? 255 : std::uint8_t(v));
        }
    return out;
}
// Image.rotate(angle, BICUBIC, expand=False, center=(cx, cy)) of an RGBA image (premultiplied)
inline Rgba rotateAbout(const Rgba &src, double angleDeg, double cx, double cy)
{
    angleDeg = std::fmod(angleDeg, 360.0);
    if (angleDeg < 0)
        angleDeg += 360.0;
    const double a = -angleDeg * kPi / 180.0;
    const auto r15 = [](double v) { return std::nearbyint(v * 1e15) / 1e15; };
    double m[6] = {r15(std::cos(a)), r15(std::sin(a)), 0.0, r15(-std::sin(a)), r15(std::cos(a)), 0.0};
    m[2] = m[0] * -cx + m[1] * -cy + cx, m[5] = m[3] * -cx + m[4] * -cy + cy;
    Rgba in = src;
    premultiply(in);
    Rgba out(src.w, src.h);
    for (int k = 0; k < 4; ++k) {
        gold::M8 ch(src.w, src.h);
        for (size_t i = 0; i < ch.p.size(); ++i)
            ch.p[i] = in.p[i * 4 + size_t(k)];
        const gold::M8 o = affineBicubic(ch, src.w, src.h, m);
        for (size_t i = 0; i < o.p.size(); ++i)
            out.p[i * 4 + size_t(k)] = o.p[i];
    }
    unpremultiply(out);
    return out;
}
inline double interp(double x, const std::vector<double> &xp, const std::vector<double> &fp)
{
    if (x <= xp.front())
        return fp.front();
    if (x >= xp.back())
        return fp.back();
    size_t i = 1;
    while (xp[i] < x)
        ++i;
    const double s = (fp[i] - fp[i - 1]) / (xp[i] - xp[i - 1]);
    return s * (x - xp[i - 1]) + fp[i - 1];
}
// ImageDraw.ellipse(box, outline, width) / arc on the walker
template <typename Img, typename C>
void ellipseOutline(Img &im, double l, double t, double r, double b, const C &c, int width)
{
    pil::ellipse(int(l), int(t), int(r), int(b), false, width, [&](int xl, int xr, int y) {
        for (int x = xl; x <= xr; ++x)
            set(im, x, y, c);
    });
}
} // namespace s77

class Stage83 : public DraftEffect
{
public:
    Stage83(const GoldText &g, const DraftActor &a, const char *kind) : kind_(QString::fromLatin1(kind))
    {
        text_.bind(g, a);
        struct D { const char *k, *title, *sub, *cap; s77::Ink ink, acc, sec; };
        static const D defs[] = {
            {"aurum", "Sf\xC3\xA2nta Liturghie", "Rug\xC4\x83" "ciune \xC8\x99i comuniune", "", {229, 193, 118, 255}, {190, 147, 72, 255}, {244, 231, 201, 255}},
            {"rubric", "Acatistul", "Sf\xC3\xA2ntului Nicolae", "Rug\xC4\x83" "ciune \xC8\x99i n\xC4\x83" "dejde", {54, 39, 30, 255}, {139, 38, 40, 255}, {154, 111, 58, 255}},
            {"kandela", "Rug\xC4\x83" "ciunea de sear\xC4\x83", "\xC3\x8En lini\xC8\x99te \xC8\x99i credin\xC8\x9B\xC4\x83", "", {248, 236, 210, 255}, {211, 170, 96, 255}, {151, 35, 41, 255}},
        };
        for (const D &d : defs)
            if (kind_ == QLatin1String(d.k))
                title_ = QString::fromUtf8(d.title), sub_ = QString::fromUtf8(d.sub), cap_ = QString::fromUtf8(d.cap), ink_ = d.ink, acc_ = d.acc, sec_ = d.sec;
        if (a.text)
            title_ = *a.text;
        if (a.secondary)
            sub_ = *a.secondary;
        cap_ = s77::effectString(a, "caption", cap_);
        ok_ = true;
        if (kind_ == QLatin1String("aurum")) {
            ok_ = txt(QStringLiteral("italic"), sub_, 45, 1260, sec_, sub) && gilded();
        } else if (kind_ == QLatin1String("rubric")) {
            ok_ = !title_.isEmpty() && txt(QStringLiteral("regular"), sub_, 105, 1330, ink_, sub) && txt(QStringLiteral("italic"), cap_, 39, 1260, acc_, cap);
        } else {
            ok_ = txt(QStringLiteral("regular"), title_, 112, 880, ink_, main) && txt(QStringLiteral("italic"), sub_, 43, 880, acc_, sub);
            lamp_ = lampBase();
        }
    }
    void draw(Rgba &f, double t) const override
    {
        if (!ok_ || t < 0 || t >= 6 - 1 / 25.0 - 1e-8)
            return;
        Rgba im(1600, 800);
        const double lt = std::min(t, 2.0);
        if (kind_ == QLatin1String("aurum"))
            aurum(im, lt);
        else if (kind_ == QLatin1String("rubric"))
            rubric(im, lt);
        else
            kandela(im, lt);
        s77::fade(im, s77::cue(t, 0, .12) * (1 - s77::cue(t, 6 - .64, 6 - 1 / 25.0)));
        s77::copyInto(f, im, 160, 140);
    }

private:
    // txt(): mask() fits getlength and the ink width (not below 12), margin 6; too long → refused
    bool txt(const QString &f, const QString &s, int size, double maxw, const s77::Ink &c, Rgba &out) const
    {
        int used = size;
        out = s77::textLayer(text_, f, s, size, maxw, c, 6, true, 12, &used);
        return text_.length(f, used, s) <= maxw;
    }
    static void over(Rgba &im, const Rgba &l, double x, double y, double k = 1)
    {
        if (k <= 0)
            return;
        Rgba c = l;
        s77::fade(c, k);
        composite(im, c, pyRound(x), pyRound(y));
    }
    static void center(Rgba &im, const Rgba &l, double x, double y, double k = 1) { over(im, l, x - l.w / 2.0, y - l.h / 2.0, k); }
    static void drawpath(Rgba &im, const std::vector<s77::Pt> &pts, const s77::Ink &c, int w, double p)
    {
        if (p <= 0)
            return;
        const std::vector<s77::Pt> out = p >= 1 ? pts : s77::partial(pts, p);
        if (out.size() > 1)
            s77::line(im, out, w, c, true);
    }
    static void leaf(Rgba &im, double x, double y, double angle, double length, double width, const s77::Ink &c, double p = 1)
    {
        if (p <= 0)
            return;
        const double cs = std::cos(angle), sn = std::sin(angle);
        length *= p, width *= p;
        std::vector<s77::Pt> pts;
        for (int side : {1, -1})
            for (int i = 0; i < 16; ++i) {
                const double t = side == 1 ? (i == 15 ? 1.0 : i * (1.0 / 15)) : (i == 15 ? 0.0 : 1 + i * (-1.0 / 15));
                const double u = length * t, v = side * width * std::pow(std::sin(kPi * t), .8);
                pts.push_back({x + u * cs - v * sn, y + u * sn + v * cs});
            }
        s77::polygon(im, pts, c);
    }
    static void diamond(Rgba &im, double x, double y, double r, const s77::Ink &c)
    {
        s77::polygon(im, {{x, y - r}, {x + r * .62, y}, {x, y + r}, {x - r * .62, y}}, c);
    }
    static void cross(Rgba &im, double x, double y, double r, const s77::Ink &c, double p = 1)
    {
        if (p <= 0)
            return;
        r *= p;
        std::vector<s77::Pt> pts;
        const double uv[7][2] = {{.22, .22}, {.34, .76}, {.34, 1}, {0, .88}, {-.34, 1}, {-.34, .76}, {-.22, .22}};
        for (int j = 0; j < 4; ++j) {
            const double a = j * kPi / 2;
            for (const auto &q : uv) {
                const double u = r * q[0], v = r * q[1];
                pts.push_back({x + u * std::cos(a) + v * std::sin(a), y - u * std::sin(a) + v * std::cos(a)});
            }
        }
        s77::polygon(im, pts, c);
    }

    // gilded(): the title mask, a seeded tesserae table and normal grain (default_rng(8301))
    bool gilded()
    {
        Rgba t;
        if (!txt(QStringLiteral("regular"), title_, 146, 1360, s77::Ink{255, 255, 255, 255}, t))
            return false;
        const int w = t.w, h = t.h;
        ga_ = gold::M8(w, h);
        for (size_t i = 0; i < ga_.p.size(); ++i)
            ga_.p[i] = t.p[i * 4 + 3];
        gold::NumpyRng rng(8301);
        const int tw = w / 22 + 3, th = h / 17 + 2;
        std::vector<double> table(size_t(tw) * th);
        for (double &v : table)
            v = -.12 + (.13 - -.12) * rng.nextDouble();
        std::vector<double> grain(size_t(w) * h);
        for (double &v : grain)
            v = 1.15 * gold::standardNormal(rng);
        grgb_ = Rgba(w, h);
        const double base[3] = {double(ink_.r), double(ink_.g), double(ink_.b)};
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int row = y / 17, shifted = x + (row % 2) * 9, cell = shifted / 22;
                const double v = table[size_t(row) * tw + cell];
                const bool seam = y % 17 == 0 || shifted % 22 == 0;
                const double g = grain[size_t(y) * w + x], wave = std::sin(x / 61.0 + y / 22.0) * 2;
                std::uint8_t *q = grgb_.px(x, y);
                for (int c = 0; c < 3; ++c) {
                    double r = base[c] * (1 + v) + g + wave;
                    if (seam)
                        r *= .88;
                    q[c] = std::uint8_t(std::clamp(r, 0.0, 255.0));
                }
            }
        return true;
    }
    void aurum(Rgba &im, double t) const
    {
        const double p = s77::cue(t, .15, 1.18), cx = 800, cy = 212;
        if (p > 0) {
            s77::arc(im, cx - 48, cy - 48, cx + 48, cy + 48, -90, -90 + 180 * p, acc_, 3);
            s77::arc(im, cx - 48, cy - 48, cx + 48, cy + 48, 90, 90 + 180 * p, acc_, 3);
            cross(im, cx, cy, 32, acc_, s77::cue(t, .38, 1.18));
        }
        for (int side : {-1, 1}) {
            const std::vector<s77::Pt> pts = s77::bez83({cx + side * 64, cy}, {cx + side * 155, cy - 40}, {cx + side * 240, cy + 48}, {cx + side * 338, cy - 4});
            const double q = s77::cue(t, .28, 1.5);
            drawpath(im, pts, acc_, 2, q);
            for (int j : {13, 24, 35, 46, 57}) {
                const double x = pts[size_t(j)].first, y = pts[size_t(j)].second, k = s77::cue(q, j / 64.0, std::min(1.0, j / 64.0 + .15));
                leaf(im, x, y, side == 1 ? -.85 : kPi + .85, 31, 7, acc_, k);
                if (j % 2 == 0)
                    leaf(im, x, y, side == 1 ? .85 : kPi - .85, 25, 6, acc_, k);
            }
            if (q >= 1)
                diamond(im, cx + side * 349, cy - 4, 5, acc_);
        }
        const int w = ga_.w, h = ga_.h;
        const double q = s77::cue(t, .40, 1.85), front = q * 1.22 - .10, sinq = std::sin(kPi * q);
        Rgba l(w, h);
        for (int x = 0; x < w; ++x) {
            const double xn = double(x) / std::max(1, w);
            double f = std::clamp((front - xn) / .16, 0.0, 1.0);
            f = f * f * (3 - 2 * f);
            const double band = std::exp(-std::pow((xn - front) / .045, 2)) * sinq;
            const double add[3] = {24, 19, 10};
            for (int y = 0; y < h; ++y) {
                std::uint8_t *d = l.px(x, y);
                const std::uint8_t *s = grgb_.px(x, y);
                for (int c = 0; c < 3; ++c)
                    d[c] = std::uint8_t(std::clamp(s[c] + band * add[c], 0.0, 255.0));
                d[3] = std::uint8_t(std::nearbyint(ga_.at(x, y) * f));
            }
        }
        center(im, l, 800, 386);
        const double q2 = s77::cue(t, 1.10, 1.88), length = std::min((w - 12) * .64, 720.0) * q2;
        if (length > 0) {
            s77::line(im, {{800 - length / 2, 484}, {800 + length / 2, 484}}, 2, acc_);
            diamond(im, 800, 484, 5, acc_);
        }
        center(im, sub, 800, 551, s77::cue(t, 1.26, 2.0));
    }

    void rubric(Rgba &im, double t) const
    {
        const s77::Ink &red = acc_, &gold = sec_;
        const double p = s77::cue(t, .10, 1.25);
        for (int side : {-1, 1}) {
            const std::vector<s77::Pt> pts = s77::bez83({800, 172}, {800.0 + side * 106, 121}, {800.0 + side * 238, 224}, {800.0 + side * 387, 163});
            drawpath(im, pts, gold, 3, p);
            for (int j : {8, 18, 28, 38, 48, 58}) {
                const double k = s77::cue(p, j / 64.0, std::min(1.0, j / 64.0 + .16));
                double angle = j % 20 == 8 ? -.95 : .95;
                if (side < 0)
                    angle = kPi - angle;
                leaf(im, pts[size_t(j)].first, pts[size_t(j)].second, angle, 35, 9, red, k);
            }
            const double q = s77::cue(t, .7, 1.3);
            if (q > 0)
                s77::line(im, {{800.0 + side * 401, 163}, {800 + side * (401 + 90 * q), 163}}, 2, gold);
        }
        cross(im, 800, 172, 20, red, s77::cue(t, .26, 1.0));
        const QString bold = QStringLiteral("bold");
        int size = 133;
        while (text_.length(bold, size, title_) > 1120 && size > 14)
            --size;
        const QList<uint> ucs = title_.toUcs4();
        const std::vector<char32_t> cps(ucs.begin(), ucs.end());
        const QString first = QString::fromUcs4(cps.data(), 1), rest = QString::fromUcs4(cps.data() + 1, int(cps.size()) - 1);
        const double advance = text_.length(bold, size, title_), x0 = 800 - advance / 2, baseline = 377, x1 = x0 + text_.length(bold, size, first);
        const TextBox b = text_.ls(bold, size, first);
        const double l = x0 + b.left - 23, r = x0 + b.right + 23, top = baseline + b.top - 16, bot = baseline + b.bottom + 16;
        const double q = s77::cue(t, .24, 1.28);
        for (int side : {-1, 1}) {
            const double x = side < 0 ? l : r, yy = side < 0 ? top : bot, sign = side < 0 ? 1 : -1;
            drawpath(im, s77::bez83({x + sign * 38, yy}, {x - sign * 16, yy - sign * 6}, {x - sign * 13, yy + sign * 43}, {x, yy + sign * 56}), gold, 2, q);
            if (q > 0)
                leaf(im, x, yy + sign * 38, side < 0 ? -kPi / 4 : 3 * kPi / 4, 18, 4, red, q);
        }
        Rgba line(1600, 250);
        const auto put = [&](const QString &s, double x, const s77::Ink &c) {
            if (s.isEmpty())
                return;
            const TextBox tb = text_.ls(bold, size, s);
            const int ox = int(x) + tb.left - 2, oy = 160 + tb.top - 2;
            const gold::M8 m = text_.mask(tb.right - tb.left + 6, tb.bottom - tb.top + 6, bold, size, s, x - ox, 160 - oy);
            s77::fillMask(line, m, ox, oy, c);
        };
        put(first, pyRound(x0), red);
        put(rest, pyRound(x1), ink_);
        const double qq = s77::cue(t, .42, 1.52);
        for (int y = 0; y < 250; ++y) {
            const double k = std::clamp((qq * 310 - y) / 30, 0.0, 1.0);
            for (int x = 0; x < 1600; ++x) {
                std::uint8_t &a = line.px(x, y)[3];
                a = std::uint8_t(std::nearbyint(a * k));
            }
        }
        over(im, line, 0, baseline - 160);
        const double sq = s77::cue(t, .95, 1.8);
        center(im, sub, 800, 477 + 12 * (1 - sq), sq);
        center(im, cap, 800, 602, s77::cue(t, 1.36, 2.0));
    }

    // lamp_base(): brass and red glass drawn at 2×, then LANCZOS to 300 × 410
    Rgba lampBase() const
    {
        const int w = 300, h = 410, S = 2;
        Rgba im(w * S, h * S);
        const s77::Ink &gold = acc_, &red = sec_;
        for (int end : {76, 150, 224})
            for (int j = 0; j < 18; ++j) {
                const double u = (j + .5) / 18, x = 150 + (end - 150) * u, y = 28 + 142 * u;
                s77::ellipseOutline(im, (x - 3) * S, (y - 6) * S, (x + 3) * S, (y + 6) * S, gold, 2 * S);
            }
        s77::ellipseOutline(im, 140 * S, 12 * S, 160 * S, 32 * S, gold, 3 * S);
        Rgba bowl(w * S, h * S);
        const std::vector<double> xp = {177, 196, 226, 250, 265}, fp = {77, 74, 60, 37, 8};
        for (int yy = 0; yy < h * S; ++yy) {
            const double Y = double(yy) / S, width = s77::interp(Y, xp, fp);
            for (int xx = 0; xx < w * S; ++xx) {
                const double X = double(xx) / S, u = (X - 150) / std::max(width, 1.0);
                std::uint8_t *q = bowl.px(xx, yy);
                const double light = .65 + .35 * std::sqrt(std::max(0.0, 1 - u * u)) + .18 * std::exp(-std::pow((u + .42) / .10, 2));
                const double e = std::exp(-std::pow((X - 150) / 37, 2) - std::pow((Y - 190) / 45, 2));
                const int add[3] = {42, 26, 10}, base[3] = {red.r, red.g, red.b};
                for (int c = 0; c < 3; ++c)
                    q[c] = std::uint8_t(std::clamp(base[c] * light + e * add[c], 0.0, 255.0));
                q[3] = (Y >= 177 && Y <= 265 && std::fabs(u) <= 1) ? 255 : 0;
            }
        }
        composite(im, bowl, 0, 0);
        const struct { double y, rx, ry; } rims[4] = {{174, 82, 12}, {180, 80, 8}, {253, 36, 7}, {264, 17, 5}};
        for (const auto &e : rims) {
            const double l = (150 - e.rx) * S, t = (e.y - e.ry) * S, r = (150 + e.rx) * S, b = (e.y + e.ry) * S;
            s77::ellipse(im, l, t, r, b, s77::Ink{83, 55, 31, 255});
            s77::ellipseOutline(im, l, t, r, b, gold, 3 * S);
            s77::arc(im, (150 - e.rx + 3) * S, (e.y - e.ry + 2) * S, (150 + e.rx - 3) * S, (e.y + e.ry - 2) * S, 200, 335, s77::Ink{245, 217, 154, 255}, 2 * S);
        }
        for (int k : {-1, 1}) {
            std::vector<s77::Pt> pts = s77::bez83({150.0 + k * 71, 187}, {150.0 + k * 85, 226}, {150.0 + k * 42, 258}, {150.0 + k * 8, 264});
            for (auto &pt : pts)
                pt = {double(pyRound(pt.first * S)), double(pyRound(pt.second * S))};
            s77::line(im, pts, 3 * S, gold, true);
        }
        std::vector<s77::Pt> fin = {{136, 268}, {164, 268}, {156, 282}, {150, 296}, {144, 282}};
        for (auto &pt : fin)
            pt = {double(pyRound(pt.first * S)), double(pyRound(pt.second * S))};
        s77::polygon(im, fin, gold);
        s77::ellipse(im, 146 * S, 295 * S, 154 * S, 303 * S, gold);
        return s77::resizeLanczos(im, w, h);
    }
    void kandela(Rgba &im, double t) const
    {
        const s77::Ink &gold = acc_;
        const double p = s77::cue(t, .10, 1.30), angle = 6 * std::sin(p * kPi * 2) * (1 - p), x = 253, y = 210 - 40 * (1 - p);
        Rgba lamp = lamp_;
        const double a = s77::cue(t, .70, 1.55), cx = 150, cy = 150;
        if (a > 0) {
            Rgba flame(300, 300);
            for (int yy = 0; yy < 300; ++yy)
                for (int xx = 0; xx < 300; ++xx) {
                    const double r = std::pow((xx - cx) / 53, 2) + std::pow((yy - cy) / 72, 2);
                    const int g = int(std::nearbyint(60 * std::exp(-r) * a));
                    if (g) {
                        std::uint8_t *q = flame.px(xx, yy);
                        q[0] = 236, q[1] = 146, q[2] = 52, q[3] = std::uint8_t(g);
                    }
                }
            std::vector<s77::Pt> pts = s77::bez83({cx, cy + 18}, {cx - 26 * a, cy + 9}, {cx + 9 * a, cy - 22}, {cx + 2 * a, cy - 40 * a}, 32);
            const std::vector<s77::Pt> p2 = s77::bez83({cx + 2 * a, cy - 40 * a}, {cx + 26 * a, cy - 9}, {cx + 22 * a, cy + 13}, {cx, cy + 18}, 32);
            pts.insert(pts.end(), p2.begin(), p2.end());
            s77::polygon(flame, pts, s77::Ink{235, 153, 49, pyRound(255 * a)});
            s77::ellipse(flame, cx - 7 * a, cy - 8 * a, cx + 7 * a, cy + 14 * a, s77::Ink{255, 239, 183, pyRound(255 * a)});
            center(lamp, flame, 150, 144);
        }
        over(im, s77::rotateAbout(lamp, angle, 150, 20), x, y, p);
        const double tx = 620, q = s77::cue(t, .65, 1.72), ln = s77::cue(t, .58, 1.42);
        if (ln > 0)
            s77::line(im, {{tx - 38, 330}, {tx - 38, 330 + 158 * ln}}, 3, gold);
        over(im, main, tx + 18 * (1 - q), 353 - main.h / 2.0, q);
        over(im, sub, tx, 446 - sub.h / 2.0, s77::cue(t, 1.20, 2.0));
        const double q2 = s77::cue(t, 1.22, 1.94), rw = std::min(740, std::max(main.w, sub.w) - 12);
        if (q2 > 0) {
            s77::line(im, {{tx, 500}, {tx + rw * q2, 500}}, 2, gold);
            diamond(im, tx + rw * q2, 500, 4, gold);
        }
    }

    QString kind_, title_, sub_, cap_;
    s77::Text text_;
    s77::Ink ink_, acc_, sec_;
    Rgba sub, cap, main, grgb_, lamp_;
    gold::M8 ga_;
    bool ok_ = false;
};


// ---------------------------------------------------------------------------------------------
// Stages 87 and 88 (Romanian): DATINA (stitch), TRICOLOR (ribbon), UNIRE (rosette), LUT (paint).
class Stage87 : public DraftEffect
{
public:
    Stage87(const GoldText &g, const DraftActor &a, const char *kind) : kind_(QString::fromLatin1(kind))
    {
        text_.bind(g, a);
        struct D { const char *k, *title, *sub; int ts, ss, maxw, x, y; const char *tc, *sc, *a0, *a1, *a2; };
        static const D defs[] = {
            {"datina", "ROM\xC3\x82NIA", "\xC8\x9A" "ar\xC4\x83 de dor \xC8\x99i de suflet", 176, 55, 1420, 960, 495, "#76272d", "#44332d", "#9c3139", "#43352d", "#ba8a48"},
            {"tricolor", "La mul\xC8\x9Bi ani, Rom\xC3\xA2nia!", "1 DECEMBRIE", 141, 37, 1530, 960, 460, "#f7eddb", "#d9c7aa", "#1453a3", "#e9c347", "#c63b3e"},
            {"unire", "Marea Unire", "1 DECEMBRIE 1918", 148, 44, 1090, 1190, 470, "#d9b477", "#f0dfc1", "#c89c60", "#765039", "#e6c28a"},
            {"lut", "P\xC4\x83m\xC3\xA2nt rom\xC3\xA2nesc", "Tradi\xC8\x9Bie, suflet \xC8\x99i lumin\xC4\x83", 151, 61, 1430, 960, 470, "#264b70", "#3f5265", "#2d5477", "#88a2aa", "#a64f3f"},
        };
        const D *d = nullptr;
        for (const D &e : defs)
            if (kind_ == QLatin1String(e.k))
                d = &e;
        title_ = a.text ? *a.text : QString::fromUtf8(d->title);
        sub_ = a.secondary ? *a.secondary : QString::fromUtf8(d->sub);
        x_ = d->x, y_ = d->y, maxw_ = d->maxw;
        acc_ = {s77::hexInk(d->a0), s77::hexInk(d->a1), s77::hexInk(d->a2)};
        ok_ = layer(QStringLiteral("title"), title_, d->ts, s77::hexInk(d->tc), kind_ == QLatin1String("unire"), title)
              && layer(QStringLiteral("subtitle"), sub_, d->ss, s77::hexInk(d->sc), false, sub);
        span_ = std::max(360.0, std::min(double(maxw_), title.w + 48.0));
        n_ = std::max(3, std::min(9, 2 * pyRound((span_ / 120 - 1) / 2) + 1));
        ribbonW_ = pyRound(span_ * .88);
        freeze(2.28, 149 / 25.0 - .76);
    }
    void draw(Rgba &f, double t) const override
    {
        if (!ok_)
            return;
        const double end = 149 / 25.0, x = x_, y = y_;
        Rgba im(FW, FH);
        const double v = s77::cue(t, .18, 1.42), sp = s77::cue(t, 1.05, 1.91);
        if (kind_ == QLatin1String("datina")) {
            put(im, stitches(n_, s77::cue(t, .02, 1.60), 10), x, y - 184);
            put(im, reveal(title, v, 64), x, y + 12 * (1 - v), v);
            put(im, sub, x, y + 134, sp);
            put(im, stitches(std::max(3, n_ - 2), s77::cue(t, .70, 2.13), 7), x, y + 224);
        } else if (kind_ == QLatin1String("tricolor")) {
            const double p = s77::cue(t, .06, 1.78), q = s77::cue(t, .36, 1.56), ry = y + 154 - 115 * (1 - p);
            put(im, reveal(title, q, 64), x, y + 22 * (1 - q), q);
            put(im, ribbon(ribbonW_, p), x, ry, s77::cue(t, 0, .3));
            put(im, sub, x, y + 230, sp);
        } else if (kind_ == QLatin1String("unire")) {
            put(im, rosette(s77::cue(t, .02, 1.54)), 420, y + 37, s77::cue(t, 0, .28));
            put(im, reveal(title, v, 64), x, y, v);
            Rgba r(pyRound(span_), 14);
            const int w = pyRound((r.w - 12) * s77::cue(t, .75, 1.75));
            const s77::Ink rule = s77::hexInk("#a87945");
            s77::line(r, {{8, 7}, {8.0 + w, 7}}, 2, rule);
            s77::polygon(r, {{0, 7}, {7, 0}, {14, 7}, {7, 14}}, rule);
            put(im, r, x, y + 99, sp);
            put(im, sub, x, y + 158, sp);
        } else {
            const double q = s77::cue(t, .52, 1.66), s = s77::cue(t, 1.2, 2.1);
            put(im, reveal(title, q, 90), 960, y - 46, q);
            put(im, sub, 960, y + 77, s);
            const Rgba branch = sprig(s77::cue(t, .06, 1.72));
            put(im, branch, 960 - 275, y + 194);
            put(im, flipH(branch), 960 + 275, y + 194);
            Rgba r(170, 24);
            const double k = s77::cue(t, 1.0, 1.85);
            s77::line(r, {{85 - 65 * k, 12}, {85 + 65 * k, 12}}, 2, acc_[0]);
            s77::ellipse(r, 80, 7, 90, 17, acc_[2]);
            put(im, r, 960, y + 194, k);
        }
        s77::fade(im, s77::cue(t, 0, .2) * s77::cue(end - t, 0, .76));
        s77::copyInto(f, im, 0, 0);
    }

private:
    static void put(Rgba &im, const Rgba &l, double x, double y, double p = 1)
    {
        if (p <= 0)
            return;
        Rgba c = l;
        s77::fade(c, p);
        composite(im, c, pyRound(x - l.w / 2.0), pyRound(y - l.h / 2.0));
    }
    static Rgba reveal(const Rgba &l, double p, double feather)
    {
        if (p >= 1)
            return l;
        Rgba o = l;
        for (int x = 0; x < l.w; ++x) {
            const double a = std::fabs(x - (l.w - 1) / 2.0), q = std::clamp((p * (l.w / 2.0 + feather) - a) / feather, 0.0, 1.0);
            for (int y = 0; y < l.h; ++y) {
                std::uint8_t &al = o.px(x, y)[3];
                al = std::uint8_t(std::nearbyint(al * q));
            }
        }
        return o;
    }
    // textlayer(): 1 px smaller (not below 24) until getlength and the ink width fit; margin 12;
    // `material`: the carved-wood bevel and seeded grain of 87C
    bool layer(const QString &f, const QString &s, int size, const s77::Ink &c, bool material, Rgba &out) const
    {
        if (s.trimmed().isEmpty()) {
            out = Rgba(1, 1);
            return true;
        }
        TextBox b;
        for (;; --size) {
            if (size < 24)
                return false;
            b = text_.la(f, size, s);
            if (std::max(text_.length(f, size, s), double(b.right - b.left)) <= maxw_)
                break;
        }
        const int asc = text_.g->ascender(f, size);
        const gold::M8 m = text_.mask(b.right - b.left + 24, b.bottom - b.top + 24, f, size, s, 12 - b.left, 12 - b.top + asc);
        out = s77::layer(m, c);
        if (!material)
            return true;
        const int w = m.w, h = m.h;
        const gold::M8 soft = gaussianBlur(m, 2.0f);
        const auto sv = [&](int x, int y) { return float(soft.at(x, y)) / 255.0f; };
        gold::NumpyRng rng(87);
        const double base[3] = {double(c.r), double(c.g), double(c.b)};
        std::vector<double> noise(size_t(w) * h);
        for (double &n : noise)
            n = .012 * gold::standardNormal(rng);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const float dy = h < 2 ? 0.f : (y == 0 ? sv(x, 1) - sv(x, 0) : (y == h - 1 ? sv(x, y) - sv(x, y - 1) : (sv(x, y + 1) - sv(x, y - 1)) / 2.f));
                const float dx = w < 2 ? 0.f : (x == 0 ? sv(1, y) - sv(0, y) : (x == w - 1 ? sv(x, y) - sv(x - 1, y) : (sv(x + 1, y) - sv(x - 1, y)) / 2.f));
                const float bevel = std::clamp((-.7f * dx - dy) * 4.f, -.36f, .40f);
                const double grain = .04 * std::sin(y * .47 + std::sin(x * .023) * 2.1) + .022 * std::sin(y * 1.35 + x * .009) + noise[size_t(y) * w + x];
                std::uint8_t *q = out.px(x, y);
                for (int k = 0; k < 3; ++k)
                    q[k] = std::uint8_t(std::clamp(base[k] * (1 + grain + double(bevel)) + std::max(double(bevel), 0.0) * 24, 0.0, 255.0));
            }
        return true;
    }
    // stitches(): an eight-point stepped diamond repeat, every stitch two crossing strands, at 2×
    Rgba stitches(int n, double p, int cell) const
    {
        struct C { int x, y, k; };
        std::vector<std::pair<int, int>> cells;
        for (int y = -4; y < 5; ++y)
            for (int x = -4; x < 5; ++x) {
                const int a = std::abs(x), b = std::abs(y);
                if (a + b == 4 || (a == 0 && b <= 2) || (b == 0 && a <= 2) || (a == 1 && b == 1))
                    cells.push_back({x, y});
            }
        std::vector<C> plan;
        for (int j = -(n / 2); j < n / 2 + 1; ++j) {
            for (const auto &c : cells)
                plan.push_back({j * 12 + c.first, c.second, ((j % 2) + 2) % 2 == 0 ? 0 : 1});
            if (j < n / 2)
                for (const auto &c : {std::pair<int, int>{5, 0}, {6, 1}, {7, 0}, {6, -1}})
                    plan.push_back({j * 12 + c.first, c.second, 2});
        }
        std::sort(plan.begin(), plan.end(), [](const C &a, const C &b) {
            return std::make_tuple(std::abs(a.x), a.y, a.x) < std::make_tuple(std::abs(b.x), b.y, b.x);
        });
        const int width = (12 * n + 2) * cell, height = 12 * cell, S = 2;
        Rgba im(width * S, height * S);
        const double cx = width * S / 2.0, cy = height * S / 2.0;
        const s77::Ink shadow = s77::hexInk("#412720", 150), light = s77::hexInk("#f5dfb2", 100);
        for (size_t j = 0; j < plan.size(); ++j) {
            double v = clamp01(p * double(plan.size()) - double(j));
            v = v * v * (3 - 2 * v);
            if (v == 0)
                continue;
            const double X = cx + plan[j].x * cell * S, Y = cy + plan[j].y * cell * S, r = cell * S * .37;
            for (const auto &dd : {std::pair<int, int>{1, 1}, {-1, 1}}) {
                const double x0 = X - dd.first * r, y0 = Y - dd.second * r, x1 = x0 + 2 * dd.first * r * v, y1 = y0 + 2 * dd.second * r * v;
                s77::line(im, {{x0, y0 + 1}, {x1, y1 + 1}}, 6, shadow);
                s77::line(im, {{x0, y0}, {x1, y1}}, 5, acc_[size_t(plan[j].k)]);
                s77::line(im, {{x0, y0 - 1}, {x1, y1 - 1}}, 1, light);
            }
        }
        return s77::resizeLanczos(im, width, height);
    }
    // ribbon(): three coloured regions of one unfolding cloth band
    Rgba ribbon(int width, double p) const
    {
        const int h = 76, w = width;
        Rgba im(w + 24, h + 50);
        const double length = w * p;
        if (length <= 0)
            return im;
        const double left = 12 + (w - length) / 2, right = 12 + (w + length) / 2;
        const int n = std::max(8, pyRound(length / 3));
        std::vector<double> xs(static_cast<size_t>(n)), y(static_cast<size_t>(n)), th(static_cast<size_t>(n));
        const double step = (right - left) / (n - 1);
        for (int i = 0; i < n; ++i) {
            xs[size_t(i)] = i == n - 1 ? right : left + i * step;
            const double v = (xs[size_t(i)] - left) / length;
            y[size_t(i)] = 25 + 22 * (1 - p) * std::sin(2 * kPi * (v * 1.25 - p * .7));
            th[size_t(i)] = 48 - 9 * (1 - p) * std::cos(2 * kPi * (v - p));
        }
        const auto shaded = [&](int k, double shade) {
            const s77::Ink &c = acc_[size_t(k)];
            return s77::Ink{pyRound(std::min(255.0, c.r * shade)), pyRound(std::min(255.0, c.g * shade)), pyRound(std::min(255.0, c.b * shade)), 255};
        };
        for (int i = 0; i + 1 < n; ++i) {
            const double x0 = xs[size_t(i)], x1 = xs[size_t(i) + 1], u = (x0 + x1 - 2 * left) / (2 * length);
            const int k = std::min(2, std::max(0, int(u * 3)));
            const double shade = .98 + .20 * (1 - p) * std::cos(2 * kPi * (u * 1.25 - p * .7));
            s77::polygon(im, {{x0, y[size_t(i)]}, {x1 + 1, y[size_t(i) + 1]}, {x1 + 1, y[size_t(i) + 1] + th[size_t(i) + 1]}, {x0, y[size_t(i)] + th[size_t(i)]}}, shaded(k, shade));
        }
        if (p >= 1)
            for (int k = 0; k < 3; ++k)
                for (int row = 0; row < 48; ++row) {
                    const double shade = .91 + .105 * std::sin(kPi * (row + .5) / 48) + .018 * std::sin(row * 1.9);
                    s77::line(im, {{12.0 + pyRound(w * k / 3.0), 25.0 + row}, {12.0 + pyRound(w * (k + 1) / 3.0) - 1, 25.0 + row}}, 1, shaded(k, shade));
                }
        for (int i = 0; i + 1 < n; ++i) {
            s77::line(im, {{xs[size_t(i)], y[size_t(i)] + 2}, {xs[size_t(i) + 1], y[size_t(i) + 1] + 2}}, 2, s77::Ink{255, 247, 225, 95});
            s77::line(im, {{xs[size_t(i)], y[size_t(i)] + th[size_t(i)] - 3}, {xs[size_t(i) + 1], y[size_t(i) + 1] + th[size_t(i) + 1] - 3}}, 2, s77::Ink{20, 15, 12, 105});
        }
        return im;
    }
    // rosette(): eight carved facets growing from the centre, two rings, at 2×
    Rgba rosette(double p) const
    {
        const int size = 340, S = 2;
        Rgba im(size * S, size * S);
        const double c = size * S / 2.0;
        const auto xy = [&](double r, double a) { return s77::Pt{c + r * S * std::cos(a), c + r * S * std::sin(a)}; };
        for (int j = 0; j < 8; ++j) {
            double q = clamp01(p * 9 - j * .42);
            q = q * q * (3 - 2 * q);
            const double a = -kPi / 2 + j * kPi / 4;
            if (q <= 0)
                continue;
            const s77::Pt tip = xy(146 * q, a), v1 = xy(65 * q, a - kPi / 8), v2 = xy(65 * q, a + kPi / 8), ridge = xy(61 * q, a);
            s77::polygon(im, {{c, c}, v1, tip, ridge}, acc_[0]);
            s77::polygon(im, {{c, c}, ridge, tip, v2}, acc_[1]);
            s77::line(im, {v1, tip, v2}, 2, acc_[2]);
            for (double hh : {0.50, .72})
                s77::line(im, {xy(65 * q * hh, a - kPi / 10), xy(146 * q * hh, a), xy(65 * q * hh, a + kPi / 10)}, 2, s77::Ink{acc_[2].r, acc_[2].g, acc_[2].b, 130});
        }
        double r = 158 * S;
        s77::arc(im, c - r, c - r, c + r, c + r, -90, -90 + 360 * p, acc_[2], 3);
        r = 151 * S;
        s77::arc(im, c - r, c - r, c + r, c + r, -90, -90 + 360 * p, acc_[1], 2);
        return s77::resizeLanczos(im, size, size);
    }
    // paint_sprig(): a cobalt slip-painted branch, leaves and berries, at 2×
    Rgba sprig(double p) const
    {
        const int w = 370, h = 184, S = 2;
        Rgba im(w * S, h * S);
        const auto point = [](double u) { return s77::Pt{18 + 332 * u, 143 - 88 * u - 26 * std::sin(kPi * u)}; };
        const auto sc = [&](s77::Pt q) { return s77::Pt{q.first * S, q.second * S}; };
        const s77::Ink &co = acc_[0], &hi = acc_[1], &red = acc_[2];
        const int n = std::max(2, pyRound(100 * p));
        std::vector<double> u(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i)
            u[size_t(i)] = i == n - 1 ? p : i * (p / (n - 1));
        if (p > 0)
            for (int i = 0; i + 1 < n; ++i)
                s77::line(im, {sc(point(u[size_t(i)])), sc(point(u[size_t(i) + 1]))}, std::max(2, pyRound((9 - 6 * u[size_t(i)]) * S)), co);
        const double leaves[6] = {.17, .30, .43, .56, .69, .82};
        for (int j = 0; j < 6; ++j) {
            const double t = leaves[j];
            double q = clamp01((p - t) / .18);
            q = q * q * (3 - 2 * q);
            if (q <= 0)
                continue;
            const s77::Pt o = point(t);
            const double ang = j % 2 == 0 ? -1 : 1, nv = std::hypot(.56, ang * .83), vx = .56 / nv, vy = ang * .83 / nv, nx = -vy, ny = vx;
            const double L = (52 - 13 * t) * q, B = 13 * q;
            std::vector<s77::Pt> outline;
            for (int side : {1, -1})
                for (int i = 0; i < 24; ++i) {
                    const double r = side == 1 ? (i == 23 ? 1.0 : i * (1.0 / 23)) : (i == 23 ? 0.0 : 1 + i * (-1.0 / 23));
                    const double e = std::pow(std::sin(kPi * r), .85) * B * side;
                    outline.push_back(sc({o.first + vx * L * r + nx * e, o.second + vy * L * r + ny * e}));
                }
            s77::polygon(im, outline, co);
            s77::line(im, {sc({o.first + vx * L * .15, o.second + vy * L * .15}), sc({o.first + vx * L * .8, o.second + vy * L * .8})}, 2, hi);
        }
        const double berries[3] = {.34, .66, .92};
        for (double t : berries) {
            double q = clamp01((p - t) / .08);
            q = q * q * (3 - 2 * q);
            if (q <= 0)
                continue;
            const s77::Pt b = point(t);
            const double x = b.first + 6, y = b.second - 23, r = 6 * q;
            s77::ellipse(im, (x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S, red);
        }
        return s77::resizeLanczos(im, w, h);
    }

    QString kind_, title_, sub_;
    s77::Text text_;
    std::array<s77::Ink, 3> acc_;
    Rgba title, sub;
    double span_ = 360;
    int x_ = 960, y_ = 470, maxw_ = 1420, n_ = 3, ribbonW_ = 0;
    bool ok_ = false;
};


// ---------------------------------------------------------------------------------------------
// 77A Now Playing (30 fps): a player panel drawn at 2× and reduced with LANCZOS; the song title
// scrolls when it is wider than its window, the progress follows the song's own clock.
class Stage77 : public DraftEffect
{
public:
    Stage77(const GoldText &g, const DraftActor &a)
    {
        text_.bind(g, a);
        song_ = a.text ? *a.text : QStringLiteral("Somewhere Between the City Lights");
        artist_ = a.secondary ? *a.secondary : QStringLiteral("Dafin Sessions");
        bool ok1 = true, ok2 = true;
        length_ = s77::effectString(a, "length", QStringLiteral("222")).toDouble(&ok1);
        start_ = s77::effectString(a, "start", QStringLiteral("42")).toDouble(&ok2);
        ok_ = ok1 && ok2 && !song_.trimmed().isEmpty() && !artist_.trimmed().isEmpty() && !song_.contains(QLatin1Char('\n'))
              && !artist_.contains(QLatin1Char('\n')) && song_.size() <= 512 && artist_.size() <= 512 && length_ > 0 && length_ <= 86400
              && start_ >= 0 && start_ <= length_;
        if (!ok_)
            return;
        const QString medium = QStringLiteral("medium"), regular = QStringLiteral("regular");
        // the song strip: getbbox(anchor='lt'), drawn at (2S − min(0, l), 2S)
        const TextBox b = text_.ls(medium, 72, song_);
        textW_ = int(std::ceil(std::max(text_.length(medium, 72, song_), double(b.right)) - std::min(0, b.left))) + 8;
        strip_ = Rgba(textW_, 108);
        drawLT(strip_, medium, 72, song_, 4 - std::min(0, b.left), 4, s77::Ink{248, 247, 241, 255});
        overflow_ = textW_ > window_ * 2;
        // the artist, shortened by grapheme clusters with "…" until it fits
        QString shown = artist_;
        const QList<uint> ucs = artist_.toUcs4();
        std::vector<char32_t> cps(ucs.begin(), ucs.end());
        while (text_.length(regular, 60, shown) > window_ * 2 && !cps.empty()) {
            cps.pop_back();
            while (!cps.empty() && (cps.back() >= 0x300 && cps.back() < 0x370))
                cps.pop_back();
            shown = QString::fromUcs4(cps.data(), int(cps.size())) + QString(QChar(0x2026));
        }
        artistShown_ = shown;
    }
    void draw(Rgba &f, double t) const override
    {
        if (!ok_)
            return;
        Rgba panel = drawPanel(t);
        const double end = 8 - 1 / 30.0, a = std::min(s77::smooth(t / .4), s77::smooth((end - t) / .4));
        if (a < 1)
            s77::fade(panel, a);
        Rgba full(FW, FH);
        composite(full, panel, 175, 395);
        s77::copyInto(f, full, 0, 0);
    }

private:
    // ImageDraw.text((x, y), s, fill, anchor='lt') onto RGBA: the baseline below the ink top
    void drawLT(Rgba &im, const QString &f, int px, const QString &s, double x, double y, const s77::Ink &c) const
    {
        const TextBox b = text_.ls(f, px, s);
        const double bx = x, by = y - b.top;
        const int ox = int(std::floor(bx)) + b.left - 2, oy = int(std::floor(by)) + b.top - 2;
        const gold::M8 m = text_.mask(b.right - b.left + 6, b.bottom - b.top + 6, f, px, s, bx - ox, by - oy);
        s77::fillMask(im, m, ox, oy, c);
    }
    Rgba marquee(double t) const
    {
        Rgba im(window_ * 2, 108);
        if (!overflow_) {
            composite(im, strip_, 0, 0);
            return im;
        }
        const int period = textW_ + 116;
        const int off = ((pyRound(std::max(0.0, t - .65) * 66.0 * 2) % period) + period) % period;
        composite(im, strip_, -off, 0);
        composite(im, strip_, period - off, 0);
        const int n = 32;
        for (int y = 0; y < im.h; ++y)
            for (int i = 0; i < n; ++i) {
                const double r = i == n - 1 ? 1.0 : i * (1.0 / (n - 1));
                if (off > 0) {
                    std::uint8_t &a = im.px(i, y)[3];
                    a = std::uint8_t(a * r);
                }
                std::uint8_t &b = im.px(im.w - n + i, y)[3];
                const double rr = (n - 1 - i) == n - 1 ? 1.0 : (n - 1 - i) * (1.0 / (n - 1));
                b = std::uint8_t(b * rr);
            }
        return im;
    }
    Rgba drawPanel(double t) const
    {
        const int S = 2;
        Rgba im(650 * S, 340 * S);
        const auto pt = [&](double v) { return double(pyRound(v * S)); };
        const s77::Ink white{248, 247, 241, 255}, artist{194, 199, 196, 235}, fill{244, 244, 237, 255};
        composite(im, marquee(t), 24, 16);
        drawLT(im, QStringLiteral("regular"), 60, artistShown_, 28, 128, artist);
        std::vector<s77::Pt> st;
        for (int i = 0; i < 10; ++i) {
            const double k = i % 2 == 0 ? 1 : .44;
            st.push_back({548 + std::sin(i * kPi / 5) * 16 * k, 30 - std::cos(i * kPi / 5) * 16 * k});
        }
        st.push_back(st.front());
        for (auto &q : st)
            q = {pt(q.first), pt(q.second)};
        s77::line(im, st, pyRound(2.6 * S), white, true);
        for (int x : {600, 612, 624})
            s77::ellipse(im, pt(x - 2.7), pt(27.3), pt(x + 2.7), pt(32.7), white);
        const double elapsed = std::min(length_, start_ + std::max(0.0, t)), frac = elapsed / length_;
        const bool playing = elapsed < length_;
        s77::roundedRectangle(im, pt(14), pt(136), pt(636), pt(143), 7, s77::Ink{142, 154, 154, pyRound(255 * .47)});
        if (frac > 0) {
            Rgba fg = rect(1245, 15, Rgb{fill.r, fill.g, fill.b}, 7);
            const int n = std::min(fg.w, pyRound(622 * S * frac));
            for (int y = 0; y < fg.h; ++y)
                for (int x = n; x < fg.w; ++x)
                    fg.px(x, y)[3] = 0;
            composite(im, fg, 28, 272);
        }
        const double cy = 247;
        for (const auto &cd : {std::pair<int, int>{119, -1}, {531, 1}})
            for (int shift : {-15, 15}) {
                const double cc = cd.first + shift, dir = cd.second;
                s77::polygon(im, {{pt(cc + dir * 15), pt(cy)}, {pt(cc - dir * 13), pt(cy - 20)}, {pt(cc - dir * 13), pt(cy + 20)}}, white);
            }
        if (playing)
            for (int cx : {310, 340})
                s77::roundedRectangle(im, pt(cx - 9), pt(cy - 30), pt(cx + 9), pt(cy + 30), 4 * S, white);
        else
            s77::polygon(im, {{pt(307), pt(cy - 30)}, {pt(307), pt(cy + 30)}, {pt(355), pt(cy)}}, white);
        return s77::resizeLanczos(im, 650, 340);
    }

    QString song_, artist_, artistShown_;
    s77::Text text_;
    Rgba strip_;
    int textW_ = 0, window_ = 484;
    double length_ = 222, start_ = 42;
    bool overflow_ = false, ok_ = false;
};

// ---------------------------------------------------------------------------------------------
inline const QStringList &stage77Kinds()
{
    static const QStringList k = {QStringLiteral("nowplaying"), QStringLiteral("foldline"), QStringLiteral("bookend"), QStringLiteral("silk"), QStringLiteral("dial"),
                                  QStringLiteral("beacon"), QStringLiteral("stackmark"), QStringLiteral("orbit"),
                                  QStringLiteral("gateway"), QStringLiteral("shear"), QStringLiteral("segment"),
                                  QStringLiteral("pecete"), QStringLiteral("chenar"), QStringLiteral("trilob"),
                                  QStringLiteral("psalm"), QStringLiteral("evergreen"), QStringLiteral("frost"),
                                  QStringLiteral("giftwrap"), QStringLiteral("nativitystar"), QStringLiteral("aurum"),
                                  QStringLiteral("rubric"), QStringLiteral("kandela"), QStringLiteral("datina"),
                                  QStringLiteral("tricolor"), QStringLiteral("unire"), QStringLiteral("lut")};
    return k;
}

inline std::shared_ptr<const DraftEffect> makeStage77(const GoldText &g, const DraftActor &a)
{
    const QByteArray k = a.kind.toUtf8();
    if (k == "nowplaying")
        return std::make_shared<Stage77>(g, a);
    for (const char *s : {"bookend", "silk", "dial", "beacon", "stackmark", "orbit", "foldline"})
        if (k == s)
            return std::make_shared<Stage78>(g, a, s);
    for (const char *s : {"gateway", "shear", "segment"})
        if (k == s)
            return std::make_shared<Stage81>(g, a, s);
    for (const char *s : {"datina", "tricolor", "unire", "lut"})
        if (k == s)
            return std::make_shared<Stage87>(g, a, s);
    for (const char *s : {"aurum", "rubric", "kandela"})
        if (k == s)
            return std::make_shared<Stage83>(g, a, s);
    for (const char *s : {"evergreen", "frost", "giftwrap", "nativitystar"})
        if (k == s)
            return std::make_shared<Stage82>(g, a, s);
    for (const char *s : {"pecete", "chenar", "trilob", "psalm"})
        if (k == s)
            return std::make_shared<Stage84>(g, a, s);
    return nullptr;
}

} // namespace drift::scene::draft
