// SceneDraftCreative.h — the Stage 73–76 creative titles (draft1x), as their shared scripts draw
// them (tools/scene-ref/drafts/73, 73B, 74, 75, 76 render.py): sprites of shaped text placed and
// composited the scripts' way, ImageDraw shapes written straight into the frame, one fade out.
#pragma once

#include "SceneDraftBase.h"
#include "SceneDraftHighlights.h"
#include "SceneDraftOps.h"

#include <QDate>
#include <QJsonObject>
#include <QString>

#include <cmath>
#include <map>
#include <mutex>
#include <tuple>
#include <vector>

namespace drift::scene::draft {

namespace cr {

struct Rgba4
{
    int r = 0, g = 0, b = 0, a = 255;
};

// Image.transform(size, AFFINE, c, BICUBIC) of an 8-bit plane (Geometry.c's bicubic filter)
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

// Image.rotate(angle, BICUBIC, expand=True) of an RGBA image (transformed premultiplied)
inline Rgba rotateExpand(const Rgba &src, double angleDeg)
{
    angleDeg = std::fmod(angleDeg, 360.0);
    if (angleDeg < 0)
        angleDeg += 360.0;
    const int w = src.w, h = src.h;
    if (angleDeg == 0)
        return src;
    const double cx = w / 2.0, cy = h / 2.0, a = -angleDeg * kHlPi / 180.0;
    const auto r15 = [](double v) { return std::nearbyint(v * 1e15) / 1e15; };
    double m[6] = {r15(std::cos(a)), r15(std::sin(a)), 0.0, r15(-std::sin(a)), r15(std::cos(a)), 0.0};
    const auto tf = [&](double x, double y, double &ox, double &oy) { ox = m[0] * x + m[1] * y + m[2], oy = m[3] * x + m[4] * y + m[5]; };
    tf(-cx, -cy, m[2], m[5]);
    m[2] += cx, m[5] += cy;
    double xx[4], yy[4];
    const double cs[4][2] = {{0, 0}, {double(w), 0}, {double(w), double(h)}, {0, double(h)}};
    for (int i = 0; i < 4; ++i)
        tf(cs[i][0], cs[i][1], xx[i], yy[i]);
    const int nw = int(std::ceil(*std::max_element(xx, xx + 4)) - std::floor(*std::min_element(xx, xx + 4)));
    const int nh = int(std::ceil(*std::max_element(yy, yy + 4)) - std::floor(*std::min_element(yy, yy + 4)));
    tf(-(nw - w) / 2.0, -(nh - h) / 2.0, m[2], m[5]);
    Rgba in = src;
    premultiply(in);
    Rgba out(nw, nh);
    for (int k = 0; k < 4; ++k) {
        gold::M8 ch(w, h);
        for (size_t i = 0; i < ch.p.size(); ++i)
            ch.p[i] = in.p[i * 4 + size_t(k)];
        const gold::M8 o = affineBicubic(ch, nw, nh, m);
        for (size_t i = 0; i < o.p.size(); ++i)
            out.p[i * 4 + size_t(k)] = o.p[i];
    }
    unpremultiply(out);
    return out;
}

// d.rounded_rectangle / rectangle / ellipse / line / polygon written straight into an RGBA image
inline void put(Rgba &im, int x, int y, const Rgba4 &c)
{
    if (x < 0 || y < 0 || x >= im.w || y >= im.h)
        return;
    std::uint8_t *q = im.px(x, y);
    q[0] = std::uint8_t(c.r), q[1] = std::uint8_t(c.g), q[2] = std::uint8_t(c.b), q[3] = std::uint8_t(c.a);
}
inline void rectangle(Rgba &im, int x0, int y0, int x1, int y1, const Rgba4 &c)
{
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            put(im, x, y, c);
}
inline void roundedRectangle(Rgba &im, int x0, int y0, int x1, int y1, double radius, const Rgba4 &c)
{
    gold::M8 m(x1 - x0 + 1, y1 - y0 + 1);
    hl::roundedRectangle(m, 0, 0, m.w - 1, m.h - 1, radius, 255);
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w; ++x)
            if (m.at(x, y))
                put(im, x0 + x, y0 + y, c);
}
inline void ellipse(Rgba &im, int x0, int y0, int x1, int y1, bool fill, int width, const Rgba4 &c)
{
    pil::ellipse(x0, y0, x1, y1, fill, width, [&](int a, int b, int y) {
        for (int x = a; x <= b; ++x)
            put(im, x, y, c);
    });
}
inline void line(Rgba &im, double x0, double y0, double x1, double y1, int width, const Rgba4 &c)
{
    pil::lines({{x0, y0}, {x1, y1}}, width, im.h, [&](int x, int y) { put(im, x, y, c); });
}

} // namespace cr

class Creative : public DraftEffect
{
public:
    struct Settings
    {
        const char *kind, *text, *secondary;
        cr::Rgba4 ink, accent;
    };

    Creative(const GoldText &, const DraftActor &a, const Settings &s) : live_(a.live), kind_(QString::fromLatin1(s.kind)), ink_(s.ink), accent_(s.accent)
    {
        if (!live_)
            return;
        text_ = a.text && !a.text->isEmpty() ? *a.text : QString::fromUtf8(s.text);
        secondary_ = a.secondary ? *a.secondary : QString::fromUtf8(s.secondary);
        const auto arg = [&](const char *k, const char *def) {
            const QJsonValue v = a.effect.value(QLatin1String(k));
            return v.isString() ? v.toString() : QString::fromUtf8(def);
        };
        previous_ = arg("previous", "Standing still");
        mark_ = arg("mark", "?");
        original_ = arg("original", "120.00"), sale_ = arg("sale", "89.00"), currency_ = arg("currency", "\xE2\x82\xAC");
        rating_ = arg("rating", "4.5");
        date_ = QDate::fromString(arg("date", "2026-04-18"), Qt::ISODate);
        bool okc = false, okt = false, okv = false, okl = false;
        count_ = arg("count", "8").toInt(&okc), total_ = arg("total", "12").toInt(&okt);
        value_ = arg("value", "-18.5").toDouble(&okv), limit_ = arg("limit", "30").toDouble(&okl);
        if (kind_ == QLatin1String("tally") && (!okc || !okt || total_ < 1 || total_ > 24 || count_ < 0 || count_ > total_))
            return;
        if (kind_ == QLatin1String("balance") && (!okv || !okl || !(limit_ > 0 && limit_ <= 1e6) || std::fabs(value_) > limit_))
            return;
        if (kind_ == QLatin1String("datecard") && !date_.isValid())
            return;
        if (kind_ == QLatin1String("punctuate") && !(mark_ == QLatin1String("?") || mark_ == QLatin1String("!") || mark_ == QLatin1String(".") || mark_ == QLatin1String(":")))
            return;
        if (kind_ == QLatin1String("discount") && !money())
            return;
        if (kind_ == QLatin1String("rating")) {
            bool ok = false;
            const double v = rating_.toDouble(&ok);
            const int tenths = int(std::lround(v * 10));
            if (!ok || v < 0 || v > 5 || std::fabs(v * 10 - tenths) > 1e-9)
                return;
            ratingTenths_ = tenths;
        }
        if (kind_ == QLatin1String("initial") && text_.toUcs4().size() < 2)
            return;
        ok_ = true;
    }

    void draw(Rgba &f, double t) const override
    {
        if (!ok_)
            return;
        Rgba im(FW, FH);
        if (kind_ == QLatin1String("crossline"))
            crossline(im, t);
        else if (kind_ == QLatin1String("initial"))
            initial(im, t);
        else if (kind_ == QLatin1String("cast"))
            cast(im, t);
        else if (kind_ == QLatin1String("datecard"))
            datecard(im, t);
        else if (kind_ == QLatin1String("inkset"))
            inkset(im, t);
        else if (kind_ == QLatin1String("flipboard"))
            flipboard(im, t);
        else if (kind_ == QLatin1String("tally"))
            tally(im, t);
        else if (kind_ == QLatin1String("trackset"))
            trackset(im, t);
        else if (kind_ == QLatin1String("stamp"))
            stamp(im, t);
        else if (kind_ == QLatin1String("punctuate"))
            punctuate(im, t);
        else if (kind_ == QLatin1String("balance"))
            balance(im, t);
        else if (kind_ == QLatin1String("lens"))
            lens(im, t);
        else if (kind_ == QLatin1String("halftone"))
            halftone(im, t);
        else if (kind_ == QLatin1String("reflect"))
            reflect(im, t);
        else if (kind_ == QLatin1String("discount"))
            discount(im, t);
        else if (kind_ == QLatin1String("rating"))
            rating(im, t);
        // the shared fade out
        const double p = 1 - ease(t, 5.55, 5.96);
        if (p < 1) {
            std::uint8_t lut[256];
            for (int i = 0; i < 256; ++i)
                lut[i] = std::uint8_t(pyRound(i * p));
            for (size_t i = 3; i < im.p.size(); i += 4)
                im.p[i] = lut[im.p[i]];
        }
        composite(f, im, 0, 0);
    }

private:
    const GoldText &g() const { return *live_; }
    struct Sprite
    {
        gold::M8 m;
        TextBox b;
        double adv = 0;
    };
    using Key = std::tuple<QString, int, QString>;

    // sprite(text, role, size): the ink box of the text (anchor 'ls'), drawn into it
    const Sprite &sprite(const QString &text, const char *role, int size) const
    {
        std::lock_guard<std::mutex> lock(mu_);
        const Key k{QString::fromLatin1(role), size, text};
        auto it = cache_.find(k);
        if (it != cache_.end())
            return it->second;
        Sprite s;
        const QString R = QString::fromLatin1(role);
        s.b = g().bbox(R, size, text);
        s.m = gold::M8(std::max(1, s.b.right - s.b.left), std::max(1, s.b.bottom - s.b.top));
        g().draw(s.m, R, size, text, -s.b.left, -s.b.top);
        s.adv = g().length(R, size, text);
        if (cache_.size() > 200)
            cache_.clear();
        return cache_.emplace(k, std::move(s)).first->second;
    }
    int fit(const QString &text, const char *role, int size, int maxw) const
    {
        while (sprite(text, role, size).m.w > maxw && size > 18)
            --size;
        return size;
    }
    double length(const QString &text, int size) const { return g().length(QStringLiteral("main"), size, text); }
    // layer(im, m, x, y, color, opacity)
    static void layer(Rgba &im, const gold::M8 &m, double x, double y, const cr::Rgba4 &c, double opacity = 1)
    {
        if (opacity <= 0)
            return;
        Rgba patch(m.w, m.h);
        std::uint8_t lut[256];
        for (int i = 0; i < 256; ++i)
            lut[i] = opacity == 1 ? std::uint8_t(i) : std::uint8_t(pyRound(i * opacity));
        for (size_t i = 0; i < m.p.size(); ++i) {
            std::uint8_t *q = &patch.p[i * 4];
            q[0] = std::uint8_t(c.r), q[1] = std::uint8_t(c.g), q[2] = std::uint8_t(c.b), q[3] = lut[m.p[i]];
        }
        composite(im, patch, pyRound(x), pyRound(y));
    }
    void centered(Rgba &im, const QString &text, const char *role, int size, double cx, double cy, const cr::Rgba4 &c, double op = 1) const
    {
        const gold::M8 &m = sprite(text, role, size).m;
        layer(im, m, cx - m.w / 2.0, cy - m.h / 2.0, c, op);
    }
    static gold::M8 crop(const gold::M8 &m, int l, int t, int r, int b)
    {
        gold::M8 out(r - l, b - t);
        for (int y = 0; y < out.h; ++y)
            for (int x = 0; x < out.w; ++x)
                out.at(x, y) = m.get(x + l, y + t);
        return out;
    }
    static Rgba solid(int w, int h, const cr::Rgba4 &c)
    {
        Rgba out(w, h);
        for (size_t i = 0; i < out.p.size(); i += 4)
            out.p[i] = std::uint8_t(c.r), out.p[i + 1] = std::uint8_t(c.g), out.p[i + 2] = std::uint8_t(c.b), out.p[i + 3] = std::uint8_t(c.a);
        return out;
    }
    static cr::Rgba4 faded(const cr::Rgba4 &z, double p) { return {z.r, z.g, z.b, pyRound(z.a * p)}; }

    // ---- Stage 73 ------------------------------------------------------------------------------
    void crossline(Rgba &im, double t) const
    {
        const int size = fit(text_, "main", 112, 1250);
        const gold::M8 &m = sprite(text_, "main", size).m;
        const double x = (FW - m.w) / 2.0, y = 540 - m.h / 2.0;
        const double q = ease(t, .12, .78), gap = ease(t, .70, 1.65) * (m.w / 2.0 + 36), reach = 780 * q;
        if (reach > gap) {
            cr::rectangle(im, pyRound(960 - reach), 538, pyRound(960 - gap), 541, accent_);
            cr::rectangle(im, pyRound(960 + gap), 538, pyRound(960 + reach), 541, accent_);
        }
        const double p = ease(t, .75, 1.65);
        layer(im, m, x, y + 38 * (1 - p), ink_, p);
        centered(im, secondary_, "small", 30, 960, 690, ink_, ease(t, 1.55, 2.05));
    }
    void initial(Rgba &im, double t) const
    {
        const QString text = text_.normalized(QString::NormalizationForm_C);
        const QList<uint> cps = text.toUcs4();
        const QString first = QString::fromUcs4(reinterpret_cast<const char32_t *>(&cps[0]), 1);
        const QString rest = QString::fromUcs4(reinterpret_cast<const char32_t *>(&cps[1]), cps.size() - 1);
        const int size = fit(text, "main", 144, 1450);
        const Sprite &s1 = sprite(first, "main", size);
        const Sprite &s2 = sprite(rest, "main", size);
        const double adv = s1.adv;
        const double left = std::min(double(s1.b.left), adv + s2.b.left), right = std::max(double(s1.b.right), adv + s2.b.right);
        const double x = 960 - (left + right) / 2;
        const int baseline = 590;
        const double p = ease(t, .68, 1.55);
        const int sz = pyRound(mix(330, size, p));
        const gold::M8 &m = sprite(first, "main", sz).m;
        const double fcx = x + s1.b.left + s1.m.w / 2.0, fcy = baseline + s1.b.top + s1.m.h / 2.0;
        const double cx = mix(960, fcx, p), cy = mix(512, fcy, p);
        const cr::Rgba4 tc{pyRound(mix(accent_.r, ink_.r, p)), pyRound(mix(accent_.g, ink_.g, p)), pyRound(mix(accent_.b, ink_.b, p)),
                           pyRound(mix(accent_.a, ink_.a, p))};
        layer(im, m, cx - m.w / 2.0, cy - m.h / 2.0, tc, ease(t, .10, .5));
        const int width = pyRound(s2.m.w * ease(t, 1.55, 2.05));
        if (width > 0)
            layer(im, crop(s2.m, 0, 0, width, s2.m.h), x + adv + s2.b.left, baseline + s2.b.top, ink_);
        centered(im, secondary_, "small", 30, 960, 700, accent_, ease(t, 1.95, 2.3));
    }
    void cast(Rgba &im, double t) const
    {
        const int size = fit(text_, "main", 156, 1470);
        const gold::M8 &m = sprite(text_, "main", size).m;
        const int depth = pyRound(38 * ease(t, .65, 1.7));
        const double p = ease(t, .12, .65), x = (FW - m.w) / 2.0 - 19, y = 540 - m.h / 2.0 - 14;
        if (depth) { // the union of the glyph mask stepped along (1, .72)
            gold::M8 sh(m.w + depth, m.h + pyRound(depth * .72));
            for (int i = 0; i <= depth; ++i) {
                const int ox = i, oy = pyRound(i * .72);
                for (int yy = 0; yy < m.h; ++yy)
                    for (int xx = 0; xx < m.w; ++xx) {
                        std::uint8_t &v = sh.at(xx + ox, yy + oy);
                        v = std::max(v, m.at(xx, yy));
                    }
            }
            layer(im, sh, x, y, accent_, p);
        }
        layer(im, m, x, y, ink_, p);
        centered(im, secondary_, "small", 30, 960, 690, ink_, ease(t, 1.6, 2.15));
    }
    void datecard(Rgba &im, double t) const
    {
        static const char *months[] = {"JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE", "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};
        static const char *days[] = {"MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY", "SUNDAY"};
        const int wd = date_.dayOfWeek() - 1;
        const QString day = QStringLiteral("%1").arg(date_.day(), 2, 10, QLatin1Char('0'));
        const double p = ease(t, .18, .9);
        centered(im, day, "main", 250, 684, 526, accent_, p);
        const double q = ease(t, .45, 1.25);
        cr::rectangle(im, 904, pyRound(540 - 128 * q), 907, pyRound(540 + 128 * q), q > 0 ? ink_ : cr::Rgba4{0, 0, 0, 0});
        const auto left = [&](const QString &txt, const char *role, int size, double x, double cy, double op) {
            size = fit(txt, role, size, 520);
            const gold::M8 &m = sprite(txt, role, size).m;
            layer(im, m, x, cy - m.h / 2.0, ink_, op);
        };
        left(QString::fromLatin1(days[wd]), "small", 40, 952, 447, ease(t, .75, 1.4));
        left(QString::fromLatin1(months[date_.month() - 1]) + QLatin1Char(' ') + QString::number(date_.year()), "main", 62, 952, 520, ease(t, .95, 1.6));
        left(text_, "small", 32, 952, 595, ease(t, 1.15, 1.8));
        const char *labels = "MTWTFSS";
        for (int i = 0; i < 7; ++i) {
            const double r = ease(t, 1.35 + i * .065, 1.8 + i * .065);
            const int x = 976 + i * 64;
            if (i == wd && r > 0)
                cr::ellipse(im, x - 24, 683 - 24, x + 24, 683 + 24, true, 1, {accent_.r, accent_.g, accent_.b, pyRound(255 * r)});
            centered(im, QString(QLatin1Char(labels[i])), "small", 25, x, 683, i == wd ? cr::Rgba4{24, 37, 37, 255} : ink_, r);
        }
    }

    // ---- Stage 74 ------------------------------------------------------------------------------
    void inkset(Rgba &im, double t) const
    {
        const int size = fit(text_, "main", 154, 1510);
        const QString R = QStringLiteral("main");
        TextBox b = g().bbox(R, size, text_);
        b.left -= 2, b.top -= 2, b.right += 2, b.bottom += 2; // stroke_width=2
        gold::M8 ring(b.right - b.left, b.bottom - b.top), fill(ring.w, ring.h);
        g().draw(ring, R, size, text_, -b.left, -b.top, 2);
        g().draw(fill, R, size, text_, -b.left, -b.top);
        for (size_t i = 0; i < ring.p.size(); ++i) // the glyphs drawn over the stroke with fill 0
            ring.p[i] = blend8(0, ring.p[i], fill.p[i]);
        const double x = (FW - ring.w) / 2.0, y = 520 - ring.h / 2.0;
        const double p = ease(t, .12, .65), q = ease(t, .65, 1.65);
        const int k = pyRound(ring.h * q);
        layer(im, ring, x, y, accent_, p * (1 - q));
        if (k)
            layer(im, crop(fill, 0, ring.h - k, ring.w, ring.h), x, y + ring.h - k, ink_);
        centered(im, secondary_, "small", 32, 960, 690, accent_, ease(t, 1.55, 2.15));
    }
    void flipboard(Rgba &im, double t) const
    {
        const int size = std::min(fit(text_, "main", 134, 1280), fit(previous_, "main", 134, 1280));
        const gold::M8 &m = sprite(text_, "main", size).m;
        const gold::M8 &n = sprite(previous_, "main", size).m;
        const int w = std::max(m.w, n.w) + 100, h = 220, x = pyRound((FW - w) / 2.0), y = 410, mid = h / 2;
        const auto panel = [&](const QString &word) {
            Rgba z = solid(w, h, accent_);
            centered(z, word, "main", size, w / 2.0, h / 2.0, ink_);
            return z;
        };
        const Rgba oldp = panel(previous_), newp = panel(text_);
        Rgba z = oldp;
        const auto pasteAt = [&](const Rgba &src, int oy) {
            for (int yy = 0; yy < src.h; ++yy)
                if (oy + yy >= 0 && oy + yy < z.h)
                    std::copy_n(src.px(0, yy), size_t(src.w) * 4, z.px(0, oy + yy));
        };
        const double q = ease(t, .85, 1.35), r = ease(t, 1.35, 1.85);
        if (t >= .85) {
            pasteAt(crop(newp, 0, 0, w, mid), 0);
            int height = pyRound(mid * std::cos(q * kHlPi / 2));
            if (height > 0)
                pasteAt(resample::resize(crop(oldp, 0, 0, w, mid), w, height, resample::Filter::Bicubic), mid - height);
            height = pyRound(mid * std::sin(r * kHlPi / 2));
            if (height > 0)
                pasteAt(resample::resize(crop(newp, 0, mid, w, h), w, height, resample::Filter::Bicubic), mid);
        }
        const int seam = pyRound(100 * std::sin(kHlPi * std::max(0.0, std::min(1.0, (t - .85) / 1.0))));
        if (seam)
            composite(z, solid(w, 2, {10, 18, 20, seam}), 0, mid - 1);
        const double p = ease(t, .12, .55);
        std::uint8_t lut[256];
        for (int i = 0; i < 256; ++i)
            lut[i] = std::uint8_t(pyRound(i * p));
        for (size_t i = 3; i < z.p.size(); i += 4)
            z.p[i] = lut[z.p[i]];
        composite(im, z, x, y + pyRound(24 * (1 - p)));
        centered(im, secondary_, "small", 32, 960, 705, accent_, ease(t, 1.8, 2.2)); // 'label' is the accent
    }
    static Rgba crop(const Rgba &s, int l, int t, int r, int b) { return draft::crop(s, l, t, r, b); }
    void tally(Rgba &im, double t) const
    {
        const int n = int(std::floor(count_ * ease(t, .55, 1.85) + 1e-9));
        const double p = ease(t, .12, .55);
        centered(im, text_, "small", 43, 960, 358, ink_, p);
        centered(im, QStringLiteral("%1 / %2").arg(n).arg(total_), "main", 150, 960, 520, ink_, p);
        const int gap = 14, cell = std::min(66, int(std::floor((1320.0 - (total_ - 1) * gap) / total_)));
        const int width = total_ * cell + (total_ - 1) * gap, x = pyRound((FW - width) / 2.0);
        const cr::Rgba4 inactive{199, 210, 201, 255};
        for (int i = 0; i < total_; ++i) {
            const cr::Rgba4 &z = i < n ? accent_ : inactive;
            cr::roundedRectangle(im, x + i * (cell + gap), 661, x + i * (cell + gap) + cell - 1, 701, 7, faded(z, p));
        }
        centered(im, secondary_, "small", 30, 960, 780, ink_, ease(t, 1.75, 2.15));
    }
    void trackset(Rgba &im, double t) const
    {
        const QString text = text_.normalized(QString::NormalizationForm_C);
        const int size = fit(text, "main", 142, 1200);
        const double p = ease(t, .12, .75), q = ease(t, .35, 1.65);
        const QList<uint> cps = text.toUcs4();
        const int len = int(cps.size());
        const double track = std::min(22.0, std::max(0.0, (1530 - length(text, size)) / std::max(1, len - 1))) * (1 - q);
        std::vector<double> pos(static_cast<size_t>(len));
        double left = 1e18, right = -1e18;
        std::vector<QString> chs;
        for (int i = 0; i < len; ++i) {
            const QString ch = QString::fromUcs4(reinterpret_cast<const char32_t *>(&cps[i]), 1);
            const QString prefix = QString::fromUcs4(reinterpret_cast<const char32_t *>(cps.constData()), i + 1);
            chs.push_back(ch);
            pos[size_t(i)] = length(prefix, size) - length(ch, size) + i * track;
            const TextBox &b = sprite(ch, "main", size).b;
            left = std::min(left, pos[size_t(i)] + b.left), right = std::max(right, pos[size_t(i)] + b.right);
        }
        const double start = 960 - (left + right) / 2;
        for (int i = 0; i < len; ++i) {
            if (chs[size_t(i)].trimmed().isEmpty())
                continue;
            const Sprite &s = sprite(chs[size_t(i)], "main", size);
            layer(im, s.m, start + pos[size_t(i)] + s.b.left, 570 + s.b.top, ink_, p);
        }
        const double reach = (right - left) / 2 * ease(t, 1.25, 1.9);
        if (reach > 0)
            cr::rectangle(im, pyRound(960 - reach), 628, pyRound(960 + reach), 631, accent_);
        centered(im, secondary_, "small", 32, 960, 710, accent_, ease(t, 1.7, 2.2));
    }

    // ---- Stage 75 ------------------------------------------------------------------------------
    void stamp(Rgba &im, double t) const
    {
        const int size = fit(text_, "main", 145, 1350);
        const gold::M8 &m = sprite(text_, "main", size).m;
        const int w = m.w + 100, h = m.h + 66;
        if (stampMask_.w != w || stampMask_.h != h || stampText_ != text_) {
            gold::M8 mm(w, h);
            // rounded_rectangle((3, 3, w − 4, h − 4), radius=10, outline=255, width=5)
            gold::M8 outer(w, h), inner(w, h);
            hl::roundedRectangle(outer, 3, 3, w - 4, h - 4, 10, 255);
            hl::roundedRectangle(inner, 8, 8, w - 9, h - 9, 5, 255);
            for (size_t i = 0; i < mm.p.size(); ++i)
                mm.p[i] = outer.p[i] && !inner.p[i] ? 255 : 0;
            for (int yy = 0; yy < m.h; ++yy)
                for (int xx = 0; xx < m.w; ++xx)
                    mm.at(50 + xx, 33 + yy) = m.at(xx, yy);
            gold::NumpyRng rng(751);
            for (auto &v : mm.p)
                if (rng.nextDouble() < .022)
                    v = std::uint8_t(float(v) * .56f);
            stampMask_ = mm, stampText_ = text_;
        }
        const double p = ease(t, .12, .48), q = ease(t, .48, .84);
        const double scale = 1 + .16 * (1 - p) - .025 * std::sin(kHlPi * q), angle = -5 * (1 - p) + 1.4 * std::sin(kHlPi * q);
        if (p > 0) {
            Rgba z(w, h);
            for (size_t i = 0; i < stampMask_.p.size(); ++i) {
                std::uint8_t *o = &z.p[i * 4];
                o[0] = std::uint8_t(ink_.r), o[1] = std::uint8_t(ink_.g), o[2] = std::uint8_t(ink_.b), o[3] = std::uint8_t(pyRound(stampMask_.p[i] * p));
            }
            z = cr::rotateExpand(resample::resize(z, pyRound(w * scale), pyRound(h * scale), resample::Filter::Bicubic), angle);
            composite(im, z, pyRound(960 - z.w / 2.0), pyRound(520 - z.h / 2.0));
        }
        centered(im, secondary_, "small", 32, 960, 710, accent_, ease(t, .82, 1.45));
    }
    void punctuate(Rgba &im, double t) const
    {
        const int size = fit(text_ + mark_, "main", 154, 1510);
        const Sprite &s = sprite(text_, "main", size);
        const Sprite &n = sprite(mark_, "main", size);
        const TextBox whole = g().bbox(QStringLiteral("main"), size, text_ + mark_);
        const double left = 960 - (whole.left + whole.right) / 2.0;
        const int baseline = 570;
        const double tx = left + length(text_ + mark_, size) - length(mark_, size) + n.b.left + n.m.w / 2.0, ty = baseline + n.b.top + n.m.h / 2.0;
        const double p = ease(t, .10, .50), q = ease(t, .50, 1.42);
        const int sz = pyRound(mix(std::min(390.0, size * 2.5), size, q));
        const gold::M8 &nm = sprite(mark_, "main", sz).m;
        layer(im, nm, mix(960, tx, q) - nm.w / 2.0, mix(510, ty, q) - nm.h / 2.0, accent_, p);
        const int k = pyRound(s.m.w * ease(t, 1.42, 2.0));
        if (k)
            layer(im, crop(s.m, s.m.w - k, 0, s.m.w, s.m.h), left + s.b.left + s.m.w - k, baseline + s.b.top, ink_);
        centered(im, secondary_, "small", 33, 960, 690, accent_, ease(t, 1.95, 2.3));
    }
    void balance(Rgba &im, double t) const
    {
        const double p = ease(t, .12, .55), q = ease(t, .55, 1.85), val = value_ * q;
        const cr::Rgba4 neg{174, 78, 57, 255}, base{218, 220, 210, 255};
        const cr::Rgba4 &col = value_ >= 0 ? accent_ : neg;
        const auto fmt = [](double v) {
            if (std::fabs(v) < .05)
                return QStringLiteral("0.0%");
            return (v >= 0 ? QStringLiteral("+") : QString()) + QString::number(v, 'f', 1) + QLatin1Char('%');
        };
        centered(im, text_, "small", 45, 960, 340, ink_, p);
        centered(im, fmt(val), "main", 160, 960, 500, col, p);
        cr::roundedRectangle(im, 380, 650, 1539, 681, 4, faded(base, p));
        const int extent = pyRound(580 * std::fabs(val) / limit_);
        if (extent)
            cr::rectangle(im, val >= 0 ? 960 : 960 - extent, 650, val >= 0 ? 959 + extent : 959, 681, faded(col, p));
        cr::rectangle(im, 959, 637, 960, 649, faded(ink_, p));
        cr::rectangle(im, 959, 682, 960, 694, faded(ink_, p));
        const QString lim = QString::number(limit_, 'g', 6);
        centered(im, QStringLiteral("−") + lim + QLatin1Char('%'), "small", 30, 380, 725, ink_, p);
        centered(im, QStringLiteral("0"), "small", 30, 960, 725, ink_, p);
        centered(im, QLatin1Char('+') + lim + QLatin1Char('%'), "small", 30, 1540, 725, ink_, p);
        centered(im, secondary_, "small", 28, 960, 820, ink_, ease(t, 1.75, 2.2));
    }
    void lens(Rgba &im, double t) const
    {
        const int size = fit(text_, "main", 145, 1350);
        const gold::M8 &m = sprite(text_, "main", size).m;
        const int x = pyRound(960 - m.w / 2.0), y = pyRound(520 - m.h / 2.0);
        const double p = ease(t, .12, .55);
        layer(im, m, x, y, ink_, p);
        const double q = ease(t, .60, 1.62), show = ease(t, .52, .78) * (1 - ease(t, 1.65, 2.05));
        const int radius = pyRound(116 * show);
        const double inset = std::min(100.0, m.w / 3.0);
        const int cx = pyRound(mix(x + inset, x + m.w - inset, q)), cy = 520;
        if (radius > 2) {
            const int D = 2 * radius + 1;
            gold::M8 lm(D, D);
            pil::ellipse(0, 0, 2 * radius, 2 * radius, true, 1, [&](int a, int b, int yy) {
                for (int xx = a; xx <= b; ++xx)
                    if (xx >= 0 && yy >= 0 && xx < D && yy < D)
                        lm.at(xx, yy) = 255;
            });
            for (int yy = 0; yy < D; ++yy) // the ordinary glyphs removed inside the lens
                for (int xx = 0; xx < D; ++xx) {
                    const int X = cx - radius + xx, Y = cy - radius + yy;
                    if (X >= 0 && Y >= 0 && X < im.w && Y < im.h)
                        im.px(X, Y)[3] = std::uint8_t(im.px(X, Y)[3] * (255 - lm.at(xx, yy)) / 255);
                }
            const double fac = 1 + .40 * show;
            const double c[6] = {1 / fac, 0, cx - x - radius / fac, 0, 1 / fac, cy - y - radius / fac};
            gold::M8 z = cr::affineBicubic(m, D, D, c);
            for (size_t i = 0; i < z.p.size(); ++i)
                z.p[i] = std::uint8_t(z.p[i] * lm.p[i] / 255);
            layer(im, z, cx - radius, cy - radius, ink_, p);
            cr::ellipse(im, cx - radius, cy - radius, cx + radius, cy + radius, false, 4, {accent_.r, accent_.g, accent_.b, pyRound(255 * show)});
        }
        centered(im, secondary_, "small", 32, 960, 690, accent_, ease(t, 1.85, 2.3));
    }

    // ---- Stage 76 ------------------------------------------------------------------------------
    void halftone(Rgba &im, double t) const
    {
        const int size = fit(text_, "main", 180, 1500);
        const gold::M8 &m = sprite(text_, "main", size).m;
        const int x = pyRound(960 - m.w / 2.0), y = pyRound(520 - m.h / 2.0);
        const double p = ease(t, .12, .48), q = ease(t, .48, 1.75);
        const int step = 10, hh = m.h, ww = m.w;
        if (p != 0 && q < 1) {
            gold::M8 dot(ww, hh);
            for (int yy = 5; yy < hh; yy += step)
                for (int xx = 5; xx < ww; xx += step) {
                    double sum = 0;
                    int cnt = 0;
                    for (int j = std::max(0, yy - 4); j < std::min(hh, yy + 5); ++j)
                        for (int i = std::max(0, xx - 4); i < std::min(ww, xx + 5); ++i)
                            sum += m.at(i, j), ++cnt;
                    const double coverage = sum / cnt / 255;
                    if (coverage > .04) {
                        const double phase = std::max(0.0, std::min(1.0, (q - 0.45 * xx / std::max(1, ww)) / .55));
                        const double r = 4.3 * std::sqrt(coverage) * p * (1 - .45 * phase);
                        if (r > .3) {
                            const int v = pyRound(255 * (1 - phase));
                            pil::ellipse(pyRound(xx - r), pyRound(yy - r), pyRound(xx + r), pyRound(yy + r), true, 1, [&](int a, int b, int Y) {
                                for (int X = a; X <= b; ++X)
                                    if (X >= 0 && Y >= 0 && X < ww && Y < hh)
                                        dot.at(X, Y) = std::uint8_t(v);
                            });
                        }
                    }
                }
            layer(im, dot, x, y, accent_);
        }
        if (q > 0) {
            gold::M8 mask(ww, hh);
            const double step2 = ww > 1 ? .65 / (ww - 1) : 0;
            for (int i = 0; i < ww; ++i) {
                double r = std::clamp((q * 1.5 - (i == ww - 1 && ww > 1 ? .65 : i * step2)) / .65, 0.0, 1.0);
                r = r * r * (3 - 2 * r);
                for (int j = 0; j < hh; ++j)
                    mask.at(i, j) = std::uint8_t(std::nearbyint(m.at(i, j) * r));
            }
            layer(im, mask, x, y, ink_);
        }
        centered(im, secondary_, "small", 32, 960, 685, accent_, ease(t, 1.65, 2.25));
    }
    void reflect(Rgba &im, double t) const
    {
        const int size = fit(text_, "main", 148, 1450);
        const gold::M8 &m = sprite(text_, "main", size).m;
        const int x = pyRound(960 - m.w / 2.0), floorY = 583, y = floorY - m.h - 16;
        const double p = ease(t, .12, .85), q = ease(t, .62, 1.65);
        layer(im, m, x, pyRound(y - 45 * (1 - p)), ink_, p);
        const int rh = std::max(1, pyRound(m.h * .72));
        gold::M8 flip(m.w, m.h);
        for (int j = 0; j < m.h; ++j)
            for (int i = 0; i < m.w; ++i)
                flip.at(i, j) = m.at(i, m.h - 1 - j);
        gold::M8 refl = resample::resize(flip, m.w, rh, resample::Filter::Bicubic);
        for (int j = 0; j < rh; ++j) {
            const double lv = rh > 1 ? (j == rh - 1 ? 1.0 : j * (1.0 / (rh - 1))) : 0.0;
            const double ramp = std::pow(1 - lv, 1.7);
            for (int i = 0; i < m.w; ++i)
                refl.at(i, j) = std::uint8_t(std::nearbyint(refl.at(i, j) * ramp));
        }
        layer(im, refl, x, floorY + 16 + 45 * (1 - p), accent_, .42 * q);
        const int half = pyRound((m.w / 2.0 + 55) * ease(t, .48, 1.35));
        if (half)
            cr::line(im, 960 - half, floorY, 960 + half, floorY, 2, {accent_.r, accent_.g, accent_.b, pyRound(160 * p)});
        centered(im, secondary_, "small", 29, 960, 775, accent_, ease(t, 1.7, 2.25));
    }
    bool money() // original and sale: positive, at most two decimals; the discount rounded half up
    {
        const auto cents = [](const QString &s, long long &out) {
            static const QRegularExpression re(QStringLiteral("^\\s*(\\d+)(?:\\.(\\d{1,2}))?\\s*$"));
            const QRegularExpressionMatch mm = re.match(s);
            if (!mm.hasMatch())
                return false;
            QString frac = mm.captured(2);
            while (frac.size() < 2)
                frac += QLatin1Char('0');
            out = mm.captured(1).toLongLong() * 100 + frac.toLongLong();
            return true;
        };
        if (!cents(original_, oc_) || !cents(sale_, sc_) || oc_ <= 0 || oc_ > 10000000 || sc_ < 0 || sc_ > oc_)
            return false;
        const long long num = 1000 * (oc_ - sc_);
        pct10_ = num / oc_ + ((num % oc_) * 2 >= oc_ ? 1 : 0);
        return true;
    }
    static QString grouped2(long long c) // f'{v:,.2f}' of a value in cents
    {
        QString whole = QString::number(c / 100);
        for (int i = whole.size() - 3; i > 0; i -= 3)
            whole.insert(i, QLatin1Char(','));
        return whole + QLatin1Char('.') + QStringLiteral("%1").arg(c % 100, 2, 10, QLatin1Char('0'));
    }
    void discount(Rgba &im, double t) const
    {
        const double p = ease(t, .12, .55), q = ease(t, .55, 1.2), r = ease(t, 1.0, 1.85);
        centered(im, text_, "small", fit(text_, "small", 48, 1400), 960, 305, ink_, p);
        const QString original = currency_ + grouped2(oc_), sale = currency_ + grouped2(sc_);
        const gold::M8 &om = sprite(original, "small", 76).m;
        const int ox = pyRound(960 - om.w / 2.0), oy = 390;
        layer(im, om, ox, oy, ink_, p * .72);
        if (q != 0)
            cr::line(im, ox - 12, oy + om.h / 2, pyRound(ox - 12 + (om.w + 24) * q), oy + om.h / 2, 5, {accent_.r, accent_.g, accent_.b, 255});
        centered(im, sale, "main", fit(sale, "main", 164, 1400), 960, 565, ink_, r);
        const QString label = QStringLiteral("SAVE %1.%2%").arg(pct10_ / 10).arg(pct10_ % 10);
        const gold::M8 &bm = sprite(label, "small", 42).m;
        const int bw = bm.w + 58, bh = bm.h + 32, bx = pyRound(960 - bw / 2.0), by = 690;
        const double k = ease(t, 1.65, 2.25);
        if (k != 0) {
            cr::roundedRectangle(im, bx, by, bx + bw, by + bh, 8, {accent_.r, accent_.g, accent_.b, pyRound(255 * k)});
            layer(im, bm, bx + 29, by + 16, {248, 245, 234, 255}, k);
        }
        centered(im, secondary_, "small", 28, 960, 825, ink_, ease(t, 1.85, 2.25));
    }
    void rating(Rgba &im, double t) const
    {
        const double p = ease(t, .12, .55), q = ease(t, .55, 1.95), vis = ratingTenths_ / 10.0 * q;
        centered(im, text_, "small", fit(text_, "small", 52, 1400), 960, 315, ink_, p);
        centered(im, QString::number(vis, 'f', 1) + QStringLiteral(" / 5"), "main", 136, 960, 485, ink_, p);
        if (star_.empty()) {
            star_ = gold::M8(107, 107);
            std::vector<std::array<int, 2>> pts;
            for (int j = 0; j < 10; ++j) {
                const double angle = -kHlPi / 2 + j * kHlPi / 5, rad = j % 2 == 0 ? 51 : 23;
                pts.push_back({int(53 + rad * std::cos(angle)), int(53 + rad * std::sin(angle))});
            }
            pil::polygon(reinterpret_cast<const int(*)[2]>(pts.data()), int(pts.size()), 107, [&](int xx, int yy) {
                if (xx >= 0 && yy >= 0 && xx < 107 && yy < 107)
                    star_.at(xx, yy) = 255;
            });
        }
        for (int i = 0; i < 5; ++i) {
            const int x = pyRound(960 + (i - 2) * 134 - 53.0), y = 620;
            layer(im, star_, x, y, {105, 119, 126, 255}, p);
            const int extent = pyRound(107 * std::max(0.0, std::min(1.0, vis - i)));
            if (extent)
                layer(im, crop(star_, 0, 0, extent, 107), x, y, accent_, p);
        }
        centered(im, secondary_, "small", 29, 960, 810, accent_, ease(t, 1.75, 2.25));
    }

    std::shared_ptr<const GoldText> live_;
    bool ok_ = false;
    QString kind_, text_, secondary_, previous_, mark_, original_, sale_, currency_, rating_;
    cr::Rgba4 ink_, accent_;
    QDate date_;
    int count_ = 0, total_ = 0, ratingTenths_ = 0;
    double value_ = 0, limit_ = 1;
    long long oc_ = 0, sc_ = 0, pct10_ = 0;
    mutable std::mutex mu_;
    mutable std::map<Key, Sprite> cache_;
    mutable gold::M8 stampMask_, star_;
    mutable QString stampText_;
};

} // namespace drift::scene::draft
