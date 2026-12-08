#include "ui/imageproviders/TextStylePreviewImageProvider.h"
#include "core/base/ResourceBudget.h"

#include "core/project/clip/Clip.h"
#include "core/text/animation/TextAnimationPreset.h"
#include "core/text/TextLook.h"
#include "core/text/TextStyle.h"
#ifdef DRIFT_WITH_SKIA
#include "engine/render2d/skia/SkiaRuntime.h"
#include "engine/render2d/text/SkiaTextPainter.h"
#endif

#include <QCache>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QUrl>
#include <QUrlQuery>

#include <optional>

namespace {

// Fallback when a pack has no sampleText (should not happen for built-in packs).
const QString kFallbackSample = QStringLiteral("Your text here");

// Preview cards are sized in project pixels against a 1080-wide canvas, which is what maps a pack's
// pixelSize onto the card at the same relative scale the compositor uses.
constexpr double kReferenceWidth = 1080.0;
constexpr int kDefaultWidth = 240;
constexpr int kDefaultHeight = 108;

// Animation and look tiles are small; their canned text is sized against a 150 px tall card so
// the preset's px values (blur, rise) read at thumbnail scale.
constexpr double kTileReferenceHeight = 150.0;
constexpr int kTilePixelSize = 58;

QMutex g_cardMutex;
// Dafin: both caches are bounded in bytes (cost = KiB), not entries. 96 cards and 160 frames were
// counted as one each whatever their size; at a high-DPI card size that was 100+ MB held for
// previews nobody may look at again. The budgets still keep a full grid of cards and a hovered
// card's whole loop.
constexpr int kCardCacheKiB = 24 * 1024;
constexpr int kFrameCacheKiB = 32 * 1024;
QCache<QString, QImage> g_cardCache(kCardCacheKiB);
// Dafin: frames of a hovered card's animation, kept so the loop after the first is free.
QCache<QString, QImage> g_frameCache(kFrameCacheKiB);

// Budgets sized to the machine (drift::resources; the constants above are a 16 GB machine's), and
// both caches emptied when the system runs low on memory.
void syncCacheBudgets()
{
    const drift::resources::Budget &b = drift::resources::current();
    if (g_cardCache.maxCost() != int(drift::resources::cacheBytes(b.titleCardCacheBytes) / 1024))
        g_cardCache.setMaxCost(int(drift::resources::cacheBytes(b.titleCardCacheBytes) / 1024));
    if (g_frameCache.maxCost() != int(drift::resources::cacheBytes(b.titleFrameCacheBytes) / 1024))
        g_frameCache.setMaxCost(int(drift::resources::cacheBytes(b.titleFrameCacheBytes) / 1024));
}

const bool g_trimRegistered = [] {
    drift::resources::addTrimHandler([] {
        QMutexLocker lock(&g_cardMutex);
        g_cardCache.clear();
        g_frameCache.clear();
    });
    return true;
}();

int imageCostKiB(const QImage &image)
{
    syncCacheBudgets(); // called with g_cardMutex held, right before each insert
    return int(qMax<qsizetype>(1, image.sizeInBytes() / 1024));
}

// How long the card's title is shown for: long enough for an entrance, a readable hold and an
// exit (entrance + exit never take more than half a clip).
constexpr double kAnimatedCardSeconds = 3.0;

QImage cachedCard(const QString &key)
{
    QMutexLocker lock(&g_cardMutex);
    const QImage *hit = g_cardCache.object(key);
    return hit ? *hit : QImage();
}

void storeCard(const QString &key, const QImage &image)
{
    QMutexLocker lock(&g_cardMutex);
    // Counted per card: a byte cost against a max of 96 held at most one card.
    g_cardCache.insert(key, new QImage(image), imageCostKiB(image));
}

drift::Clip tileClip(const QString &fontFamily, int weight, bool italic, drift::TimeUs durationUs)
{
    drift::Clip clip;
    clip.type = drift::ClipType::Text;
    clip.timelineDuration = durationUs;
    clip.textStyle.fontFamily = fontFamily.isEmpty() ? QStringLiteral("Inter") : fontFamily;
    clip.textStyle.fontWeight = weight > 0 ? weight : 700;
    clip.textStyle.italic = italic;
    clip.textStyle.pixelSize = kTilePixelSize;
    clip.textStyle.wordWrap = true;
    return clip;
}

} // namespace

QImage renderTextCard(const drift::Clip &clip, const QString &text, const QSize &size, double renderScale,
                      drift::TimeUs clipTimeUs, int activeWordIndex)
{
    QImage card(size, QImage::Format_ARGB32_Premultiplied);
    card.fill(Qt::transparent);
#ifdef DRIFT_WITH_SKIA
    const QRectF layoutRect(0, 0, size.width(), size.height());
    // Same painter the compositor draws, rasterised on the CPU: no GL on the image provider.
    const drift::skia::TextPainterResult painted =
        drift::skia::makeTextPainter(clip, text, layoutRect, renderScale, activeWordIndex, clipTimeUs);
    if (painted.painter) {
        QImage raster = drift::skia::SkiaRuntime::rasterize(*painted.painter);
        // The whole-block motion (fade, slide, pop, zoom...) rides on the GPU layer in playback;
        // a card has no layer, so it applies the same offset/scale/rotation/opacity here. Blur
        // is approximated by a down/up-scale, which is all a thumbnail needs.
        const drift::textanim::BlockProps &block = painted.block;
        if (block.opacity <= 0.001)
            return card;
        if (block.blurPx > 0.5 && !raster.isNull()) {
            const double shrink = 1.0 + block.blurPx / 2.0;
            const QSize small(qMax(1, int(raster.width() / shrink)), qMax(1, int(raster.height() / shrink)));
            raster = raster.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                         .scaled(raster.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        QPainter p(&card);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setOpacity(block.opacity);
        const QPointF centre = painted.rect.center() + QPointF(block.dx, block.dy);
        p.translate(centre);
        p.rotate(block.rotation);
        p.scale(block.scale, block.scale);
        p.translate(-painted.rect.center());
        p.drawImage(painted.rect.topLeft(), raster);
    }
#else
    Q_UNUSED(clip); Q_UNUSED(text); Q_UNUSED(renderScale); Q_UNUSED(clipTimeUs); Q_UNUSED(activeWordIndex);
#endif
    return card;
}

namespace {

// One card of `preset`: the resting pose when animatedAt < 0, else the frame at animatedAt seconds
// of a kAnimatedCardSeconds clip.
QImage renderPresetCard(const drift::TextPreset &preset, double animatedAt, const QSize &cardSize)
{
    drift::Clip clip;
    clip.type = drift::ClipType::Text;
    clip.textStyle = preset.style;
    if (animatedAt >= 0.0) {
        clip.timelineDuration = drift::secondsToUs(kAnimatedCardSeconds);
        clip.srcIn = 0;
        clip.srcOut = clip.timelineDuration;
    }

    const QString sample = preset.sampleText.isEmpty() ? kFallbackSample : preset.sampleText;
    // A karaoke pack accents nothing at all without a playhead, so the card borrows the second
    // word; while it plays, the accent walks the words.
    int activeWord = -1;
    if (preset.style.accent.rule == drift::WordAccentRule::Karaoke) {
        const int words = qMax(1, int(sample.split(QLatin1Char(' '), Qt::SkipEmptyParts).size()));
        activeWord = animatedAt >= 0.0 ? int(animatedAt / kAnimatedCardSeconds * words) % words : 1;
    }
    return renderTextCard(clip, sample, cardSize, cardSize.width() / kReferenceWidth,
                          animatedAt >= 0.0 ? drift::secondsToUs(animatedAt) : -1, activeWord);
}

} // namespace

TextStylePreviewImageProvider::TextStylePreviewImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

double TextStylePreviewImageProvider::animatedCardSeconds()
{
    return kAnimatedCardSeconds;
}

QImage TextStylePreviewImageProvider::renderAnimatedFrame(const QString &presetId, double seconds, const QSize &size)
{
    if (size.isEmpty())
        return {};
    const std::optional<drift::TextPreset> preset = drift::textPresetForId(presetId);
    if (!preset)
        return {};
    return renderPresetCard(*preset, qBound(0.0, seconds, kAnimatedCardSeconds), size);
}

QImage TextStylePreviewImageProvider::requestImage(const QString &rawId, QSize *size,
                                                   const QSize &requestedSize)
{
    // Dafin: "<presetId>?t=<seconds>[&rev=<n>]" is one frame of the title playing (the card
    // animates on hover, like a sticker); a bare id is the resting card. `rev` only keeps the
    // frame cache apart from an edited template's old frames.
    const qsizetype queryAt = rawId.indexOf(QLatin1Char('?'));
    const QString id = queryAt < 0 ? rawId : rawId.left(queryAt);
    double animatedAt = -1.0;
    if (queryAt >= 0) {
        bool ok = false;
        const double t = QUrlQuery(rawId.mid(queryAt + 1)).queryItemValue(QStringLiteral("t")).toDouble(&ok);
        if (ok && t >= 0.0)
            animatedAt = qMin(t, kAnimatedCardSeconds);
    }

    const std::optional<drift::TextPreset> preset = drift::textPresetForId(id);
    if (!preset) {
        if (size)
            *size = QSize();
        return {};
    }

    const int width = requestedSize.width() > 0 ? requestedSize.width() : kDefaultWidth;
    const int height = requestedSize.height() > 0 ? requestedSize.height() : kDefaultHeight;

    const QString frameKey = animatedAt >= 0.0
                                 ? QStringLiteral("frame|%1|%2x%3").arg(rawId).arg(width).arg(height)
                                 : QString();
    if (!frameKey.isEmpty()) {
        QMutexLocker lock(&g_cardMutex);
        if (const QImage *hit = g_frameCache.object(frameKey)) {
            if (size)
                *size = hit->size();
            return *hit;
        }
    }

    const QImage card = renderPresetCard(*preset, animatedAt, QSize(width, height));
    if (!frameKey.isEmpty()) {
        QMutexLocker lock(&g_cardMutex);
        g_frameCache.insert(frameKey, new QImage(card), imageCostKiB(card));
    }
    if (size)
        *size = card.size();
    return card;
}

// ---------------------------------------------------------------------------------------------

namespace {

// What a gallery tile plays: the canned clip with the preset in its slot, the sample words and the
// window [t0, t1] the frames span.
struct AnimTile
{
    drift::Clip clip;
    QString sample;
    double t0 = 0.0;
    double t1 = 2.0;
};

std::optional<AnimTile> animTile(const QString &slot, const QString &presetId)
{
    const std::optional<drift::TextAnimationPreset> preset =
        drift::TextAnimationPresetCatalog::instance().presetForId(presetId);
    if (!preset)
        return std::nullopt;

    // The window the frames span: an entrance plus a short hold, a hold then the exit, or one
    // loop period. Reveals are timed from the preset's own defaults over the sample's units.
    const QMap<QString, drift::VectorSlotValue> defaults = preset->defaultParams();
    const double duration = drift::scalarParam(defaults, QStringLiteral("duration"), 0.4);
    const double stagger = drift::scalarParam(defaults, QStringLiteral("stagger"), 0.0);
    AnimTile tile;
    tile.sample = preset->sampleText.isEmpty() ? QStringLiteral("Your text") : preset->sampleText;
    const int units = qMax(1, tile.sample.size());
    const double reveal = duration + stagger * qMin(units, 12);
    double windowS = 2.0;
    if (slot == QLatin1String("loop")) {
        const double period = drift::scalarParam(defaults, QStringLiteral("period"), 0.0);
        windowS = period > 0.0 ? period : 2.0;
    } else {
        windowS = reveal + 0.6;
    }
    tile.t0 = 0.0;
    tile.t1 = windowS;

    tile.clip = tileClip(QString(), 700, false, drift::secondsToUs(windowS));
    drift::TextAnimationSlot animation;
    animation.presetId = presetId;
    if (slot == QLatin1String("out"))
        tile.clip.textStyle.animation.out = animation;
    else if (slot == QLatin1String("loop"))
        tile.clip.textStyle.animation.loop = animation;
    else
        tile.clip.textStyle.animation.in = animation;
    return tile;
}

} // namespace

TextAnimPreviewImageProvider::TextAnimPreviewImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

double TextAnimPreviewImageProvider::windowSeconds(const QString &slot, const QString &presetId)
{
    const std::optional<AnimTile> tile = animTile(slot, presetId);
    return tile ? tile->t1 - tile->t0 : 0.0;
}

QImage TextAnimPreviewImageProvider::renderFrame(const QString &slot, const QString &presetId, double seconds,
                                                 const QSize &size)
{
    if (size.isEmpty())
        return {};
    const std::optional<AnimTile> tile = animTile(slot, presetId);
    if (!tile)
        return {};
    const double t = qBound(tile->t0, tile->t0 + seconds, tile->t1);
    return renderTextCard(tile->clip, tile->sample, size, size.height() / kTileReferenceHeight,
                          drift::secondsToUs(t));
}

QImage TextAnimPreviewImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    Q_UNUSED(requestedSize);
    const QUrl url(QStringLiteral("image://textanim/") + id);
    const QUrlQuery query(url);
    const QStringList path = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (path.size() < 2) {
        if (size)
            *size = QSize();
        return {};
    }
    const QString slot = path.at(0);
    const QString presetId = path.at(1);
    const int frameW = qBound(16, query.queryItemValue(QStringLiteral("w")).toInt(), 512);
    const int frameH = qBound(16, query.queryItemValue(QStringLiteral("h")).toInt(), 512);
    const int frames = qBound(1, query.queryItemValue(QStringLiteral("frames")).toInt(), 60);
    // `still` asks for the gallery's parked pose instead of a sprite sheet.
    const bool still = query.hasQueryItem(QStringLiteral("still"));
    const int columns = qMin(6, frames);
    const int rows = (frames + columns - 1) / columns;

    const QString key = QStringLiteral("anim|") + id;
    if (const QImage hit = cachedCard(key); !hit.isNull()) {
        if (size)
            *size = hit.size();
        return hit;
    }

    const std::optional<AnimTile> tile = animTile(slot, presetId);
    if (!tile) {
        if (size)
            *size = QSize();
        return {};
    }
    const drift::Clip &clip = tile->clip;
    const QString &sample = tile->sample;
    const double t0 = tile->t0;
    const double t1 = tile->t1;

    const double scale = frameH / kTileReferenceHeight;
    if (still) {
        // Text fully in for an entrance; not yet leaving for an exit; the rest pose for a loop.
        const bool settledAtEnd = slot != QLatin1String("out") && slot != QLatin1String("loop");
        const QImage frame = renderTextCard(clip, sample, QSize(frameW, frameH), scale,
                                            drift::secondsToUs(settledAtEnd ? t1 : t0));
        storeCard(key, frame);
        if (size)
            *size = frame.size();
        return frame;
    }

    QImage sheet(frameW * columns, frameH * rows, QImage::Format_ARGB32_Premultiplied);
    sheet.fill(Qt::transparent);
    QPainter p(&sheet);
    for (int i = 0; i < frames; ++i) {
        const double t = frames > 1 ? t0 + (t1 - t0) * i / (frames - 1) : t0;
        const QImage frame = renderTextCard(clip, sample, QSize(frameW, frameH), scale, drift::secondsToUs(t));
        p.drawImage((i % columns) * frameW, (i / columns) * frameH, frame);
    }
    p.end();
    storeCard(key, sheet);
    if (size)
        *size = sheet.size();
    return sheet;
}

// ---------------------------------------------------------------------------------------------

TextLookPreviewImageProvider::TextLookPreviewImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage TextLookPreviewImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QUrl url(QStringLiteral("image://textlook/") + id);
    const QUrlQuery query(url);
    const QString lookId = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts).value(0);
    if (!drift::textLookForId(lookId)) {
        if (size)
            *size = QSize();
        return {};
    }
    const int width = requestedSize.width() > 0 ? requestedSize.width() : 144;
    const int height = requestedSize.height() > 0 ? requestedSize.height() : 80;
    const QString key = QStringLiteral("look|%1|%2x%3").arg(id).arg(width).arg(height);
    if (const QImage hit = cachedCard(key); !hit.isNull()) {
        if (size)
            *size = hit.size();
        return hit;
    }

    QString text = query.queryItemValue(QStringLiteral("text"), QUrl::FullyDecoded).trimmed();
    if (text.isEmpty())
        text = QStringLiteral("Aa");
    drift::Clip clip = tileClip(query.queryItemValue(QStringLiteral("font"), QUrl::FullyDecoded),
                                query.queryItemValue(QStringLiteral("weight")).toInt(),
                                query.queryItemValue(QStringLiteral("italic")).toInt() != 0, drift::secondsToUs(1.0));
    clip.textStyle.wordWrap = false;
    drift::applyTextLook(clip.textStyle, lookId, {});
    const QImage card = renderTextCard(clip, text, QSize(width, height), height / kTileReferenceHeight);
    storeCard(key, card);
    if (size)
        *size = card.size();
    return card;
}
