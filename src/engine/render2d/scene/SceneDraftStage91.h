// SceneDraftStage91.h — the Stage 91–103 titles (draft1x, the 2026-12-12 handoff), drawn as their
// scripts draw them (tools/scene-ref/drafts/<ID>/render/render.py, kept verbatim; the steps are in
// SceneDraftStage91Ops.h). Every title is a live actor graph: the texts are shaped per edit, the
// masks, glyph fields, warps, blurs and paper pieces are computed here from the same numbers, and
// the time of each frame is the scene's design time (the clip's hold stretched by timing.hold).
//
//   95A Quiet Hour, 95B Breaking Point, 95C Field Notes         Stage95 (focus / shutter / locator)
//   97A Horizon Fold, 97B Long Exposure, 97C Chapter Reel       Stage97 (hinge / exposure / index)
//   98A Silver Etch, 98B Imprint, 98C Margin of Meaning         Stage98 (etch / relief / quote)
//   99A Prism Passage, 99B Focal Planes, 99C Ribbon Cut         Stage99 (prism / focus / ribbon)
//   100A Undercurrent, 100C Counterform                         Stage100 (wave / panel)
//   101A Raking Light, 101B Echo Convergence, 101C Hinge Seq.   Stage101 (light / echo / hinge)
//   102A Sidelong, 102B Redacted, 102C Weight Transfer          Stage102 (shadow / redact / weight)
//   103A Iris Gate, 103B Suspension, 103C Tessera               Stage103 (iris / suspension / tessera)
//   91B Contratimp, 92A Witching Hour                           Stage91 (counterweight / halloween)
//   92B Christmas Evergreen, 93C Paschal Vigil, 94C Lily Ann.   StagePaper (SceneDraftStage91Paper.h)
//   96A Fault Line, 96B Monolith                                Stage96 (exact historical timing)
#pragma once

#include "SceneDraftStage91Ops.h"
#include "SceneDraftStage91Paper.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <mutex>
#include <vector>

namespace drift::scene::draft {

namespace s91 {

// "#rrggbb" (a colour param) or [r, g, b]
inline Rgb colorOf(const QJsonValue &v, Rgb def)
{
    if (v.isArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() >= 3)
            return {a.at(0).toInt(), a.at(1).toInt(), a.at(2).toInt()};
    }
    QString s = v.toString().trimmed();
    if (s.startsWith(QLatin1Char('#')))
        s = s.mid(1);
    if (s.size() == 6 || s.size() == 8) {
        bool ok = true;
        const int r = s.mid(0, 2).toInt(&ok, 16), g = ok ? s.mid(2, 2).toInt(&ok, 16) : 0, b = ok ? s.mid(4, 2).toInt(&ok, 16) : 0;
        if (ok)
            return {r, g, b};
    }
    return def;
}

// Each script's own CFG (first line of drafts/<ID>/render/render.py): sizes, tracking, the two
// colours (defaults of the scene's colour params), entrance end and exit length.
struct Cfg
{
    const char *kind;
    int size, size2;
    double tracking;
    Rgb color, accent;
    double entry, exitLen;
};
inline const Cfg &cfg(const QString &kind)
{
    static const Cfg table[] = {
        {"quiethour", 118, 36, 6.5, {244, 236, 219}, {166, 150, 119}, 1.84, 1.12},
        {"breakingpoint", 228, 262, 1.0, {235, 237, 233}, {224, 167, 90}, 1.4, 0.88},
        {"fieldnotes", 91, 35, 0, {245, 240, 229}, {207, 171, 103}, 1.32, 0.88},
        {"horizonfold", 130, 36, 2.5, {242, 231, 211}, {173, 153, 119}, 1.48, 0.96},
        {"longexposure", 166, 36, 0, {244, 246, 247}, {149, 177, 194}, 1.32, 0.76},
        {"chapterreel", 90, 202, 0, {244, 238, 222}, {199, 160, 103}, 1.52, 0.8},
        {"silveretch", 146, 50, 5, {241, 236, 225}, {197, 172, 126}, 1.76, 0.84},
        {"imprint", 176, 50, 0, {235, 226, 205}, {111, 81, 58}, 1.36, 0.84},
        {"marginofmeaning", 92, 112, 0, {240, 235, 222}, {221, 182, 117}, 1.9, 0.84},
        {"prismpassage", 178, 48, 0, {235, 239, 237}, {115, 210, 226}, 1.68, 0.84},
        {"focalplanes", 128, 154, 0, {236, 229, 212}, {204, 181, 137}, 1.84, 0.92},
        {"ribboncut", 148, 216, 0, {242, 239, 228}, {210, 122, 68}, 1.48, 0.88},
        {"undercurrent", 122, 48, 0, {233, 224, 205}, {160, 192, 185}, 1.72, 0.88},
        {"counterform", 172, 96, 0, {220, 193, 144}, {220, 193, 144}, 1.52, 0.84},
        {"rakinglight", 126, 48, 0, {226, 204, 163}, {255, 240, 200}, 1.68, 0.88},
        {"echoconvergence", 144, 48, 0, {237, 241, 239}, {119, 181, 190}, 1.44, 0.76},
        {"hingesequence", 138, 48, 0, {240, 228, 209}, {192, 160, 119}, 1.68, 0.92},
        {"sidelong", 130, 48, 0, {37, 43, 44}, {44, 54, 57}, 1.52, 0.92},
        {"redacted", 146, 146, 0, {238, 234, 222}, {198, 82, 46}, 1.52, 0.92},
        {"weighttransfer", 172, 172, 0, {231, 228, 217}, {238, 186, 118}, 1.68, 0.92},
        {"irisgate", 142, 39, 0, {239, 232, 218}, {221, 168, 103}, 1.56, 0.96},
        {"suspension", 164, 39, 0, {33, 36, 39}, {125, 64, 43}, 1.64, 0.84},
        {"tessera", 155, 39, 0, {245, 225, 192}, {177, 112, 74}, 1.76, 0.92},
    };
    for (const Cfg &c : table)
        if (kind == QLatin1String(c.kind))
            return c;
    return table[0];
}

// What every script-backed title starts from: its two texts, its two colours, the shaper.
class Base : public DraftEffect
{
public:
    Base(const GoldText &g, const DraftActor &a) : C(cfg(a.kind))
    {
        T.bind(g, a);
        title = a.text.value_or(QString());
        second = a.secondary.value_or(QString());
        col = colorOf(a.effect.value(QStringLiteral("color")), C.color);
        acc = colorOf(a.effect.value(QStringLiteral("accent")), C.accent);
        entry = C.entry, exitLen = C.exitLen;
    }

protected:
    const Cfg &C;
    Shaper T;
    QString title, second;
    Rgb col, acc;
    double entry = 1, exitLen = 1;
    bool ok = true;
    const QString F1 = QStringLiteral("main"), F2 = QStringLiteral("second");
};

// ---------------------------------------------------------------------------------------------
// Stage 95: focus (95A), shutter (95B), locator (95C)
class Stage95 : public Base
{
public:
    enum Kind { Focus, Shutter, Locator };
    Stage95(const GoldText &g, const DraftActor &a, Kind k)
        : Base(g, a), kind(k)
    {
        size = C.size, size2 = C.size2, tracking = C.tracking;
        bool o1 = true, o2 = true;
        main = textMask(T, F1, size, title, k == Locator ? 1320 : 1480, tracking, false, &o1);
        sub = textMask(T, F2, size2, second, 1480, k == Locator ? 3 : 0, false, &o2);
        ok = o1 && o2;
    }
    // clipped(): a soft boundary travelling across x + slope·y (direction −1: from the right)
    static M8 clipped(const M8 &m, double progress, int direction, double slope, double feather)
    {
        const int h = m.h, w = m.w;
        const double edge = -feather + progress * (w + slope * h + 2 * feather);
        M8 out(w, h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const double coord = (direction == 1 ? x : w - 1 - x) + slope * y;
                const double p = std::clamp((edge - coord) / feather, 0.0, 1.0);
                out.at(x, y) = std::uint8_t(std::nearbyint(m.at(x, y) * p));
            }
        return out;
    }
    void draw(Rgba &im, double t) const override
    {
        if (!ok)
            return;
        const double out = phase(t, kDesign - exitLen, kDesign - .04), enter = phase(t, 0, entry);
        if (kind == Focus) {
            const double q = enter, r = out, trk = tracking + 12 * (1 - q) + 7 * r;
            M8 m = q == 1 && r == 0 ? main : textMask(T, F1, size, title, 1550, trk, false);
            const double blur = 10 * std::pow(1 - q, 1.5) + 5 * r;
            if (blur > .01) {
                const int pad = pyRound(blur * 3) + 2;
                m = pilBlur(padded(m, pad, pad, pad, pad), blur);
            }
            tintAt(im, m, pyRound(960 - m.w / 2.0), pyRound(540 + 9 * (1 - q) - 5 * r - m.h / 2.0), col, phase(t, .08, 1.27) * (1 - r));
        } else if (kind == Shutter) {
            const double q1 = phase(t, .04, .97), q2 = phase(t, .26, entry);
            const M8 m1 = clipped(main, q1 * (1 - out), 1, .40, 18), m2 = clipped(sub, q2 * (1 - out), -1, .40, 18);
            const double left = 960 - std::max(main.w, sub.w) / 2.0;
            tintAt(im, m1, pyRound(left - 55 * (1 - q1) + 38 * out), pyRound(530.0 - main.h - 9), col);
            tintAt(im, m2, pyRound(left + 55 * (1 - q2) - 38 * out), 550, acc);
        } else {
            const int x = 150, y = 755, h = 154;
            const double q1 = phase(t, .04, .66), q2 = phase(t, .30, entry), q3 = phase(t, .48, entry);
            const int length = pyRound(h * q1 * (1 - out));
            if (length)
                s77::rectangle(im, x, y + h - length, x + 3, y + h, s77::ink(acc));
            const M8 m = clipped(main, q2 * (1 - out), 1, 0, 16), s = clipped(sub, q3 * (1 - out), 1, 0, 11);
            tintAt(im, s, x + 31, y + 8, acc);
            tintAt(im, m, x + 31, y + 55, col);
        }
    }

private:
    Kind kind;
    int size, size2;
    double tracking;
    M8 main, sub;
};

// ---------------------------------------------------------------------------------------------
// Stage 97: hinge (97A), exposure (97B), index (97C)
class Stage97 : public Base
{
public:
    enum Kind { Hinge, Exposure, Index };
    Stage97(const GoldText &g, const DraftActor &a, Kind k)
        : Base(g, a), kind(k)
    {
        main = textMask(T, F1, C.size, title, k == Index ? 960 : 1480, C.tracking, false, &ok);
        if (k == Index && ok) {
            const QString s = second;
            ok = s.size() == 2 && s.at(0).isDigit() && s.at(1).isDigit() && s.at(0).unicode() < 128 && s.at(1).unicode() < 128;
            if (!ok)
                return;
            // Equal-width slots; consistent height and baseline across digit glyphs.
            const int sz = C.size2, pad = 4;
            double mx = 0;
            for (int d = 0; d < 10; ++d)
                mx = std::max(mx, T.length(F2, sz, QString::number(d)));
            const TextBox all = T.la(F2, sz, QStringLiteral("0123456789"));
            cellw = int(std::ceil(mx)) + pad * 2;
            cellh = all.bottom - all.top + 2 * pad;
            for (int d = 0; d < 10; ++d) {
                M8 m(cellw, cellh);
                T.textLA(m, F2, sz, QString::number(d), (cellw - T.length(F2, sz, QString::number(d))) / 2, pad - all.top);
                digits.push_back(m);
            }
            index = s.toInt();
        }
    }
    void draw(Rgba &im, double t) const override
    {
        if (!ok)
            return;
        const double e = entry, out = phase(t, kDesign - exitLen, kDesign - .04), q = phase(t, 0, e);
        if (kind == Hinge) {
            // Rigid plane rotated about the vertical axis; all four corners projected (pinhole camera).
            const double angle = (72 * (1 - q) - 52 * out) * kPi / 180, ca = std::cos(angle), sa = std::sin(angle);
            const M8 &m = main;
            const double h = m.h, w = m.w, focal = 1700, cx = 960, cy = 540;
            if (q == 1 && out == 0) {
                tintAt(im, m, pyRound(cx - m.w / 2.0), pyRound(cy - m.h / 2.0), col);
                return;
            }
            std::array<std::pair<double, double>, 4> pts;
            const double corner[4][2] = {{-w / 2, -h / 2}, {w / 2, -h / 2}, {w / 2, h / 2}, {-w / 2, h / 2}};
            for (int i = 0; i < 4; ++i) {
                const double x = corner[i][0], y = corner[i][1], den = focal + x * sa;
                pts[size_t(i)] = {cx + focal * x * ca / den, cy + focal * y / den};
            }
            double lx = 1e18, ly = 1e18, hx = -1e18, hy = -1e18;
            for (const auto &p : pts)
                lx = std::min(lx, p.first), ly = std::min(ly, p.second), hx = std::max(hx, p.first), hy = std::max(hy, p.second);
            const int x0 = int(std::floor(lx)) - 3, y0 = int(std::floor(ly)) - 3, x1 = int(std::ceil(hx)) + 3, y1 = int(std::ceil(hy)) + 3;
            const std::array<float, 8> src{0, 0, float(w - 1), 0, float(w - 1), float(h - 1), 0, float(h - 1)};
            std::array<float, 8> dst{};
            for (int i = 0; i < 4; ++i)
                dst[size_t(2 * i)] = float(pts[size_t(i)].first - x0), dst[size_t(2 * i + 1)] = float(pts[size_t(i)].second - y0);
            const M8 warp = cv::warpPerspective(m, cv::perspective(src, dst), x1 - x0, y1 - y0);
            const double shade = .63 + .37 * std::max(0.0, ca);
            const double op = phase(t, 0, .54) * (1 - out);
            if (op > 0)
                tintAt(im, warp, x0, y0, scaled(col, shade), op);
        } else if (kind == Exposure) {
            // Temporal supersampling over a one-sided shutter: twelve translated samples accumulated.
            const M8 &m = main;
            const int w = m.w, h = m.h, L = 1800;
            const double start = (L - w) / 2.0;
            if (q == 1 && out == 0) {
                tintAt(im, m, pyRound(960 - w / 2.0), pyRound(540 - h / 2.0), col);
                return;
            }
            std::vector<float> loc(size_t(h) * L, 0.0f);
            for (int j = 0; j < 12; ++j) {
                const double st = std::max(0.0, t - (j + .5) / 12 * .12);
                const double a = phase(st, .03, e), b = phase(st, kDesign - exitLen, kDesign - .04);
                const double x = start - 450 * (1 - a) + 365 * b, op = phase(st, 0, .38) * (1 - b);
                const M8 layer = cv::warpAffine(m, {1, 0, float(x), 0, 1, 0}, L, h);
                const float k = float(op);
                for (size_t i = 0; i < loc.size(); ++i)
                    loc[i] += float(layer.p[i]) * k / 12.0f;
            }
            if (out < 1) {
                M8 acc8(L, h);
                for (size_t i = 0; i < loc.size(); ++i)
                    acc8.p[i] = std::uint8_t(std::nearbyintf(std::clamp(loc[i], 0.0f, 255.0f)));
                const double op = 1 - std::pow(out, 8);
                if (op > 0)
                    tintAt(im, acc8, 60, pyRound(540 - h / 2.0), col, op);
            }
        } else {
            // The chapter number rolls upward in its own slots; the title settles into a window.
            const int cw = cellw, ch = cellh, g = 8, nw = 2 * cw + g, gap = 70;
            const double total = nw + gap + main.w, left = (1920 - total) / 2, top = 540 - ch / 2.0;
            const int old = ((index - 1) % 100 + 100) % 100, now = index;
            const double rr = phase(t, .08, .92);
            const int disp = pyRound(rr * (ch + 18));
            const double alpha = phase(t, 0, .38) * (1 - out);
            const int od[2] = {old / 10, old % 10}, nd[2] = {now / 10, now % 10};
            for (int k = 0; k < 2; ++k) {
                M8 slot(cw, ch);
                if (od[k] == nd[k]) {
                    pasteL(slot, digits[size_t(nd[k])], 0, 0);
                } else {
                    pasteL(slot, digits[size_t(od[k])], 0, -disp);
                    pasteL(slot, digits[size_t(nd[k])], 0, ch + 18 - disp);
                }
                if (alpha > 0)
                    tintAt(im, slot, pyRound(left + k * (cw + g)), pyRound(top - 18 * out), acc, alpha);
            }
            // A slim slash shares the number's optical axis.
            Rgba dd(38, ch + 20);
            s77::line(dd, {{31, 7}, {5, double(ch + 11)}}, 3, s77::ink(acc, pyRound(180 * phase(t, .55, 1.05) * (1 - out))));
            composite(im, dd, pyRound(left + nw + 14), pyRound(top - 10 - 18 * out));
            const double p = phase(t, .48, e);
            const int th = main.h;
            M8 window(main.w, th + 16);
            pasteL(window, main, 0, pyRound(8 + th * (1 - p) + th * out));
            if (p * (1 - out) > 0)
                tintAt(im, window, pyRound(left + nw + gap), pyRound(540 - th / 2.0 - 8), col, p * (1 - out));
        }
    }

private:
    Kind kind;
    M8 main;
    int cellw = 0, cellh = 0, index = 0;
    std::vector<M8> digits;
};

// ---------------------------------------------------------------------------------------------
// The tapered, hand-inked rule of 98C: a supersampled polygon reduced with LANCZOS.
inline M8 taperedRule(int width, double c)
{
    const int length = std::max(1, pyRound(width * c)), s = 3;
    M8 line(width * s + 8, 15 * s);
    std::vector<s77::Pt> pts;
    const auto half = [&](int i, double u) { return (1.6 + 1.1 * std::sin(kPi * u)) * std::min({1.0, (i + 1) / 9.0, (length - i + 1) / 9.0}); };
    for (int i = 0; i <= length; ++i) {
        const double u = double(i) / std::max(1, width), yy = 6 + 1.4 * std::sin(kPi * u) + .8 * u;
        pts.push_back({double(i * s), (yy - half(i, u)) * s});
    }
    for (int i = length; i >= 0; --i) {
        const double u = double(i) / std::max(1, width), yy = 6 + 1.4 * std::sin(kPi * u) + .8 * u;
        pts.push_back({double(i * s), (yy + half(i, u)) * s});
    }
    s77::polygon(line, pts, 255);
    return resizeLanczos(line, width + 3, 15);
}

// Stage 98: etch (98A), relief (98B), quote (98C)
class Stage98 : public Base
{
public:
    enum Kind { Etch, Relief, Quote };
    Stage98(const GoldText &g, const DraftActor &a, Kind k)
        : Base(g, a), kind(k)
    {
        bool o2 = true;
        main = textMask(T, F1, C.size, title, k == Quote ? 1180 : 1480, C.tracking, true, &ok);
        sec = textMask(T, F2, C.size2, second, 1180, 0, true, &o2);
        ok = ok && o2;
        if (!ok)
            return;
        if (k == Etch) {
            a8 = padded(main, 10, 10, 10, 10);
            M8 bin(a8.w, a8.h), inv(a8.w, a8.h);
            for (size_t i = 0; i < a8.p.size(); ++i)
                bin.p[i] = a8.p[i] >= 128, inv.p[i] = !bin.p[i];
            const MF in = gold::exactDistance(bin), outD = gold::exactDistance(inv);
            sd = MF(a8.w, a8.h);
            for (size_t i = 0; i < sd.p.size(); ++i)
                sd.p[i] = bin.p[i] ? in.p[i] - .5f : -outD.p[i] + .5f;
        } else if (k == Relief) {
            a8 = padded(main, 12, 12, 96, 96);
            const M8 sh = cv::warpAffine(a8, {1, 0, 1.3f, 0, 1, 1.5f}, a8.w, a8.h);
            edge = M8(a8.w, a8.h);
            for (size_t i = 0; i < a8.p.size(); ++i) {
                const float e = std::max(float(a8.p[i]) - float(sh.p[i]), 0.0f);
                edge.p[i] = std::uint8_t(std::nearbyintf(e * .70f));
            }
        } else {
            quote = textMask(T, F2, 135, QString(QChar(char16_t(0x201C))), 180, 0, true);
        }
    }
    void draw(Rgba &im, double t) const override
    {
        if (!ok)
            return;
        const double q = phase(t, 0, entry), out = phase(t, kDesign - exitLen, kDesign - .04), op = phase(t, 0, .4) * (1 - out);
        const M8 &m = main;
        if (kind == Etch) {
            // Signed-distance contour on the glyph boundary; the fill progresses diagonally.
            const double f = phase(t, .38, entry);
            if (f == 1 && out == 0) {
                center(im, m, 960, 540, col, 1);
                return;
            }
            const float stroke = float(1.6 - .55 * f);
            const double extent = a8.w + .82 * a8.h, boundary = -48 + f * (extent + 96);
            M8 outline(a8.w, a8.h), fill(a8.w, a8.h);
            for (int y = 0; y < a8.h; ++y)
                for (int x = 0; x < a8.w; ++x) {
                    const double cont = std::clamp(stroke + .5f - std::fabs(sd.at(x, y)), 0.0f, 1.0f);
                    const double wet = std::clamp((boundary - (x + .82 * y)) / 48, 0.0, 1.0);
                    outline.at(x, y) = std::uint8_t(std::nearbyint(cont * (1 - wet) * 255));
                    fill.at(x, y) = std::uint8_t(std::nearbyint(a8.at(x, y) * wet));
                }
            center(im, outline, 960, 540, acc, op);
            center(im, fill, 960, 540, col, op);
        } else if (kind == Relief) {
            // Constant light and depth from translated silhouettes (the union of the glyph slices).
            const double depth = 14 + 47 * (1 - q) + 22 * out;
            const int n = std::max(1, int(std::ceil(depth)));
            const double x = 960 - m.w / 2.0 - 12, y = 540 - m.h / 2.0 - 12 - 52 * (1 - q) + 25 * out;
            if (op <= 0)
                return;
            M8 uni(a8.w, a8.h);
            for (int i = 1; i <= n; ++i) {
                const double z = depth * i / n;
                const M8 s = cv::warpAffine(a8, {1, 0, float(z * .76), 0, 1, float(z * .56)}, a8.w, a8.h);
                for (size_t k = 0; k < s.p.size(); ++k)
                    uni.p[k] = std::max(uni.p[k], s.p[k]);
            }
            place(im, uni, x, y, acc, op);
            place(im, a8, x, y, col, op);
            place(im, edge, x, y, Rgb{255, 246, 224}, op);
        } else {
            // Whole shaped lines move independently; the rule follows the second line's ink width.
            const M8 &first = m, &sline = sec;
            const int left = pyRound((1920 - std::max(first.w, sline.w)) / 2.0 + 35), top = 390;
            const double a = phase(t, .12, .95), b = phase(t, .57, 1.4), c = phase(t, 1.15, entry), ex = 1 - out;
            place(im, quote, left - quote.w - 42, top - 12 - 10 * (1 - a), acc, a * ex);
            place(im, first, left, top + 22 * (1 - a) - 18 * out, col, a * ex);
            const double sy = top + first.h + 38;
            place(im, sline, left, sy + 22 * (1 - b) - 18 * out, mixRgb(col, acc, c), b * ex);
            if (c > 0 && hasInk(sline))
                place(im, taperedRule(sline.w, c), left, sy + sline.h + 15 - 18 * out, acc, ex);
        }
    }

private:
    Kind kind;
    M8 main, sec, a8, edge, quote;
    MF sd;
};

// ---------------------------------------------------------------------------------------------
// Stage 99: prism (99A), focus (99B), ribbon (99C)
class Stage99 : public Base
{
public:
    enum Kind { Prism, Focus, Ribbon };
    Stage99(const GoldText &g, const DraftActor &a, Kind k)
        : Base(g, a), kind(k)
    {
        bool o2 = true;
        main = textMask(T, F1, C.size, title, 1360, 0, true, &ok);
        sec = textMask(T, F2, C.size2, second, 1360, 0, true, &o2);
        ok = ok && o2;
        if (k == Prism)
            a8 = padded(main, 64, 32, 64, 32);
        if (k == Ribbon) {
            const int gap = 18;
            a8 = M8(std::max(main.w, sec.w) + 144, main.h + sec.h + gap + 48);
            pasteL(a8, main, 72, 24);
            pasteL(a8, sec, 72, 24 + main.h + gap);
        }
    }
    void draw(Rgba &im, double t) const override
    {
        if (!ok)
            return;
        const double q = phase(t, 0, entry), out = phase(t, kDesign - exitLen, kDesign - .04);
        const M8 &m = main;
        if (kind == Prism) {
            const double op = phase(t, 0, .32) * (1 - out);
            if (op <= 0)
                return;
            if (t >= entry && out == 0) {
                center(im, m, 960, 540, col, 1);
                return;
            }
            // Localised optical displacement in a moving prism window; the three channels sampled apart.
            const int w = a8.w, h = a8.h;
            const double sweep = phase(t, .08, entry);
            double cx = -260 + sweep * (w + 520);
            if (out > 0)
                cx = w + 260 - out * (w + 520);
            const float strength = out == 0 ? 1.f : .7f;
            MF env(w, h), base(w, h), vert(w, h);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const float u = (float(x) - float(cx) + .22f * (float(y) - float(h / 2.0))) / 102.f;
                    const float e = std::exp(-u * u * .5f);
                    env.at(x, y) = e;
                    base.at(x, y) = 23 * strength * e * std::tanh(u * 1.6f);
                    vert.at(x, y) = 5 * strength * e * std::sin(float(y) / float(h) * float(kPi) * 2);
                }
            std::array<M8, 3> ch;
            const float disp[3] = {-9.f, 0.f, 9.f};
            for (int c = 0; c < 3; ++c)
                ch[size_t(c)] = cv::remap(a8, w, h, [&](int x, int y, float &mx, float &my) {
                    mx = float(x) - base.at(x, y) - disp[c] * strength * env.at(x, y);
                    my = float(y) - vert.at(x, y);
                });
            Rgba actor(w, h);
            const int colv[3] = {col.r, col.g, col.b};
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const float v[3] = {ch[0].at(x, y) / 255.f, ch[1].at(x, y) / 255.f, ch[2].at(x, y) / 255.f};
                    const float al = std::max({v[0], v[1], v[2]});
                    const int a = int(std::nearbyint(double(al) * op * 255));
                    if (!a)
                        continue;
                    std::uint8_t *p = actor.px(x, y);
                    for (int c = 0; c < 3; ++c) {
                        float r = std::clamp(v[c] * float(colv[c]) / std::max(al, 1e-6f), 0.f, 255.f);
                        r = std::clamp(r + 12 * env.at(x, y), 0.f, 255.f);
                        p[c] = std::uint8_t(std::nearbyintf(r));
                    }
                    p[3] = std::uint8_t(a);
                }
            composite(im, actor, pyRound(960 - w / 2.0), pyRound(540 - h / 2.0));
        } else if (kind == Focus) {
            // Two depth planes: the first line crosses focus earlier, the second follows.
            const M8 &n = sec;
            const int gap = 34;
            const double height = m.h + n.h + gap, y0 = 540 - height / 2;
            struct Plane { const M8 *mask; double cy, delay, z0; Rgb c; };
            const Plane planes[2] = {{&m, y0 + m.h / 2.0, .02, .36, col}, {&n, y0 + m.h + gap + n.h / 2.0, .40, -.24, acc}};
            for (int j = 0; j < 2; ++j) {
                const Plane &P = planes[j];
                const double a = phase(t, P.delay, entry - (j == 0 ? .28 : 0)), fade = phase(t, P.delay, P.delay + .48) * (1 - out);
                const double z = P.z0 * (1 - a) + (j == 0 ? .20 : -.26) * out;
                if (fade <= 0)
                    continue;
                const double scale = 1 / (1 + z * .70), radius = std::fabs(z) * 24, y = P.cy + (j == 0 ? 28 : -26) * (1 - a) - 18 * out;
                if (a == 1 && out == 0) {
                    center(im, *P.mask, 960, P.cy, P.c, 1);
                    continue;
                }
                const int w = std::max(1, pyRound(P.mask->w * scale)), h = std::max(1, pyRound(P.mask->h * scale));
                const M8 r = resizeLanczos(*P.mask, w, h);
                const int pad = int(std::ceil(radius * 4)) + 3;
                center(im, pilBlur(padded(r, pad, pad, pad, pad), radius), 960, y, P.c, fade);
            }
        } else {
            if (t == 0 || out >= 1)
                return;
            const int h = a8.h, w = a8.w;
            const double left = 960 - w / 2.0, top = 540 - h / 2.0;
            if (q >= 1 && out == 0) {
                place(im, a8, left, top, col, 1);
                return;
            }
            // A continuous curved cut of fixed thickness; the reveal follows the ribbon's trailing edge.
            const double p = out == 0 ? q : 1 - out, gate = phase(t, 0, .22) * (1 - out);
            M8 fill(w, h);
            Rgba ribbon(w, h);
            for (int y = 0; y < h; ++y) {
                const float yy = float(y);
                const float bend = 43 * std::sin((yy / float(h)) * float(kPi) * 1.65f + .35f) + .17f * (yy - float(h / 2.0));
                const float band = 38 + 7 * std::sin(yy / float(h) * float(kPi));
                const double v = double(yy) / std::max(1, h - 1), taper = std::clamp(v * 14, 0.0, 1.0) * std::clamp((1 - v) * 14, 0.0, 1.0);
                for (int x = 0; x < w; ++x) {
                    const double front = -155 + p * (w + 310) + bend, d = front - x;
                    const double reveal = std::clamp((d - band) / 2 + .5, 0.0, 1.0);
                    fill.at(x, y) = std::uint8_t(std::nearbyint(a8.at(x, y) * reveal));
                    const double body = std::clamp(d + .5, 0.0, 1.0) * std::clamp(band - d + .5, 0.0, 1.0) * taper;
                    const int al = int(std::nearbyint(body * gate * 255));
                    if (!al)
                        continue;
                    double shade = .72 + .27 * std::exp(-std::pow((d / band - .24) / .20, 2)) + .18 * (d / band > .77);
                    shade = std::clamp(shade, 0.0, 1.15);
                    std::uint8_t *px = ribbon.px(x, y);
                    px[0] = std::uint8_t(std::nearbyint(std::clamp(shade * acc.r, 0.0, 255.0)));
                    px[1] = std::uint8_t(std::nearbyint(std::clamp(shade * acc.g, 0.0, 255.0)));
                    px[2] = std::uint8_t(std::nearbyint(std::clamp(shade * acc.b, 0.0, 255.0)));
                    px[3] = std::uint8_t(al);
                }
            }
            place(im, fill, left, top, col, gate);
            composite(im, ribbon, pyRound(left), pyRound(top));
        }
    }

private:
    Kind kind;
    M8 main, sec, a8;
};

// ---------------------------------------------------------------------------------------------
// Stage 100: wave (100A), knockout panel (100C)
class Stage100 : public Base
{
public:
    enum Kind { Wave, Knockout };
    Stage100(const GoldText &g, const DraftActor &a, Kind k) : Base(g, a), kind(k)
    {
        bool o2 = true;
        main = textMask(T, F1, C.size, title, 1420, 0, true, &ok);
        sec = textMask(T, F2, C.size2, second, 1200, 0, true, &o2);
        ok = ok && o2;
        if (k == Wave) {
            a8 = padded(main, 56, 110, 56, 110);
        } else {
            const int gap = 24, padx = 92, pady = 66;
            holes = M8(std::max(main.w, sec.w) + 2 * padx, main.h + sec.h + gap + 2 * pady);
            pasteL(holes, main, padx, pady);
            pasteL(holes, sec, padx, pady + main.h + gap);
        }
    }
    void draw(Rgba &im, double t) const override
    {
        if (!ok)
            return;
        const double q = phase(t, 0, entry), r = phase(t, kDesign - exitLen, kDesign - .04);
        if (t <= 0 || r >= 1)
            return;
        const double p = r == 0 ? q : 1 - r;
        if (kind == Wave) {
            if (q >= 1 && r == 0) {
                center(im, main, 960, 540, col, 1);
                return;
            }
            // A travelling wave displacement on the whole shaped run (inverse mapping).
            const float env = float(1 - p);
            const int h = a8.h, w = a8.w;
            const M8 a = cv::remap(a8, w, h, [&](int x, int y, float &mx, float &my) {
                const float u = float(x) / float(std::max(1, w - 1));
                const float dy = env * (62 * std::sin(float(2 * kPi) * (u - float(.8 * p))) + 21 * std::sin(float(kPi) * (u + float(.3 * p))));
                const float dx = env * 17 * std::sin(float(2 * kPi) * (u - float(.5 * p)));
                mx = float(x) - dx, my = float(y) - dy;
            });
            center(im, a, 960, 540, col, phase(t, 0, .36) * (1 - r));
        } else {
            // A panel opens about a vertical hinge; the letters are real holes in it.
            const int h = holes.h, w = holes.w;
            const double pivot = w * .22, left = pivot * (1 - p), right = pivot + (w - pivot) * p, inset = h * .14 * (1 - p);
            const double fade = phase(t, 0, .20) * (1 - r);
            Rgba actor(w, h);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    double panel = std::clamp(x - left + .5, 0.0, 1.0) * std::clamp(right - x + .5, 0.0, 1.0);
                    panel *= std::clamp(y - inset + .5, 0.0, 1.0) * std::clamp(h - 1 - inset - y + .5, 0.0, 1.0);
                    const double alpha = panel * (1 - double(float(holes.at(x, y)) / 255.f)) * fade;
                    const int a = int(std::nearbyint(alpha * 255));
                    if (!a)
                        continue;
                    const double shade = p == 1 ? 1.0
                                                : 1 - .27 * (1 - p) * std::exp(-std::pow((x - (right - 18)) / 36, 2))
                                                      - .12 * (1 - p) * std::exp(-std::pow((x - pivot) / 55, 2));
                    std::uint8_t *px = actor.px(x, y);
                    px[0] = std::uint8_t(std::nearbyint(std::clamp(col.r * shade, 0.0, 255.0)));
                    px[1] = std::uint8_t(std::nearbyint(std::clamp(col.g * shade, 0.0, 255.0)));
                    px[2] = std::uint8_t(std::nearbyint(std::clamp(col.b * shade, 0.0, 255.0)));
                    px[3] = std::uint8_t(a);
                }
            composite(im, actor, pyRound(960 - w / 2.0), pyRound(540 - h / 2.0));
        }
    }

private:
    Kind kind;
    M8 main, sec, a8, holes;
};

// ---------------------------------------------------------------------------------------------
// Stage 101: raking light (101A), echo convergence (101B), hinge sequence (101C)
class Stage101 : public Base
{
public:
    enum Kind { Light, Echo, Hinge };
    Stage101(const GoldText &g, const DraftActor &a, Kind k) : Base(g, a), kind(k)
    {
        main = textMask(T, F1, C.size, title, 1420, 0, true, &ok);
        if (!ok)
            return;
        const QString s = title.normalized(QString::NormalizationForm_C);
        if (k == Light) {
            // Relief normals from the capped interior distance of the glyphs.
            const M8 pad = padded(main, 4, 4, 4, 4);
            af = MF(pad.w, pad.h);
            M8 bin(pad.w, pad.h);
            for (size_t i = 0; i < pad.p.size(); ++i) {
                af.p[i] = float(pad.p[i]) / 255.f;
                bin.p[i] = af.p[i] > .5f;
            }
            MF z = gold::chamfer(bin, 5);
            for (float &v : z.p)
                v = std::min(v, 3.8f);
            z = cv::gaussianF(z, .9);
            const MF dx = cv::sobel(z, 1, 0), dy = cv::sobel(z, 0, 1);
            nx = ny = nz = MF(pad.w, pad.h);
            for (size_t i = 0; i < z.p.size(); ++i) {
                const float gx = dx.p[i] / 8, gy = dy.p[i] / 8, inv = 1 / std::sqrt(1 + gx * gx + gy * gy);
                nx.p[i] = -gx * inv, ny.p[i] = -gy * inv, nz.p[i] = inv;
            }
        } else if (k == Echo) {
            const M8 a3 = padded(main, 3, 3, 3, 3), d = cv::morph(a3, cv::ellipse(5), true);
            outline = M8(a3.w, a3.h);
            for (size_t i = 0; i < a3.p.size(); ++i)
                outline.p[i] = std::uint8_t(std::max(0, int(d.p[i]) - int(a3.p[i])));
        } else {
            // Latin glyph pivots at their advance positions (pair kerning through prefix advances);
            // other scripts keep the shaped run as one pivot.
            int size = C.size;
            while (T.length(F1, size, s) > 1400 && size > 12)
                size = std::max(12, int(size * 1400 / T.length(F1, size, s)));
            const std::vector<QString> cps = codePoints(s);
            bool latin = true;
            for (const QString &c : cps) {
                const char16_t u = c.at(0).unicode();
                latin = latin && c.size() == 1 && (u < 0x80 || (u >= 0x100 && u <= 0x24f));
            }
            if (!latin) {
                glyphs.push_back({main, 960 - main.w / 2.0, 540 - main.h / 2.0});
                return;
            }
            const TextBox b = T.la(F1, size, s);
            const double left = 960 - (b.right - b.left) / 2.0 - b.left, top = 540 - (b.bottom - b.top) / 2.0 - b.top;
            for (size_t i = 0; i < cps.size(); ++i) {
                const TextBox cb = T.la(F1, size, cps[i]);
                M8 gm(std::max(1, cb.right - cb.left + 4), std::max(1, cb.bottom - cb.top + 4));
                T.textLA(gm, F1, size, cps[i], 2 - cb.left, 2 - cb.top);
                if (!hasInk(gm))
                    continue;
                const double x = left + T.length(F1, size, joinCodePoints(cps, i + 1)) - T.length(F1, size, cps[i]) + cb.left - 2;
                glyphs.push_back({gm, x, top + cb.top - 2});
            }
        }
    }
    void draw(Rgba &im, double t) const override
    {
        if (!ok)
            return;
        const double q = phase(t, 0, entry), r = phase(t, kDesign - exitLen, kDesign - .04), p = r == 0 ? q : 1 - r;
        if (t <= 0 || r >= 1)
            return;
        if (kind == Light) {
            // A moving directional light over the relief, settling to a steady studio light.
            const double angle = -.8 + 1.6 * p, Lx = .68 * std::cos(angle), Ly = -.68 * std::sin(angle) - .35, Lz = .76;
            const double norm = std::sqrt(Lx * Lx + Ly * Ly + Lz * Lz);
            const float fLx = float(Lx), fLy = float(Ly), fLz = float(Lz), fn = float(norm);
            const int w = af.w, h = af.h;
            const float op = float(phase(t, 0, .4) * (1 - r));
            Rgba actor(w, h);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const float al = af.at(x, y) * op;
                    const int a = int(std::nearbyintf(al * 255));
                    if (!a)
                        continue;
                    const float lam = std::max(0.f, (nx.at(x, y) * fLx + ny.at(x, y) * fLy + nz.at(x, y) * fLz) / fn);
                    const float xx = w > 1 ? float(x) / float(w - 1) : 0.f;
                    float gain;
                    if (p == 1) {
                        gain = .57f + .48f * lam;
                    } else {
                        const float spot = std::exp(-std::pow((xx - float(-.25 + 1.5 * p)) / .21f, 2.f));
                        gain = .56f + .47f * lam + .38f * spot * float(1 - p);
                    }
                    std::uint8_t *px = actor.px(x, y);
                    px[0] = std::uint8_t(std::nearbyintf(std::clamp(col.r * gain, 0.f, 255.f)));
                    px[1] = std::uint8_t(std::nearbyintf(std::clamp(col.g * gain, 0.f, 255.f)));
                    px[2] = std::uint8_t(std::nearbyintf(std::clamp(col.b * gain, 0.f, 255.f)));
                    px[3] = std::uint8_t(a);
                }
            composite(im, actor, pyRound(960 - w / 2.0), pyRound(540 - h / 2.0));
        } else if (kind == Echo) {
            // Three paired contour impressions converge to the shaped title.
            for (int j : {3, 2, 1}) {
                const double travel = std::pow(1 - p, 1.15), opacity = .30 * phase(t, 0, .18) * (1 - p) * (1 - r) * (1 - .13 * j);
                for (int sign : {-1, 1})
                    center(im, outline, 960 + sign * j * 58 * travel, 540 + sign * j * 34 * travel, acc, opacity);
            }
            center(im, main, 960, 540, col, phase(p, .18, .85) * (1 - r));
        } else {
            const int count = std::max(1, int(glyphs.size()));
            if (q >= 1 && r == 0) {
                for (const Glyph &g : glyphs)
                    place(im, g.m, g.x, g.y, col, 1);
                return;
            }
            for (size_t i = 0; i < glyphs.size(); ++i) {
                const Glyph &g = glyphs[i];
                const double u = double(i) / std::max(1, count - 1);
                const double local = r == 0 ? phase(t, .08 + .55 * u, 1.08 + .55 * u) : 1 - phase(t, kDesign - exitLen + .18 * (1 - u), kDesign - .04);
                const double angle = (1 - local) * kPi * .48;
                const int w = g.m.w, h = g.m.h;
                const double cx = w / 2.0, cy = h / 2.0;
                M8 a;
                if (local >= 1) {
                    a = g.m;
                } else {
                    // pinhole projection of the glyph turning about its own vertical centre (900 px focal)
                    const std::array<float, 8> src{0, 0, float(w - 1), 0, float(w - 1), float(h - 1), 0, float(h - 1)};
                    std::array<float, 8> dst{};
                    for (int c = 0; c < 4; ++c) {
                        const double xx = src[size_t(2 * c)], yy = src[size_t(2 * c + 1)], dx = xx - cx, zz = dx * std::sin(angle), sc = 900 / (900 + zz);
                        dst[size_t(2 * c)] = float(cx + dx * std::cos(angle) * sc), dst[size_t(2 * c + 1)] = float(cy + (yy - cy) * sc);
                    }
                    a = cv::warpPerspective(g.m, cv::perspective(src, dst), w, h);
                }
                place(im, a, g.x, g.y, scaled(col, .68 + .32 * local), std::min(1.0, local * 2.7) * (1 - r));
            }
        }
    }

private:
    struct Glyph { M8 m; double x, y; };
    Kind kind;
    M8 main, outline;
    MF af, nx, ny, nz;
    std::vector<Glyph> glyphs;
};

// ---------------------------------------------------------------------------------------------
// Stage 102: sidelong shadow (102A), redacted (102B), weight transfer (102C)
class Stage102 : public Base
{
public:
    enum Kind { Shadow, Redact, Weight };
    Stage102(const GoldText &g, const DraftActor &a, Kind k) : Base(g, a), kind(k)
    {
        title = title.normalized(QString::NormalizationForm_C);
        second = second.normalized(QString::NormalizationForm_C);
        bool o2 = true;
        main = textMask(T, F1, C.size, title, 1380, 0, true, &ok);
        sub = textMask(T, F2, C.size2, second, 1380, 0, true, &o2);
        ok = ok && o2;
        if (k == Weight) {
            // Width for both words at the font's heaviest weight the title reaches.
            size = C.size;
            for (;;) {
                int ay, by;
                const M8 aw = varMask(title, size, 800, ay), bw = varMask(second, size, 800, by);
                if (aw.w + bw.w + 72 <= 1500 && std::max(aw.w, bw.w) <= 820)
                    break;
                size = std::max(12, int(size * std::min(1450.0 / (aw.w + bw.w + 72), 800.0 / std::max(aw.w, bw.w))));
                if (size <= 12)
                    break;
            }
            int ay, by;
            const M8 la = varMask(title, size, 360, ay), lb = varMask(second, size, 800, by);
            sep = 960 + (la.w - lb.w) / 2.0;
        }
        if (k == Redact) {
            y1 = 390, y2 = y1 + main.h + 26;
            if (y2 + sub.h > 880)
                y2 = 880 - sub.h;
        }
    }
    // varmask(s, size, weight): the text at the variable font's wght axis (the font key
    // "main@wght=…"), anchor 'ls' with 4 px around its ink box; `top` is the box top − pad.
    M8 varMask(const QString &s, int px, double weight, int &top) const
    {
        const QString f = F1 + QStringLiteral("@wght=") + QString::number(pyRound(weight));
        const TextBox b = T.ls(f, px, s);
        const int pad = 4;
        M8 m(std::max(1, b.right - b.left + pad * 2), std::max(1, b.bottom - b.top + pad * 2));
        T.textLS(m, f, px, s, pad - b.left, pad - b.top);
        top = b.top - pad;
        return m;
    }
    void draw(Rgba &im, double t) const override
    {
        if (!ok)
            return;
        const double q = phase(t, 0, entry), r = phase(t, kDesign - exitLen, kDesign - .04);
        if (t <= 0 || r >= 1)
            return;
        const M8 &m = main;
        const double p = r == 0 ? q : 1 - r;
        if (kind == Shadow) {
            // A ground-plane shadow: the glyph bottoms touch the baseline, the tops project forward.
            const int x = pyRound(960 - m.w / 2.0), base = 545, y = base - m.h;
            const double sx = -1.60 + 1.02 * p, sy = .84 - .44 * p;
            const int pad = int(std::ceil(1.7 * m.h + 24)), h = int(std::ceil(m.h * .9 + 48)), w = m.w + pad * 2;
            const std::array<float, 6> M{1, float(-sx), float(pad + sx * (m.h - 1)), 0, float(-sy), float(12 + sy * (m.h - 1))};
            const M8 sh = cv::gaussian8(cv::warpAffine(m, M, w, h), 1.2 + 3.1 * (1 - p));
            const double fade = phase(t, 0, .42) * (1 - r);
            place(im, sh, x - pad, base - 12, acc, .30 * fade);
            place(im, m, x, y, col, fade);
        } else if (kind == Redact) {
            // Paired solid bars; the words are revealed by the same moving bar edge.
            const int left = 230;
            const M8 *masks[2] = {&main, &sub};
            const int ys[2] = {y1, y2};
            for (int i = 0; i < 2; ++i) {
                const M8 &mask = *masks[i];
                const int y = ys[i];
                if (!hasInk(mask))
                    continue;
                const double start = .08 + .21 * i;
                double travel = phase(t, start + .23, start + 1.03), arrive = phase(t, start, start + .24);
                if (r > 0)
                    travel = 1 - phase(t, kDesign - exitLen + .08 * i, kDesign - .04), arrive = 1 - r;
                const int ww = mask.w + 24, hh = mask.h + 16, x = left;
                const int edge = pyRound(ww * travel), visible = std::max(0, std::min(mask.w, edge - 12));
                if (visible > 0)
                    place(im, cropTo(mask, 0, 0, visible, mask.h), x + 12, y, col, 1 - r);
                if (edge < ww && arrive > 0) {
                    const double cy = y + mask.h / 2.0, bh = hh * arrive / 2;
                    if (bh >= .5)
                        s77::rectangle(im, x + edge, pyRound(cy - bh), x + ww - 1, pyRound(cy + bh), s77::ink(acc, pyRound(255 * arrive * (1 - r))));
                }
            }
        } else {
            // Real variable-font axis interpolation: one word gives weight to the other.
            int ay, by;
            const M8 a = varMask(title, size, 760 - 400 * p, ay), b = varMask(second, size, 280 + 520 * p, by);
            const double gap = 64, baseline = 575, opacity = phase(t, 0, .36) * (1 - r);
            place(im, a, sep - gap / 2 - a.w, baseline + ay, col, opacity);
            place(im, b, sep + gap / 2, baseline + by, mixRgb(col, acc, p), opacity);
        }
    }

private:
    Kind kind;
    M8 main, sub;
    int size = 0, y1 = 0, y2 = 0;
    double sep = 960;
};

// ---------------------------------------------------------------------------------------------
// Image.rotate(angle, BICUBIC, expand=True) of an 'L' image
inline M8 rotateExpand(const M8 &src, double angleDeg)
{
    const int w = src.w, h = src.h;
    const double a = -(std::fmod(std::fmod(angleDeg, 360.0) + 360.0, 360.0)) * kPi / 180.0;
    const auto r15 = [](double v) { return std::nearbyint(v * 1e15) / 1e15; };
    double m[6] = {r15(std::cos(a)), r15(std::sin(a)), 0.0, r15(-std::sin(a)), r15(std::cos(a)), 0.0};
    const auto tr = [&](double x, double y, double &ox, double &oy) { ox = m[0] * x + m[1] * y + m[2], oy = m[3] * x + m[4] * y + m[5]; };
    const double cx = w / 2.0, cy = h / 2.0;
    tr(-cx, -cy, m[2], m[5]);
    m[2] += cx, m[5] += cy;
    double lx = 1e18, ly = 1e18, hx = -1e18, hy = -1e18;
    for (const auto &c : {std::pair<double, double>{0, 0}, {double(w), 0}, {double(w), double(h)}, {0, double(h)}}) {
        double ox, oy;
        tr(c.first, c.second, ox, oy);
        lx = std::min(lx, ox), ly = std::min(ly, oy), hx = std::max(hx, ox), hy = std::max(hy, oy);
    }
    const int nw = int(std::ceil(hx) - std::floor(lx)), nh = int(std::ceil(hy) - std::floor(ly));
    double t2, t5;
    tr(-(nw - w) / 2.0, -(nh - h) / 2.0, t2, t5);
    m[2] = t2, m[5] = t5;
    return s77::affineBicubic(src, nw, nh, m);
}

// Stage 103: iris gate (103A), suspension (103B), tessera (103C)
class Stage103 : public Base
{
public:
    enum Kind { Iris, Suspension, Tessera };
    Stage103(const GoldText &g, const DraftActor &a, Kind k) : Base(g, a), kind(k)
    {
        title = title.normalized(QString::NormalizationForm_C);
        second = second.normalized(QString::NormalizationForm_C);
        bool o2 = true;
        main = textMask(T, F1, C.size, title, 1440, 0, true, &ok);
        sub = textMask(T, F2, C.size2, second, 1350, 0, true, &o2);
        ok = ok && o2;
        if (k == Suspension) {
            // Each whole word shaped (internal kerning kept) on a shared baseline and fitted advance.
            QStringList words = title.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (words.isEmpty())
                words << QString();
            int fs = C.size;
            std::vector<double> adv;
            double gap = 0, total = 0;
            for (;;) {
                adv.clear();
                for (const QString &w : words)
                    adv.push_back(T.length(F1, fs, w));
                gap = T.length(F1, fs, QStringLiteral(" ")) * 1.15;
                total = 0;
                for (double v : adv)
                    total += v;
                total += gap * (words.size() - 1);
                if (total <= 1440 || fs <= 12)
                    break;
                fs = std::max(12, int(fs * 1420 / total));
            }
            double x = 960 - total / 2;
            for (qsizetype i = 0; i < words.size(); ++i) {
                const TextBox b = T.ls(F1, fs, words[i]);
                const int pad = 6;
                M8 a8(std::max(1, b.right - b.left + 2 * pad), std::max(1, b.bottom - b.top + 2 * pad));
                T.textLS(a8, F1, fs, words[i], pad - b.left, pad - b.top);
                parts.push_back({a8, x + b.left - pad, 570.0 + b.top - pad});
                x += adv[size_t(i)] + gap;
            }
        }
        if (k == Tessera) {
            const M8 &a8 = main;
            for (int j = 0; j < 3; ++j)
                for (int i = 0; i < 7; ++i) {
                    const int x0 = pyRound(i * a8.w / 7.0), x1 = pyRound((i + 1) * a8.w / 7.0);
                    const int y0 = pyRound(j * a8.h / 3.0), y1 = pyRound((j + 1) * a8.h / 3.0);
                    if (x1 <= x0 || y1 <= y0)
                        continue;
                    M8 m = cropTo(a8, x0, y0, x1, y1);
                    if (!hasInk(m))
                        continue;
                    tiles.push_back({m, x0, y0, i, j});
                }
        }
    }
    void draw(Rgba &im, double t) const override
    {
        if (!ok)
            return;
        const double e = entry, r = phase(t, kDesign - exitLen, kDesign - .04);
        if (t <= 0 || r >= 1)
            return;
        const M8 &m = main;
        const double x = 960 - m.w / 2.0, y = 540 - m.h / 2.0;
        if (kind == Iris) {
            const double q = phase(t, 0.06, e), p = r == 0 ? q : 1 - r;
            if (p >= 1) {
                center(im, m, 960, 540, col);
            } else if (p > 0) {
                // A turning eight-sided aperture in the text's own coordinates.
                const int h = m.h, w = m.w;
                const double rad = std::hypot(w / 2.0, h / 2.0) / std::cos(kPi / 8) + 12, R = rad * p, theta = kPi / 8 + .46 * (1 - p);
                std::vector<s77::Pt> poly;
                for (int j = 0; j < 8; ++j)
                    poly.push_back({w / 2.0 + R * std::cos(theta + j * kPi / 4), h / 2.0 + R * std::sin(theta + j * kPi / 4)});
                M8 gate(w, h);
                s77::polygon(gate, poly, 255);
                gate = pilBlur(gate, .65);
                const M8 er = cv::morph(gate, cv::rect(3), false);
                M8 a(w, h), rim(w, h);
                for (size_t i = 0; i < m.p.size(); ++i) {
                    a.p[i] = std::uint8_t(std::nearbyintf(float(m.p[i]) * float(gate.p[i]) / 255.f));
                    const double rv = std::max(int(gate.p[i]) - int(er.p[i]), 0) / 255.0;
                    rim.p[i] = std::uint8_t(std::nearbyint(m.p[i] * rv));
                }
                place(im, a, x, y, col, phase(t, 0, .18) * (1 - r));
                place(im, rim, x, y, acc, .85 * (1 - r));
            }
        } else if (kind == Suspension) {
            for (size_t i = 0; i < parts.size(); ++i) {
                const Part &P = parts[i];
                // a fixed entrance budget for any number of words
                const double delay = .08 + .30 * double(i) / std::max(1, int(parts.size()) - 1);
                const double z = std::clamp((t - delay) / (e - delay), 0.0, 1.0);
                if (z <= 0)
                    continue;
                // damped, a single overshoot, inside a smooth finite envelope
                const double f = std::pow(1 - z, 3);
                double dy = -168 * f * std::cos(1.42 * kPi * z), ang = 5.5 * (i % 2 ? -1 : 1) * f * std::cos(kPi * z);
                if (r > 0)
                    dy = 48 * r, ang = 0;
                const M8 rot = std::fabs(ang) > 1e-8 ? rotateExpand(P.m, ang) : P.m;
                place(im, rot, P.x + (P.m.w - rot.w) / 2.0, P.y + (P.m.h - rot.h) / 2.0 + dy, col, phase(z, 0, .25) * (1 - r));
            }
        } else {
            if (t >= e && r == 0) {
                center(im, m, 960, 540, col);
            } else {
                for (const Tile &tl : tiles) {
                    const double delay = .06 + .44 * (std::abs(tl.i - 3) / 3.0 * .70 + std::abs(tl.j - 1) * .30);
                    const double z = phase(t, delay, e - .04), p = r == 0 ? z : 1 - r;
                    const double ox = (tl.i - 3) * 34 * (1 - p), oy = (tl.j - 1) * 90 * (1 - p) + (tl.i % 2 ? 1 : -1) * 22 * (1 - p);
                    place(im, tl.m, x + tl.x + ox, y + tl.y + oy, mixRgb(acc, col, p), phase(z, 0, .32) * (1 - r));
                }
            }
        }
        if (!second.isEmpty())
            center(im, sub, 960, 665, col, phase(t, e - .42, e) * (1 - r));
    }

private:
    struct Part { M8 m; double x, y; };
    struct Tile { M8 m; int x, y, i, j; };
    Kind kind;
    M8 main, sub;
    std::vector<Part> parts;
    std::vector<Tile> tiles;
};

// ---------------------------------------------------------------------------------------------
// Stages 91–92 (91B Contratimp, 92A Witching Hour): one text, set at 3× with per-character pens
// (pair kerning from getlength), reduced with LANCZOS, placed in the 1760 × 670 box at (80, 170) with
// Pillow's bicubic affine transform.
constexpr int BOXX = 80, BOXY = 170, BW = 1760, BH = 670;

inline M8 typeset(const Shaper &T, const QString &font, const QString &text, double size, double tracking, double maxwidth)
{
    const int S = 3;
    const std::vector<QString> cps = codePoints(text);
    struct Lay { int px; std::vector<double> pos; double adv; };
    const auto layout = [&](double sz, double tr) {
        Lay l;
        l.px = pyRound(sz * S);
        double x = 0;
        for (size_t i = 0; i < cps.size(); ++i) {
            if (i)
                x += T.length(font, l.px, cps[i - 1] + cps[i]) - T.length(font, l.px, cps[i - 1]) - T.length(font, l.px, cps[i]) + tr * S;
            l.pos.push_back(x);
            x += T.length(font, l.px, cps[i]);
        }
        l.adv = x;
        return l;
    };
    Lay l = layout(size, tracking);
    if (l.adv / S > maxwidth) {
        const double sc = maxwidth / (l.adv / S);
        l = layout(size * sc, tracking * sc);
    }
    M8 m(int(std::ceil(l.adv)) + 180, int(std::ceil(l.px * 2.1)));
    for (size_t i = 0; i < cps.size(); ++i)
        T.textLS(m, font, l.px, cps[i], 90 + l.pos[i], l.px * 1.35);
    const M8 c = cropInk(m);
    return resizeLanczos(c, pyRound(c.w / double(S)), pyRound(c.h / double(S)));
}
// shifted(m, x, y): the mask moved to (x, y) of the frame, inside the box
inline M8 shifted(const M8 &m, double x, double y)
{
    const double c[6] = {1, 0, BOXX - x, 0, 1, BOXY - y};
    return s77::affineBicubic(m, BW, BH, c);
}
inline M8 opacityLut(const M8 &m, double v)
{
    std::uint8_t lut[256];
    for (int i = 0; i < 256; ++i)
        lut[i] = std::uint8_t(pyRound(i * v));
    M8 out(m.w, m.h);
    for (size_t i = 0; i < m.p.size(); ++i)
        out.p[i] = lut[m.p[i]];
    return out;
}
// im.alpha_composite(solid(mask, colour)) in the box
inline void solidInBox(Rgba &im, const M8 &m, Rgb c) { compositeMask(im, m, BOXX, BOXY, c); }

class Stage91 : public DraftEffect
{
public:
    enum Kind { Counterweight, Halloween };
    Stage91(const GoldText &g, const DraftActor &a, Kind k) : kind(k)
    {
        T.bind(g, a);
        const QString text = a.text.value_or(QString());
        const QString F = QStringLiteral("main");
        if (k == Counterweight) {
            // "ÎN CONTRATIMP": the first word small and warm above, the rest large
            const qsizetype sp = text.indexOf(QLatin1Char(' '));
            const QString p = sp < 0 ? text : text.left(sp);
            QString rest = sp < 0 ? QString() : text.mid(sp + 1);
            if (rest.isEmpty())
                rest = p;
            pre = typeset(T, F, p, 100, 5, 500);
            m = typeset(T, F, rest, 230, 1, 1400);
            x = 960 - m.w / 2.0, y = 565 - m.h / 2.0;
            px = x + 2, py = y - pre.h - 26;
        } else {
            m = typeset(T, F, text, 190, 4, 1620);
            x = 960 - m.w / 2.0, y = 530 - m.h / 2.0;
            const M8 arr8 = shifted(m, x, y);
            arr = MF(BW, BH);
            for (size_t i = 0; i < arr8.p.size(); ++i)
                arr.p[i] = arr8.p[i];
            field = MF(BW, BH);
            rgb = Rgba(BW, BH);
            const double stops[4] = {0, .25, .7, 1};
            const int cols[4][3] = {{236, 213, 181}, {212, 168, 117}, {179, 111, 66}, {137, 61, 35}};
            for (int yy = 0; yy < BH; ++yy) {
                const float Y = float(yy + BOXY);
                const float v = std::clamp((Y - float(y)) / float(m.h), 0.f, 1.f);
                int c[3];
                for (int k2 = 0; k2 < 3; ++k2) {
                    int seg = 0;
                    while (seg < 2 && double(v) > stops[seg + 1])
                        ++seg;
                    const double f = (double(v) - stops[seg]) / (stops[seg + 1] - stops[seg]);
                    c[k2] = int(cols[seg][k2] + (cols[seg + 1][k2] - cols[seg][k2]) * f);
                }
                for (int xx = 0; xx < BW; ++xx) {
                    const float X = float(xx + BOXX);
                    field.at(xx, yy) = (X - 960) + .34f * (Y - 530) + 37 * std::sin(X * .013f + Y * .018f) + 17 * std::sin(Y * .057f - X * .011f)
                                       + 8 * std::sin(X * .049f + Y * .073f);
                    std::uint8_t *q = rgb.px(xx, yy);
                    q[0] = std::uint8_t(c[0]), q[1] = std::uint8_t(c[1]), q[2] = std::uint8_t(c[2]), q[3] = 255;
                }
            }
            const M8 mn = rankFilter(arr8, 5, false);
            edge = MF(BW, BH);
            for (size_t i = 0; i < edge.p.size(); ++i)
                edge.p[i] = std::max(0.f, arr.p[i] - float(mn.p[i])) / 255;
            // the crescent and two original bats, drawn at 3× and reduced (shifted per frame)
            M8 b(660, 465);
            const auto xy = [](double v) { return v * 3; };
            s77::ellipse(b, xy(65), xy(17), xy(155), xy(107), 255);
            s77::ellipse(b, xy(91), xy(5), xy(165), xy(87), 0);
            const double bat[][2] = {{-36, -9}, {-26, -13}, {-17, -8}, {-7, 1}, {-4, -7}, {0, -3}, {4, -7}, {7, 1}, {17, -8}, {26, -13}, {36, -9},
                                     {30, -3}, {21, -3}, {14, 2}, {11, 10}, {4, 7}, {0, 14}, {-4, 7}, {-11, 10}, {-14, 2}, {-21, -3}, {-30, -3}};
            for (const auto &bc : {std::array<double, 3>{48, 49, .62}, std::array<double, 3>{172, 73, .49}}) {
                std::vector<s77::Pt> pts;
                for (const auto &v : bat)
                    pts.push_back({xy(bc[0] + v[0] * bc[2]), xy(bc[1] + v[1] * bc[2])});
                s77::polygon(b, pts, 255);
            }
            badge = resizeLanczos(b, 220, 155);
        }
    }
    void draw(Rgba &out, double t) const override
    {
        const double d = kDesign, e = phase(t, d - .8, d - .04), tail = 1 - e;
        if (t <= 0 || tail <= 1e-8)
            return;
        if (kind == Counterweight) {
            const double p = phase(t, .06, 1.12), q = phase(t, .20, 1.38);
            solidInBox(out, opacityLut(shifted(pre, px - 125 * (1 - p) + 35 * e, py), phase(t, .06, .52) * tail), {238, 139, 84});
            solidInBox(out, opacityLut(shifted(m, x + 145 * (1 - q) - 52 * e, y), phase(t, .20, .74) * tail), {245, 241, 231});
            return;
        }
        // A scorched reveal front across a noise field; a heat glow along the edges of the letters.
        const double p = phase(t, .06, 1.76);
        const float front = float(-1000 + 2000 * p), rin = float(phase(t, .06, .36)), cool = float(1 - phase(t, 1.54, 1.93));
        const float exitFront = float(1000 - 2000 * e), ftail = float(tail);
        const auto smooth = [](float v) { v = std::clamp(v, 0.f, 1.f); return v * v * (3 - 2 * v); };
        Rgba layer(BW, BH);
        for (size_t i = 0; i < arr.p.size(); ++i) {
            if (arr.p[i] == 0)
                continue;
            const float delta = front - field.p[i];
            const float reveal = smooth((delta + 34) / 68) * rin;
            const float exitmask = smooth((exitFront - field.p[i] + 34) / 68);
            const int a = int(std::nearbyintf(arr.p[i] * reveal * exitmask * ftail));
            if (!a)
                continue;
            const float heat = std::exp(-std::pow((delta - 4) / 28, 2.f)) * edge.p[i] * cool;
            const std::uint8_t *c = &rgb.p[i * 4];
            const float hot[3] = {255, 112, 37};
            std::uint8_t *q = &layer.p[i * 4];
            for (int k = 0; k < 3; ++k)
                q[k] = std::uint8_t(std::clamp(float(c[k]) + (hot[k] - float(c[k])) * heat, 0.f, 255.f));
            q[3] = std::uint8_t(a);
        }
        composite(out, layer, BOXX, BOXY);
        const double b = phase(t, .35, 1.58);
        solidInBox(out, opacityLut(shifted(badge, 850, 286 + 24 * (1 - b)), b * tail), {199, 152, 105});
    }

private:
    Kind kind;
    Shaper T;
    M8 m, pre, badge;
    double x = 0, y = 0, px = 0, py = 0;
    MF arr, field, edge;
    Rgba rgb;
};

// ---------------------------------------------------------------------------------------------
// Stage 96 (96A Fault Line, 96B Monolith): the recovered historical scripts, exact. Their time is
// normalised to the clip (t = frame / 149 at 25 fps over 6 s), so the whole design scales with the
// clip: no static hold exists (adaptation gate). Full-frame translucent actors (a vignette of grey
// lines, scanlines, a light band) are part of the approved design and kept.
class Stage96 : public DraftEffect
{
public:
    enum Kind { FaultLine, Monolith };
    Stage96(const GoldText &g, const DraftActor &a, Kind k) : kind(k)
    {
        T.bind(g, a);
        title = a.text.value_or(QString());
        sub = a.secondary.value_or(QString());
        main = k == FaultLine ? textRgba(QStringLiteral("serif_bold"), 126, title, {238, 238, 236, 255}, 4)
                              : textRgba(QStringLiteral("sans_black"), 168, title, {247, 247, 245, 255}, 2);
    }
    // text_width(): the characters' textbbox widths plus tracking between them
    double textWidth(const QString &f, int px, const std::vector<QString> &cps, double tracking) const
    {
        double x = 0;
        for (size_t i = 0; i < cps.size(); ++i) {
            const TextBox b = T.la(f, px, cps[i]);
            x += (b.right - b.left) + (i + 1 < cps.size() ? tracking : 0);
        }
        return x;
    }
    // ImageDraw.text((x, y), s, fill) onto RGBA (Paste.c's alpha-aware fill)
    void textAt(Rgba &im, const QString &f, int px, const QString &s, double x, double y, const s77::Ink &c) const
    {
        const TextBox b = T.la(f, px, s);
        const int ox = int(std::floor(x)) + b.left - 2, oy = int(std::floor(y)) + b.top - 2;
        M8 m(b.right - b.left + 6, b.bottom - b.top + 6);
        T.textLA(m, f, px, s, x - ox, y - oy);
        s77::fillMask(im, m, ox, oy, c);
    }
    // draw_tracked_text(img, pos, text, font, fill, tracking, anchor)
    void tracked(Rgba &im, double x, double y, const QString &f, int px, const QString &s, const s77::Ink &c, double tracking, bool mt) const
    {
        const std::vector<QString> cps = codePoints(s);
        if (mt)
            x -= textWidth(f, px, cps, tracking) / 2;
        for (size_t i = 0; i < cps.size(); ++i) {
            textAt(im, f, px, cps[i], x, y, c);
            const TextBox b = T.la(f, px, cps[i]);
            x += (b.right - b.left) + (i + 1 < cps.size() ? tracking : 0);
        }
    }
    // make_text_rgba(text, font, fill, tracking)
    Rgba textRgba(const QString &f, int px, const QString &s, const s77::Ink &c, double tracking) const
    {
        const std::vector<QString> cps = codePoints(s);
        const double width = textWidth(f, px, cps, tracking);
        const TextBox b = T.la(f, px, s);
        Rgba img(int(width + 20), int(double(b.bottom - b.top) + 20));
        tracked(img, 10, 10 - b.top, f, px, s, c, tracking, false);
        return img;
    }
    static void hline(Rgba &im, int y, const s77::Ink &c)
    {
        if (y < 0 || y >= im.h)
            return;
        for (int x = 0; x < im.w; ++x)
            s77::set(im, x, y, c);
    }
    static Rgba blurRgba(const Rgba &src, double radius)
    {
        Rgba out = src;
        for (int k = 0; k < 4; ++k) {
            M8 ch(src.w, src.h);
            for (size_t i = 0; i < ch.p.size(); ++i)
                ch.p[i] = src.p[i * 4 + size_t(k)];
            const M8 b = pilBlur(ch, radius);
            for (size_t i = 0; i < b.p.size(); ++i)
                out.p[i * 4 + size_t(k)] = b.p[i];
        }
        return out;
    }
    static void alphaPoint(Rgba &im, double k) // putalpha(A.point(lambda p: int(p * k)))
    {
        for (size_t i = 3; i < im.p.size(); i += 4)
            im.p[i] = std::uint8_t(int(im.p[i] * k));
    }
    void draw(Rgba &out, double td) const override
    {
        const int W = 1920, H = 1080;
        const double t = td / (149.0 / 25.0); // i / (FRAMES − 1)
        const auto clamp = [](double v) { return std::clamp(v, 0.0, 1.0); };
        const auto lerp = [](double a, double b, double x) { return a + (b - a) * x; };
        const auto outCubic = [](double x) { return 1 - std::pow(1 - x, 3); };
        Rgba img(W, H);
        if (kind == FaultLine) {
            for (int y = 0; y < H; ++y) {
                const int v = int(10 + 12 * (1 - std::fabs(y - H / 2.0) / (H / 2.0)));
                hline(img, y, {v, v, v, 18});
            }
            const double resolve = outCubic(clamp(t / 1.2)), mis = lerp(54, 0, resolve), blur = lerp(3.2, 0, resolve);
            Rgba top = crop(main, 0, 0, main.w, main.h / 2), bot = crop(main, 0, main.h / 2, main.w, main.h);
            if (blur > 0.1)
                top = blurRgba(top, blur), bot = blurRgba(bot, blur);
            const double sa = t < 1.3 ? 180 * (1 - std::fabs(clamp((t - 0.55) / 0.35) - 0.5) * 2) : 0;
            const int seam = std::max(0, int(sa) / 2);
            s77::rectangle(img, 280, H / 2 + 8, W - 280, H / 2 + 10, s77::Ink{220, 220, 220, seam});
            const int x = int(960 - main.w / 2.0), y = int(520 - main.h / 2.0);
            composite(img, top, x - int(mis), y - int(lerp(12, 0, resolve)));
            composite(img, bot, x + int(mis), y + main.h / 2 + int(lerp(10, 0, resolve)));
            const double subOp = clamp((t - 0.9) / 0.35), subY = lerp(H / 2.0 + 92, H / 2.0 + 112, outCubic(clamp((t - 0.85) / 0.45)));
            tracked(img, W / 2.0, subY, QStringLiteral("sans_regular"), 38, sub, {185, 185, 185, int(255 * subOp)}, 8, true);
            for (int yy = 0; yy < H; yy += 4)
                hline(img, yy, {255, 255, 255, yy % 8 == 0 ? 6 : 4});
            if (t > 0.92)
                alphaPoint(img, 1 - clamp((t - 0.92) / 0.08));
        } else {
            for (int y = 0; y < H; ++y) {
                const int v = int(8 + 18 * (1 - std::fabs(y - H * 0.52) / (H * 0.6)));
                hline(img, y, {v, v, v, 14});
            }
            const double t9 = clamp(t / 0.9), s1 = 1.7, eb = 1 + (s1 + 1) * std::pow(t9 - 1, 3) + s1 * std::pow(t9 - 1, 2);
            const double y = lerp(H + 140, H / 2.0 - 15, eb), scale = lerp(1.08, 1.0, outCubic(clamp(t / 0.8)));
            const int tw = std::max(1, int(main.w * scale)), th = std::max(1, int(main.h * scale));
            const Rgba ts = s77::resizeLanczos(main, tw, th);
            Rgba shadow = blurRgba(ts, 18);
            for (size_t i = 3; i < shadow.p.size(); i += 4)
                shadow.p[i] = std::uint8_t(int(shadow.p[i] * 0.4));
            composite(img, shadow, int(970 - shadow.w / 2.0), int(y + 18 - shadow.h / 2.0));
            composite(img, ts, int(960 - ts.w / 2.0), int(y - ts.h / 2.0));
            const double sweep = clamp((t - 0.16) / 0.18);
            if (sweep < 1) {
                const double x = lerp(-200, W + 200, sweep);
                Rgba band(W, H);
                s77::polygon(band, {{x - 120, 0}, {x + 40, 0}, {x - 200, double(H)}, {x - 360, double(H)}}, s77::Ink{255, 255, 255, 28});
                composite(img, band, 0, 0);
            }
            const double subOp = clamp((t - 0.55) / 0.25);
            tracked(img, W / 2.0, H / 2.0 + 130, QStringLiteral("sans_regular"), 32, sub, {184, 184, 184, int(255 * subOp)}, 10, true);
            if (t > 0.93) {
                const double p = clamp((t - 0.93) / 0.07);
                Rgba moved(W, H);
                composite(moved, img, 0, int(lerp(0, 70, p)));
                img = moved;
                alphaPoint(img, 1 - p);
            }
        }
        composite(out, img, 0, 0);
    }

private:
    Kind kind;
    Shaper T;
    QString title, sub;
    Rgba main;
};

// ---------------------------------------------------------------------------------------------
// The hold of every script here is static (each script cached it, and its tests assert so), so the
// frame of the hold is drawn once and reused: a paper title costs 0.1–0.25 s a frame to draw.
// Preview and export may share the effect, hence the lock.
class HoldCached : public DraftEffect
{
public:
    HoldCached(std::shared_ptr<const DraftEffect> inner, double a, double b) : inner_(std::move(inner)), a_(a), b_(b) {}
    void draw(Rgba &f, double t) const override
    {
        if (t < a_ || t > b_) {
            inner_->draw(f, t);
            return;
        }
        std::shared_ptr<const Rgba> held;
        {
            std::lock_guard<std::mutex> lk(m_);
            if (!held_) {
                auto im = std::make_shared<Rgba>(FW, FH);
                inner_->draw(*im, (a_ + b_) / 2);
                held_ = im;
            }
            held = held_;
        }
        composite(f, *held, 0, 0);
    }

private:
    std::shared_ptr<const DraftEffect> inner_;
    double a_, b_;
    mutable std::mutex m_;
    mutable std::shared_ptr<const Rgba> held_;
};

} // namespace s91

// ---------------------------------------------------------------------------------------------
inline const QStringList &stage91Kinds()
{
    static const QStringList k = {
        QStringLiteral("quiethour"), QStringLiteral("breakingpoint"), QStringLiteral("fieldnotes"),
        QStringLiteral("horizonfold"), QStringLiteral("longexposure"), QStringLiteral("chapterreel"),
        QStringLiteral("silveretch"), QStringLiteral("imprint"), QStringLiteral("marginofmeaning"),
        QStringLiteral("prismpassage"), QStringLiteral("focalplanes"), QStringLiteral("ribboncut"),
        QStringLiteral("undercurrent"), QStringLiteral("counterform"), QStringLiteral("rakinglight"),
        QStringLiteral("echoconvergence"), QStringLiteral("hingesequence"), QStringLiteral("sidelong"),
        QStringLiteral("redacted"), QStringLiteral("weighttransfer"), QStringLiteral("irisgate"),
        QStringLiteral("suspension"), QStringLiteral("tessera"), QStringLiteral("contratimp"),
        QStringLiteral("witchinghour"), QStringLiteral("faultline"), QStringLiteral("monolith"),
        QStringLiteral("christmasevergreen"), QStringLiteral("paschalvigil"), QStringLiteral("annunciation"),
    };
    return k;
}

inline std::shared_ptr<const DraftEffect> makeStage91Raw(const GoldText &g, const DraftActor &a)
{
    using namespace s91;
    const QString &k = a.kind;
    if (k == QLatin1String("quiethour"))
        return std::make_shared<Stage95>(g, a, Stage95::Focus);
    if (k == QLatin1String("breakingpoint"))
        return std::make_shared<Stage95>(g, a, Stage95::Shutter);
    if (k == QLatin1String("fieldnotes"))
        return std::make_shared<Stage95>(g, a, Stage95::Locator);
    if (k == QLatin1String("horizonfold"))
        return std::make_shared<Stage97>(g, a, Stage97::Hinge);
    if (k == QLatin1String("longexposure"))
        return std::make_shared<Stage97>(g, a, Stage97::Exposure);
    if (k == QLatin1String("chapterreel"))
        return std::make_shared<Stage97>(g, a, Stage97::Index);
    if (k == QLatin1String("silveretch"))
        return std::make_shared<Stage98>(g, a, Stage98::Etch);
    if (k == QLatin1String("imprint"))
        return std::make_shared<Stage98>(g, a, Stage98::Relief);
    if (k == QLatin1String("marginofmeaning"))
        return std::make_shared<Stage98>(g, a, Stage98::Quote);
    if (k == QLatin1String("prismpassage"))
        return std::make_shared<Stage99>(g, a, Stage99::Prism);
    if (k == QLatin1String("focalplanes"))
        return std::make_shared<Stage99>(g, a, Stage99::Focus);
    if (k == QLatin1String("ribboncut"))
        return std::make_shared<Stage99>(g, a, Stage99::Ribbon);
    if (k == QLatin1String("contratimp"))
        return std::make_shared<Stage91>(g, a, Stage91::Counterweight);
    if (k == QLatin1String("witchinghour"))
        return std::make_shared<Stage91>(g, a, Stage91::Halloween);
    if (k == QLatin1String("christmasevergreen"))
        return std::make_shared<paper::Stage92B>(g, a);
    if (k == QLatin1String("paschalvigil"))
        return std::make_shared<paper::Stage93C>(g, a);
    if (k == QLatin1String("annunciation"))
        return std::make_shared<paper::Stage94C>(g, a);
    if (k == QLatin1String("faultline"))
        return std::make_shared<Stage96>(g, a, Stage96::FaultLine);
    if (k == QLatin1String("monolith"))
        return std::make_shared<Stage96>(g, a, Stage96::Monolith);
    struct K { const char *k; int stage, kind; };
    static const K more[] = {{"undercurrent", 100, Stage100::Wave}, {"counterform", 100, Stage100::Knockout},
                             {"rakinglight", 101, Stage101::Light}, {"echoconvergence", 101, Stage101::Echo},
                             {"hingesequence", 101, Stage101::Hinge}, {"sidelong", 102, Stage102::Shadow},
                             {"redacted", 102, Stage102::Redact}, {"weighttransfer", 102, Stage102::Weight},
                             {"irisgate", 103, Stage103::Iris}, {"suspension", 103, Stage103::Suspension},
                             {"tessera", 103, Stage103::Tessera}};
    for (const K &m : more) {
        if (k != QLatin1String(m.k))
            continue;
        switch (m.stage) {
        case 100: return std::make_shared<Stage100>(g, a, Stage100::Kind(m.kind));
        case 101: return std::make_shared<Stage101>(g, a, Stage101::Kind(m.kind));
        case 102: return std::make_shared<Stage102>(g, a, Stage102::Kind(m.kind));
        default: return std::make_shared<Stage103>(g, a, Stage103::Kind(m.kind));
        }
    }
    return nullptr;
}

// The title with its static hold drawn once (96A/96B have none: their time is the clip's).
inline std::shared_ptr<const DraftEffect> makeStage91(const GoldText &g, const DraftActor &a)
{
    std::shared_ptr<const DraftEffect> fx = makeStage91Raw(g, a);
    if (!fx)
        return fx;
    const QString &k = a.kind;
    double hs = -1, he = -1;
    if (k == QLatin1String("contratimp") || k == QLatin1String("witchinghour"))
        hs = 2.0, he = s91::kDesign - .8;
    else if (k == QLatin1String("christmasevergreen") || k == QLatin1String("paschalvigil"))
        hs = 2.0, he = s91::kDesign - .92;
    else if (k == QLatin1String("annunciation"))
        hs = 2.28, he = s91::kDesign - 1.0;
    else if (k != QLatin1String("faultline") && k != QLatin1String("monolith"))
        hs = s91::cfg(k).entry, he = s91::kDesign - s91::cfg(k).exitLen;
    return hs >= 0 ? std::make_shared<s91::HoldCached>(fx, hs, he) : fx;
}

} // namespace drift::scene::draft
