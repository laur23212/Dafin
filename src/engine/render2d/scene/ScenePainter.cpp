#include "engine/render2d/scene/ScenePainter.h"
#include "engine/render2d/scene/ScenePathDraw.h"
#include "core/scene/SceneShapes.h"

#include "core/scene/SceneKeycaps.h"
#include "core/scene/SceneMaskKernel.h"
#include "engine/render2d/scene/SceneDraftEffects.h"
#include "engine/render2d/scene/SceneGoldEffects.h"
#include "engine/render2d/text/fonts/SkiaFonts.h"

#include <QImage>
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMetrics.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/core/SkRegion.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkStream.h"
#include "include/core/SkSurface.h"
#include "include/core/SkSurfaceProps.h"
#include "include/core/SkFontArguments.h"
#include "include/core/SkTypeface.h"
#if defined(SK_FONTMGR_FREETYPE_EMPTY_AVAILABLE)
#include "include/ports/SkFontMgr_empty.h"
#endif
#include "modules/skshaper/include/SkShaper.h"
#include "modules/skshaper/include/SkShaper_harfbuzz.h"
#include "modules/skunicode/include/SkUnicode_icu.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QMutex>
#include <QPair>
#include <QSet>
#include <QStandardPaths>

#include <array>
#include <cfenv>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

#ifdef DAFIN_SCENE_FREETYPE
// Dafin's private FreeType 2.14.3 (cmake/DafinFreeType.cmake), its symbols renamed dafin_*.
#include "dafin_ft_prefix.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_GLYPH_H
#include FT_OUTLINE_H
#include FT_STROKER_H
#include FT_TRUETYPE_TABLES_H
#include FT_MULTIPLE_MASTERS_H
#endif

namespace drift::skia {

using scene::Actor;
using scene::Channels;
using scene::Profile;
using scene::Rgba;
using scene::Scene;
using scene::TimedBlock;

namespace {

constexpr int kSS = 2; // sprite2x supersampling (a flattened group may draw its sprite at its own "ss")

// Python's round(): half to even.
double roundHalfEven(double v)
{
    std::fesetround(FE_TONEAREST);
    return std::nearbyint(v);
}

// ---- fonts -----------------------------------------------------------------------------------

QHash<QString, QStringList> fontIndex(const QStringList &dirs)
{
    static QMutex mutex;
    static QHash<QString, QHash<QString, QStringList>> cache;
    const QString key = dirs.join(QLatin1Char('\n'));
    QMutexLocker lock(&mutex);
    if (const auto it = cache.constFind(key); it != cache.constEnd())
        return it.value();
    QHash<QString, QStringList> index;
    for (const QString &dir : dirs) {
        if (!QFileInfo(dir).isDir())
            continue;
        QStringList found;
        QDirIterator it(dir, {QStringLiteral("*.ttf"), QStringLiteral("*.otf"), QStringLiteral("*.ttc"),
                              QStringLiteral("*.TTF"), QStringLiteral("*.OTF")},
                        QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            found << it.next();
        found.sort();
        for (const QString &path : std::as_const(found))
            index[QFileInfo(path).fileName()].append(path);
    }
    cache.insert(key, index);
    return index;
}

QString fileSha256(const QString &path)
{
    static QMutex mutex;
    static QHash<QString, QString> cache;
    QMutexLocker lock(&mutex);
    if (const auto it = cache.constFind(path); it != cache.constEnd())
        return it.value();
    QFile f(path);
    QString hex;
    if (f.open(QIODevice::ReadOnly)) {
        QCryptographicHash h(QCryptographicHash::Sha256);
        h.addData(&f);
        hex = QString::fromLatin1(h.result().toHex());
    }
    cache.insert(path, hex);
    return hex;
}

QString resolveFont(const scene::FontSpec &spec, const QStringList &dirs, QString *error)
{
    QStringList candidates;
    if (QFileInfo(spec.file).isAbsolute() && QFileInfo::exists(spec.file))
        candidates << spec.file;
    else if (QFileInfo(spec.file).isAbsolute()) // Dafin: a picked font whose folder moved (another install): by its file name
        candidates = fontIndex(dirs).value(QFileInfo(spec.file).fileName());
    else
        candidates = fontIndex(dirs).value(spec.file);
    const QString package = spec.package.isEmpty() ? QString() : QStringLiteral(" (package: %1)").arg(spec.package);
    if (candidates.isEmpty()) {
        *error = QStringLiteral("font file %1 (%2) not found%3").arg(spec.file, spec.family, package);
        return {};
    }
    if (spec.sha256.isEmpty())
        return candidates.first();
    for (const QString &c : std::as_const(candidates))
        if (fileSha256(c) == spec.sha256)
            return c;
    *error = QStringLiteral("font %1: no file with sha256 %2… (found %3 other cut(s))%4")
                 .arg(spec.file, spec.sha256.left(12))
                 .arg(candidates.size())
                 .arg(package);
    return {};
}

// ---- PIL's Lanczos resample, exactly (Resample.c, 8 bpc) -------------------------------------

double sincf(double x)
{
    if (x == 0.0)
        return 1.0;
    x *= M_PI;
    return std::sin(x) / x;
}

double lanczos(double x)
{
    return (x > -3.0 && x < 3.0) ? sincf(x) * sincf(x / 3.0) : 0.0;
}

struct Coeffs
{
    int ksize = 0;
    std::vector<int> bounds;   // xmin, xcount per output
    std::vector<int> kk;       // fixed-point weights
};

constexpr int kPrecisionBits = 32 - 8 - 2;

Coeffs precompute(int inSize, int outSize)
{
    const double scale = double(inSize) / outSize;
    const double filterscale = qMax(1.0, scale);
    const double support = 3.0 * filterscale;
    Coeffs c;
    c.ksize = int(std::ceil(support)) * 2 + 1;
    c.bounds.resize(outSize * 2);
    c.kk.assign(size_t(outSize) * c.ksize, 0);
    std::vector<double> k(c.ksize);
    for (int xx = 0; xx < outSize; ++xx) {
        const double center = (xx + 0.5) * scale;
        const double ss = 1.0 / filterscale;
        int xmin = int(center - support + 0.5);
        if (xmin < 0)
            xmin = 0;
        int xmax = int(center + support + 0.5);
        if (xmax > inSize)
            xmax = inSize;
        xmax -= xmin;
        double ww = 0.0;
        for (int x = 0; x < xmax; ++x) {
            const double w = lanczos((x + xmin - center + 0.5) * ss);
            k[x] = w;
            ww += w;
        }
        for (int x = 0; x < xmax; ++x)
            k[x] = ww != 0.0 ? k[x] / ww : k[x];
        for (int x = xmax; x < c.ksize; ++x)
            k[x] = 0;
        for (int x = 0; x < c.ksize; ++x) {
            const double v = k[x] * (1 << kPrecisionBits);
            c.kk[size_t(xx) * c.ksize + x] = int(v < 0 ? v - 0.5 : v + 0.5);
        }
        c.bounds[xx * 2] = xmin;
        c.bounds[xx * 2 + 1] = xmax;
    }
    return c;
}

inline quint8 clip8(qint64 v)
{
    v >>= kPrecisionBits;
    return quint8(v < 0 ? 0 : (v > 255 ? 255 : v));
}

// 4-channel uint8 image, row-major.
struct Img
{
    int w = 0, h = 0;
    std::vector<quint8> px;
    quint8 *at(int x, int y) { return &px[(size_t(y) * w + x) * 4]; }
    const quint8 *at(int x, int y) const { return &px[(size_t(y) * w + x) * 4]; }
};

Img resampleH(const Img &in, int outW)
{
    const Coeffs c = precompute(in.w, outW);
    Img out{outW, in.h, std::vector<quint8>(size_t(outW) * in.h * 4)};
    for (int y = 0; y < in.h; ++y)
        for (int xx = 0; xx < outW; ++xx) {
            const int xmin = c.bounds[xx * 2], xmax = c.bounds[xx * 2 + 1];
            const int *k = &c.kk[size_t(xx) * c.ksize];
            for (int ch = 0; ch < 4; ++ch) {
                qint64 ss = qint64(1) << (kPrecisionBits - 1);
                for (int x = 0; x < xmax; ++x)
                    ss += qint64(in.at(x + xmin, y)[ch]) * k[x];
                out.at(xx, y)[ch] = clip8(ss);
            }
        }
    return out;
}

Img resampleV(const Img &in, int outH)
{
    const Coeffs c = precompute(in.h, outH);
    Img out{in.w, outH, std::vector<quint8>(size_t(in.w) * outH * 4)};
    for (int yy = 0; yy < outH; ++yy) {
        const int ymin = c.bounds[yy * 2], ymax = c.bounds[yy * 2 + 1];
        const int *k = &c.kk[size_t(yy) * c.ksize];
        for (int x = 0; x < in.w; ++x)
            for (int ch = 0; ch < 4; ++ch) {
                qint64 ss = qint64(1) << (kPrecisionBits - 1);
                for (int y = 0; y < ymax; ++y)
                    ss += qint64(in.at(x, y + ymin)[ch]) * k[y];
                out.at(x, yy)[ch] = clip8(ss);
            }
    }
    return out;
}

inline quint8 muldiv255(int a, int b)
{
    const int tmp = a * b + 128;
    return quint8(((tmp >> 8) + tmp) >> 8);
}

// Image.resize(..., LANCZOS) on an RGBA image: premultiplied (RGBa) both ways, as Pillow does.
Img pilResizeRgba(Img img, int outW, int outH)
{
    for (size_t i = 0; i < img.px.size(); i += 4) {
        const int a = img.px[i + 3];
        for (int ch = 0; ch < 3; ++ch)
            img.px[i + ch] = muldiv255(img.px[i + ch], a);
    }
    if (outW != img.w)
        img = resampleH(img, outW);
    if (outH != img.h)
        img = resampleV(img, outH);
    for (size_t i = 0; i < img.px.size(); i += 4) {
        const int a = img.px[i + 3];
        if (a == 0 || a == 255)
            continue;
        for (int ch = 0; ch < 3; ++ch) {
            const int v = 255 * img.px[i + ch] / a;
            img.px[i + ch] = quint8(v > 255 ? 255 : v);
        }
    }
    return img;
}

// ---- glyph runs ------------------------------------------------------------------------------

struct GlyphRun
{
    SkFont font;
    std::vector<SkGlyphID> glyphs;
    std::vector<SkPoint> pos; // glyph positions relative to the text's origin (pen + offset)
    SkScalar end = 0;         // pen position after the run's last advance
    std::vector<SkPoint> offsets; // HarfBuzz glyph offsets (marks); folded into pos by the shaper
};

class CollectRuns final : public SkShaper::RunHandler
{
public:
    std::vector<GlyphRun> runs;
    SkScalar x = 0;

    void beginLine() override {}
    void runInfo(const RunInfo &) override {}
    void commitRunInfo() override {}
    Buffer runBuffer(const RunInfo &info) override
    {
        GlyphRun run{info.fFont, std::vector<SkGlyphID>(info.glyphCount), std::vector<SkPoint>(info.glyphCount), 0,
                     std::vector<SkPoint>(info.glyphCount)};
        runs.push_back(std::move(run));
        // With an offsets buffer SkShaper writes the bare pen positions and the offsets apart, so the
        // advances can be read back from consecutive pens (quantizeLikeHbFt).
        return {runs.back().glyphs.data(), runs.back().pos.data(), runs.back().offsets.data(), nullptr, {x, 0}};
    }
    void commitRunBuffer(const RunInfo &info) override
    {
        x += info.fAdvance.fX;
        runs.back().end = x;
    }
    void commitLine() override {}
};

// The scene fonts as FreeType faces on every platform. The reference measures and draws with PIL,
// which is FreeType; the platform manager would be DirectWrite on Windows and CoreText on macOS,
// whose hinting and glyph boxes are not PIL's (13C U3 moved 0.501 px on Windows only). Builds
// without Skia's FreeType typeface (no SK_FONTMGR_FREETYPE_EMPTY_AVAILABLE) keep the platform one.
sk_sp<SkFontMgr> sceneFontMgr()
{
#if defined(SK_FONTMGR_FREETYPE_EMPTY_AVAILABLE)
    static const sk_sp<SkFontMgr> mgr = SkFontMgr_New_Custom_Empty();
    if (mgr)
        return mgr;
#endif
    return systemFontMgr();
}

SkFont pixelFont(const sk_sp<SkTypeface> &tf, double size)
{
    SkFont f(tf, SkScalar(size));
    f.setHinting(SkFontHinting::kNormal);
    f.setSubpixel(false);
    // PIL lays glyphs out with unhinted (linear) advances, in 26.6 (quantizeLikeHbFt), and puts
    // each one on a whole pixel.
    f.setLinearMetrics(true);
    f.setEdging(SkFont::Edging::kAntiAlias);
    f.setBaselineSnap(true);
    return f;
}

// PIL's Raqm layout keeps every advance in FreeType's 26.6: HarfBuzz runs on hb-ft, so a glyph
// advances by its linear advance rounded to 1/64 px, (v + 512) >> 10 of the 16.16 value, plus its
// GPOS adjustment scaled to 26.6 by HarfBuzz (em_mult: (units * mult + 32768) >> 16, mult =
// (px * 64 << 16) / upem). The pens are summed as integers and put on whole pixels with PIXEL().
// SkShaper keeps 16.16 instead, and the difference decides ties: ALT at 43 px ends at 72.498 px in
// Skia (key 162 px) but at 4640/64 = 72.5 px in PIL, PIXEL() 73 (key 164 px, 13A relayout). So the
// shaped run is put back on PIL's grid: the unkerned advance is Skia's linear width (FreeType's
// linearHoriAdvance), the kerning is whatever the shaper added to it, in font units.
// Returns the pen after the run, relative to `atX`, in 26.6.
qint64 quantizeLikeHbFt(GlyphRun &r, const SkFont &shapedWith, SkScalar atX, qint64 pen26)
{
    const size_t n = r.glyphs.size();
    if (n == 0)
        return pen26;
    const double size = double(shapedWith.getSize());
    const int upem = shapedWith.getTypeface() ? shapedWith.getTypeface()->getUnitsPerEm() : 0;
    if (size <= 0 || upem <= 0)
        return std::llround(double(r.end - atX) * 64.0); // nothing to scale with: leave the run as shaped
    std::vector<SkScalar> widths(n);
    shapedWith.getWidths({r.glyphs.data(), n}, {widths.data(), n});
    const qint64 mult = (qint64(std::llround(size * 64.0)) << 16) / upem;
    const auto emMult = [mult](qint64 units) { return (units * mult + 32768) >> 16; };
    const auto units = [&](double px) { return qint64(std::llround(px * upem / size)); };
    for (size_t i = 0; i < n; ++i) {
        const double shaped = double((i + 1 < n ? r.pos[i + 1].fX : r.end) - r.pos[i].fX);
        const qint64 linear16 = std::llround(double(widths[i]) * 65536.0);
        const qint64 adv26 = ((linear16 + 512) >> 10) + emMult(units(shaped - double(widths[i])));
        const qint64 off26 = emMult(units(double(r.offsets[i].fX)));
        r.pos[i].fX = atX + SkScalar(double(pen26 + off26) / 64.0);
        r.pos[i].fY += r.offsets[i].fY;
        pen26 += adv26;
    }
    r.end = atX + SkScalar(double(pen26) / 64.0);
    return pen26;
}

// Both profiles shape with HarfBuzz and the font's linear advances, on PIL's 26.6 grid
// (quantizeLikeHbFt). sprite2x: cmap glyphs and pair kerning, no ligatures or contextual forms, so
// those features are off. mask1x is RAQM: HarfBuzz's default features.
// letterSpacing draws one character at a time, as the proofs did.
std::vector<GlyphRun> shapedLayout(const SkFont &font, const QString &text, double letterSpacing, bool ligatures,
                                   double *advance = nullptr, const QStringList &extraFeatures = {})
{
    static const sk_sp<SkUnicode> unicode = SkUnicodes::ICU::Make();
    static QMutex mutex; // one shaper, not thread-safe
    QMutexLocker lock(&mutex);
    static const std::unique_ptr<SkShaper> shaper = SkShapers::HB::ShapeDontWrapOrReorder(unicode, nullptr);
    std::vector<GlyphRun> out;
    const auto shapeOne = [&](const QString &s, double atX) {
        const QByteArray utf8 = s.toUtf8();
        const size_t n = size_t(utf8.size());
        CollectRuns h;
        h.x = SkScalar(atX);
        if (!shaper || n == 0)
            return atX;
        // Advances come from the unhinted outline, fractional as PIL's are; the glyphs are then
        // drawn hinted with `font`.
        SkFont unhinted = font;
        unhinted.setHinting(SkFontHinting::kNone);
        unhinted.setSubpixel(true); // SkShaper rounds advances of a non-subpixel font
        SkShaper::TrivialFontRunIterator fonts(unhinted, n);
        SkShaper::TrivialBiDiRunIterator bidi(0, n);
        std::unique_ptr<SkShaper::ScriptRunIterator> script = SkShapers::HB::ScriptRunIterator(utf8.constData(), n);
        SkShaper::TrivialLanguageRunIterator language("", n);
        std::vector<SkShaper::Feature> features;
        if (!ligatures)
            for (const char *tag : {"liga", "clig", "calt", "rlig", "dlig"})
                features.push_back({SkSetFourByteTag(tag[0], tag[1], tag[2], tag[3]), 0, 0, n});
        for (const QString &f : extraFeatures) // features=['tnum'], …: on over the whole text
            if (f.size() == 4)
                features.push_back({SkSetFourByteTag(char(f[0].unicode()), char(f[1].unicode()), char(f[2].unicode()), char(f[3].unicode())), 1, 0, n});
        shaper->shape(utf8.constData(), n, fonts, bidi, *script, language, features.data(), features.size(), 1e9f, &h);
        qint64 pen26 = 0;
        for (GlyphRun &r : h.runs) {
            pen26 = quantizeLikeHbFt(r, unhinted, SkScalar(atX), pen26);
            r.font = font;
            out.push_back(std::move(r));
        }
        return h.runs.empty() ? double(h.x) : atX + double(pen26) / 64.0;
    };
    double end = 0.0;
    if (letterSpacing == 0.0) {
        end = shapeOne(text, 0.0);
    } else {
        double x = 0.0;
        for (const QChar c : text)
            end = x = shapeOne(QString(c), x) + letterSpacing;
    }
    if (advance)
        *advance = end;
    return out;
}

std::vector<GlyphRun> basicLayout(const SkFont &font, const QString &text, double *advance = nullptr)
{
    return shapedLayout(font, text, 0.0, false, advance);
}

// mask1x letterSpacing, as render.py's Mask1x.text_mask draws it: one code point at a time (a
// surrogate pair stays whole), the pen starting at `penX` and moving by the character's advance on
// hb-ft's 26.6 grid plus the spacing, in double and in the reference's order (x += adv + sp). Each
// character goes on the pixel PIL snaps that pen to (pilPenPixel), which is not floor(x + 0.5):
// 10.495 is pixel 11 in PIL. Glyph positions stay relative to `penX`, as maskText's origin.
int pilTopLs(const SkFont &font, const QString &text);

// Each character is drawn with anchor 'lt' (text_mask), so its own ink top, not the line's, sits
// on the line's top: a character is lowered by (its top − the whole text's top), both getbbox
// tops with anchor 'ls'. A lowercase letter comes out higher than a capital.
std::vector<GlyphRun> spacedLayout(const SkFont &font, const QString &text, double letterSpacing, double penX,
                                   std::vector<int> *pens = nullptr)
{
    std::vector<GlyphRun> out;
    const int wholeTop = pilTopLs(font, text);
    double x = penX;
    for (qsizetype i = 0; i < text.size();) {
        const qsizetype len =
            text.at(i).isHighSurrogate() && i + 1 < text.size() && text.at(i + 1).isLowSurrogate() ? 2 : 1;
        const QString ch = text.mid(i, len);
        i += len;
        double adv = 0.0;
        std::vector<GlyphRun> one = shapedLayout(font, ch, 0.0, true, &adv); // adv: pen26 / 64, exact
        const int px = pilPenPixel(x);
        if (pens)
            pens->push_back(px);
        const int dy = wholeTop - pilTopLs(font, ch);
        for (GlyphRun &r : one) {
            for (SkPoint &p : r.pos)
                p.fX += SkScalar(double(px) - penX), p.fY += SkScalar(dy);
            out.push_back(std::move(r));
        }
        x += adv + letterSpacing;
    }
    return out;
}

// Which layout PIL used: basic (no ligatures or contextual alternates), or RAQM (HarfBuzz's
// defaults, plus any features the script asked for).
struct PilLayout
{
    bool raqm = false;
    QStringList features;
};

std::vector<GlyphRun> pilLayout(const SkFont &font, const QString &text, const PilLayout &l, double *advance = nullptr)
{
    return l.raqm ? shapedLayout(font, text, 0.0, true, advance, l.features) : basicLayout(font, text, advance);
}

// PIL's textbbox / getbbox of a basic layout, pen at 0 and the baseline at 0 (anchor "ls"): the
// glyphs' boxes (FT_GLYPH_BBOX_PIXELS), widened to the pen on the left, to the rounded advance on
// the right and to the baseline below/above.
// It is not the ink: "File" is 0..135 at 84 px although its ink is 7..133. render.py measures
// fitBox and centres group texts with it, so the native layout must too.
struct PilBox
{
    int left = 0, top = 0, right = 0, bottom = 0;
    double advance = 0.0;
};

// The layout's pen positions and total advance in FreeType's 26.6 units, as PIL sums them: every
// glyph advance is a whole 1/64 px (HarfBuzz at a 64× scale), Skia's shaper keeps 1/65536. Only
// the measurements use this; the drawn glyphs keep Skia's positions. ("Export settings and more"
// at 126 px: 1479.50 in PIL, 1479.49 unquantised, which rounds the other way.)
double quantisedPens(const std::vector<GlyphRun> &runs, double end, std::vector<double> *pens)
{
    std::vector<double> x;
    for (const GlyphRun &r : runs)
        for (const SkPoint &p : r.pos)
            x.push_back(p.fX);
    double q = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        if (pens)
            pens->push_back(q);
        const double next = i + 1 < x.size() ? x[i + 1] : end;
        q += std::round((next - x[i]) * 64.0) / 64.0;
    }
    return x.empty() ? end : q;
}

double pilAdvance(const SkFont &font, const QString &text, const PilLayout &l = {})
{
    double end = 0.0;
    const std::vector<GlyphRun> runs = pilLayout(font, text, l, &end);
    return quantisedPens(runs, end, nullptr);
}

PilBox pilBBox(const SkFont &font, const QString &text, const PilLayout &l = {})
{
    PilBox box;
    double end = 0.0;
    const std::vector<GlyphRun> runs = pilLayout(font, text, l, &end);
    std::vector<double> pens;
    box.advance = quantisedPens(runs, end, &pens);
    SkRect u = SkRect::MakeEmpty();
    size_t k = 0;
    for (const GlyphRun &r : runs) {
        std::vector<SkRect> b(r.glyphs.size());
        r.font.getBounds({r.glyphs.data(), r.glyphs.size()}, {b.data(), b.size()}, nullptr);
        for (size_t i = 0; i < b.size(); ++i, ++k)
            if (!b[i].isEmpty())
                u.join(b[i].makeOffset(std::floor(pens[k] + 0.5), std::floor(r.pos[i].fY + 0.5f)));
    }
    const SkIRect g = u.isEmpty() ? SkIRect::MakeEmpty() : u.roundOut();
    box.left = qMin(0, g.left());
    box.right = qMax(int(std::floor(box.advance + 0.5)), g.isEmpty() ? 0 : g.right()); // PIXEL(): half up
    // Vertically the box always holds the baseline ("-" is -40..0 at 126 px, "." -19..1).
    box.top = g.isEmpty() ? 0 : qMin(0, g.top());
    box.bottom = g.isEmpty() ? 0 : qMax(0, g.bottom());
    return box;
}

// FreeType's size ascender (PIL's getmetrics()[0]): hhea ascender scaled, rounded up.
int pilDescender(const SkFont &font)
{
    // FreeType's scaled hhea descender, floored to whole pixels (negative)
    const sk_sp<SkTypeface> tf = font.refTypeface();
    const int upem = tf ? tf->getUnitsPerEm() : 0;
    quint8 hhea[8] = {};
    if (upem > 0 && tf->getTableData(SkSetFourByteTag('h', 'h', 'e', 'a'), 0, sizeof hhea, hhea) == sizeof hhea) {
        const int desc = qint16(quint16(hhea[6]) << 8 | hhea[7]);
        return int(std::floor(desc * double(font.getSize()) / upem + 1e-9));
    }
    SkFontMetrics m;
    font.getMetrics(&m);
    return int(std::floor(-m.fDescent + 1e-9));
}

int pilAscender(const SkFont &font)
{
    const sk_sp<SkTypeface> tf = font.refTypeface();
    const int upem = tf ? tf->getUnitsPerEm() : 0;
    quint8 hhea[8] = {};
    if (upem > 0 && tf->getTableData(SkSetFourByteTag('h', 'h', 'e', 'a'), 0, sizeof hhea, hhea) == sizeof hhea) {
        const int asc = qint16(quint16(hhea[4]) << 8 | hhea[5]);
        return int(std::ceil(asc * double(font.getSize()) / upem - 1e-9));
    }
    SkFontMetrics m;
    font.getMetrics(&m);
    return int(std::ceil(-m.fAscent - 1e-9));
}

// Variable fonts (draft1x 102C): a scene font key "main@wght=650" is that font at those design
// coordinates. SkiaGoldText makes the typeface (SkTypeface::makeClone, which the shaper follows) and
// records its coordinates here by uniqueID; PilFreeType reads the font file, the default instance,
// and sets them on its FreeType face (FT_Set_Var_Design_Coordinates), as Pillow's
// set_variation_by_axes does.
struct VariationRegistry
{
    QMutex lock;
    QHash<quint32, QList<QPair<quint32, double>>> coords; // uniqueID → (axis tag, value)
};
VariationRegistry &variationRegistry()
{
    static VariationRegistry r;
    return r;
}
// "@wght=650@wdth=80" after the font key → (tag, value) pairs; empty without '@'
QList<QPair<quint32, double>> variationOf(const QString &font)
{
    QList<QPair<quint32, double>> out;
    const QStringList parts = font.section(QLatin1Char('+'), 0, 0).split(QLatin1Char('@'));
    for (qsizetype i = 1; i < parts.size(); ++i) {
        const QByteArray tag = parts.at(i).section(QLatin1Char('='), 0, 0).toLatin1();
        bool ok = false;
        const double v = parts.at(i).section(QLatin1Char('='), 1).toDouble(&ok);
        if (tag.size() == 4 && ok)
            out.append({SkSetFourByteTag(tag[0], tag[1], tag[2], tag[3]), v});
    }
    return out;
}

#ifdef DAFIN_SCENE_FREETYPE
// The scene profiles copy Pillow scripts pixel for pixel, so their text is rasterised and measured
// with FreeType itself, the version Pillow ships (2.14.3, cmake/DafinFreeType.cmake): the glyph
// bitmaps (hinted at any size; Skia draws glyphs above 256 px as unhinted paths), FreeType's
// control boxes for getbbox, its size ascender for the 'a' anchors and its stroker for
// stroke_width. Glyphs and pens still come from the shaped layout. Without DAFIN_SCENE_FREETYPE
// (Android, wasm) coverage() and SkiaGoldText fall back to Skia's rasteriser.
class PilFreeType
{
public:
    PilFreeType() { FT_Init_FreeType(&lib_); }
    ~PilFreeType()
    {
        for (FT_Face f : std::as_const(faces_))
            FT_Done_Face(f);
        if (lib_)
            FT_Done_FreeType(lib_);
    }
    PilFreeType(const PilFreeType &) = delete;
    PilFreeType &operator=(const PilFreeType &) = delete;

    // The face of `tf` at px pixels (its font file read through Skia), or null.
    FT_Face face(const sk_sp<SkTypeface> &tf, int px) const
    {
        if (!lib_ || !tf)
            return nullptr;
        const QString key = QString::number(tf->uniqueID()) + QLatin1Char('/') + QString::number(px);
        if (const auto it = faces_.constFind(key); it != faces_.constEnd())
            return *it;
        const QString dk = QString::number(tf->uniqueID());
        if (!data_.contains(dk)) {
            int index = 0;
            const std::unique_ptr<SkStreamAsset> st = tf->openStream(&index);
            QByteArray bytes;
            if (st && st->getLength() > 0) {
                bytes.resize(qsizetype(st->getLength()));
                bytes.resize(qsizetype(st->read(bytes.data(), size_t(bytes.size()))));
            }
            data_.insert(dk, bytes);
            index_.insert(dk, index);
        }
        const QByteArray &bytes = data_[dk];
        FT_Face f = nullptr;
        if (bytes.isEmpty() || FT_New_Memory_Face(lib_, reinterpret_cast<const FT_Byte *>(bytes.constData()), FT_Long(bytes.size()),
                                                  index_.value(dk), &f))
            return nullptr;
        QList<QPair<quint32, double>> vc;
        {
            QMutexLocker lk(&variationRegistry().lock);
            vc = variationRegistry().coords.value(tf->uniqueID());
        }
        if (!vc.isEmpty()) {
            FT_MM_Var *mm = nullptr;
            if (!FT_Get_MM_Var(f, &mm)) {
                std::vector<FT_Fixed> c(mm->num_axis);
                for (FT_UInt i = 0; i < mm->num_axis; ++i)
                    c[i] = mm->axis[i].def;
                for (const auto &tv : std::as_const(vc))
                    for (FT_UInt i = 0; i < mm->num_axis; ++i)
                        if (FT_ULong(mm->axis[i].tag) == FT_ULong(tv.first))
                            c[i] = FT_Fixed(std::lround(tv.second * 65536.0));
                FT_Set_Var_Design_Coordinates(f, mm->num_axis, c.data());
                FT_Done_MM_Var(lib_, mm);
            }
        }
        FT_Set_Pixel_Sizes(f, 0, FT_UInt(px));
        // FreeType 2.14 (Pillow's) auto-hints a TrueType font that carries no bytecode (Fugaz One).
        FT_ULong len = 0;
        const bool glyf = FT_Load_Sfnt_Table(f, FT_MAKE_TAG('g', 'l', 'y', 'f'), 0, nullptr, &len) == 0;
        len = 0;
        const bool fpgm = FT_Load_Sfnt_Table(f, FT_MAKE_TAG('f', 'p', 'g', 'm'), 0, nullptr, &len) == 0;
        autohint_.insert(f, glyf && !fpgm);
        faces_.insert(key, f);
        return f;
    }
    // font_render's 'L' merge: v + MULDIV255(target, 255 − v), or v on an empty pixel.
    static quint8 blendL(int target, int v)
    {
        if (!target)
            return quint8(v);
        const int tmp = target * (255 - v) + 128;
        return quint8(qMin(255, v + (((tmp >> 8) + tmp) >> 8)));
    }
    FT_Int32 flags(FT_Face f, FT_Int32 base) const { return autohint_.value(f) ? base | FT_LOAD_FORCE_AUTOHINT : base; }

    // size->metrics.ascender in whole pixels (PIL's 'a' anchors and getmetrics()[0]).
    static int ascender(FT_Face f) { return int(f->size->metrics.ascender >> 6); }
    // size->metrics.descender in whole pixels (negative; PIL's 'd' anchors and −getmetrics()[1]).
    static int descender(FT_Face f) { return int(f->size->metrics.descender >> 6); }

    // getbbox(text, anchor='ls'): the glyphs' pixel control boxes at their pens, the pen line from
    // 0 to the advance, and the baseline.
    scene::gold::TextBox bbox(FT_Face f, const std::vector<GlyphRun> &runs, const std::vector<double> &pens, double advance) const
    {
        int l = 0, t = 0, r = int(std::floor(advance + 0.5)), b = 0;
        size_t k = 0;
        for (const GlyphRun &run : runs)
            for (size_t g = 0; g < run.glyphs.size(); ++g, ++k) {
                if (FT_Load_Glyph(f, run.glyphs[g], flags(f, FT_LOAD_DEFAULT | FT_LOAD_NO_BITMAP)) || f->glyph->format != FT_GLYPH_FORMAT_OUTLINE)
                    continue;
                FT_BBox cb;
                FT_Outline_Get_CBox(&f->glyph->outline, &cb);
                const int px = int(std::floor(pens[k] + 0.5)), py = int(std::floor(run.pos[g].fY + 0.5f));
                l = std::min(l, px + int(cb.xMin >> 6)), r = std::max(r, px + int((cb.xMax + 63) >> 6));
                t = std::min(t, py - int((cb.yMax + 63) >> 6)), b = std::max(b, py - int(cb.yMin >> 6));
            }
        return {l, t, r, b};
    }

    // ImageDraw.text((x, y), text, fill=255, anchor='ls', stroke_width=stroke) into an 8-bit mask:
    // the stroked glyphs first (FT_Glyph_Stroke, round caps and joins), then the glyphs, each glyph
    // put over what is there.
    void draw(FT_Face f, const std::vector<GlyphRun> &runs, const std::vector<double> &pens, scene::gold::M8 &into, double x,
              double y, int stroke) const
    {
        FT_Stroker st = nullptr;
        if (stroke > 0) {
            FT_Stroker_New(lib_, &st);
            FT_Stroker_Set(st, FT_Fixed(stroke) * 64, FT_STROKER_LINECAP_ROUND, FT_STROKER_LINEJOIN_ROUND, 0);
        }
        for (int pass = st ? 0 : 1; pass < 2; ++pass) {
            size_t k = 0;
            for (const GlyphRun &run : runs)
                for (size_t g = 0; g < run.glyphs.size(); ++g, ++k) {
                    if (FT_Load_Glyph(f, run.glyphs[g], flags(f, st ? FT_LOAD_NO_BITMAP : FT_LOAD_DEFAULT)))
                        continue;
                    FT_Glyph gl = nullptr;
                    if (FT_Get_Glyph(f->glyph, &gl))
                        continue;
                    if (pass == 0)
                        FT_Glyph_Stroke(&gl, st, 1);
                    if (FT_Glyph_To_Bitmap(&gl, FT_RENDER_MODE_NORMAL, nullptr, 1) == 0) {
                        const FT_BitmapGlyph bg = reinterpret_cast<FT_BitmapGlyph>(gl);
                        const int ox = int(std::floor(x + pens[k] + 0.5)) + bg->left;
                        const int oy = int(y) + int(std::floor(run.pos[g].fY + 0.5f)) - bg->top;
                        const FT_Bitmap &bm = bg->bitmap;
                        for (unsigned j = 0; j < bm.rows; ++j) {
                            const int Y = oy + int(j);
                            if (Y < 0 || Y >= into.h)
                                continue;
                            const unsigned char *row = bm.buffer + qptrdiff(j) * bm.pitch;
                            for (unsigned i = 0; i < bm.width; ++i) {
                                const int X = ox + int(i), v = row[i];
                                if (X < 0 || X >= into.w || !v)
                                    continue;
                                into.at(X, Y) = blendL(into.at(X, Y), v);
                            }
                        }
                    }
                    FT_Done_Glyph(gl);
                }
        }
        if (st)
            FT_Stroker_Done(st);
    }

    // ImageDraw.text into an 'L' mask: each run's glyphs at their whole-pixel pens.
    bool coverage(const std::vector<GlyphRun> &runs, SkPoint origin, const SkIRect &bounds, SkBitmap &bm) const
    {
        for (const GlyphRun &r : runs)
            if (!face(r.font.refTypeface(), int(r.font.getSize())))
                return false;
        for (const GlyphRun &r : runs) {
            const FT_Face f = face(r.font.refTypeface(), int(r.font.getSize()));
            for (size_t g = 0; g < r.glyphs.size(); ++g) {
                if (FT_Load_Glyph(f, r.glyphs[g], flags(f, FT_LOAD_DEFAULT | FT_LOAD_RENDER)))
                    continue;
                const FT_GlyphSlot slot = f->glyph;
                const FT_Bitmap &b = slot->bitmap;
                if (b.pixel_mode != FT_PIXEL_MODE_GRAY)
                    continue;
                const int ox = int(std::floor(origin.fX + r.pos[g].fX + 0.5f)) + slot->bitmap_left - bounds.left();
                const int oy = int(std::floor(origin.fY + r.pos[g].fY + 0.5f)) - slot->bitmap_top - bounds.top();
                for (unsigned j = 0; j < b.rows; ++j) {
                    const int Y = oy + int(j);
                    if (Y < 0 || Y >= bm.height())
                        continue;
                    const unsigned char *row = b.buffer + qptrdiff(j) * b.pitch;
                    auto *dst = static_cast<quint8 *>(bm.getAddr(0, Y));
                    for (unsigned i = 0; i < b.width; ++i) {
                        const int X = ox + int(i);
                        if (X >= 0 && X < bm.width() && row[i])
                            dst[X] = blendL(dst[X], row[i]);
                    }
                }
            }
        }
        return true;
    }

private:
    FT_Library lib_ = nullptr;
    mutable QHash<QString, FT_Face> faces_;
    mutable QHash<QString, QByteArray> data_;
    mutable QHash<QString, int> index_;
    mutable QHash<FT_Face, bool> autohint_;
};
#endif
#ifdef DAFIN_SCENE_FREETYPE
// One FreeType library per thread (FT_Library objects are not shared between threads).
const PilFreeType &pilFreeType()
{
    thread_local PilFreeType ft;
    return ft;
}
#endif

// getbbox(text, anchor='ls')[1] for mask1x text (RAQM): the ink top, or the baseline when the ink
// is all below it.
int pilTopLs(const SkFont &font, const QString &text)
{
    const PilLayout raqm{true, {}};
#ifdef DAFIN_SCENE_FREETYPE
    if (FT_Face ft = pilFreeType().face(font.refTypeface(), int(font.getSize()))) {
        double end = 0.0;
        const std::vector<GlyphRun> runs = pilLayout(font, text, raqm, &end);
        std::vector<double> pens;
        const double advance = quantisedPens(runs, end, &pens);
        return pilFreeType().bbox(ft, runs, pens, advance).top;
    }
#endif
    return pilBBox(font, text, raqm).top;
}

// Coverage of a glyph layout drawn with its pen at `origin` on an A8 surface the size of `bounds`
// (integer px). Pen positions are put on whole pixels (FreeType's PIXEL()), as PIL does.
SkBitmap coverage(const std::vector<GlyphRun> &runs, SkPoint origin, const SkIRect &bounds)
{
    SkBitmap bm;
    bm.allocPixels(SkImageInfo::MakeA8(qMax(1, bounds.width()), qMax(1, bounds.height())));
    bm.eraseColor(SK_ColorTRANSPARENT);
#ifdef DAFIN_SCENE_FREETYPE
    if (pilFreeType().coverage(runs, origin, bounds, bm))
        return bm;
#endif
    // Linear coverage, as FreeType renders it for PIL: no text contrast and gamma 1. Skia's default
    // (contrast 0.5, sRGB, applied to A8 masks) left every proof text ~3.5 % lighter, which
    // moved the centroid of 15_B's definition line by 0.55 px (gate 0.5).
    const SkSurfaceProps linear(0, kUnknown_SkPixelGeometry, 0.0f, 1.0f);
    SkCanvas canvas(bm, linear);
    canvas.translate(SkScalar(-bounds.left()), SkScalar(-bounds.top()));
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(SK_ColorBLACK);
    for (const GlyphRun &r : runs) {
        std::vector<SkPoint> pos(r.pos.size());
        for (size_t i = 0; i < pos.size(); ++i)
            pos[i] = {SkScalar(std::floor(origin.fX + r.pos[i].fX + 0.5f)),
                      SkScalar(std::floor(origin.fY + r.pos[i].fY + 0.5f))};
        canvas.drawGlyphs({r.glyphs.data(), r.glyphs.size()}, {pos.data(), pos.size()}, {0, 0}, r.font, paint);
    }
    return bm;
}

SkIRect layoutBounds(const std::vector<GlyphRun> &runs, SkPoint origin)
{
    SkRect u = SkRect::MakeEmpty();
    for (const GlyphRun &r : runs) {
        std::vector<SkRect> b(r.glyphs.size());
        r.font.getBounds({r.glyphs.data(), r.glyphs.size()}, {b.data(), b.size()}, nullptr);
        for (size_t i = 0; i < b.size(); ++i)
            u.join(b[i].makeOffset(std::floor(origin.fX + r.pos[i].fX + 0.5f), std::floor(origin.fY + r.pos[i].fY + 0.5f)));
    }
    if (u.isEmpty())
        return SkIRect::MakeXYWH(int(origin.fX), int(origin.fY), 1, 1);
    return u.roundOut().makeOutset(4, 4);
}

// Bounding box of non-zero alpha, relative to the bitmap; empty when blank.
SkIRect alphaBox(const SkBitmap &bm)
{
    int l = bm.width(), t = bm.height(), r = -1, b = -1;
    for (int y = 0; y < bm.height(); ++y) {
        const quint8 *row = static_cast<const quint8 *>(bm.getAddr(0, y));
        for (int x = 0; x < bm.width(); ++x)
            if (row[x]) {
                l = qMin(l, x);
                r = qMax(r, x);
                t = qMin(t, y);
                b = qMax(b, y);
            }
    }
    return r < 0 ? SkIRect::MakeEmpty() : SkIRect::MakeLTRB(l, t, r + 1, b + 1);
}

// ---- per-actor static art --------------------------------------------------------------------

struct TextArt
{
    bool valid = false;
    sk_sp<SkImage> image;   // sprite2x: premultiplied RGBA sprite; mask1x: A8 mask (cropped)
    SkBitmap mask;          // mask1x: the A8 pixels, for the per-frame opacity table
    QPointF origin;         // design px of the image's top-left
    QRectF ink;             // design px, right/bottom exclusive
};

sk_sp<SkImage> premulImage(const Img &spr)
{
    SkBitmap bm;
    bm.allocPixels(SkImageInfo::MakeN32Premul(qMax(1, spr.w), qMax(1, spr.h)));
    for (int y = 0; y < spr.h; ++y) {
        auto *row = static_cast<uint32_t *>(bm.getAddr(0, y));
        for (int x = 0; x < spr.w; ++x) {
            const quint8 *p = spr.at(x, y);
            const int a = p[3];
            row[x] = SkPreMultiplyARGB(U8CPU(a), U8CPU(p[0]), U8CPU(p[1]), U8CPU(p[2]));
        }
    }
    bm.setImmutable();
    return bm.asImage();
}

// sprite2x text: drawn at f× (2, or a flattened group's 3) with 7/8 px (1x) of padding, reduced
// with Lanczos. The padding is chosen so that the pen lands exactly on the actor's baseline
// anchor. `exactGrid` keeps the f× sprite a whole multiple of f: a flattened group reduces its
// whole f× image to exactly 1/f (render.py group_sprite), a lone text sprite by width // 2.
TextArt spriteText(const SkFont &fontF, const QString &text, const Rgba &color, QPointF pen, int f = kSS,
                   bool exactGrid = false)
{
    TextArt art;
    const std::vector<GlyphRun> runs = basicLayout(fontF, text);
    const SkIRect bounds = layoutBounds(runs, {0, 0});
    const SkBitmap cov = coverage(runs, {0, 0}, bounds);
    // The sprite is sized by PIL's getbbox (render.py text_sprite), which spans the pen origin and
    // the advance, not by the drawn ink: with the ink, an odd width made (w + 14 ss) / ss truncate,
    // the reduction was no longer exactly ss : 1 and a long line drifted (15_B line1, 0.55 px).
    const PilBox pb = pilBBox(fontF, text);
    SkIRect ink = SkIRect::MakeLTRB(pb.left, pb.top, pb.right, pb.bottom);
    if (ink.isEmpty())
        ink = SkIRect::MakeXYWH(0, 0, 1, 1);
    // L, T: ink box relative to the pen at f× (PIL's getbbox, ascender cancelled out).
    const int L = ink.left(), T = ink.top();
    const double penF = pen.x() * f, baseF = pen.y() * f;
    // Sprite top-left at f× = penF - (padL - L); it must be a multiple of f so the 1x sprite is
    // whole: the smallest pad from `base` up that makes it so (f = 2: 14 or 15, 16 or 17).
    const auto padFor = [f](long long p, int inkOffset, int base) {
        return base + int(((p + inkOffset - base) % f + f) % f);
    };
    const int padL = padFor(std::llround(penF), L, 7 * f);
    const int padT = padFor(std::llround(baseF), T, 8 * f);
    int sprW = ink.width() + 14 * f, sprH = ink.height() + 16 * f;
    if (exactGrid) {
        sprW = (sprW + f - 1) / f * f;
        sprH = (sprH + f - 1) / f * f;
    }
    Img spr{sprW, sprH, {}};
    spr.px.assign(size_t(spr.w) * spr.h * 4, 0);
    for (int y = 0; y < ink.height(); ++y)
        for (int x = 0; x < ink.width(); ++x) {
            const int cx = ink.left() - bounds.left() + x, cy = ink.top() - bounds.top() + y;
            if (cx < 0 || cy < 0 || cx >= cov.width() || cy >= cov.height())
                continue; // inside PIL's box but outside every glyph: blank, as in PIL
            const quint8 a = *static_cast<const quint8 *>(cov.getAddr(cx, cy));
            quint8 *p = spr.at(x + padL, y + padT);
            p[0] = quint8(color.r);
            p[1] = quint8(color.g);
            p[2] = quint8(color.b);
            p[3] = a;
        }
    // Outside the ink PIL leaves (0,0,0,0); inside, colour with coverage alpha (zero alpha keeps
    // the colour, which premultiplication erases anyway).
    const Img small = pilResizeRgba(std::move(spr), sprW / f, sprH / f);
    art.image = premulImage(small);
    art.origin = QPointF((std::llround(penF) - (padL - L)) / double(f), (std::llround(baseF) - (padT - T)) / double(f));
    int l = small.w, t = small.h, r = -1, b = -1;
    for (int y = 0; y < small.h; ++y)
        for (int x = 0; x < small.w; ++x)
            if (small.at(x, y)[3]) {
                l = qMin(l, x);
                r = qMax(r, x);
                t = qMin(t, y);
                b = qMax(b, y);
            }
    art.ink = r < 0 ? QRectF(art.origin, QSizeF(0, 0))
                    : QRectF(art.origin + QPointF(l, t), QSizeF(r + 1 - l, b + 1 - t));
    art.valid = true;
    return art;
}

// sprite1x text ("ss": 1, the Stage11/12 Label): drawn once at 1x, no reduction. The sprite is
// PIL's getbbox (anchor "la") plus 4 px each side and 2 below, the pen 4 px in on the ascender
// line, laid at (bx − 4, by − ascender). What falls outside the sprite is cut, as in PIL.
TextArt sprite1xText(const SkFont &font1x, const QString &text, const Rgba &color, QPointF pen)
{
    constexpr int kPad = 4;
    TextArt art;
    const std::vector<GlyphRun> runs = basicLayout(font1x, text);
    const PilBox box = pilBBox(font1x, text);
    const int asc = pilAscender(font1x);
    const int w = qMax(1, box.right + 2 * kPad), h = qMax(1, box.bottom + asc + 2);
    const SkBitmap cov = coverage(runs, {SkScalar(kPad), SkScalar(asc)}, SkIRect::MakeWH(w, h));
    Img spr{w, h, std::vector<quint8>(size_t(w) * h * 4, 0)};
    int l = w, t = h, r = -1, b = -1;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const quint8 a = *static_cast<const quint8 *>(cov.getAddr(x, y));
            if (!a)
                continue;
            quint8 *p = spr.at(x, y);
            p[0] = quint8(color.r);
            p[1] = quint8(color.g);
            p[2] = quint8(color.b);
            p[3] = a;
            l = qMin(l, x);
            r = qMax(r, x);
            t = qMin(t, y);
            b = qMax(b, y);
        }
    art.image = premulImage(spr);
    art.origin = QPointF(pen.x() - kPad, pen.y() - asc);
    art.ink = r < 0 ? QRectF(art.origin, QSizeF(0, 0)) : QRectF(art.origin + QPointF(l, t), QSizeF(r + 1 - l, b + 1 - t));
    art.valid = true;
    return art;
}

// mask1x text: a 1x mask with the pen on the baseline anchor, cropped to its ink.
TextArt maskText(const SkFont &font, const QString &text, double letterSpacing, QPointF pen)
{
    TextArt art;
    const std::vector<GlyphRun> runs =
        letterSpacing == 0.0 ? shapedLayout(font, text, 0.0, true) : spacedLayout(font, text, letterSpacing, pen.x());
    const SkPoint origin{SkScalar(pen.x()), SkScalar(pen.y())};
    const SkIRect bounds = layoutBounds(runs, origin);
    const SkBitmap cov = coverage(runs, origin, bounds);
    const SkIRect ink = alphaBox(cov);
    if (ink.isEmpty()) {
        art.origin = pen;
        art.ink = QRectF(pen, QSizeF(0, 0));
        art.valid = true;
        return art;
    }
    SkBitmap crop;
    crop.allocPixels(SkImageInfo::MakeA8(ink.width(), ink.height()));
    cov.readPixels(crop.pixmap(), ink.left(), ink.top());
    crop.setImmutable();
    art.mask = crop;
    art.image = crop.asImage();
    art.origin = QPointF(bounds.left() + ink.left(), bounds.top() + ink.top());
    art.ink = QRectF(art.origin, QSizeF(ink.width(), ink.height()));
    art.valid = true;
    return art;
}

// pil1x text: the scripts' 1x PIL sprite (basic layout: kerning, no ligatures), as an A8 mask at
// the pen; drawn in the actor's colour like mask1x. art.ink is the sprite's textbbox (the sprite is
// that plus its padding).
TextArt pilText(const SkFont &font, const QString &text, QPointF pen)
{
    // Rendered with the pen on whole pixels, as inside the script's sprite; the sprite itself lands
    // at round(pen + box − pad + offset) when drawn (drawPilText), so the art keeps pen's fraction.
    TextArt art;
    const std::vector<GlyphRun> runs = basicLayout(font, text);
    const QPointF whole(std::floor(pen.x()), std::floor(pen.y()));
    const QPointF frac = pen - whole;
    const SkPoint origin{SkScalar(whole.x()), SkScalar(whole.y())};
    const SkIRect bounds = layoutBounds(runs, origin);
    const SkBitmap cov = coverage(runs, origin, bounds);
    const SkIRect ink = alphaBox(cov);
    if (ink.isEmpty()) {
        art.origin = pen;
        art.ink = QRectF(pen, QSizeF(0, 0));
        art.valid = true;
        return art;
    }
    SkBitmap crop;
    crop.allocPixels(SkImageInfo::MakeA8(ink.width(), ink.height()));
    cov.readPixels(crop.pixmap(), ink.left(), ink.top());
    crop.setImmutable();
    art.mask = crop;
    art.image = crop.asImage();
    const QPointF o(bounds.left() + ink.left(), bounds.top() + ink.top());
    // The sprite's box is textbbox(), not the ink: from the pen (or the ink left of it) to the
    // advance (or the ink beyond it), and from the ink top down to the baseline or the ink below.
    const double l = qMin(whole.x(), o.x()), t = qMin(whole.y(), o.y());
    const double r = qMax(whole.x() + std::floor(pilAdvance(font, text) + 0.5), o.x() + ink.width());
    const double b = qMax(whole.y(), o.y() + ink.height());
    art.origin = o + frac;
    art.ink = QRectF(l + frac.x(), t + frac.y(), r - l, b - t);
    art.valid = true;
    return art;
}

// Stage08 tracked text: each glyph laid out alone, at round(pen), pen += its advance + tracking.
// The art is placed as the script's sprite: ink left 8 px + bearing, ink top 9 px from its top;
// `spriteW`/`spriteH` (in art.ink of a QRectF built here) give the sprite's own size.
struct TrackedArt
{
    TextArt art;
    double spriteW = 0.0, spriteH = 0.0;
};

TrackedArt trackedText(const SkFont &font, const QString &text, double tracking)
{
    TrackedArt out;
    std::vector<GlyphRun> runs;
    double pen = 8.0, sumAdv = 0.0;
    for (int i = 0; i < text.size(); ++i) {
        const QString ch = text.mid(i, 1);
        std::vector<GlyphRun> one = basicLayout(font, ch);
        double adv = 0.0;
        for (GlyphRun &r : one) {
            for (SkPoint &p : r.pos)
                p.fX += SkScalar(std::round(pen));
            runs.push_back(std::move(r));
        }
        adv = pilAdvance(font, ch); // getlength(ch), on hb-ft's 26.6 grid
        sumAdv += adv;
        pen += adv + tracking;
    }
    const SkIRect bounds = layoutBounds(runs, {0, 0});
    const SkBitmap cov = coverage(runs, {0, 0}, bounds);
    const SkIRect ink = alphaBox(cov);
    out.spriteW = std::ceil(sumAdv + tracking * qMax(0, int(text.size()) - 1)) + 16;
    if (ink.isEmpty()) {
        out.spriteH = 20;
        return out;
    }
    SkBitmap crop;
    crop.allocPixels(SkImageInfo::MakeA8(ink.width(), ink.height()));
    cov.readPixels(crop.pixmap(), ink.left(), ink.top());
    crop.setImmutable();
    out.art.mask = crop;
    out.art.image = crop.asImage();
    // In sprite coordinates: x as laid out from pen 8, ink top at 9.
    out.art.origin = QPointF(bounds.left() + ink.left(), 9.0);
    out.art.ink = QRectF(out.art.origin, QSizeF(ink.width(), ink.height()));
    out.art.valid = true;
    out.spriteH = ink.height() + 20;
    return out;
}

// Dark Chapter A v2: glyphs at pen + Σ(advance + tracking) from the baseline anchor; the script's
// sprite starts 4 px left of the pen and is ceil(Σ(adv + tracking) − tracking) + 11 px wide.
TrackedArt chapterText(const SkFont &font, const QString &text, double tracking, QPointF pen)
{
    TrackedArt out;
    std::vector<GlyphRun> runs;
    double x = 0.0;
    for (int i = 0; i < text.size(); ++i) {
        std::vector<GlyphRun> one = basicLayout(font, text.mid(i, 1));
        double adv = 0.0;
        for (GlyphRun &r : one) {
            for (SkPoint &p : r.pos)
                p.fX += SkScalar(x);
            runs.push_back(std::move(r));
        }
        adv = pilAdvance(font, text.mid(i, 1)); // getlength(ch), on hb-ft's 26.6 grid
        x += adv + tracking;
    }
    const SkPoint origin{SkScalar(pen.x()), SkScalar(pen.y())};
    const SkIRect bounds = layoutBounds(runs, origin);
    const SkBitmap cov = coverage(runs, origin, bounds);
    const SkIRect ink = alphaBox(cov);
    out.spriteW = std::ceil(x - (text.isEmpty() ? 0.0 : tracking)) + 11;
    if (ink.isEmpty())
        return out;
    SkBitmap crop;
    crop.allocPixels(SkImageInfo::MakeA8(ink.width(), ink.height()));
    cov.readPixels(crop.pixmap(), ink.left(), ink.top());
    crop.setImmutable();
    out.art.mask = crop;
    out.art.image = crop.asImage();
    out.art.origin = QPointF(bounds.left() + ink.left(), bounds.top() + ink.top());
    out.art.ink = QRectF(out.art.origin, QSizeF(ink.width(), ink.height()));
    out.art.valid = true;
    out.spriteH = ink.height() + 11;
    return out;
}

// ---- cov1x (Chapter A/B v4, RECONSTRUCTED_APPROX): float coverage maps, composited in order ----
struct CovMap
{
    SkIRect rect = SkIRect::MakeEmpty(); // design px
    std::vector<quint8> px;              // rect.width() × rect.height(), row-major
    quint8 at(int x, int y) const
    {
        if (!rect.contains(x, y))
            return 0;
        return px[size_t(y - rect.top()) * size_t(rect.width()) + size_t(x - rect.left())];
    }
};

// An A8 bitmap whose (0, 0) is at `origin` (supersampled px), reduced by `ss` with a box filter
// onto the design grid, as PIL's resize(BOX) of the whole ss× frame did.
CovMap boxReduce(const SkBitmap &bm, SkIPoint origin, int ss)
{
    CovMap m;
    if (bm.width() <= 0 || bm.height() <= 0)
        return m;
    const auto fdiv = [](int v, int d) { return v >= 0 ? v / d : -((-v + d - 1) / d); };
    const int x0 = fdiv(origin.x(), ss), y0 = fdiv(origin.y(), ss);
    const int x1 = fdiv(origin.x() + bm.width() + ss - 1, ss), y1 = fdiv(origin.y() + bm.height() + ss - 1, ss);
    m.rect = SkIRect::MakeLTRB(x0, y0, x1, y1);
    m.px.assign(size_t(m.rect.width()) * size_t(m.rect.height()), 0);
    const int n = ss * ss;
    for (int Y = y0; Y < y1; ++Y)
        for (int X = x0; X < x1; ++X) {
            int sum = 0;
            for (int j = 0; j < ss; ++j) {
                const int by = Y * ss + j - origin.y();
                if (by < 0 || by >= bm.height())
                    continue;
                const quint8 *row = static_cast<const quint8 *>(bm.getAddr(0, by));
                for (int i = 0; i < ss; ++i) {
                    const int bx = X * ss + i - origin.x();
                    if (bx >= 0 && bx < bm.width())
                        sum += row[bx];
                }
            }
            m.px[size_t(Y - y0) * size_t(m.rect.width()) + size_t(X - x0)] = quint8((sum + n / 2) / n);
        }
    return m;
}

// Advance-rounded text: each glyph at (round(pen), ascender line), pen += advance + tracking,
// all on an ss× grid; PIL's anchor 'la' puts the baseline one (whole-px) ascender lower.
CovMap covText(const sk_sp<SkTypeface> &tf, const Actor &a, int ss)
{
    const SkFont font = pixelFont(tf, roundHalfEven(a.size * ss));
    SkFontMetrics fm;
    font.getMetrics(&fm);
    std::vector<GlyphRun> runs;
    double pen = roundHalfEven(a.ascender.x() * ss);
    for (int i = 0; i < a.text.size(); ++i) {
        const int len = (a.text.at(i).isHighSurrogate() && i + 1 < a.text.size()) ? 2 : 1;
        std::vector<GlyphRun> one = basicLayout(font, a.text.mid(i, len));
        i += len - 1;
        const double px = roundHalfEven(pen);
        double adv = 0.0;
        adv = pilAdvance(font, a.text.mid(i - (len - 1), len)); // getlength(ch), on hb-ft's 26.6 grid
        for (GlyphRun &g : one) {
            for (SkPoint &p : g.pos)
                p.fX += SkScalar(px);
            runs.push_back(std::move(g));
        }
        pen += adv + a.letterSpacing * ss;
    }
    const SkPoint origin{0, SkScalar(roundHalfEven(a.ascender.y() * ss) + std::ceil(-fm.fAscent))};
    const SkIRect bounds = layoutBounds(runs, origin);
    return boxReduce(coverage(runs, origin, bounds), {bounds.left(), bounds.top()}, ss);
}

// A box: the (inclusive) pixel rect as a rounded rect drawn at 4×, box-reduced.
CovMap covBox(const Actor &a)
{
    const int x0 = int(a.box[0]), y0 = int(a.box[1]);
    const int w = int(a.box[2]) - x0 + 1, h = int(a.box[3]) - y0 + 1;
    SkBitmap bm;
    bm.allocPixels(SkImageInfo::MakeA8(qMax(1, w * 4), qMax(1, h * 4)));
    bm.eraseColor(SK_ColorTRANSPARENT);
    SkCanvas canvas(bm);
    SkPaint paint;
    paint.setAntiAlias(false);
    paint.setColor(SK_ColorBLACK);
    const SkRect r = SkRect::MakeWH(SkScalar(w * 4), SkScalar(h * 4));
    canvas.drawRRect(SkRRect::MakeRectXY(r, SkScalar(a.radius * 4), SkScalar(a.radius * 4)), paint);
    return boxReduce(bm, {x0 * 4, y0 * 4}, 4);
}

// ---- fx1x (Stage10 effects) -----------------------------------------------------------------
// Exact Euclidean distance to the nearest feature pixel (Felzenszwalb & Huttenlocher), as
// scipy's distance_transform_edt measured it.
std::vector<float> edt(const std::vector<quint8> &feature, int w, int h)
{
    const double inf = 1e20;
    std::vector<double> g(size_t(w) * size_t(h));
    std::vector<double> f(size_t(qMax(w, h))), d(size_t(qMax(w, h)));
    std::vector<int> v(size_t(qMax(w, h)));
    std::vector<double> z(size_t(qMax(w, h)) + 1);
    const auto pass = [&](int n) {
        int k = 0;
        v[0] = 0;
        z[0] = -inf;
        z[1] = inf;
        for (int q = 1; q < n; ++q) {
            double s = ((f[size_t(q)] + double(q) * q) - (f[size_t(v[size_t(k)])] + double(v[size_t(k)]) * v[size_t(k)])) / (2.0 * q - 2.0 * v[size_t(k)]);
            while (s <= z[size_t(k)]) {
                --k;
                s = ((f[size_t(q)] + double(q) * q) - (f[size_t(v[size_t(k)])] + double(v[size_t(k)]) * v[size_t(k)])) / (2.0 * q - 2.0 * v[size_t(k)]);
            }
            ++k;
            v[size_t(k)] = q;
            z[size_t(k)] = s;
            z[size_t(k) + 1] = inf;
        }
        k = 0;
        for (int q = 0; q < n; ++q) {
            while (z[size_t(k) + 1] < q)
                ++k;
            const double r = q - v[size_t(k)];
            d[size_t(q)] = r * r + f[size_t(v[size_t(k)])];
        }
    };
    for (int x = 0; x < w; ++x) {
        for (int y = 0; y < h; ++y)
            f[size_t(y)] = feature[size_t(y) * size_t(w) + size_t(x)] ? 0.0 : inf;
        pass(h);
        for (int y = 0; y < h; ++y)
            g[size_t(y) * size_t(w) + size_t(x)] = d[size_t(y)];
    }
    std::vector<float> out(g.size());
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x)
            f[size_t(x)] = g[size_t(y) * size_t(w) + size_t(x)];
        pass(w);
        for (int x = 0; x < w; ++x)
            out[size_t(y) * size_t(w) + size_t(x)] = float(std::sqrt(qMin(d[size_t(x)], 1e18)));
    }
    return out;
}

// cv2.GaussianBlur on a float image: kernel size round(8σ + 1) | 1, BORDER_REFLECT_101.
// cv2.GaussianBlur(src, (0, 0), sigma) with BORDER_REFLECT_101. With `frame`, src is the part
// `rect` of a frame-sized image that is zero outside it: the border reflects at the frame's edges.
std::vector<float> gaussBlur(const std::vector<float> &src, int w, int h, double sigma, const SkIRect *rect = nullptr, int frameW = 0, int frameH = 0)
{
    const int k = int(std::lround(sigma * 8.0 + 1.0)) | 1, r = k / 2;
    std::vector<double> ker(static_cast<size_t>(k));
    double sum = 0.0;
    for (int i = 0; i < k; ++i) {
        const double x = i - r;
        ker[size_t(i)] = std::exp(-x * x / (2.0 * sigma * sigma));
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
    // the source index for i (in rect coordinates) along an axis, or -1 for a zero outside rect
    const auto index = [&](int i, int n, int origin, int frame) {
        if (!rect)
            return refl(i, n);
        const int f = refl(origin + i, frame) - origin;
        return f >= 0 && f < n ? f : -1;
    };
    const int ox = rect ? rect->left() : 0, oy = rect ? rect->top() : 0;
    std::vector<float> tmp(src.size()), out(src.size());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            double s = 0.0;
            for (int i = 0; i < k; ++i)
                if (const int q = index(x + i - r, w, ox, frameW); q >= 0)
                    s += ker[size_t(i)] * src[size_t(y) * size_t(w) + size_t(q)];
            tmp[size_t(y) * size_t(w) + size_t(x)] = float(s);
        }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            double s = 0.0;
            for (int i = 0; i < k; ++i)
                if (const int q = index(y + i - r, h, oy, frameH); q >= 0)
                    s += ker[size_t(i)] * tmp[size_t(q) * size_t(w) + size_t(x)];
            out[size_t(y) * size_t(w) + size_t(x)] = float(s);
        }
    return out;
}

// A text's coverage (0..1) in a w × h cell with its pen (baseline) at `pen`.
std::vector<float> cellMask(const SkFont &font, const QString &text, QPointF pen, int w, int h)
{
    std::vector<float> m(size_t(qMax(1, w)) * size_t(qMax(1, h)), 0.0f);
    const SkBitmap bm = coverage(basicLayout(font, text), {SkScalar(pen.x()), SkScalar(pen.y())}, SkIRect::MakeWH(qMax(1, w), qMax(1, h)));
    for (int y = 0; y < bm.height(); ++y) {
        const quint8 *row = static_cast<const quint8 *>(bm.getAddr(0, y));
        for (int x = 0; x < bm.width(); ++x)
            m[size_t(y) * size_t(w) + size_t(x)] = row[x] / 255.0f;
    }
    return m;
}

double advanceOf(const SkFont &font, const QString &text)
{
    return pilAdvance(font, text); // getlength, on hb-ft's 26.6 grid
}

struct FxArt
{
    QString kind;
    QHash<QString, std::array<std::vector<float>, 2>> fields; // sdfMorph: per letter, both weights
    std::vector<double> adv0, adv1;
    std::vector<float> mask, soft; // maskedLight: text mask + halo (rect); focusMix: sharp + blurred (cell)
    SkIRect rect = SkIRect::MakeEmpty();
    double xmax = 0.0;
};

double fxNum(const QJsonObject &o, const char *k, int i = -1)
{
    const QJsonValue v = o.value(QLatin1String(k));
    return i < 0 ? v.toDouble() : v.toArray().at(i).toDouble();
}

// A Stage10 timing block {start, dur, ease}: smoothstep or easeOutCubic of the clamped phase.
double fxEase(const QJsonObject &e, const char *k, double t)
{
    const QJsonObject b = e.value(QLatin1String(k)).toObject();
    const double x = qBound(0.0, (t - b.value(QStringLiteral("start")).toDouble()) / b.value(QStringLiteral("dur")).toDouble(), 1.0);
    return b.value(QStringLiteral("ease")).toString(QStringLiteral("smoothstep")) == QLatin1String("easeOutCubic")
               ? 1.0 - std::pow(1.0 - x, 3.0)
               : x * x * (3.0 - 2.0 * x);
}


// gold1x: the Golden Run effects' text, drawn as PIL drew it (basic layout on hb-ft's 26.6 grid).
class SkiaGoldText : public scene::gold::GoldText
{
public:
    // raqm: the draft1x scripts opened their fonts with layout_engine=RAQM; a font key may end in
    // "+tnum" (and so on) for features=['tnum'].
    explicit SkiaGoldText(QHash<QString, sk_sp<SkTypeface>> faces, bool raqm = false) : faces_(std::move(faces)), raqm_(raqm) {}
    bool has(const QString &font) const override { return face(font) != nullptr; }
    scene::gold::TextBox bbox(const QString &font, int px, const QString &text) const override
    {
        const SkFont f = font_(font, px);
        const PilBox b = pilBBox(f, text, layout(font));
#ifdef DAFIN_SCENE_FREETYPE
        if (FT_Face ft = pilFreeType().face(face(font), px)) {
            double end = 0.0;
            const std::vector<GlyphRun> runs = pilLayout(f, text, layout(font), &end);
            std::vector<double> pens;
            quantisedPens(runs, end, &pens);
            return pilFreeType().bbox(ft, runs, pens, b.advance);
        }
#endif
        // PIL's getbbox is FreeType's control box of the hinted outline, which for these fonts is
        // the ink of what it draws (checked over the scene fonts at 29…658 px); Skia's glyph
        // bounds are looser at display sizes (7 px at Baloo 2's 658 px). So the box is measured
        // on the coverage itself, then given PIL's rules: the pen origin and the advance count.
        const int pad = 8 + px / 8;
        const int w = b.right - b.left + 2 * pad, h = b.bottom - b.top + 2 * pad;
        if (w <= 0 || h <= 0 || qint64(w) * h > 64LL * 1024 * 1024)
            return {b.left, b.top, b.right, b.bottom};
        const SkBitmap bm = coverage(pilLayout(f, text, layout(font)), {SkScalar(pad - b.left), SkScalar(pad - b.top)},
                                     SkIRect::MakeWH(w, h));
        int x0 = w, y0 = h, x1 = -1, y1 = -1;
        for (int j = 0; j < bm.height(); ++j) {
            const quint8 *row = static_cast<const quint8 *>(bm.getAddr(0, j));
            for (int i = 0; i < bm.width(); ++i)
                if (row[i])
                    x0 = std::min(x0, i), x1 = std::max(x1, i), y0 = std::min(y0, j), y1 = std::max(y1, j);
        }
        if (x1 < 0)
            return {0, 0, int(std::floor(b.advance + 0.5)), 0};
        const int ox = pad - b.left, oy = pad - b.top;
        return {std::min(0, x0 - ox), std::min(0, y0 - oy), std::max(int(std::floor(b.advance + 0.5)), x1 + 1 - ox),
                std::max(0, y1 + 1 - oy)};
    }
    double length(const QString &font, int px, const QString &text) const override
    {
        return pilAdvance(font_(font, px), text, layout(font));
    }
    int ascender(const QString &font, int px) const override
    {
#ifdef DAFIN_SCENE_FREETYPE
        if (FT_Face ft = pilFreeType().face(face(font), px))
            return PilFreeType::ascender(ft);
#endif
        return pilAscender(font_(font, px));
    }
    int descender(const QString &font, int px) const override
    {
#ifdef DAFIN_SCENE_FREETYPE
        if (FT_Face ft = pilFreeType().face(face(font), px))
            return PilFreeType::descender(ft);
#endif
        return pilDescender(font_(font, px));
    }
    void draw(scene::gold::M8 &into, const QString &font, int px, const QString &text, double x, double y, int stroke) const override
    {
        if (into.empty() || !face(font))
            return;
        // PIL puts the pen on whole pixels with x half up but y half down (100.5 draws at 100).
        y = std::ceil(y - 0.5);
#ifdef DAFIN_SCENE_FREETYPE
        if (FT_Face ft = pilFreeType().face(face(font), px)) {
            double end = 0.0;
            const std::vector<GlyphRun> runs = pilLayout(font_(font, px), text, layout(font), &end);
            std::vector<double> pens;
            quantisedPens(runs, end, &pens);
            pilFreeType().draw(ft, runs, pens, into, x, y, stroke);
            return;
        }
#endif
        if (stroke > 0) {
            strokeInto(into, font, px, text, x, y, stroke);
            return;
        }
        const SkBitmap bm = coverage(pilLayout(font_(font, px), text, layout(font)), {SkScalar(x), SkScalar(y)},
                                     SkIRect::MakeWH(into.w, into.h));
        for (int j = 0; j < bm.height() && j < into.h; ++j) {
            const quint8 *row = static_cast<const quint8 *>(bm.getAddr(0, j));
            for (int i = 0; i < bm.width() && i < into.w; ++i) {
                const int o = into.at(i, j), v = row[i];
                into.at(i, j) = quint8(o + (255 - o) * v / 255); // fill 255 over what is there
            }
        }
    }

private:
    // PIL's stroke_width: FreeType's stroker (ftstroke.c) runs both borders of every contour, with
    // round joins on the outer side and the offset lines' intersection on the inner side, and the
    // borders are filled by the nonzero rule; then the text is drawn over them. Where a counter is
    // smaller than the stroke its inner border turns inside out and leaves the counter's middle
    // open (Art 27's "A"); Skia's stroker routes inner joins through the corner and fills it.
    // So the borders are built here from the glyph outlines, as FreeType builds them.
    void strokeInto(scene::gold::M8 &into, const QString &font, int px, const QString &text, double x, double y, int stroke) const
    {
        const SkFont f = font_(font, px);
        const std::vector<GlyphRun> runs = pilLayout(f, text, layout(font));
        const double d = stroke;
        std::vector<std::vector<SkPoint>> borders;
        for (const GlyphRun &r : runs)
            for (size_t g = 0; g < r.glyphs.size(); ++g) {
                const std::optional<SkPath> path = r.font.getPath(r.glyphs[g]);
                if (!path)
                    continue;
                const SkPoint at{SkScalar(std::floor(x + r.pos[g].fX + 0.5f)), SkScalar(std::floor(y + r.pos[g].fY + 0.5f))};
                for (const std::vector<SkPoint> &c : flatten(*path, at))
                    strokeContour(c, d, borders);
            }
        // The text itself, then the borders' nonzero fill, both "fill 255 over" into the mask.
        draw(into, font, px, text, x, y, 0);
        fillNonzero(into, borders);
    }
    // The outline as closed polylines (quadratics in 8 steps, cubics in 16), offset to `at`.
    static std::vector<std::vector<SkPoint>> flatten(const SkPath &p, SkPoint at)
    {
        std::vector<std::vector<SkPoint>> out;
        const SkSpan<const SkPoint> pts = p.points();
        const SkSpan<const float> weights = p.conicWeights();
        size_t k = 0, w = 0;
        SkPoint last{0, 0};
        auto add = [&](SkPoint q) {
            if (!out.empty())
                out.back().push_back(q + at);
            last = q;
        };
        for (const SkPathVerb v : p.verbs()) {
            switch (v) {
            case SkPathVerb::kMove:
                out.emplace_back();
                add(pts[k++]);
                break;
            case SkPathVerb::kLine:
                add(pts[k++]);
                break;
            case SkPathVerb::kQuad:
            case SkPathVerb::kConic: { // a conic weight ≠ 1 is drawn as its quadratic (glyphs have none)
                const SkPoint a = last, b = pts[k], c = pts[k + 1];
                for (int i = 1; i <= 8; ++i) {
                    const float t = i / 8.0f, u = 1 - t;
                    add({u * u * a.fX + 2 * u * t * b.fX + t * t * c.fX, u * u * a.fY + 2 * u * t * b.fY + t * t * c.fY});
                }
                k += 2;
                if (v == SkPathVerb::kConic)
                    ++w;
                break;
            }
            case SkPathVerb::kCubic: {
                const SkPoint a = last, b = pts[k], c = pts[k + 1], e = pts[k + 2];
                for (int i = 1; i <= 16; ++i) {
                    const float t = i / 16.0f, u = 1 - t;
                    add({u * u * u * a.fX + 3 * u * u * t * b.fX + 3 * u * t * t * c.fX + t * t * t * e.fX,
                         u * u * u * a.fY + 3 * u * u * t * b.fY + 3 * u * t * t * c.fY + t * t * t * e.fY});
                }
                k += 3;
                break;
            }
            case SkPathVerb::kClose:
                break;
            }
        }
        (void)w;
        for (auto &c : out) { // closed: drop a repeated last point and zero-length edges
            std::vector<SkPoint> q;
            for (const SkPoint &p0 : c)
                if (q.empty() || SkPoint::Distance(q.back(), p0) > 1e-4f)
                    q.push_back(p0);
            while (q.size() > 1 && SkPoint::Distance(q.front(), q.back()) <= 1e-4f)
                q.pop_back();
            c = q;
        }
        return out;
    }
    // Both borders of a closed polyline at distance d: the left one forward, the right one backward.
    static void strokeContour(const std::vector<SkPoint> &c, double d, std::vector<std::vector<SkPoint>> &out)
    {
        const size_t n = c.size();
        if (n < 2)
            return;
        for (int side : {1, -1}) {
            std::vector<SkPoint> b;
            for (size_t i = 0; i < n; ++i) {
                const SkPoint p = c[i], p0 = c[(i + n - 1) % n], p1 = c[(i + 1) % n];
                double ax = p.fX - p0.fX, ay = p.fY - p0.fY, bx = p1.fX - p.fX, by = p1.fY - p.fY;
                const double la = std::hypot(ax, ay), lb = std::hypot(bx, by);
                ax /= la, ay /= la, bx /= lb, by /= lb;
                const double nax = -ay * side, nay = ax * side, nbx = -by * side, nby = bx * side;
                const double cross = ax * by - ay * bx, dot = ax * bx + ay * by;
                const double turn = std::atan2(cross, dot); // signed turn from a to b
                const bool inner = side * turn > 0;          // this side is inside the turn
                if (std::abs(turn) < 1e-6) {
                    b.push_back({SkScalar(p.fX + d * nbx), SkScalar(p.fY + d * nby)});
                } else if (inner) {
                    // ft_stroker_inside: the offset lines' intersection, unless the turn is about
                    // 180° or a segment is shorter than radius·tan(θ/2); then straight across.
                    const double theta = std::abs(turn) / 2, minLen = d * std::tan(theta);
                    if (theta < 89.6 * M_PI / 180 && la >= minLen && lb >= minLen) {
                        const double mx = nax + nbx, my = nay + nby, ml = std::hypot(mx, my);
                        const double r = d / std::cos(theta);
                        b.push_back({SkScalar(p.fX + mx / ml * r), SkScalar(p.fY + my / ml * r)});
                    } else {
                        b.push_back({SkScalar(p.fX + d * nax), SkScalar(p.fY + d * nay)});
                        b.push_back({SkScalar(p.fX + d * nbx), SkScalar(p.fY + d * nby)});
                    }
                } else { // round join: the arc around the corner
                    const double a0 = std::atan2(nay, nax);
                    const int steps = std::max(1, int(std::ceil(std::abs(turn) / (M_PI / 32))));
                    for (int k = 0; k <= steps; ++k) {
                        const double ang = a0 + turn * k / steps;
                        b.push_back({SkScalar(p.fX + d * std::cos(ang)), SkScalar(p.fY + d * std::sin(ang))});
                    }
                }
            }
            if (side < 0)
                std::reverse(b.begin(), b.end());
            out.push_back(std::move(b));
        }
    }
    // Nonzero fill of closed polygons, 4 × 4 samples a pixel, "fill 255 over" into the mask.
    static void fillNonzero(scene::gold::M8 &into, const std::vector<std::vector<SkPoint>> &polys)
    {
        struct Edge { double x0, y0, x1, y1; int dir; };
        std::vector<Edge> edges;
        double top = 1e18, bottom = -1e18;
        for (const auto &p : polys)
            for (size_t i = 0; i < p.size(); ++i) {
                const SkPoint a = p[i], b = p[(i + 1) % p.size()];
                if (a.fY == b.fY)
                    continue;
                edges.push_back(a.fY < b.fY ? Edge{a.fX, a.fY, b.fX, b.fY, 1} : Edge{b.fX, b.fY, a.fX, a.fY, -1});
                top = std::min(top, double(std::min(a.fY, b.fY))), bottom = std::max(bottom, double(std::max(a.fY, b.fY)));
            }
        if (edges.empty())
            return;
        std::sort(edges.begin(), edges.end(), [](const Edge &a, const Edge &b) { return a.y0 < b.y0; });
        const int y0 = std::max(0, int(std::floor(top))), y1 = std::min(into.h, int(std::ceil(bottom)) + 1);
        std::vector<int> count(size_t(into.w));
        std::vector<std::pair<double, int>> xs;
        for (int y = y0; y < y1; ++y) {
            std::fill(count.begin(), count.end(), 0);
            for (int sy = 0; sy < 4; ++sy) {
                const double yy = y + (sy + 0.5) / 4;
                xs.clear();
                for (const Edge &e : edges) {
                    if (e.y0 > yy)
                        break;
                    if (yy < e.y1)
                        xs.push_back({e.x0 + (yy - e.y0) * (e.x1 - e.x0) / (e.y1 - e.y0), e.dir});
                }
                std::sort(xs.begin(), xs.end());
                int wind = 0;
                for (size_t i = 0; i + 1 < xs.size(); ++i) {
                    wind += xs[i].second;
                    if (!wind)
                        continue;
                    // samples at x + (sx + ½)/4 between xs[i] and xs[i+1]
                    const double l = xs[i].first, r = xs[i + 1].first;
                    const int s0 = std::max(0, int(std::ceil(l * 4 - 0.5))), s1 = std::min(into.w * 4 - 1, int(std::ceil(r * 4 - 0.5)) - 1);
                    for (int s = s0; s <= s1; ++s)
                        ++count[size_t(s / 4)];
                }
            }
            for (int xx = 0; xx < into.w; ++xx)
                if (count[size_t(xx)]) {
                    const int v = std::min(255, count[size_t(xx)] * 255 / 16), o = into.at(xx, y);
                    into.at(xx, y) = quint8(o + (255 - o) * v / 255);
                }
        }
    }
    sk_sp<SkTypeface> face(const QString &font) const
    {
        const QString key = font.section(QLatin1Char('+'), 0, 0);
        const QString base = key.section(QLatin1Char('@'), 0, 0);
        sk_sp<SkTypeface> tf = faces_.value(base);
        if (!tf || key.size() == base.size())
            return tf;
        QMutexLocker lk(&varied_->lock);
        if (const auto it = varied_->faces.constFind(key); it != varied_->faces.constEnd())
            return *it;
        const QList<QPair<quint32, double>> vc = variationOf(key);
        std::vector<SkFontArguments::VariationPosition::Coordinate> coords;
        for (const auto &tv : vc)
            coords.push_back({SkFourByteTag(tv.first), float(tv.second)});
        SkFontArguments args;
        args.setVariationDesignPosition({coords.data(), int(coords.size())});
        sk_sp<SkTypeface> v = tf->makeClone(args);
        if (!v)
            v = tf;
        {
            QMutexLocker rk(&variationRegistry().lock);
            variationRegistry().coords.insert(v->uniqueID(), vc);
        }
        varied_->faces.insert(key, v);
        return v;
    }
    // PIL's FreeType (2.14) auto-hints a TrueType font that has no bytecode (no fpgm; Fugaz One):
    // so does draft1x, whatever FreeType Skia was built with.
    SkFont font_(const QString &font, int px) const
    {
        const sk_sp<SkTypeface> tf = face(font);
        SkFont f = pixelFont(tf, px);
        if (raqm_ && tf && tf->getTableSize(SkSetFourByteTag('g', 'l', 'y', 'f')) > 0
            && tf->getTableSize(SkSetFourByteTag('f', 'p', 'g', 'm')) == 0)
            f.setForceAutoHinting(true);
        return f;
    }
    PilLayout layout(const QString &font) const
    {
        PilLayout l;
        l.raqm = raqm_;
        l.features = font.split(QLatin1Char('+')).mid(1);
        return l;
    }
    QHash<QString, sk_sp<SkTypeface>> faces_;
    bool raqm_ = false;
    // the variable-font instances made for "@axis=value" keys, shared by the copies of this shaper
    struct Varied
    {
        QMutex lock;
        QHash<QString, sk_sp<SkTypeface>> faces;
    };
    std::shared_ptr<Varied> varied_ = std::make_shared<Varied>();
};

// PIL's ImageDraw.line: not anti-aliased, square ends at the end points, pixel centres on whole
// coordinates. Width 1 is a thin line.
// ImageDraw.line((ax, ay, bx, by), fill, width): Pillow's own pixels (Bresenham, or the wide-line
// polygon), each drawn once with the paint.
void pilLine(SkCanvas &c, double ax, double ay, double bx, double by, double width, SkColor color,
             SkBlendMode blend = SkBlendMode::kSrcOver)
{
    std::vector<SkIRect> dots;
    const int h = c.getBaseLayerSize().height();
    scene::draft::pil::lines({{ax, ay}, {bx, by}}, int(std::trunc(width)), h, [&](int x, int y) { dots.push_back(SkIRect::MakeXYWH(x, y, 1, 1)); });
    SkRegion px;
    px.setRects(dots.data(), int(dots.size()));
    SkPaint paint;
    paint.setAntiAlias(false);
    paint.setBlendMode(blend);
    paint.setColor(color);
    c.drawRegion(px, paint);
}

// ImageDraw.ellipse((x0, y0, x1, y1), fill=…) or (…, outline=…, width=w): Pillow's pixels.
void pilEllipse(SkCanvas &c, double x0, double y0, double x1, double y1, bool fill, int width, SkColor color,
                SkBlendMode blend = SkBlendMode::kSrcOver)
{
    std::vector<SkIRect> spans;
    scene::draft::pil::ellipse(int(x0), int(y0), int(x1), int(y1), fill, width, [&](int l, int r, int y) {
        if (r >= l)
            spans.push_back(SkIRect::MakeLTRB(l, y, r + 1, y + 1));
    });
    SkRegion px;
    px.setRects(spans.data(), int(spans.size()));
    SkPaint paint;
    paint.setAntiAlias(false);
    paint.setBlendMode(blend);
    paint.setColor(color);
    c.drawRegion(px, paint);
}

SkColor skColor(const Rgba &c, double alphaScale = 1.0)
{
    const int a = int(std::lround(qBound(0.0, c.a * alphaScale, 255.0)));
    return SkColorSetARGB(U8CPU(a), U8CPU(c.r), U8CPU(c.g), U8CPU(c.b));
}

} // namespace

// Dafin: a text that is wider than the frame used to run off both sides (its first and last letters
// were cut, so a long sentence could not be read in full). The Golden Run effects that draw the text on
// ONE line (their letters move one by one along it) now take the size at which the whole line fits the
// frame, less a margin on each side. A text that already fits keeps the size it has, so every approved
// frame stays as it was. The effects that wrap in a box (gold::wrapsText) break the text onto more lines
// instead, and the Draft titles wrap or fit their text themselves, so neither is touched here.
static void fitLongTexts(Scene &sc, const QHash<QString, sk_sp<SkTypeface>> &faces)
{
    if (sc.profile != Profile::Gold1x)
        return;
    const double room = sc.width * 0.92;
    for (Actor &a : sc.actors) {
        if (a.type != QLatin1String("text") || a.effect.isEmpty() || a.text.isEmpty() || a.size <= 10.0)
            continue;
        if (a.text.contains(QLatin1Char('\n')) || scene::gold::wrapsText(a.effect))
            continue;
        const sk_sp<SkTypeface> tf = faces.value(a.font);
        if (!tf)
            continue;
        const int letters = int(a.text.toUcs4().size());
        const double tracking = a.effect.value(QStringLiteral("tracking")).toDouble() * qMax(0, letters - 1);
        const PilBox b = pilBBox(pixelFont(tf, a.size), a.text);
        const double width = double(b.right - b.left) + tracking;
        if (width <= room)
            continue;
        // The tracking does not shrink with the letters, so solve for the letters' share of the room.
        const double inkRoom = room - tracking;
        const double ratio = inkRoom > 0 ? inkRoom / double(b.right - b.left) : room / width;
        a.size = qMax(10.0, std::floor(a.size * qBound(0.05, ratio, 1.0)));
    }
}

class SceneRenderer
{
public:
    Scene scene;
    quint64 key = 0;
    QHash<QString, TextArt> texts;
    QHash<QString, QSizeF> trackedSprites; // Stage08: the sprite size the centring uses
    QHash<QString, CovMap> covs;           // cov1x: each actor's coverage on the design grid
    QHash<QString, FxArt> fx;              // fx1x: the Stage10 effects' masks and fields
    QHash<QString, std::shared_ptr<const scene::gold::GoldEffect>> gold; // gold1x: one per text actor
    QHash<QString, SkIRect> goldBoxes;     // gold1x: where each effect has ink at rest (frame 65)
    QHash<QString, std::shared_ptr<const scene::draft::DraftEffect>> draft; // draft1x: one per text actor
    QHash<QString, sk_sp<SkTypeface>> fontFaces; // the scene's fonts, for the editor's caret positions

    void build(const QStringList &dirs, QString *error)
    {
        QHash<QString, sk_sp<SkTypeface>> faces;
        for (auto it = scene.fonts.begin(); it != scene.fonts.end(); ++it) {
            if (it.value().system) {
                // Dafin: a font picked in the Template tab that is installed on the computer (or added by the
                // person): matched by family and weight by the system font manager, not read from a file.
                const SkFontStyle style(it.value().weight, SkFontStyle::kNormal_Width, SkFontStyle::kUpright_Slant);
                sk_sp<SkTypeface> sys = systemFontMgr()->matchFamilyStyle(it.value().family.toUtf8().constData(), style);
                if (!sys) {
                    *error = QStringLiteral("font %1 is not installed").arg(it.value().family);
                    return;
                }
                faces.insert(it.key(), sys);
                continue;
            }
            const QString path = resolveFont(it.value(), dirs, error);
            if (path.isEmpty())
                return;
            sk_sp<SkTypeface> tf = sceneFontMgr()->makeFromFile(QFile::encodeName(path).constData());
            if (!tf) {
                *error = QStringLiteral("font %1 could not be read").arg(path);
                return;
            }
            faces.insert(it.key(), tf);
        }
        fontFaces = faces;
        fitLongTexts(scene, faces);
        // Smart Keycaps, phase B (docs/scene-keycaps.md): widths, rows and anchors from the same ink
        // the sprites are placed by, before any text art is made from those anchors.
        if (scene.keycaps) {
            QHash<QString, scene::KeycapInk> measured;
            const scene::KeycapMeasure measure = [&](const QString &font, int px,
                                                     const QString &text) -> std::optional<scene::KeycapInk> {
                const sk_sp<SkTypeface> tf = faces.value(font);
                if (!tf || px <= 0)
                    return std::nullopt;
                const QString key = font + QLatin1Char('\n') + QString::number(px) + QLatin1Char('\n') + text;
                if (const auto it = measured.constFind(key); it != measured.constEnd())
                    return it.value();
                const PilBox b = pilBBox(pixelFont(tf, px), text);
                const scene::KeycapInk ink{b.left, b.top, b.right, b.bottom};
                measured.insert(key, ink);
                return ink;
            };
            if (!scene::layoutKeycaps(scene, measure, error))
                return;
        }
        // Measured layout first (fitBox, after, fillGroup): it moves pens and sizes groups, so
        // the texts below are drawn where they end up. render.py does it in Sprite2x only.
        if (scene.profile == Profile::Sprite2x) {
            scene::LayoutFns fns;
            fns.inkWidth = [&faces](const Actor &t, int ss) -> std::optional<double> {
                const sk_sp<SkTypeface> tf = faces.value(t.font);
                if (!tf)
                    return std::nullopt;
                const PilBox b = pilBBox(pixelFont(tf, int(t.size) * ss), t.text);
                return double(b.right - b.left);
            };
            fns.advance = [&faces](const Actor &t, int ss) -> std::optional<double> {
                const sk_sp<SkTypeface> tf = faces.value(t.font);
                if (!tf)
                    return std::nullopt;
                return pilAdvance(pixelFont(tf, int(t.size) * ss), t.text);
            };
            if (!scene::resolveLayout(scene, fns, error))
                return;
        }
        if (scene.profile == Profile::Gold1x) {
            const SkiaGoldText gt(faces);
            for (const Actor &a : std::as_const(scene.actors)) {
                if (a.type != QLatin1String("text") || a.effect.isEmpty())
                    continue;
                scene::gold::GoldActor ga;
                ga.font = a.font;
                ga.size = int(a.size);
                ga.text = a.text;
                ga.color[0] = a.color.r;
                ga.color[1] = a.color.g;
                ga.color[2] = a.color.b;
                ga.effect = a.effect;
                std::shared_ptr<const scene::gold::GoldEffect> effect = scene::gold::makeGoldEffect(gt, ga);
                if (!effect)
                    continue;
                scene::gold::Frame rest;
                effect->draw(rest, 2.6);
                SkIRect box = SkIRect::MakeEmpty();
                for (int y = 0; y < scene::gold::FH; ++y)
                    for (int x = 0; x < scene::gold::FW; ++x) {
                        const quint8 *p = rest.px(x, y);
                        if (qMax(p[0], qMax(p[1], p[2])) > 8)
                            box.join(SkIRect::MakeXYWH(x, y, 1, 1));
                    }
                goldBoxes.insert(a.id, box.isEmpty() ? SkIRect::MakeWH(scene.width, scene.height) : box.makeOutset(20, 20));
                gold.insert(a.id, effect);
            }
        }
        if (scene.profile == Profile::Draft1x) {
            const SkiaGoldText gt(faces, true);
            for (const Actor &a : std::as_const(scene.actors)) {
                if (a.type != QLatin1String("text") || a.effect.isEmpty())
                    continue;
                scene::draft::DraftActor da;
                da.kind = a.effect.value(QStringLiteral("type")).toString();
                da.font = a.font;
                da.text = a.text;
                if (a.effect.contains(QStringLiteral("secondary")))
                    da.secondary = a.effect.value(QStringLiteral("secondary")).toString();
                da.effect = a.effect; // 69A/B/C carry their measured graphic
                da.live = std::make_shared<SkiaGoldText>(gt);
                std::shared_ptr<const scene::draft::DraftEffect> effect = scene::draft::makeDraftEffect(gt, da);
                if (!effect)
                    continue;
                scene::draft::Rgba rest(scene::draft::FW, scene::draft::FH);
                effect->draw(rest, effect->timeFor(2.6));
                SkIRect box = SkIRect::MakeEmpty();
                for (int y = 0; y < rest.h; ++y)
                    for (int x = 0; x < rest.w; ++x)
                        if (rest.px(x, y)[3] > 8)
                            box.join(SkIRect::MakeXYWH(x, y, 1, 1));
                goldBoxes.insert(a.id, box.isEmpty() ? SkIRect::MakeWH(scene.width, scene.height) : box.makeOutset(20, 20));
                draft.insert(a.id, effect);
            }
        }
        if (scene.profile == Profile::Fx1x) {
            for (const Actor &a : std::as_const(scene.actors)) {
                if (a.type != QLatin1String("text") || a.effect.isEmpty())
                    continue;
                const QJsonObject &e = a.effect;
                FxArt art;
                art.kind = e.value(QStringLiteral("type")).toString();
                const SkFont f = pixelFont(faces.value(a.font), int(a.size));
                if (art.kind == QLatin1String("sdfMorph")) {
                    const SkFont f2 = pixelFont(faces.value(e.value(QStringLiteral("fontTo")).toString()), int(a.size));
                    const int cw = int(fxNum(e, "cell", 0)), ch = int(fxNum(e, "cell", 1));
                    const QPointF o(fxNum(e, "origin", 0), fxNum(e, "origin", 1));
                    for (int i = 0; i < a.text.size(); ++i) {
                        const QString l = a.text.mid(i, 1);
                        art.adv0.push_back(advanceOf(f, l));
                        art.adv1.push_back(advanceOf(f2, l));
                        if (art.fields.contains(l))
                            continue;
                        std::array<std::vector<float>, 2> pair;
                        for (int k = 0; k < 2; ++k) {
                            const std::vector<float> m = cellMask(k ? f2 : f, l, o, cw, ch);
                            std::vector<quint8> in(m.size()), out(m.size());
                            for (size_t q = 0; q < m.size(); ++q) {
                                in[q] = m[q] > 0.5f;
                                out[q] = !in[q];
                            }
                            // edt(inside) − edt(outside): distance to the nearest outside / inside pixel
                            const std::vector<float> din = edt(out, cw, ch), dout = edt(in, cw, ch);
                            pair[size_t(k)].resize(m.size());
                            for (size_t q = 0; q < m.size(); ++q)
                                pair[size_t(k)][q] = din[q] - dout[q];
                        }
                        art.fields.insert(l, pair);
                    }
                    double w0 = 0.0;
                    for (double v : art.adv0)
                        w0 += v;
                    w0 += fxNum(e, "tracking", 0) * double(qMax<qsizetype>(0, a.text.size() - 1));
                    const double x0 = fxNum(e, "centerX") - w0 / 2.0 - o.x();
                    art.rect = SkIRect::MakeXYWH(int(x0), int(fxNum(e, "baselineY") - o.y()), int(w0) + cw, ch);
                } else if (art.kind == QLatin1String("maskedLight")) {
                    const double sig = fxNum(e, "haloSigma");
                    const int m = int(std::ceil(sig * 4.0)) + 2;
                    const std::vector<GlyphRun> runs = basicLayout(f, a.text);
                    SkIRect b = layoutBounds(runs, {SkScalar(a.baseline.x()), SkScalar(a.baseline.y())}).makeOutset(m, m);
                    if (!b.intersect(SkIRect::MakeWH(scene.width, scene.height)))
                        continue;
                    art.rect = b;
                    art.mask = cellMask(f, a.text, a.baseline - QPointF(b.left(), b.top()), b.width(), b.height());
                    art.soft = gaussBlur(art.mask, b.width(), b.height(), sig, &b, scene.width, scene.height);
                    art.xmax = std::trunc(a.baseline.x() + advanceOf(f, a.text) + fxNum(e, "beam", 1));
                } else if (art.kind == QLatin1String("focusMix")) {
                    const int cw = int(fxNum(e, "cell", 0)), ch = int(fxNum(e, "cell", 1));
                    const QPointF o(fxNum(e, "origin", 0), fxNum(e, "origin", 1));
                    art.mask = cellMask(f, a.text, o, cw, ch);
                    art.soft = gaussBlur(art.mask, cw, ch, fxNum(e, "sigma"));
                    art.rect = SkIRect::MakeXYWH(int(a.baseline.x() - o.x()), int(a.baseline.y() - o.y()), cw, ch);
                }
                fx.insert(a.id, art);
            }
        }
        if (scene.profile == Profile::Cov1x) {
            for (const Actor &a : std::as_const(scene.actors)) {
                if (a.type == QLatin1String("text"))
                    covs.insert(a.id, covText(faces.value(a.font), a, a.ss > 0 ? a.ss : scene.supersample));
                else if (a.type == QLatin1String("rect") || a.type == QLatin1String("roundRect"))
                    covs.insert(a.id, covBox(a));
            }
        }
        for (const Actor &a : std::as_const(scene.actors)) {
            if (a.type != QLatin1String("text") || scene.profile == Profile::Cov1x || scene.profile == Profile::Fx1x
                || scene.profile == Profile::Gold1x || scene.profile == Profile::Draft1x)
                continue;
            const sk_sp<SkTypeface> tf = faces.value(a.font);
            if (scene.profile == Profile::Pil1x && a.spriteChapter) {
                const TrackedArt ta = chapterText(pixelFont(tf, int(a.size)), a.text, a.letterSpacing, a.baseline);
                texts.insert(a.id, ta.art);
                trackedSprites.insert(a.id, QSizeF(ta.spriteW, ta.spriteH));
                continue;
            }
            if (scene.profile == Profile::Pil1x && a.tracked) {
                const TrackedArt ta = trackedText(pixelFont(tf, int(a.size)), a.text, a.tracking);
                texts.insert(a.id, ta.art);
                trackedSprites.insert(a.id, QSizeF(ta.spriteW, ta.spriteH));
                continue;
            }
            if (scene.profile == Profile::Pil1x) {
                const SkFont f1 = pixelFont(tf, int(a.size));
                // at.right/top: the script's sprite (ink + 8 px padding) has its right edge and top
                // there, whatever the text is (the Stage06 counter).
                const auto place = [&a](TextArt art) {
                    if (a.anchorLeft) { // Stage09 text_layer(): the sprite's top-left corner
                        const QPointF o(a.anchorLeftX + a.spritePad, a.anchorTopY + a.spritePad);
                        art.origin += o - art.ink.topLeft();
                        art.ink.moveTopLeft(o); // exactly: the trunc offsets snap from it
                        return art;
                    }
                    if (!a.anchorRight)
                        return art;
                    const QPointF o(a.anchorRightX - 8 - art.ink.width(), a.anchorTopY + 8);
                    art.origin += o - art.ink.topLeft();
                    art.ink.moveTopLeft(o); // exactly: the trunc offsets snap from it
                    return art;
                };
                texts.insert(a.id, place(pilText(f1, a.text, a.baseline)));
                if (a.hasCounter)
                    for (int n = 0; n <= a.counterTo; ++n)
                        texts.insert(a.id + QLatin1Char('#') + QString::number(n), place(pilText(f1, QString::number(n), a.baseline)));
                continue;
            }
            const Actor *flat = flatGroupOf(a);
            if (scene.profile == Profile::Sprite2x || flat) {
                QPointF pen = a.baseline;
                if (a.anchorKind == QLatin1String("sprite")) {
                    *error = QStringLiteral("%1: at.sprite is a conversion-only anchor; use at.baseline").arg(a.id);
                    return;
                }
                // Inside a flattened group the group's factor draws it (its own "ss" is unused).
                const int f = flat ? flat->ss : a.ss;
                if (f == 1) {
                    texts.insert(a.id, sprite1xText(pixelFont(tf, int(a.size)), a.text, a.color, pen));
                    continue;
                }
                const SkFont ff = pixelFont(tf, int(a.size) * f);
                if (a.centerInGroup) {
                    // render.py group_sprite: centred on PIL's textbbox (not the ink), at f×.
                    const Actor *g = scene.actor(a.parent);
                    const PilBox bb = pilBBox(ff, a.text);
                    const double gw = g ? g->groupW : 0, gh = g ? g->groupH : 0;
                    pen = QPointF(((gw * f - (bb.right - bb.left)) / 2.0 - bb.left) / f,
                                  a.alignTop ? (a.centerTop * f - bb.top) / f
                                             : ((gh * f - (bb.bottom - bb.top)) / 2.0 - bb.top) / f + a.centerDy);
                }
                texts.insert(a.id, spriteText(ff, a.text, a.color, pen, f, flat != nullptr));
            } else {
                if (a.anchorKind != QLatin1String("baseline")) {
                    *error = QStringLiteral("%1: at.lt is a conversion-only anchor; use at.baseline").arg(a.id);
                    return;
                }
                const double size = qMax(10.0, roundHalfEven(a.size));
                texts.insert(a.id, maskText(pixelFont(tf, size), a.text, a.letterSpacing, a.baseline));
            }
        }
        // pil1x "row" (Stage09 A_Crisp): pens getlength + gap apart, the run centred in row.width.
        QList<QPair<QString, TimedBlock>> enters; // added after the walk: the list must not change under it
        for (const Actor &g : std::as_const(scene.actors)) {
            if (!g.hasRow || scene.profile != Profile::Pil1x)
                continue;
            std::vector<const Actor *> kids;
            std::vector<double> lens;
            double sum = 0.0;
            for (const Actor &k : std::as_const(scene.actors)) {
                if (k.parent != g.id || k.type != QLatin1String("text"))
                    continue;
                const SkFont f1 = pixelFont(faces.value(k.font), int(k.size));
                const double len = pilAdvance(f1, k.text); // getlength, on hb-ft's 26.6 grid
                kids.push_back(&k);
                lens.push_back(len);
                sum += len;
            }
            if (kids.empty())
                continue;
            double x = (g.rowWidth - (sum + g.rowGap * double(kids.size() - 1))) / 2.0;
            if (g.rowRoundLeft)
                x = roundHalfEven(x);
            for (size_t i = 0; i < kids.size(); ++i) {
                const Actor &k = *kids[i];
                texts.insert(k.id, pilText(pixelFont(faces.value(k.font), int(k.size)), k.text, QPointF(x, g.rowBaseline)));
                if (g.rowEnter.present) { // Stage11 Phrase Reflow: from the word's own centred place
                    TimedBlock b = g.rowEnter;
                    b.values = {{QStringLiteral("dx"), (g.rowWidth / 2.0 - lens[i] / 2.0) - x}};
                    enters.append({k.id, b});
                }
                x += lens[i] + g.rowGap;
            }
        }
        for (const auto &[id, b] : std::as_const(enters))
            for (Actor &m : scene.actors)
                if (m.id == id)
                    m.inMore.append(b);
        const scene::InkFn ink = [this](const Actor &t) -> std::optional<QRectF> {
            const auto it = texts.constFind(t.id);
            if (it == texts.constEnd())
                return std::nullopt;
            return it->ink;
        };
        scene::resolveConstraints(scene, ink, error);
    }

    // The nearest flattened group around `a` (which then draws it), or null.
    const Actor *flatGroupOf(const Actor &a) const
    {
        for (QString p = a.parent; !p.isEmpty();) {
            const Actor *g = scene.actor(p);
            if (!g)
                return nullptr;
            if (g->flatten)
                return g;
            p = g->parent;
        }
        return nullptr;
    }
};

namespace {

void drawLine(SkCanvas &c, const Actor &a, const Channels &ch, bool snap)
{
    const double op = qMin(1.0, ch.opacity);
    if (op <= 0.0 || ch.progress <= 0.0)
        return;
    const double q = qBound(0.0, ch.progress, 1.0);
    const double dx = snap ? roundHalfEven(ch.dx) : ch.dx, dy = snap ? roundHalfEven(ch.dy) : ch.dy;
    std::vector<std::pair<QPointF, QPointF>> segs;
    if (a.type == QLatin1String("line")) {
        const QPointF p(std::trunc(a.from.x()), std::trunc(a.from.y()));
        const QPointF e(roundHalfEven(a.from.x() + (a.to.x() - a.from.x()) * q),
                        roundHalfEven(a.from.y() + (a.to.y() - a.from.y()) * q));
        segs.push_back({p, e});
    } else {
        QList<QPointF> pts;
        for (const QPointF &p : a.points)
            pts << QPointF(std::trunc(p.x()), std::trunc(p.y()));
        double total = 0;
        for (int i = 1; i < pts.size(); ++i)
            total += std::hypot(pts[i].x() - pts[i - 1].x(), pts[i].y() - pts[i - 1].y());
        double remain = total * q;
        for (int i = 1; i < pts.size() && remain > 0; ++i) {
            const QPointF p = pts[i - 1], n = pts[i];
            const double len = std::hypot(n.x() - p.x(), n.y() - p.y());
            const double f = len > 0 ? qMin(1.0, remain / len) : 1.0;
            segs.push_back({p, QPointF(roundHalfEven(p.x() + (n.x() - p.x()) * f), roundHalfEven(p.y() + (n.y() - p.y()) * f))});
            remain -= len;
        }
    }
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setStyle(SkPaint::kStroke_Style);
    // cv2.line(..., LINE_AA) covers 2·ceil(t/2)+1 whole pixels plus ~0.22 px of ramp each side
    // for t >= 2 (1.35 px for t = 1): measured from OpenCV, which the proofs drew with.
    const int t = qMax(1, int(std::trunc(a.width)));
    paint.setStrokeWidth(SkScalar(t == 1 ? 1.35 : 2 * ((t + 1) / 2) + 1.43));
    paint.setStrokeCap(SkPaint::kRound_Cap);
    paint.setColor(skColor(a.color, op));
    // cv2 draws pixel centres at whole coordinates; one path so joints do not double up.
    SkPathBuilder path;
    for (const auto &[p, e] : segs) {
        // cv2's round ends reach ~W/2 past a horizontal end but ~0.25 px less past a vertical one.
        const double len = std::hypot(e.x() - p.x(), e.y() - p.y());
        const double k = len > 0.5 ? 0.25 * std::fabs(e.y() - p.y()) / len : 0.0;
        const double ux = len > 0 ? (e.x() - p.x()) / len : 0, uy = len > 0 ? (e.y() - p.y()) / len : 0;
        path.moveTo(SkScalar(p.x() + ux * k + dx + 0.5), SkScalar(p.y() + uy * k + dy + 0.5));
        path.lineTo(SkScalar(e.x() - ux * k + dx + 0.5), SkScalar(e.y() - uy * k + dy + 0.5));
    }
    if (segs.size() <= 1) {
        c.drawPath(path.detach(), paint);
    } else {
        // Separate cv2.line calls overwrite each other in a mask: union, not sum.
        c.saveLayerAlpha(nullptr, paint.getAlpha());
        paint.setAlpha(255);
        c.drawPath(path.detach(), paint);
        c.restore();
    }
}

// PIL shapes drawn at f× with inclusive corners: the last f× pixel ends 1/f px past the 1x corner.
// `replace`: inside a flattened group, as render.py's ImageDraw on the group's RGBA sprite, a shape
// replaces what is under it instead of blending over it (a stroke over its own fill, a line over a
// plate). kSrc does that, and its coverage lerp stands in for the f× edge after the Lanczos.
void drawBoxShape(SkCanvas &c, const Actor &a, const Channels &ch, bool snap, double ox, double oy, int f = kSS,
                  bool replace = false)
{
    const double dx = (snap ? roundHalfEven(ch.dx) : ch.dx) + ox;
    const double dy = (snap ? roundHalfEven(ch.dy) : ch.dy) + oy;
    const double end = 1.0 / qMax(1, f);
    const SkRect r = SkRect::MakeLTRB(SkScalar(a.box[0] + dx), SkScalar(a.box[1] + dy),
                                      SkScalar(a.box[0] + a.boxWidth() + end + dx), SkScalar(a.box[3] + end + dy));
    c.save();
    if (ch.wipe < 1.0)
        c.clipRect(SkRect::MakeLTRB(r.left() - 8, r.top() - 8, SkScalar(r.left() + roundHalfEven(r.width() * qMax(0.0, ch.wipe))), r.bottom() + 8));
    const bool ellipse = a.type == QLatin1String("ellipse") || a.type == QLatin1String("ring");
    const SkRRect outer = ellipse ? SkRRect::MakeOval(r) : SkRRect::MakeRectXY(r, SkScalar(a.radius), SkScalar(a.radius));
    SkPaint paint;
    paint.setAntiAlias(true);
    if (replace)
        paint.setBlendMode(SkBlendMode::kSrc);
    if (a.hasFill && a.type != QLatin1String("ring")) {
        paint.setColor(skColor(a.fill, ch.opacity));
        c.drawRRect(outer, paint);
    }
    if (a.hasStroke && a.stroke > 0) {
        // PIL's outline is int(stroke·f) f× px, inside the box.
        const SkScalar w = SkScalar(std::trunc(a.stroke * f) / f);
        SkRRect inner;
        outer.inset(w, w, &inner);
        paint.setColor(skColor(a.strokeColor, ch.opacity));
        c.drawDRRect(outer, inner, paint);
    }
    c.restore();
}

// cv2.circle(..., LINE_AA) on the alpha layer: integer centre on a pixel centre. Measured against
// OpenCV with an area-coverage model (tools/scene-ref: see docs, "Native mirror (C10n)"): a disc
// of radius r covers up to r + 0.5; a ring of thickness t is centred on r and 1.3 px wide for
// t = 1, else 2·ceil(t/2) + 1.7 (r = 22, t = 2: 3.7 px; SSIM 0.997 against cv2). Opacity scales
// the coverage, as render.py's draw_alpha does ("mixWith" / "mix" only matter on an opaque frame).
void drawCircle(SkCanvas &c, const Actor &a, const Channels &ch, bool snap)
{
    const double op = qMin(1.0, ch.opacity);
    if (op <= 0.0)
        return;
    const double dx = snap ? roundHalfEven(ch.dx) : ch.dx, dy = snap ? roundHalfEven(ch.dy) : ch.dy;
    const SkScalar cx = SkScalar(a.center.x() + dx + 0.5), cy = SkScalar(a.center.y() + dy + 0.5);
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(skColor(a.color, op));
    if (a.hasFill) {
        c.drawCircle(cx, cy, SkScalar(a.radius + 0.5), paint);
        return;
    }
    const int t = qMax(1, int(std::trunc(a.width)));
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(SkScalar(t == 1 ? 1.3 : 2 * ((t + 1) / 2) + 1.7));
    c.drawCircle(cx, cy, SkScalar(a.radius), paint);
}

// v2 path actor (docs/scene-titles.md "Shapes and operators (v2)"): the geometry at the actor's design
// time (trim by the draw-on channel, dashes, Offset Path, Merge Paths via SkPathOps, nested repeaters),
// drawn by ScenePathDraw under each copy's matrix. Offsets are not snapped: a path is a vector.
void drawPath(SkCanvas &c, const Actor &a, const Channels &ch)
{
    const double op = qMin(1.0, ch.opacity);
    if (op <= 0.0 || !a.path)
        return;
    QString err;
    const auto g = scene::shapes::geometry(*a.path, ch.t, ch.progress, op, scene::pathdraw::mergeContours, &err);
    if (!g)
        return;
    scene::pathdraw::Paints paints;
    paints.hasFill = a.hasFill;
    paints.fill = SkColorSetARGB(U8CPU(a.fill.a), U8CPU(a.fill.r), U8CPU(a.fill.g), U8CPU(a.fill.b));
    paints.stroke = SkColorSetARGB(U8CPU(a.color.a), U8CPU(a.color.r), U8CPU(a.color.g), U8CPU(a.color.b));
    scene::pathdraw::draw(c, *g, a.path->stroke, paints, ch.dx, ch.dy);
}

class ScenePainterImpl final : public VectorPainter
{
public:
    std::shared_ptr<const SceneRenderer> r;
    double t = 0.0;
    QSize sz;
    quint64 key = 0;
    // v2 motion layer (scene.motion set): one plan per sub-frame sample, in draw order, each with
    // the same actors. Empty for v1 scenes, which take the v1 path below unchanged.
    QList<QList<scene::motion::ActorPlan>> samples;
    bool halfResolution = false; // preview blur: the samples are rendered at half size
    // Masks and track mattes (docs/scene-titles.md "Masks and mattes (v2)"): the top-level actors painted as
    // one isolated unit (masks, a matte, or read by a matte), those a matte hides, and each sample's design
    // time (masks and mattes are evaluated at the sample's own time, so blur lines up). `cut` is false for
    // every scene without them: those take paintMotion exactly as before.
    bool cut = false;
    QSet<QString> special, hiddenSources;
    QList<double> sampleT;
    double centerT = 0.0;

    QSize size() const override { return sz; }
    quint64 cacheKey() const override { return key; }

    void paint(SkCanvas &c) const override
    {
        const Scene &sc = r->scene;
        const double s = sz.height() / double(sc.height);
        const double offX = (sz.width() - sc.width * s) / 2.0;
        c.save();
        c.translate(SkScalar(offX), 0);
        c.scale(SkScalar(s), SkScalar(s));
        const bool exact = s == 1.0 && offX == std::floor(offX);
        const SkSamplingOptions sampling = exact ? SkSamplingOptions() : SkSamplingOptions(SkCubicResampler::Mitchell());
        if (!samples.isEmpty()) {
            if (cut)
                paintMotionCut(c, sampling, s, offX);
            else
                paintMotion(c, sampling, s, offX);
            c.restore();
            return;
        }
        if (sc.profile == Profile::Pil1x) {
            paintPil(c);
            c.restore();
            return;
        }
        if (sc.profile == Profile::Cov1x) {
            paintCov(c, sampling);
            c.restore();
            return;
        }
        if (sc.profile == Profile::Fx1x) {
            paintFx(c, sampling);
            c.restore();
            return;
        }
        if (sc.profile == Profile::Gold1x) {
            paintGold(c, sampling);
            c.restore();
            return;
        }
        if (sc.profile == Profile::Draft1x) {
            paintDraft(c, sampling);
            c.restore();
            return;
        }
        const bool sprite = sc.profile == Profile::Sprite2x;
        for (const Actor &a : sc.actors) {
            if (a.hidden) // Smart Keycaps: a "+" that would start a wrapped row
                continue;
            bool skip = false;
            Channels ch = scene::drawChannels(sc, a, t, &skip);
            if (skip)
                continue;
            if (a.snapTrunc) { // "snap": "trunc", as Stage13 A: int(dx), int(dy)
                ch.dx = std::trunc(ch.dx);
                ch.dy = std::trunc(ch.dy);
            }
            drawActor(c, a, ch, sampling, sprite);
        }
        c.restore();
    }

private:
    // One actor of the sprite2x / mask1x loop, in design px (v1, and v2 under its H).
    // `warped`: drawn under a v2 H that is not the identity (drawPlanned), with `sampling` linear.
    void drawActor(SkCanvas &c, const Actor &a, const Channels &ch, const SkSamplingOptions &sampling, bool sprite,
                   bool warped = false) const
    {
        if (a.type == QLatin1String("group")) {
            if (a.flatten)
                drawFlatGroup(c, a, ch, sampling);
            return;
        }
        if (a.type == QLatin1String("text"))
            sprite ? drawSpriteText(c, a, ch, sampling, 0, 0) : drawMaskText(c, a, ch);
        else if (a.type == QLatin1String("line") || a.type == QLatin1String("route"))
            drawLine(c, a, ch, sprite);
        else if (a.type == QLatin1String("circle"))
            drawCircle(c, a, ch, sprite);
        else if (a.type == QLatin1String("path"))
            drawPath(c, a, ch);
        else if (a.type == QLatin1String("rect"))
            sprite ? (warped ? drawWarpedSpriteRect(c, a, ch, sampling) : drawSpriteRect(c, a, ch, 0, 0))
                   : drawReplaceRect(c, a, ch);
        else if (a.type == QLatin1String("image"))
            drawImageActor(c, a, ch, sampling);
        else if (a.hasBox)
            drawBoxShape(c, a, ch, sprite, 0, 0);
    }

    // Dafin: an "image" actor (docs/motion-graphics-workspace.md): decoded once by Qt (no Skia codecs needed)
    // and kept, then drawn into the box: cover crops to fill it, contain fits inside it, fill stretches.
    // Its opacity is the actor's; the v2 H, masks and blur apply around it like any actor.
    void drawImageActor(SkCanvas &c, const Actor &a, const Channels &ch, const SkSamplingOptions &sampling) const
    {
        static QMutex cacheMutex;
        static QHash<QByteArray, std::shared_ptr<QImage>> cache; // by content hash; a few pictures at most
        const QByteArray key = QCryptographicHash::hash(a.imageBytes, QCryptographicHash::Sha1);
        std::shared_ptr<QImage> img;
        {
            QMutexLocker lock(&cacheMutex);
            img = cache.value(key);
            if (!img) {
                QImage decoded = QImage::fromData(a.imageBytes);
                if (decoded.isNull())
                    return;
                img = std::make_shared<QImage>(decoded.convertToFormat(QImage::Format_ARGB32_Premultiplied));
                if (cache.size() > 16)
                    cache.clear();
                cache.insert(key, img);
            }
        }
        SkBitmap bm;
        bm.installPixels(SkImageInfo::MakeN32Premul(img->width(), img->height()), const_cast<uchar *>(img->constBits()),
                         size_t(img->bytesPerLine()));
        const double bx = a.box[0], by = a.box[1], bw = a.box[2] - a.box[0], bh = a.box[3] - a.box[1];
        const double iw = img->width(), ih = img->height();
        SkRect src = SkRect::MakeWH(SkScalar(iw), SkScalar(ih));
        SkRect dst = SkRect::MakeXYWH(SkScalar(bx), SkScalar(by), SkScalar(bw), SkScalar(bh));
        if (a.imageFit == QLatin1String("cover")) {
            const double s = std::max(bw / iw, bh / ih);
            const double cw = bw / s, chh = bh / s;
            src = SkRect::MakeXYWH(SkScalar((iw - cw) / 2.0), SkScalar((ih - chh) / 2.0), SkScalar(cw), SkScalar(chh));
        } else if (a.imageFit == QLatin1String("contain")) {
            const double s = std::min(bw / iw, bh / ih);
            dst = SkRect::MakeXYWH(SkScalar(bx + (bw - iw * s) / 2.0), SkScalar(by + (bh - ih * s) / 2.0), SkScalar(iw * s), SkScalar(ih * s));
        }
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setAlphaf(SkScalar(std::clamp(ch.opacity, 0.0, 1.0)));
        c.drawImageRect(bm.asImage(), src, dst, sampling, &paint, SkCanvas::kStrict_SrcRectConstraint);
    }

    // v2 (docs/scene-titles.md M9.3): an actor is its flat v1 drawing mapped by its homography H.
    // An identity H draws exactly the v1 way (decision 8); any other H draws the same calls under
    // SkCanvas::concat(H) (a perspective SkMatrix, H maps design px to design px, pixel i spans
    // [i, i+1) as in Skia) with linear sampling and no mipmaps.
    void drawPlanned(SkCanvas &c, const scene::motion::ActorPlan &p, const SkSamplingOptions &sampling) const
    {
        if (p.skip || !p.proj.visible || p.proj.opacity <= 0.0)
            return;
        const Actor &a = r->scene.actors.at(p.index);
        Channels ch = p.channels;
        if (a.snapTrunc) {
            ch.dx = std::trunc(ch.dx);
            ch.dy = std::trunc(ch.dy);
        }
        ch.opacity *= p.proj.opacity;
        if (p.identity) {
            drawActor(c, a, ch, sampling, true);
            return;
        }
        const scene::motion::Mat3 &H = p.proj.H;
        const double w = H[8];
        c.save();
        c.concat(SkMatrix::MakeAll(SkScalar(H[0] / w), SkScalar(H[1] / w), SkScalar(H[2] / w), SkScalar(H[3] / w),
                                   SkScalar(H[4] / w), SkScalar(H[5] / w), SkScalar(H[6] / w), SkScalar(H[7] / w), 1.0f));
        drawActor(c, a, ch, SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kNone), true, true);
        c.restore();
    }

    static bool samePlan(const scene::motion::ActorPlan &x, const scene::motion::ActorPlan &y)
    {
        return x.channels == y.channels && x.skip == y.skip && x.proj.visible == y.proj.visible
            && x.proj.opacity == y.proj.opacity && x.proj.H == y.proj.H;
    }

    // v2 frame: one sample draws straight onto the canvas. Several samples (motion blur, spec M6)
    // are averaged with equal weight in a 32-bit-per-channel premultiplied accumulator and quantised
    // once. Actors that are the same in every sample and sit below (or above) every moving one are
    // drawn once, straight onto the canvas, under (over) the averaged middle: "over" is linear in
    // its destination, so mean(M_i over B) = mean(M_i) over B. Only the moving middle is redrawn per
    // sample. Preview blur renders the middle at half size (decision 5); final never does.
    void paintMotion(SkCanvas &c, const SkSamplingOptions &sampling, double s, double offX) const
    {
        const QList<scene::motion::ActorPlan> &first = samples.first();
        const int n = int(first.size());
        if (samples.size() == 1) {
            for (const auto &p : first)
                drawPlanned(c, p, sampling);
            return;
        }
        QVector<bool> still(n, true);
        for (int k = 1; k < samples.size(); ++k)
            for (int i = 0; i < n; ++i)
                if (still[i] && !samePlan(first.at(i), samples.at(k).at(i)))
                    still[i] = false;
        int lo = 0, hi = n; // [lo, hi): the actors redrawn per sample
        while (lo < n && still[lo])
            ++lo;
        while (hi > lo && still[hi - 1])
            --hi;
        for (int i = 0; i < lo; ++i)
            drawPlanned(c, first.at(i), sampling);
        if (lo < hi) {
            const double scale = halfResolution ? 0.5 : 1.0;
            const int w = qMax(1, int(std::ceil(sz.width() * scale))), h = qMax(1, int(std::ceil(sz.height() * scale)));
            const SkImageInfo info = SkImageInfo::Make(w, h, kN32_SkColorType, kPremul_SkAlphaType);
            SkBitmap layer;
            if (!layer.tryAllocPixels(info))
                return;
            std::vector<quint32> acc(size_t(w) * size_t(h) * 4, 0u);
            for (const QList<scene::motion::ActorPlan> &plan : samples) {
                layer.eraseColor(SK_ColorTRANSPARENT);
                SkCanvas sc(layer);
                sc.scale(SkScalar(scale), SkScalar(scale));
                sc.translate(SkScalar(offX), 0);
                sc.scale(SkScalar(s), SkScalar(s));
                for (int i = lo; i < hi; ++i)
                    drawPlanned(sc, plan.at(i), halfResolution ? SkSamplingOptions(SkFilterMode::kLinear) : sampling);
                const auto *px = static_cast<const quint8 *>(layer.getPixels());
                const size_t rowBytes = layer.rowBytes();
                for (int y = 0; y < h; ++y) {
                    const quint8 *row = px + size_t(y) * rowBytes;
                    quint32 *dst = acc.data() + size_t(y) * size_t(w) * 4;
                    for (int x = 0; x < w * 4; ++x)
                        dst[x] += row[x];
                }
            }
            const quint32 count = quint32(samples.size()), half = count / 2;
            auto *px = static_cast<quint8 *>(layer.getPixels());
            const size_t rowBytes = layer.rowBytes();
            for (int y = 0; y < h; ++y) {
                quint8 *row = px + size_t(y) * rowBytes;
                const quint32 *src = acc.data() + size_t(y) * size_t(w) * 4;
                for (int x = 0; x < w * 4; ++x)
                    row[x] = quint8((src[x] + half) / count); // a premultiplied mean stays premultiplied
            }
            layer.setImmutable();
            // Laid in layer px, under the caller's own transform (a scaled painter keeps working).
            c.save();
            c.scale(SkScalar(1.0 / s), SkScalar(1.0 / s));
            c.translate(SkScalar(-offX), 0);
            c.drawImageRect(layer.asImage(), SkRect::MakeWH(SkScalar(sz.width()), SkScalar(sz.height())),
                            SkSamplingOptions(SkFilterMode::kLinear), nullptr);
            c.restore();
        }
        for (int i = hi; i < n; ++i)
            drawPlanned(c, first.at(i), sampling);
    }

    // ---- masks and track mattes (spec M7), as tools/scene-ref render.py motion_sample does it -------------
    // One isolated unit per special root: its members drawn under its H on a transparent layer, multiplied by
    // the combined mask plane, then by the matte plane of its source (itself an isolated unit of the same
    // sample). A source that hides is not composed. Planes come from the Qt-free maskkernel (checked against
    // the reference by test_mask_kernel.py), computed straight in layer px: H gets the canvas scale and
    // offset, feather and expansion the scale. Every other actor keeps the path of paintMotion.
    static void scaleLayerBy(SkBitmap &bm, const std::vector<double> &plane)
    {
        const int w = bm.width(), h = bm.height();
        for (int y = 0; y < h; ++y) {
            auto *row = static_cast<quint8 *>(bm.getAddr(0, y));
            for (int x = 0; x < w; ++x) {
                const double f = std::min(1.0, std::max(0.0, plane[size_t(y) * size_t(w) + size_t(x)]));
                for (int k = 0; k < 4; ++k)
                    row[x * 4 + k] = quint8(std::lround(double(row[x * 4 + k]) * f));
            }
        }
    }

    void cutByMasks(SkBitmap &bm, const scene::motion::Node &node, const scene::motion::ActorPlan &first, double td,
                    double s, double offX) const
    {
        namespace mk = scene::maskkernel;
        if (node.masks.isEmpty())
            return;
        const scene::motion::Mat3 &H = first.proj.H;
        const scene::motion::Mat3 M{s, 0.0, offX, 0.0, s, 0.0, 0.0, 0.0, 1.0};
        mk::Mat3 Hs{};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                Hs[size_t(i * 3 + j)] = M[size_t(i * 3)] * H[size_t(j)] + M[size_t(i * 3 + 1)] * H[size_t(3 + j)]
                                        + M[size_t(i * 3 + 2)] * H[size_t(6 + j)];
        std::vector<mk::Plane> planes;
        for (const scene::motion::MaskDef &d : node.masks) {
            if (!d.enabled)
                continue;
            mk::Mask m = scene::motion::maskAt(d, td);
            m.feather *= s;
            m.expansion *= s;
            planes.push_back({m.mode, mk::maskPlane(m, Hs, bm.width(), bm.height()), m.opacity});
        }
        std::vector<double> plane;
        if (mk::combine(planes, &plane))
            scaleLayerBy(bm, plane);
    }

    static void cutByMatte(SkBitmap &bm, const SkBitmap &source, const scene::motion::MatteDef &matte)
    {
        namespace mk = scene::maskkernel;
        const int w = bm.width(), h = bm.height();
        std::vector<float> rgba(size_t(w) * size_t(h) * 4);
        for (int y = 0; y < h; ++y) {
            const auto *row = static_cast<const quint8 *>(source.getAddr(0, y));
            for (int x = 0; x < w * 4; ++x)
                rgba[size_t(y) * size_t(w) * 4 + size_t(x)] = float(row[x]) / 255.0f;
        }
        scaleLayerBy(bm, mk::mattePlane(rgba.data(), w, h, matte.mode, matte.invert));
    }

    bool isolate(int k, const QString &rid, QHash<QString, SkBitmap> &made, double s, double offX,
                 const SkSamplingOptions &sampling) const
    {
        if (made.contains(rid))
            return true;
        SkBitmap bm;
        if (!bm.tryAllocPixels(SkImageInfo::Make(sz.width(), sz.height(), kRGBA_8888_SkColorType, kPremul_SkAlphaType)))
            return false;
        bm.eraseColor(SK_ColorTRANSPARENT);
        const scene::motion::ActorPlan *first = nullptr;
        {
            SkCanvas cv(bm);
            cv.translate(SkScalar(offX), 0);
            cv.scale(SkScalar(s), SkScalar(s));
            for (const scene::motion::ActorPlan &p : samples.at(k)) {
                if (p.root != rid)
                    continue;
                if (!first)
                    first = &p;
                drawPlanned(cv, p, sampling);
            }
        }
        const auto node = r->scene.motion->nodes.constFind(rid);
        if (first && first->proj.visible && first->proj.opacity > 0.0 && node != r->scene.motion->nodes.constEnd()) {
            cutByMasks(bm, *node, *first, node->motionBlur ? sampleT.at(k) : centerT, s, offX);
            if (node->matte && node->matte->enabled) {
                if (!isolate(k, node->matte->source, made, s, offX, sampling))
                    return false;
                cutByMatte(bm, made.value(node->matte->source), *node->matte);
            }
        }
        made.insert(rid, bm);
        return true;
    }

    // Lays a full-canvas layer over `cv`, whose transform is the painter's own (translate(offX) then scale(s)).
    void layerOver(SkCanvas &cv, SkBitmap bm, double s, double offX) const
    {
        bm.setImmutable();
        cv.save();
        cv.scale(SkScalar(1.0 / s), SkScalar(1.0 / s));
        cv.translate(SkScalar(-offX), 0);
        cv.drawImageRect(bm.asImage(), SkRect::MakeWH(SkScalar(sz.width()), SkScalar(sz.height())),
                         SkSamplingOptions(SkFilterMode::kLinear), nullptr);
        cv.restore();
    }

    void composeCut(SkCanvas &cv, int k, const SkSamplingOptions &sampling, double s, double offX) const
    {
        QHash<QString, SkBitmap> made;
        QSet<QString> composed;
        for (const scene::motion::ActorPlan &p : samples.at(k)) {
            if (!special.contains(p.root)) {
                drawPlanned(cv, p, sampling);
                continue;
            }
            if (composed.contains(p.root))
                continue;
            composed.insert(p.root);
            if (hiddenSources.contains(p.root))
                continue;
            if (isolate(k, p.root, made, s, offX, sampling))
                layerOver(cv, made.value(p.root), s, offX);
        }
    }

    // A frame with masks or mattes: one sample draws straight onto the canvas; several (motion blur) are drawn
    // whole into a layer each and averaged like paintMotion's middle. Preview blur does not render at half size
    // here: the planes are made at the layer's own size.
    void paintMotionCut(SkCanvas &c, const SkSamplingOptions &sampling, double s, double offX) const
    {
        if (samples.size() == 1) {
            composeCut(c, 0, sampling, s, offX);
            return;
        }
        const int w = sz.width(), h = sz.height();
        SkBitmap frame;
        if (!frame.tryAllocPixels(SkImageInfo::Make(w, h, kRGBA_8888_SkColorType, kPremul_SkAlphaType)))
            return;
        std::vector<quint32> acc(size_t(w) * size_t(h) * 4, 0u);
        for (int k = 0; k < int(samples.size()); ++k) {
            frame.eraseColor(SK_ColorTRANSPARENT);
            {
                SkCanvas cv(frame);
                cv.translate(SkScalar(offX), 0);
                cv.scale(SkScalar(s), SkScalar(s));
                composeCut(cv, k, sampling, s, offX);
            }
            for (int y = 0; y < h; ++y) {
                const auto *row = static_cast<const quint8 *>(frame.getAddr(0, y));
                quint32 *dst = acc.data() + size_t(y) * size_t(w) * 4;
                for (int x = 0; x < w * 4; ++x)
                    dst[x] += row[x];
            }
        }
        const quint32 count = quint32(samples.size()), half = count / 2;
        for (int y = 0; y < h; ++y) {
            auto *row = static_cast<quint8 *>(frame.getAddr(0, y));
            const quint32 *src = acc.data() + size_t(y) * size_t(w) * 4;
            for (int x = 0; x < w * 4; ++x)
                row[x] = quint8((src[x] + half) / count);
        }
        layerOver(c, frame, s, offX);
    }

    // draft1x: the scripts' straight-alpha RGBA frame, effect over effect.
    void paintDraft(SkCanvas &c, const SkSamplingOptions &sampling) const
    {
        const Scene &sc = r->scene;
        scene::draft::Rgba f(scene::draft::FW, scene::draft::FH);
        bool any = false;
        for (const Actor &a : sc.actors) {
            const auto it = r->draft.constFind(a.id);
            if (it == r->draft.constEnd())
                continue;
            (*it)->draw(f, (*it)->timeFor(t));
            any = true;
        }
        if (!any)
            return;
        SkIRect ink = SkIRect::MakeEmpty();
        for (int y = 0; y < f.h; ++y)
            for (int x = 0; x < f.w; ++x)
                if (f.px(x, y)[3])
                    ink.join(SkIRect::MakeXYWH(x, y, 1, 1));
        if (ink.isEmpty())
            return;
        SkBitmap bm;
        bm.allocPixels(SkImageInfo::Make(ink.width(), ink.height(), kRGBA_8888_SkColorType, kUnpremul_SkAlphaType));
        for (int y = 0; y < ink.height(); ++y)
            std::memcpy(bm.getAddr(0, y), f.px(ink.left(), ink.top() + y), size_t(ink.width()) * 4);
        bm.setImmutable();
        c.drawImage(bm.asImage(), SkScalar(ink.left()), SkScalar(ink.top()), sampling, nullptr);
    }

    // gold1x (Golden Run 18): every effect lights a black frame as the proofs did; the frame is
    // keyed on black (alpha = the brightest channel, colour = frame / alpha).
    void paintGold(SkCanvas &c, const SkSamplingOptions &sampling) const
    {
        const Scene &sc = r->scene;
        scene::gold::Frame f;
        bool any = false;
        for (const Actor &a : sc.actors) {
            const auto it = r->gold.constFind(a.id);
            if (it == r->gold.constEnd())
                continue;
            (*it)->draw(f, t);
            any = true;
        }
        if (!any)
            return;
        // The lit box and the black-keyed pixels (alpha = brightest channel), as before; the
        // helpers skip black runs by the word and divide by table (SceneGoldOps.h).
        int x0 = 0, y0 = 0, x1 = -1, y1 = -1;
        if (!scene::gold::litBounds(f, x0, y0, x1, y1))
            return;
        const SkIRect ink = SkIRect::MakeLTRB(x0, y0, x1 + 1, y1 + 1);
        SkBitmap bm;
        bm.allocPixels(SkImageInfo::Make(ink.width(), ink.height(), kRGBA_8888_SkColorType, kUnpremul_SkAlphaType));
        for (int y = 0; y < ink.height(); ++y)
            scene::gold::blackKeyedRow(f.px(ink.left(), ink.top() + y), ink.width(), static_cast<quint8 *>(bm.getAddr(0, y)));
        bm.setImmutable();
        c.drawImage(bm.asImage(), SkScalar(ink.left()), SkScalar(ink.top()), sampling, nullptr);
    }

    // fx1x (Stage10): the effects drawn as render_stage10.py drew them, over a black and a white
    // frame (float32 mixes, uint8 after each composite), and the layer solved from the two as
    // render.py's Fx1x.draw() does: a = 255 − max(white − black), colour = black·255 / a.
    void paintFx(SkCanvas &c, const SkSamplingOptions &sampling) const
    {
        const Scene &sc = r->scene;
        const int W = sc.width, H = sc.height;
        std::vector<quint8> K(size_t(W) * size_t(H) * 3, 0), Wh(size_t(W) * size_t(H) * 3, 255);
        SkIRect all = SkIRect::MakeEmpty();
        // roi = clip(roi·(1 − a) + val·a, 0, 255).astype(uint8), in float32
        const auto over = [&](int x, int y, float a, const float val[3]) {
            if (a == 0.0f || x < 0 || y < 0 || x >= W || y >= H)
                return;
            for (std::vector<quint8> *buf : {&K, &Wh}) {
                quint8 *p = buf->data() + (size_t(y) * size_t(W) + size_t(x)) * 3;
                for (int k = 0; k < 3; ++k)
                    p[k] = quint8(qBound(0.0f, float(p[k]) * (1.0f - a) + val[k] * a, 255.0f));
            }
            all.join(SkIRect::MakeXYWH(x, y, 1, 1));
        };
        // roi = clip(roi + boost·light, 0, 255).astype(uint8)
        const auto plus = [&](int x, int y, const float add[3]) {
            if (x < 0 || y < 0 || x >= W || y >= H)
                return;
            for (std::vector<quint8> *buf : {&K, &Wh}) {
                quint8 *p = buf->data() + (size_t(y) * size_t(W) + size_t(x)) * 3;
                for (int k = 0; k < 3; ++k)
                    p[k] = quint8(qBound(0.0f, float(p[k]) + add[k], 255.0f));
            }
            all.join(SkIRect::MakeXYWH(x, y, 1, 1));
        };
        for (const Actor &a : sc.actors) {
            const auto it = r->fx.constFind(a.id);
            if (it == r->fx.constEnd())
                continue;
            const FxArt &art = *it;
            const QJsonObject &e = a.effect;
            const auto col = [](const QJsonValue &v, int k) { return float(v.toArray().at(k).toDouble()); };
            const float ink[3] = {float(a.color.r), float(a.color.g), float(a.color.b)};
            if (art.kind == QLatin1String("sdfMorph")) {
                const double enter = fxEase(e, "enter", t), morph = fxEase(e, "morph", t), leave = fxEase(e, "leave", t);
                const double shape = morph * (1 - leave) + leave * fxNum(e, "leaveShape");
                const double tr0 = fxNum(e, "tracking", 0), tr1 = fxNum(e, "tracking", 1);
                const double tracking = tr0 + (tr1 - tr0) * shape;
                double wsum = 0.0;
                std::vector<double> adv(art.adv0.size());
                for (size_t i = 0; i < adv.size(); ++i)
                    wsum += adv[i] = art.adv0[i] + (art.adv1[i] - art.adv0[i]) * shape;
                double x = fxNum(e, "centerX") - (wsum + tracking * double(adv.size() - 1)) / 2.0;
                const double rise = fxNum(e, "rise"), lift = fxNum(e, "lift");
                const double base = fxNum(e, "baselineY") + (rise + (0 - rise) * enter) + (0 + lift * leave);
                const float op = float(enter * (1 - fxEase(e, "fade", t))), sh = float(shape), sh1 = float(1 - shape);
                const int cw = int(fxNum(e, "cell", 0)), ch = int(fxNum(e, "cell", 1));
                const double gx = fxNum(e, "origin", 0), gb = fxNum(e, "origin", 1);
                for (int i = 0; i < a.text.size() && size_t(i) < adv.size(); ++i) {
                    const auto &pair = art.fields.value(a.text.mid(i, 1));
                    const int ox = int(roundHalfEven(x - gx)), oy = int(roundHalfEven(base - gb));
                    for (int yy = 0; yy < ch; ++yy)
                        for (int xx = 0; xx < cw; ++xx) {
                            const size_t q = size_t(yy) * size_t(cw) + size_t(xx);
                            const float s = pair[0][q] * sh1 + pair[1][q] * sh;
                            over(ox + xx, oy + yy, qBound(0.0f, (s + 0.8f) / 1.6f, 1.0f) * op, ink);
                        }
                    x += adv[size_t(i)] + tracking;
                }
            } else if (art.kind == QLatin1String("maskedLight")) {
                const double reveal = fxEase(e, "reveal", t), b0 = fxNum(e, "beam", 0);
                const float beam = float(b0 + (art.xmax - b0) * reveal);
                const float op = float(1 - fxEase(e, "fade", t));
                const QJsonArray roi = e.value(QStringLiteral("roi")).toArray();
                SkIRect box = SkIRect::MakeLTRB(roi.at(2).toInt(), roi.at(0).toInt(), roi.at(3).toInt(), roi.at(1).toInt());
                if (!box.intersect(art.rect))
                    continue;
                const QJsonValue haloAdd = e.value(QStringLiteral("haloAdd")), lit = e.value(QStringLiteral("lit"));
                const float spread = float(fxNum(e, "haloSpread")), edge = float(fxNum(e, "edge")), bias = float(fxNum(e, "edgeBias"));
                const float glowS = float(fxNum(e, "glowSigma")), warm = float(fxNum(e, "warm"));
                for (int y = box.top(); y < box.bottom(); ++y)
                    for (int x = box.left(); x < box.right(); ++x) {
                        const size_t q = size_t(y - art.rect.top()) * size_t(art.rect.width()) + size_t(x - art.rect.left());
                        const float d = (float(x) - beam) / spread;
                        const float L = art.soft[q] * std::exp(-0.5f * d * d);
                        const float add[3] = {col(haloAdd, 0) * L, col(haloAdd, 1) * L, col(haloAdd, 2) * L};
                        plus(x, y, add);
                    }
                for (int y = box.top(); y < box.bottom(); ++y)
                    for (int x = box.left(); x < box.right(); ++x) {
                        const size_t q = size_t(y - art.rect.top()) * size_t(art.rect.width()) + size_t(x - art.rect.left());
                        const float v = qBound(0.0f, (beam - float(x)) / edge + bias, 1.0f);
                        const float dg = (float(x) - beam) / glowS;
                        const float g = std::exp(-0.5f * dg * dg) * warm;
                        const float val[3] = {ink[0] + (col(lit, 0) - ink[0]) * g, ink[1] + (col(lit, 1) - ink[1]) * g, ink[2] + (col(lit, 2) - ink[2]) * g};
                        over(x, y, art.mask[q] * v * op, val);
                    }
            } else if (art.kind == QLatin1String("focusMix")) {
                const double enter = fxEase(e, "enter", t), move = fxEase(e, "move", t), resolve = fxEase(e, "resolve", t);
                const double outfade = 1 - fxEase(e, "fade", t);
                const double fc = e.value(QStringLiteral("order")).toInt() == 0 ? (1 - move) * (1 - resolve) + resolve : move * (1 - resolve) + resolve;
                const QJsonValue soft = e.value(QStringLiteral("soft"));
                const float rgb[3] = {float(std::trunc(col(soft, 0) + (a.color.r - col(soft, 0)) * fc)), float(std::trunc(col(soft, 1) + (a.color.g - col(soft, 1)) * fc)),
                                      float(std::trunc(col(soft, 2) + (a.color.b - col(soft, 2)) * fc))};
                // al = (blur·(1 − fc) + raw·fc)·enter·outfade, then ·(0.57 + 0.43 fc), all float32
                const float f = float(fc), f1 = float(1 - fc), en = float(enter), of = float(outfade), factor = float(0.57 + 0.43 * fc);
                for (int y = 0; y < art.rect.height(); ++y)
                    for (int x = 0; x < art.rect.width(); ++x) {
                        const size_t q = size_t(y) * size_t(art.rect.width()) + size_t(x);
                        const float al = (art.soft[q] * f1 + art.mask[q] * f) * en * of;
                        over(art.rect.left() + x, art.rect.top() + y, al * factor, rgb);
                    }
            }
        }
        if (all.isEmpty())
            return;
        const int w = all.width(), h = all.height();
        SkBitmap bm;
        bm.allocPixels(SkImageInfo::Make(w, h, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType));
        for (int y = 0; y < h; ++y) {
            auto *row = static_cast<quint8 *>(bm.getAddr(0, y));
            for (int x = 0; x < w; ++x) {
                const size_t i = (size_t(all.top() + y) * size_t(W) + size_t(all.left() + x)) * 3;
                const int a = qBound(0, 255 - qMax(int(Wh[i]) - int(K[i]), qMax(int(Wh[i + 1]) - int(K[i + 1]), int(Wh[i + 2]) - int(K[i + 2]))), 255);
                for (int k = 0; k < 3; ++k)
                    row[x * 4 + k] = a > 0 ? quint8(qMin(255, int(K[i + size_t(k)]) * 255 / a)) : 0;
                row[x * 4 + 3] = quint8(a);
            }
        }
        bm.setImmutable();
        c.drawImage(bm.asImage(), SkScalar(all.left()), SkScalar(all.top()), sampling, nullptr);
    }

    // cov1x: m = coverage · alpha · group · fade · crop wipe (· the clipTo actor's wiped box);
    // colour = c·(1 − m) + ink·m in actor order; drawn as one unpremultiplied image.
    void paintCov(SkCanvas &c, const SkSamplingOptions &sampling) const
    {
        const Scene &sc = r->scene;
        struct Layer
        {
            const CovMap *map;
            const CovMap *clip;
            double op, edge, clipEdge;
            bool wipe, clipWipe;
            int dy;
            float rgb[3];
        };
        std::vector<Layer> layers;
        SkIRect all = SkIRect::MakeEmpty();
        const auto edgeOf = [](const Actor &a, const Channels &ch) {
            return a.wipeRange[0] + (a.wipeRange[1] - a.wipeRange[0]) * ch.wipe;
        };
        for (const Actor &a : sc.actors) {
            const auto it = r->covs.constFind(a.id);
            if (it == r->covs.constEnd() || it->rect.isEmpty())
                continue;
            const Channels ch = scene::drawChannels(sc, a, t, nullptr);
            const double op = a.covAlpha * ch.opacity;
            if (op <= 0.0)
                continue;
            Layer l{&*it, nullptr, op, 0.0, 0.0, a.hasWipeRange, false, int(roundHalfEven(ch.dy)),
                    {float(a.color.r), float(a.color.g), float(a.color.b)}};
            if (a.type != QLatin1String("text"))
                l.rgb[0] = float(a.fill.r), l.rgb[1] = float(a.fill.g), l.rgb[2] = float(a.fill.b);
            if (a.type == QLatin1String("rect")) // a rect keeps its colour in both fields
                l.rgb[0] = float(a.color.r), l.rgb[1] = float(a.color.g), l.rgb[2] = float(a.color.b);
            if (l.wipe)
                l.edge = edgeOf(a, ch);
            if (!a.clipActor.isEmpty()) {
                const Actor *ca = sc.actor(a.clipActor);
                const auto ct = r->covs.constFind(a.clipActor);
                if (ca && ct != r->covs.constEnd()) {
                    l.clip = &*ct;
                    l.clipWipe = ca->hasWipeRange;
                    if (l.clipWipe)
                        l.clipEdge = edgeOf(*ca, scene::drawChannels(sc, *ca, t, nullptr));
                }
            }
            all.join(it->rect.makeOffset(0, l.dy));
            layers.push_back(l);
        }
        if (!all.intersect(SkIRect::MakeWH(sc.width, sc.height)) || layers.empty())
            return;
        const int w = all.width(), h = all.height();
        std::vector<float> accA(size_t(w) * size_t(h), 0.0f), accC(size_t(w) * size_t(h) * 3, 0.0f);
        for (const Layer &l : layers) {
            const SkIRect lr = l.map->rect.makeOffset(0, l.dy);
            for (int y = qMax(lr.top(), all.top()); y < qMin(lr.bottom(), all.bottom()); ++y)
                for (int x = qMax(lr.left(), all.left()); x < qMin(lr.right(), all.right()); ++x) {
                    float m = float(l.map->at(x, y - l.dy)) / 255.0f * float(l.op);
                    if (l.wipe)
                        m *= float(qBound(0.0, l.edge - x, 1.0));
                    if (l.clip) {
                        if (!l.clip->at(x, y))
                            continue;
                        if (l.clipWipe)
                            m *= float(qBound(0.0, l.clipEdge - x, 1.0));
                    }
                    if (m <= 0.0f)
                        continue;
                    const size_t i = size_t(y - all.top()) * size_t(w) + size_t(x - all.left());
                    for (int k = 0; k < 3; ++k)
                        accC[i * 3 + k] = accC[i * 3 + k] * (1.0f - m) + l.rgb[k] * m;
                    accA[i] = accA[i] * (1.0f - m) + m;
                }
        }
        SkBitmap bm;
        bm.allocPixels(SkImageInfo::Make(w, h, kRGBA_8888_SkColorType, kUnpremul_SkAlphaType));
        for (int y = 0; y < h; ++y) {
            auto *row = static_cast<quint8 *>(bm.getAddr(0, y));
            for (int x = 0; x < w; ++x) {
                const size_t i = size_t(y) * size_t(w) + size_t(x);
                const float a = accA[i];
                for (int k = 0; k < 3; ++k)
                    row[x * 4 + k] = a > 0.0f ? quint8(qBound(0.0f, accC[i * 3 + k] / qMax(a, 1e-6f), 255.0f)) : 0;
                row[x * 4 + 3] = quint8(qBound(0.0f, a * 255.0f, 255.0f));
            }
        }
        bm.setImmutable();
        c.drawImage(bm.asImage(), SkScalar(all.left()), SkScalar(all.top()), sampling, nullptr);
    }

    // ---- pil1x (Part5 Stage05-08): every part on its own layer, in order; scene exitWipe ----
    static double channelValue(const Channels &ch, const QString &name)
    {
        if (name == QLatin1String("opacity"))
            return ch.opacity;
        if (name == QLatin1String("wipe"))
            return ch.wipe;
        if (name == QLatin1String("progress"))
            return ch.progress;
        if (name == QLatin1String("scale"))
            return ch.scale;
        if (name == QLatin1String("vscale"))
            return ch.vscale;
        if (name == QLatin1String("dx"))
            return ch.dx;
        return ch.dy;
    }

    bool pilVisible(const Actor &a, double t) const
    {
        const Scene &sc = r->scene;
        for (const Actor *node = &a; node; node = node->parent.isEmpty() ? nullptr : sc.actor(node->parent)) {
            for (const Actor::Condition &cond : node->visibleWhen) {
                const Actor *other = cond.actor.isEmpty() ? node : sc.actor(cond.actor);
                if (!other)
                    continue;
                if (!(channelValue(scene::drawChannels(sc, *other, t, nullptr), cond.channel) > cond.gt))
                    return false;
            }
        }
        return true;
    }

    void paintPil(SkCanvas &c) const
    {
        const Scene &sc = r->scene;
        if (sc.exitSlide.present && t >= sc.exitSlide.start) {
            // Stage06 rigid exit: the title as it stood at `hold`, cropped, slides down whole.
            const TimedBlock &s = sc.exitSlide;
            if (t >= s.start + s.dur)
                return;
            const double p = s.dur <= 0.0 ? 1.0 : s.ease((t - s.start) / s.dur);
            const double dy = roundHalfEven(sc.exitSlideDistance * p);
            const double x = sc.exitSlideRect[0], y = sc.exitSlideRect[1], w = sc.exitSlideRect[2], h = sc.exitSlideRect[3];
            const double vis = qBound(0.0, double(sc.height) - (y + dy), h);
            if (vis <= 0.0)
                return;
            c.save();
            c.translate(0, SkScalar(dy));
            c.clipRect(SkRect::MakeXYWH(SkScalar(x), SkScalar(y), SkScalar(w), SkScalar(vis)));
            paintPilAt(c, sc.exitSlideHold);
            c.restore();
            return;
        }
        paintPilAt(c, t);
    }

    void paintPilAt(SkCanvas &c, double at) const
    {
        const Scene &sc = r->scene;
        const double t = at; // the frame's own time, or the exitSlide's frozen hold
        // layer "base" (Stage07 matte) first, outside the exit wipe; then everything else.
        drawPilActors(c, t, true);
        SkRect keep = SkRect::MakeWH(SkScalar(sc.width), SkScalar(sc.height));
        if (sc.exitWipe.present) {
            const TimedBlock &w = sc.exitWipe;
            const double p = w.dur <= 0.0 ? (t >= w.start ? 1.0 : 0.0) : w.ease((t - w.start) / w.dur);
            if (p >= 1.0)
                return;
            if (p > 0.0) {
                const double W = sc.width, H = sc.height;
                if (sc.exitWipeMode == QLatin1String("right"))
                    keep = SkRect::MakeLTRB(0, 0, SkScalar(roundHalfEven(W * (1.0 - p)) + 1), SkScalar(H));
                else if (sc.exitWipeMode == QLatin1String("left"))
                    keep = SkRect::MakeLTRB(SkScalar(roundHalfEven(W * p)), 0, SkScalar(W), SkScalar(H));
                else if (sc.exitWipeMode == QLatin1String("top"))
                    keep = SkRect::MakeLTRB(0, SkScalar(roundHalfEven(H * p)), SkScalar(W), SkScalar(H));
                else
                    keep = SkRect::MakeLTRB(0, 0, SkScalar(qMax(0.0, roundHalfEven(sc.exitWipeRight - (sc.exitWipeRight - sc.exitWipeLeft) * p)) + 1), SkScalar(H));
            }
        }
        c.save();
        c.clipRect(keep);
        drawPilActors(c, t, false);
        c.restore();
    }

    static bool inBase(const Scene &sc, const Actor &a)
    {
        for (const Actor *node = &a; node; node = node->parent.isEmpty() ? nullptr : sc.actor(node->parent))
            if (node->layerBase)
                return true;
        return false;
    }

    mutable SkBlendMode paneBlend_ = SkBlendMode::kSrcOver; // kSrc while drawing a pane group's shapes

    void drawPilActors(SkCanvas &c, double t, bool base) const
    {
        const Scene &sc = r->scene;
        for (const Actor &a : sc.actors) {
            if (inBase(sc, a) != base)
                continue;
            const Actor *parent = a.parent.isEmpty() ? nullptr : sc.actor(a.parent);
            if (parent && parent->pane)
                continue; // drawn with its pane
            const bool group = a.type == QLatin1String("group");
            if ((group && !a.pane) || !pilVisible(a, t))
                continue;
            if (group) {
                // One ImageDraw on the pane: each shape replaces the pixels under it.
                c.saveLayer(nullptr, nullptr);
                paneBlend_ = SkBlendMode::kSrc;
                for (const Actor &k : sc.actors)
                    if (k.parent == a.id && pilVisible(k, t))
                        drawPilShape(c, k, scene::drawChannels(sc, k, t, nullptr));
                paneBlend_ = SkBlendMode::kSrcOver;
                c.restore();
                continue;
            }
            const Channels ch = scene::drawChannels(sc, a, t, nullptr);
            if (a.type == QLatin1String("text"))
                drawPilText(c, a, ch, t);
            else
                drawPilShape(c, a, ch);
        }
    }

    void drawPilText(SkCanvas &c, const Actor &a, const Channels &ch, double t) const
    {
        const Scene &sc = r->scene;
        if (a.spriteChapter) {
            const TextArt art = r->texts.value(a.id);
            const double w = r->trackedSprites.value(a.id).width();
            if (!art.image || ch.opacity <= 0.0 || ch.wipe <= 0.0 || ch.opacity < sc.minOpacity
                || (sc.skipAtThreshold && ch.opacity <= sc.minOpacity))
                return;
            const double cw = qBound(0.0, roundHalfEven(w * ch.wipe), w);
            if (cw < 1.0)
                return;
            const double x = roundHalfEven(ch.dx), y = roundHalfEven(ch.dy);
            const double left = a.baseline.x() - 4 + x;
            c.save();
            c.clipRect(SkRect::MakeLTRB(SkScalar(left), -1e6f, SkScalar(left + cw), 1e6f));
            SkPaint paint;
            paint.setColor(skColor(a.color, qMin(1.0, ch.opacity)));
            c.drawImage(art.image, SkScalar(art.origin.x() + x), SkScalar(art.origin.y() + y), SkSamplingOptions(), &paint);
            c.restore();
            return;
        }
        if (a.tracked) {
            // Stage08: centred sprite, left-to-right crop int(w·ent), opacity 1 − exit.
            const TextArt art = r->texts.value(a.id);
            const QSizeF sp = r->trackedSprites.value(a.id);
            if (!art.image || ch.wipe <= 0.0 || ch.opacity <= 0.0)
                return;
            const double x = std::trunc(a.centerAt.x() - sp.width() / 2.0);
            const double y = std::trunc(roundHalfEven(a.centerAt.y() - sp.height() / 2.0 + ch.dy));
            const double vis = std::trunc(sp.width() * ch.wipe);
            if (vis <= 0.0)
                return;
            c.save();
            c.clipRect(SkRect::MakeXYWH(SkScalar(x), SkScalar(y), SkScalar(vis), SkScalar(sp.height())));
            SkPaint paint;
            paint.setColor(skColor(a.color, qMin(1.0, ch.opacity)));
            c.drawImage(art.image, SkScalar(x + art.origin.x()), SkScalar(y + art.origin.y()), SkSamplingOptions(), &paint);
            c.restore();
            return;
        }
        QString key = a.id;
        if (a.hasCounter) {
            const TimedBlock &k = a.counter;
            const double p = k.dur <= 0.0 ? (t >= k.start ? 1.0 : 0.0) : k.ease((t - k.start) / k.dur);
            key += QLatin1Char('#') + QString::number(qBound(0, int(roundHalfEven(a.counterTo * p)), a.counterTo));
        }
        const TextArt art = r->texts.value(key);
        const double op = qBound(0.0, ch.opacity, 1.0);
        if (!art.image || op < sc.minOpacity || (sc.skipAtThreshold && op <= sc.minOpacity))
            return;
        if (!a.reveal.isEmpty() && sc.minReveal > 0.0
            && (sc.skipAtThreshold ? ch.wipe <= sc.minReveal : qBound(0.0, ch.wipe, 1.0) < sc.minReveal))
            return;
        if (!a.reveal.isEmpty() && sc.revealCrop) {
            // Stage07 put(): the sprite cropped to max(1, int(w·v)) px from its left edge.
            const double v = qBound(0.0, ch.wipe, 1.0);
            // the sprite's top-left at round(box − pad + offset); the ink sits at a whole-pixel offset in it
            const double pad = std::trunc(a.spritePad);
            const double L = roundHalfEven(art.ink.left() - pad + ch.dx), T = roundHalfEven(art.ink.top() - pad + ch.dy);
            const double w = art.ink.width() + 2 * pad;
            c.save();
            if (v < sc.fullReveal)
                c.clipRect(SkRect::MakeLTRB(SkScalar(L), -1e6f, SkScalar(L + qMax(1.0, std::trunc(w * v))), 1e6f));
            SkPaint paint;
            paint.setColor(skColor(a.color, op));
            c.drawImage(art.image, SkScalar(L + pad + std::round(art.origin.x() - art.ink.left())), SkScalar(T + pad + std::round(art.origin.y() - art.ink.top())),
                        SkSamplingOptions(), &paint);
            c.restore();
            return;
        }
        // the sprite's top-left: round(box − pad + offset), or int(box − pad + int(offset)) (offsetSnap trunc)
        const double pad = std::trunc(a.spritePad);
        const double sx = a.snapTrunc ? std::trunc(art.ink.left() - pad + std::trunc(ch.dx)) : roundHalfEven(art.ink.left() - pad + ch.dx);
        const double sy = a.snapTrunc ? std::trunc(art.ink.top() - pad + std::trunc(ch.dy)) : roundHalfEven(art.ink.top() - pad + ch.dy);
        const double ix = sx + pad + std::round(art.origin.x() - art.ink.left()), iy = sy + pad + std::round(art.origin.y() - art.ink.top());
        c.save();
        if (a.hasClipRect) // Stage09 C: the sprite cropped to a canvas rect (right/bottom exclusive)
            c.clipRect(SkRect::MakeLTRB(SkScalar(a.clipRect[0]), SkScalar(a.clipRect[1]), SkScalar(a.clipRect[2]), SkScalar(a.clipRect[3])));
        if (!a.reveal.isEmpty()) {
            // The scripts revealed the whole sprite (box plus its padding) from one side.
            const double v = qBound(0.0, ch.wipe, 1.0);
            if (v == 0.0) {
                c.restore();
                return;
            }
            const double L = sx, T = sy;
            const double w = art.ink.width() + 2 * pad, h = art.ink.height() + 2 * pad;
            if (a.reveal == QLatin1String("x"))
                c.clipRect(SkRect::MakeLTRB(SkScalar(L), SkScalar(T), SkScalar(L + qMax(0.0, roundHalfEven(w * v))), SkScalar(T + h + 1)));
            else
                c.clipRect(SkRect::MakeLTRB(SkScalar(L), SkScalar(T + h - qMax(0.0, roundHalfEven(h * v))), SkScalar(L + w + 1), SkScalar(T + h + 1)));
        }
        SkPaint paint;
        paint.setColor(skColor(a.color, op));
        c.drawImage(art.image, SkScalar(ix), SkScalar(iy), SkSamplingOptions(), &paint);
        c.restore();
    }

    void drawPilShape(SkCanvas &c, const Actor &actor, const Channels &channels) const
    {
        // "draw": "direct" (Stage07) wrote straight on the RGB frame: opaque in the result.
        Actor a = actor;
        Channels ch = channels;
        if (a.drawDirect) {
            for (Rgba *col : {&a.color, &a.fill, &a.strokeColor, &a.ringColor, &a.dotColor, &a.stemColor})
                col->a = 255;
            ch.opacity = 1.0;
        }
        const QString &tp = a.type;
        if (tp == QLatin1String("rect") || tp == QLatin1String("roundRect")) {
            double x0 = a.box[0], y0 = a.box[1], x1 = a.box[2], y1 = a.box[3];
            const double w = x1 - x0, h = y1 - y0;
            if (a.wipeDown && a.wipeSnapRound) // Stage09 B guide bar: y0 + round(h·p)
                y1 = y0 + roundHalfEven(h * ch.wipe);
            else if (a.wipeSnapInt1)
                x1 = x0 + qMax(1.0, std::trunc(w * ch.wipe));
            else if (a.wipeSnapRound)
                x1 = x0 + roundHalfEven(w * ch.wipe);
            else if (ch.wipe != 1.0)
                x1 = x0 + w * ch.wipe;
            if (r->scene.skipEmptyRects && (x1 <= x0 || y1 <= y0))
                return;
            if (ch.vscale != 1.0) {
                const double trim = h * (1.0 - ch.vscale) / 2.0;
                y0 += trim;
                y1 -= trim;
            }
            SkPaint paint;
            paint.setAntiAlias(false);
            paint.setBlendMode(paneBlend_);
            const SkRect rr = SkRect::MakeLTRB(SkScalar(x0), SkScalar(y0), SkScalar(x1 + 1), SkScalar(y1 + 1));
            if (!a.hasFill && a.hasStroke && tp == QLatin1String("rect")) { // outline only
                paint.setStyle(SkPaint::kStroke_Style);
                paint.setStrokeWidth(SkScalar(qMax(1.0, a.stroke)));
                paint.setColor(skColor(a.strokeColor, ch.opacity));
                c.drawRect(rr.makeInset(SkScalar(a.stroke / 2.0), SkScalar(a.stroke / 2.0)), paint);
                return;
            }
            paint.setColor(skColor(tp == QLatin1String("roundRect") ? a.fill : a.color, ch.opacity));
            if (a.radius > 0) {
                const SkRRect outer = SkRRect::MakeRectXY(rr, SkScalar(a.radius), SkScalar(a.radius));
                if (a.hasStroke && a.stroke > 0 && tp == QLatin1String("roundRect")) {
                    // Dark Chapter A v2: PIL's outline replaced the fill on its own pane, so the
                    // fill stops inside the hairline and the hairline is a ring of its own.
                    SkRRect inner;
                    outer.inset(SkScalar(a.stroke), SkScalar(a.stroke), &inner);
                    c.drawRRect(inner, paint);
                    paint.setColor(skColor(a.strokeColor, ch.opacity));
                    c.drawDRRect(outer, inner, paint);
                } else {
                    c.drawRRect(outer, paint);
                }
            } else {
                c.drawRect(rr, paint);
            }
        } else if (tp == QLatin1String("line")) {
            double ax = a.from.x(), ay = a.from.y(), bx = a.to.x(), by = a.to.y();
            const double p = ch.progress, v = ch.vscale;
            if (a.progressSnapRound) {
                const double base = a.hasProgressBase ? a.progressBase : ax;
                bx = base + roundHalfEven((bx - base) * p);
            } else if (a.collapseEnds) {
                const double L = by - ay;
                ay += L * (1.0 - v) / 2.0;
                by -= L * (1.0 - v) / 2.0;
            } else if (p != 1.0 || v != 1.0) {
                const double L = by - ay, top = ay;
                ay = top + (L * p) * (1.0 - v) / 2.0;
                by = top + (L * p) * (1.0 + v) / 2.0;
            }
            pilLine(c, ax, ay, bx, by, a.width, skColor(a.color, ch.opacity), paneBlend_);
        } else if (tp == QLatin1String("route")) {
            const double p = qBound(0.0, ch.progress, 1.0);
            const int n = int(a.points.size()) - 1;
            double start = 0.0;
            for (int i = 0; i < n; ++i) {
                const QPointF q0 = a.points.at(i), q1 = a.points.at(i + 1);
                const double wgt = i < a.segmentWeights.size() ? a.segmentWeights.at(i) : 1.0 / n;
                if (i == n - 1 || p <= start + wgt) {
                    const double q = (p - start) / wgt;
                    pilLine(c, q0.x(), q0.y(), q0.x() + (q1.x() - q0.x()) * q, q0.y() + (q1.y() - q0.y()) * q, a.width,
                            skColor(a.color, ch.opacity), paneBlend_);
                    break;
                }
                pilLine(c, q0.x(), q0.y(), q1.x(), q1.y(), a.width, skColor(a.color, ch.opacity), paneBlend_);
                start += wgt;
            }
        } else if (tp == QLatin1String("pin")) { // Stage06 Location: ring, dot and stem, one scaled motif
            const double rad = roundHalfEven(a.circleRadius * ch.scale);
            const double cx = a.center.x(), cy = a.center.y(), dr = a.pinDot;
            pilEllipse(c, cx - rad, cy - rad, cx + rad, cy + rad, false, int(a.stroke), skColor(a.ringColor, ch.opacity), paneBlend_);
            pilEllipse(c, cx - dr, cy - dr, cx + dr, cy + dr, true, 1, skColor(a.dotColor, ch.opacity), paneBlend_);
            pilLine(c, cx, cy + rad, cx, cy + rad + roundHalfEven(a.pinStem * ch.scale), a.stroke, skColor(a.stemColor, ch.opacity), paneBlend_);
        } else if (tp == QLatin1String("ellipse") || tp == QLatin1String("ring")) {
            double x0 = a.box[0], y0 = a.box[1], x1 = a.box[2], y1 = a.box[3];
            if (a.hasCenter) {
                const double rad = roundHalfEven(a.circleRadius * ch.scale);
                x0 = a.center.x() - rad, y0 = a.center.y() - rad, x1 = a.center.x() + rad, y1 = a.center.y() + rad;
            }
            if (tp == QLatin1String("ring"))
                pilEllipse(c, x0, y0, x1, y1, false, int(a.stroke), skColor(a.color, ch.opacity), paneBlend_);
            else
                pilEllipse(c, x0, y0, x1, y1, true, 1, skColor(a.fill, ch.opacity), paneBlend_);
        }
    }

    void drawSpriteText(SkCanvas &c, const Actor &a, const Channels &ch, const SkSamplingOptions &sampling,
                        double ox, double oy) const
    {
        const TextArt art = r->texts.value(a.id);
        if (!art.image || ch.opacity <= 0.0 || ch.wipe <= 0.0)
            return;
        const double x = roundHalfEven(art.origin.x() + ch.dx) + ox;
        const double y = roundHalfEven(art.origin.y() + ch.dy) + oy;
        c.save();
        const int limit = int(roundHalfEven(art.image->width() * qMin(1.0, ch.wipe)));
        c.clipRect(SkRect::MakeXYWH(SkScalar(x), SkScalar(y), SkScalar(limit), SkScalar(art.image->height())));
        clipToActor(c, a, true);
        SkPaint paint;
        paint.setAlphaf(float(qMin(1.0, ch.opacity)));
        c.drawImage(art.image, SkScalar(x), SkScalar(y), sampling, &paint);
        c.restore();
    }

    void drawMaskText(SkCanvas &c, const Actor &a, const Channels &ch) const
    {
        const TextArt art = r->texts.value(a.id);
        if (!art.image || ch.opacity <= 0.0)
            return;
        c.save();
        if (!clipToActor(c, a, false) || !clipToRect(c, a)) {
            c.restore();
            return;
        }
        sk_sp<SkImage> img = art.image;
        if (ch.opacity < 1.0) {
            // Image.point(lambda p: round(p * alpha)): Python's round, half to even.
            quint8 lut[256];
            for (int i = 0; i < 256; ++i)
                lut[i] = quint8(roundHalfEven(i * ch.opacity));
            SkBitmap bm;
            bm.allocPixels(art.mask.info());
            for (int y = 0; y < bm.height(); ++y) {
                const auto *src = static_cast<const quint8 *>(art.mask.getAddr(0, y));
                auto *dst = static_cast<quint8 *>(bm.getAddr(0, y));
                for (int x = 0; x < bm.width(); ++x)
                    dst[x] = lut[src[x]];
            }
            img = bm.asImage();
        }
        SkPaint paint;
        paint.setColor(skColor(a.color));
        const bool whole = ch.dx == std::floor(ch.dx) && ch.dy == std::floor(ch.dy);
        c.drawImage(img, SkScalar(art.origin.x() + ch.dx), SkScalar(art.origin.y() + ch.dy),
                    whole ? SkSamplingOptions() : SkSamplingOptions(SkCubicResampler::CatmullRom()), &paint);
        c.restore();
    }

    // clipRect: a fixed window whose top rises as the actor enters (Stage03b A/C). The phase is the
    // entrance's alone, so the window stays open through the exit, as in the scripts.
    bool clipToRect(SkCanvas &c, const Actor &a) const
    {
        if (!a.hasClipRect)
            return true;
        double p = 1.0;
        if (a.in.present)
            p = a.in.dur <= 0.0 ? (t >= a.in.start ? 1.0 : 0.0) : a.in.ease((t - a.in.start) / a.in.dur);
        const double rise = (1.0 - p) * a.clipRise;
        const double cy0 = a.clipRect[1] + (a.clipRiseRound ? roundHalfEven(rise) : std::trunc(rise));
        if (cy0 > a.clipRect[3] || a.clipRect[2] < a.clipRect[0]) {
            c.clipRect(SkRect::MakeEmpty());
            return false;
        }
        c.clipRect(SkRect::MakeLTRB(SkScalar(std::trunc(a.clipRect[0])), SkScalar(std::trunc(cy0)),
                                    SkScalar(std::trunc(a.clipRect[2]) + 1), SkScalar(std::trunc(a.clipRect[3]) + 1)));
        return true;
    }

    // clipTo: the text shows only inside the target's current box, shrunk by the inset. PIL's
    // rectangle truncates its corners and includes both. False when the clip is empty.
    bool clipToActor(SkCanvas &c, const Actor &a, bool) const
    {
        if (a.clipActor.isEmpty())
            return true;
        const Actor *t = r->scene.actor(a.clipActor);
        if (!t)
            return true;
        const QRectF b = scene::currentBox(*t, scene::drawChannels(r->scene, *t, this->t, nullptr));
        const double cx0 = b.left() + a.clipInset[0], cy0 = b.top() + a.clipInset[1];
        const double cx1 = b.right() - a.clipInset[2], cy1 = b.bottom() - a.clipInset[3];
        if (cx1 < cx0 || cy1 < cy0) {
            c.clipRect(SkRect::MakeEmpty());
            return false;
        }
        c.clipRect(SkRect::MakeLTRB(SkScalar(std::trunc(cx0)), SkScalar(std::trunc(cy0)),
                                    SkScalar(std::trunc(cx1) + 1), SkScalar(std::trunc(cy1) + 1)));
        return true;
    }

    // sprite2x rect under a v2 H that is not the identity. render.py lays the actor out flat and warps that
    // raster with cv2.warpPerspective (bilinear, transparent border), so its edges are a bilinear ramp. A
    // plain drawRect under concat(H) has hard, aliased edges instead (SSIM 0.94-0.97 on the 8 px bar of
    // the motion goldens in CI). The same solid sprite with a 1 px transparent border, drawn as an image
    // with the H's linear sampling, gives the reference's ramp (SSIM 1.0 against all 28 motion golden frames
    // in a Skia m148 replay of these calls).
    void drawWarpedSpriteRect(SkCanvas &c, const Actor &a, const Channels &ch, const SkSamplingOptions &sampling) const
    {
        if (ch.opacity <= 0.0 || ch.wipe <= 0.0)
            return;
        const double h = std::trunc(a.box[3] - a.box[1] + 1);
        const double x = roundHalfEven(a.box[0] + ch.dx), y = roundHalfEven(a.box[1] + ch.dy);
        const int limit = int(roundHalfEven(std::trunc(a.boxWidth() + 1) * qMin(1.0, ch.wipe)));
        if (limit <= 0 || h <= 0.0)
            return;
        SkBitmap bm;
        if (!bm.tryAllocPixels(SkImageInfo::MakeN32Premul(limit + 2, int(h) + 2)))
            return;
        bm.eraseColor(SK_ColorTRANSPARENT);
        bm.erase(skColor(a.fill, qMin(1.0, ch.opacity)), SkIRect::MakeXYWH(1, 1, limit, int(h)));
        bm.setImmutable();
        c.drawImage(bm.asImage(), SkScalar(x - 1), SkScalar(y - 1), sampling, nullptr);
    }

    // sprite2x rect: a solid 1x sprite x0..x1 inclusive, whole-pixel offset and wipe.
    void drawSpriteRect(SkCanvas &c, const Actor &a, const Channels &ch, double ox, double oy) const
    {
        if (ch.opacity <= 0.0 || ch.wipe <= 0.0)
            return;
        const double w = std::trunc(a.boxWidth() + 1), h = std::trunc(a.box[3] - a.box[1] + 1);
        const double x = roundHalfEven(a.box[0] + ch.dx) + ox, y = roundHalfEven(a.box[1] + ch.dy) + oy;
        const double limit = roundHalfEven(w * qMin(1.0, ch.wipe));
        SkPaint paint;
        paint.setColor(skColor(a.fill, qMin(1.0, ch.opacity)));
        c.drawRect(SkRect::MakeXYWH(SkScalar(x), SkScalar(y), SkScalar(limit), SkScalar(h)), paint);
    }

    // mask1x rect: written straight into the canvas — the later shape replaces, alpha included.
    void drawReplaceRect(SkCanvas &c, const Actor &a, const Channels &ch) const
    {
        const QRectF b = scene::currentBox(a, ch);
        const SkRect r = SkRect::MakeLTRB(SkScalar(std::trunc(b.left()) + ch.dx), SkScalar(std::trunc(b.top()) + ch.dy),
                                          SkScalar(std::trunc(b.right()) + 1 + ch.dx), SkScalar(std::trunc(b.bottom()) + 1 + ch.dy));
        SkPaint paint;
        paint.setBlendMode(SkBlendMode::kSrc);
        paint.setColor(SkColorSetARGB(U8CPU(roundHalfEven(a.fill.a * qBound(0.0, ch.opacity, 1.0))), U8CPU(a.fill.r),
                                      U8CPU(a.fill.g), U8CPU(a.fill.b)));
        if (a.radius > 0) {
            paint.setAntiAlias(true);
            c.drawRRect(SkRRect::MakeRectXY(r, SkScalar(a.radius), SkScalar(a.radius)), paint);
        } else {
            c.drawRect(r, paint);
        }
    }

    // A line in a flattened group is render.py's ImageDraw.line at the group's ss: `width` * ss whole
    // pixels, rows Y - (W-1)/2 .. Y + W/2 (integer halves) and columns x0 * ss .. x1 * ss inclusive, in `color` with
    // its own `alpha`, replacing the plate under it. Horizontal and vertical lines only; false for
    // any other, which keeps the cv2 line.
    static bool drawGroupLine(SkCanvas &c, const Actor &k, double x, double y, int ss)
    {
        const bool horizontal = k.from.y() == k.to.y(), vertical = k.from.x() == k.to.x();
        if (!horizontal && !vertical)
            return false;
        ss = qMax(1, ss);
        const int W = qMax(1, int(k.width * ss));
        const auto across = [&](double v) { // v in group px -> [first, last + 1) in group px
            const int Y = int(std::llround(v * ss));
            return std::pair<double, double>{double(Y - (W - 1) / 2) / ss, double(Y + W / 2 + 1) / ss};
        };
        const auto along = [&](double a, double b) {
            const int A = int(std::llround(qMin(a, b) * ss)), B = int(std::llround(qMax(a, b) * ss));
            return std::pair<double, double>{double(A) / ss, double(B + 1) / ss};
        };
        const auto [a0, a1] = horizontal ? along(k.from.x(), k.to.x()) : across(k.from.x());
        const auto [b0, b1] = horizontal ? across(k.from.y()) : along(k.from.y(), k.to.y());
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setBlendMode(SkBlendMode::kSrc);
        paint.setColor(SkColorSetARGB(U8CPU(k.alpha), U8CPU(k.color.r), U8CPU(k.color.g), U8CPU(k.color.b)));
        c.drawRect(SkRect::MakeLTRB(SkScalar(x + a0), SkScalar(y + b0), SkScalar(x + a1), SkScalar(y + b1)), paint);
        return true;
    }

    // A flattened group is one sprite: its children at rest, then the group's own channels.
    void drawFlatGroup(SkCanvas &c, const Actor &g, const Channels &ch, const SkSamplingOptions &sampling) const
    {
        if (ch.opacity <= 0.0 || ch.wipe <= 0.0)
            return;
        const double x = roundHalfEven(g.groupAt.x() + ch.dx), y = roundHalfEven(g.groupAt.y() + ch.dy);
        c.save();
        c.clipRect(SkRect::MakeXYWH(SkScalar(x), SkScalar(y), SkScalar(roundHalfEven(g.groupW * qMin(1.0, ch.wipe))),
                                    SkScalar(g.groupH)));
        c.saveLayerAlphaf(nullptr, float(qMin(1.0, ch.opacity)));
        const Channels rest;
        for (const Actor &k : r->scene.actors) {
            if (k.parent != g.id)
                continue;
            if (k.type == QLatin1String("text"))
                drawSpriteText(c, k, rest, sampling, x, y);
            else if (k.type == QLatin1String("rect"))
                drawSpriteRect(c, k, rest, x, y);
            else if (k.hasBox)
                drawBoxShape(c, k, rest, true, x, y, g.ss, true);
            else if (k.type == QLatin1String("line") && !drawGroupLine(c, k, x, y, g.ss)) {
                c.save();
                c.translate(SkScalar(x), SkScalar(y));
                drawLine(c, k, rest, true);
                c.restore();
            }
        }
        c.restore();
        c.restore();
    }
};

struct CacheEntry
{
    std::shared_ptr<const SceneRenderer> renderer;
    QString error;
};

} // namespace

QStringList sceneFontDirs(const QStringList &extra)
{
    QStringList dirs = extra;
    const QString home = QDir::homePath();
#if defined(Q_OS_WIN)
    dirs << qEnvironmentVariable("WINDIR", QStringLiteral("C:/Windows")) + QStringLiteral("/Fonts")
         << qEnvironmentVariable("LOCALAPPDATA") + QStringLiteral("/Microsoft/Windows/Fonts");
#elif defined(Q_OS_MACOS)
    dirs << QStringLiteral("/System/Library/Fonts") << QStringLiteral("/Library/Fonts") << home + QStringLiteral("/Library/Fonts");
#else
    dirs << QStringLiteral("/usr/share/fonts") << QStringLiteral("/usr/local/share/fonts") << home + QStringLiteral("/.fonts")
         << home + QStringLiteral("/.local/share/fonts");
#endif
    if (QCoreApplication::instance()) {
        const QString app = QCoreApplication::applicationDirPath();
        dirs << app + QStringLiteral("/scene-fonts") << app + QStringLiteral("/../Resources/scene-fonts");
    }
#ifdef DAFIN_SCENE_FONTS_SOURCE_DIR
    dirs << QStringLiteral(DAFIN_SCENE_FONTS_SOURCE_DIR);
#endif
    return dirs;
}

SceneBuild sceneRenderer(const QJsonObject &doc, const QJsonObject &params, const QStringList &extraFontDirs)
{
    static QMutex mutex;
    static QHash<quint64, CacheEntry> cache;
    static QList<quint64> order;
    quint64 key = scene::sceneKey(doc, params);
    for (const QString &d : extraFontDirs)
        key = key * 1099511628211ULL ^ qHash(d);
    {
        QMutexLocker lock(&mutex);
        if (const auto it = cache.constFind(key); it != cache.constEnd())
            return {it->renderer, it->error};
    }
    QString error;
    std::shared_ptr<SceneRenderer> r;
    if (std::optional<Scene> sc = scene::loadScene(doc, params, &error)) {
        r = std::make_shared<SceneRenderer>();
        r->scene = std::move(*sc);
        r->key = key;
        r->build(sceneFontDirs(extraFontDirs), &error);
        if (!error.isEmpty())
            r.reset();
    }
    QMutexLocker lock(&mutex);
    cache.insert(key, {r, error});
    order.append(key);
    while (order.size() > 48)
        cache.remove(order.takeFirst());
    return {r, error};
}

const scene::Scene &sceneOf(const SceneRenderer &renderer)
{
    return renderer.scene;
}

std::shared_ptr<const VectorPainter> makeScenePainter(std::shared_ptr<const SceneRenderer> renderer, double designT,
                                                      QSize size)
{
    if (!renderer)
        return {};
    if (renderer->scene.motion) {
        // A v2 scene asked by design time alone (library cards, hover previews): the clip is the
        // scene at its own length, so clip time = design time; no blur (a card needs none).
        SceneFrameTime ft;
        ft.clipT = designT;
        ft.clipDuration = renderer->scene.duration;
        ft.fps = renderer->scene.fps;
        ft.blur = scene::motion::BlurMode::Off;
        return makeScenePainter(std::move(renderer), ft, size);
    }
    if (size.isEmpty())
        size = QSize(renderer->scene.width, renderer->scene.height);
    auto p = std::make_shared<ScenePainterImpl>();
    p->t = designT;
    p->sz = size;
    // Same channels, same pixels: a frame of the hold shares its key with every other one.
    quint64 h = renderer->key ^ (quint64(size.width()) << 32) ^ quint64(size.height());
    const auto mix = [&h](double v) {
        quint64 bits;
        std::memcpy(&bits, &v, sizeof bits);
        h = (h ^ bits) * 1099511628211ULL;
    };
    for (const Actor &a : renderer->scene.actors) {
        const Channels ch = scene::drawChannels(renderer->scene, a, designT, nullptr);
        for (double v : {ch.opacity, ch.wipe, ch.progress, ch.scale, ch.dx, ch.dy, ch.vscale})
            mix(v);
    }
    // The pil1x exit wipe moves while every actor rests: it must change the key too.
    for (const TimedBlock *ew : {&renderer->scene.exitWipe, &renderer->scene.exitSlide})
        if (ew->present)
            mix(ew->dur <= 0.0 ? (designT >= ew->start ? 1.0 : 0.0) : ew->ease((designT - ew->start) / ew->dur));
    // fx1x and gold1x effects keep their own timing, outside the channels: every time is its own frame.
    if (renderer->scene.profile == Profile::Fx1x || renderer->scene.profile == Profile::Gold1x
        || renderer->scene.profile == Profile::Draft1x)
        mix(designT);
    // A counter's value moves while its channels may rest.
    for (const Actor &a : renderer->scene.actors)
        if (a.hasCounter)
            mix(a.counter.dur <= 0.0 ? (designT >= a.counter.start ? 1.0 : 0.0) : a.counter.ease((designT - a.counter.start) / a.counter.dur));
    p->key = h ? h : 1;
    p->r = std::move(renderer);
    return p;
}

namespace {

SceneFrameTime resolvedTime(const Scene &sc, SceneFrameTime t)
{
    if (t.clipDuration <= 0.0)
        t.clipDuration = sc.duration;
    if (t.fps <= 0.0)
        t.fps = sc.fps;
    return t;
}

} // namespace

std::shared_ptr<const VectorPainter> makeScenePainter(std::shared_ptr<const SceneRenderer> renderer,
                                                      const SceneFrameTime &time, QSize size)
{
    if (!renderer)
        return {};
    const Scene &sc = renderer->scene;
    const SceneFrameTime ft = resolvedTime(sc, time);
    if (!sc.motion) // v1: one design time, the painter as it always was
        return makeScenePainter(std::move(renderer), scene::designTime(sc, ft.clipDuration, ft.fps, ft.clipT), size);
    if (size.isEmpty())
        size = QSize(sc.width, sc.height);
    const scene::motion::FrameSamples fs = scene::motion::sampleTimes(sc, ft.clipT, ft.clipDuration, ft.fps, ft.blur);
    const QHash<QString, QRectF> boxes = sceneRestBoxes(*renderer);
    auto p = std::make_shared<ScenePainterImpl>();
    p->t = fs.center.tDesign;
    p->sz = size;
    p->halfResolution = ft.blur == scene::motion::BlurMode::Preview && fs.samples.size() > 1
                     && scene::motion::previewHalfResolution(*sc.motion);
    for (const scene::motion::SampleTime &st : fs.samples) {
        p->samples << scene::motion::plan(sc, st, fs.center, boxes);
        p->sampleT << st.tDesign;
    }
    p->centerT = fs.center.tDesign;
    for (auto it = sc.motion->nodes.cbegin(); it != sc.motion->nodes.cend(); ++it) {
        if (scene::motion::isCutRoot(*sc.motion, it.key()))
            p->special.insert(it.key());
        if (scene::motion::isHiddenMatteSource(*sc.motion, it.key()))
            p->hiddenSources.insert(it.key());
    }
    p->cut = !p->special.isEmpty();
    if (p->cut)
        p->halfResolution = false; // see paintMotionCut
    // The key covers everything that changes pixels (channels, H, opacity, visibility of every
    // actor in every sample): a camera at rest over a resting title keeps one key, so the static
    // frames of a v2 title are drawn once and served from the cache like v1's.
    quint64 h = renderer->key ^ (quint64(size.width()) << 32) ^ quint64(size.height()) ^ 0x5ce2e2ull;
    const auto mix = [&h](double v) {
        quint64 bits;
        std::memcpy(&bits, &v, sizeof bits);
        h = (h ^ bits) * 1099511628211ULL;
    };
    mix(double(fs.samples.size()));
    mix(p->halfResolution ? 1.0 : 0.0);
    if (p->cut) { // masks and mattes are evaluated at the sample times: they belong in the key
        mix(2.0);
        mix(p->centerT);
        for (double v : std::as_const(p->sampleT))
            mix(v);
    }
    for (const auto &plan : std::as_const(p->samples))
        for (const scene::motion::ActorPlan &a : plan) {
            const Channels &ch = a.channels;
            for (double v : {ch.opacity, ch.wipe, ch.progress, ch.scale, ch.dx, ch.dy, ch.vscale, a.proj.opacity,
                             a.proj.visible ? 1.0 : 0.0, a.skip ? 1.0 : 0.0})
                mix(v);
            for (double v : a.proj.H)
                mix(v);
        }
    for (const Actor &a : sc.actors) // a counter's value moves while its channels may rest
        if (a.hasCounter)
            mix(fs.center.tDesign);
    p->key = h ? h : 1;
    p->r = std::move(renderer);
    return p;
}

QImage renderSceneFrame(const std::shared_ptr<const SceneRenderer> &renderer, const SceneFrameTime &time, QSize size)
{
    const std::shared_ptr<const VectorPainter> p = makeScenePainter(renderer, time, size);
    if (!p)
        return {};
    QImage image(p->size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    sk_sp<SkSurface> surface = SkSurfaces::WrapPixels(
        SkImageInfo::Make(image.width(), image.height(), kBGRA_8888_SkColorType, kPremul_SkAlphaType),
        image.bits(), size_t(image.bytesPerLine()));
    if (!surface)
        return {};
    p->paint(*surface->getCanvas());
    return image;
}

QJsonArray sceneFrameMatrices(const SceneRenderer &renderer, const SceneFrameTime &time)
{
    const Scene &sc = renderer.scene;
    if (!sc.motion)
        return {};
    const SceneFrameTime ft = resolvedTime(sc, time);
    return scene::motion::frameMatrices(sc, ft.clipT, ft.clipDuration, ft.fps, sceneRestBoxes(renderer), ft.blur);
}

QImage renderSceneFrame(const std::shared_ptr<const SceneRenderer> &renderer, double designT, QSize size)
{
    const std::shared_ptr<const VectorPainter> p = makeScenePainter(renderer, designT, size);
    if (!p)
        return {};
    // Qt's ARGB32 words are Skia's kBGRA_8888 on little-endian hosts (as SkiaRuntime::rasterize).
    QImage image(p->size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    sk_sp<SkSurface> surface = SkSurfaces::WrapPixels(
        SkImageInfo::Make(image.width(), image.height(), kBGRA_8888_SkColorType, kPremul_SkAlphaType),
        image.bits(), size_t(image.bytesPerLine()));
    if (!surface)
        return {};
    p->paint(*surface->getCanvas());
    return image;
}

QImage sceneBaseMatte(QSize size, Rgba dark)
{
    QImage out(size, QImage::Format_RGB32);
    const int w = size.width(), h = size.height();
    for (int y = 0; y < h; ++y) {
        const float fy = h > 1 ? float(y) / float(h - 1) : 0.f;
        auto *row = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const float fx = w > 1 ? float(x) / float(w - 1) : 0.f;
            const auto ch = [&](int c) { return int(qBound(0.f, float(c) + 7.2f * fx + 3.2f * (1.f - fy), 255.f)); };
            row[x] = qRgb(ch(dark.r), ch(dark.g), ch(dark.b));
        }
    }
    return out;
}

QImage compositeOverMatte(const QImage &frame, const QImage &matte)
{
    QImage out = matte.convertToFormat(QImage::Format_RGB32);
    const QImage src = frame.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < qMin(out.height(), src.height()); ++y) {
        const auto *s = reinterpret_cast<const QRgb *>(src.constScanLine(y));
        auto *d = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < qMin(out.width(), src.width()); ++x) {
            const int A = qAlpha(s[x]);
            if (A == 0)
                continue;
            const float a = A / 255.f;
            // premultiplied in, so src·a is the stored channel itself
            const auto mixc = [&](int dst, int pre) { return int(qBound(0.f, dst * (1.f - a) + float(pre), 255.f)); };
            d[x] = qRgb(mixc(qRed(d[x]), qRed(s[x])), mixc(qGreen(d[x]), qGreen(s[x])), mixc(qBlue(d[x]), qBlue(s[x])));
        }
    }
    return out;
}

int pilPenPixel(double x)
{
    const double t = std::trunc(x);
    const qint64 f26 = std::llround((x - t) * 64.0); // half away from zero
    const qint64 v = f26 + 32;
    return int(t) + int(v >= 0 ? v / 64 : -((-v + 63) / 64)); // >> 6, flooring
}

QVector<int> spacedPenPixels(const QString &fontPath, double size, const QString &text, double letterSpacing,
                             double penX)
{
    const sk_sp<SkTypeface> tf = sceneFontMgr()->makeFromFile(QFile::encodeName(fontPath).constData());
    if (!tf)
        return {};
    std::vector<int> pens;
    spacedLayout(pixelFont(tf, size), text, letterSpacing, penX, &pens);
    return QVector<int>(pens.begin(), pens.end());
}

QHash<QString, QRectF> sceneRestBoxes(const SceneRenderer &renderer)
{
    QHash<QString, QRectF> boxes;
    const Channels rest;
    const Scene &sc = renderer.scene;
    for (const Actor &a : sc.actors) {
        // As render.py rest_boxes: a hidden actor has none (Smart Keycaps), a flattened group is one
        // box and its children are inside it. A plain group only moves its children by its "at"
        // (lines, routes and circles are in group coordinates).
        if (a.hidden || renderer.flatGroupOf(a))
            continue;
        QPointF off;
        for (const Actor *g = sc.actor(a.parent); g; g = sc.actor(g->parent))
            off += g->groupAt;
        if (renderer.goldBoxes.contains(a.id)) { // gold1x: where the effect has ink at rest
            const SkIRect c = renderer.goldBoxes.value(a.id);
            boxes.insert(a.id, QRectF(c.left(), c.top(), c.width(), c.height()));
            continue;
        }
        if (renderer.fx.contains(a.id)) { // fx1x: the effect's area
            const SkIRect c = renderer.fx.value(a.id).rect;
            boxes.insert(a.id, QRectF(c.left(), c.top(), c.width(), c.height()));
            continue;
        }
        if (renderer.covs.contains(a.id)) { // cov1x: the actor's coverage rect
            const SkIRect c = renderer.covs.value(a.id).rect;
            boxes.insert(a.id, QRectF(c.left(), c.top(), c.width(), c.height()));
            continue;
        }
        if (a.type == QLatin1String("group")) {
            if (a.flatten)
                boxes.insert(a.id, QRectF(a.groupAt + off, QSizeF(a.groupW, a.groupH)));
        } else if (a.type == QLatin1String("text")) {
            boxes.insert(a.id, renderer.texts.value(a.id).ink.translated(off));
        } else if (a.hasBox) {
            boxes.insert(a.id, scene::currentBox(a, rest).translated(off));
        } else if (a.type == QLatin1String("line") || a.type == QLatin1String("route")) {
            QList<QPointF> pts = a.type == QLatin1String("line") ? QList<QPointF>{a.from, a.to} : a.points;
            QRectF r(pts.first(), QSizeF(0, 0));
            for (const QPointF &p : pts)
                r = r.united(QRectF(p, QSizeF(0, 0)));
            boxes.insert(a.id, r.adjusted(-a.width, -a.width, a.width + 1, a.width + 1).translated(off));
        } else if (a.type == QLatin1String("path") && a.path) {
            boxes.insert(a.id, scene::shapes::restBox(*a.path).translated(off));
        } else if (a.type == QLatin1String("circle")) {
            const double r = a.radius + 2;
            boxes.insert(a.id, QRectF(a.center + off - QPointF(r, r), QSizeF(2 * r + 1, 2 * r + 1)));
        }
    }
    return boxes;
}

QImage scenePreviewMatte(const scene::Scene &scene, QSize size)
{
    if (scene.previewKind == QLatin1String("solid")) {
        QImage out(size, QImage::Format_RGB32);
        out.fill(qRgb(scene.previewColor.r, scene.previewColor.g, scene.previewColor.b));
        return out;
    }
    return sceneBaseMatte(size, scene.mixColor);
}

QHash<QString, SceneTextCaret> sceneTextCarets(const SceneRenderer &renderer)
{
    QHash<QString, SceneTextCaret> out;
    const QHash<QString, QRectF> boxes = sceneRestBoxes(renderer);
    for (const Actor &a : renderer.scene.actors) {
        if (a.type != QLatin1String("text") || a.hidden || a.text.isEmpty() || !boxes.contains(a.id))
            continue;
        SceneTextCaret c;
        c.box = boxes.value(a.id);
        // Dafin: a Golden Run text that wraps in its box. Its lines are laid as the effect lays them
        // and fitted onto the ink the effect drew at rest (the box less its 20 px outset).
        if (renderer.gold.contains(a.id) && scene::gold::wrapsText(a.effect)) {
            c.wrapWidth = scene::gold::wrapBoxWidth(a.effect);
            scene::gold::GoldActor ga;
            ga.font = a.font;
            ga.size = int(a.size);
            ga.text = a.text;
            ga.effect = a.effect;
            const SkiaGoldText gt(renderer.fontFaces);
            const scene::gold::WrapCarets w = scene::gold::wrapCarets(gt, ga, c.box.adjusted(20, 20, -20, -20));
            if (w.x.size() == a.text.size() + 1) {
                c.bounds = w.x;
                c.tops = w.top;
                c.heights = w.height;
                out.insert(a.id, c);
                continue;
            }
        }
        const sk_sp<SkTypeface> tf = renderer.fontFaces.value(a.font);
        if (!tf || a.size <= 0.0) {
            out.insert(a.id, c);
            continue;
        }
        // One glyph per code point at the drawn size, each advancing by its linear width on PIL's
        // 26.6 grid plus the letter spacing (or tracking), as the painter lays a line. Kerning and
        // ligatures move a caret by a fraction of a pixel at most, so they are left out.
        const SkFont font = pixelFont(tf, a.size);
        const QString &text = a.text;
        std::vector<SkGlyphID> glyphs;
        std::vector<int> starts; // UTF-16 index of each code point
        for (int i = 0; i < text.size(); ++i) {
            char32_t cp = text.at(i).unicode();
            starts.push_back(i);
            if (text.at(i).isHighSurrogate() && i + 1 < text.size() && text.at(i + 1).isLowSurrogate()) {
                cp = QChar::surrogateToUcs4(text.at(i), text.at(i + 1));
                ++i;
            }
            glyphs.push_back(tf->unicharToGlyph(SkUnichar(cp)));
        }
        const size_t n = glyphs.size();
        std::vector<SkScalar> widths(n);
        std::vector<SkRect> inks(n);
        font.getWidths({glyphs.data(), n}, {widths.data(), n});
        font.getBounds({glyphs.data(), n}, {inks.data(), n}, nullptr);
        const double spacing = a.letterSpacing + (a.tracked ? a.tracking : 0.0);
        std::vector<double> pens(n + 1, 0.0);
        for (size_t g = 0; g < n; ++g)
            pens[g + 1] = pens[g] + double(std::llround(double(widths[g]) * 64.0)) / 64.0 + spacing;
        // Put the run where the drawn ink is: the first inked glyph's left edge on the box's left.
        double penX = c.box.left();
        for (size_t g = 0; g < n; ++g) {
            if (!inks[g].isEmpty()) {
                penX = c.box.left() - (pens[g] + double(inks[g].left()));
                break;
            }
        }
        c.bounds.resize(text.size() + 1);
        for (size_t g = 0; g < n; ++g) {
            const int at = starts[g];
            c.bounds[at] = penX + pens[g];
            if (at + 1 < text.size() && text.at(at).isHighSurrogate())
                c.bounds[at + 1] = c.bounds[at]; // inside a pair: never a caret stop
        }
        c.bounds[text.size()] = penX + pens[n];
        out.insert(a.id, c);
    }
    return out;
}

} // namespace drift::skia
