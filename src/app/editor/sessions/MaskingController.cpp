#include "app/editor/sessions/MaskingController.h"
#include "app/editor/ProjectFileController.h"

#include "app/bin/AssetLibrary.h"
#include "app/editor/AppController.h"
#include "app/editor/sessions/MaskEditSession.h"
#include "app/editor/sessions/MaskStackModel.h"
#include "app/jobs/vision/TrackingController.h"
#include "app/mcp/McpDetail.h"
#include "core/edit/MaskSpace.h"
#include "engine/compositor/FrameCompositor.h"
#include "core/edit/TimelineOps.h"
#include "core/effects/Mask.h"
#include "core/project/Project.h"
#include "core/project/Track.h"
#include "engine/encode/writers/MatteWriter.h"
#include "engine/packages/effects/EffectCatalog.h"
#include "core/effects/BrushReveal.h"
#include "ui/preview/PreviewController.h"

#include <QBuffer>
#include <QLineF>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QList>
#include <QPainter>
#include <QPair>
#include <QScopeGuard>
#include <QSet>
#include <QStringList>
#include <QUuid>
#include <QtConcurrent>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

// Where a media mask came from, so the panel offers "refine" only on an AI object matte: "brush"
// (painted PNG), "people" (RVM cutout, the only backend writing a foreground pass), "object" (a
// SAM2 matte video in the matte cache) or "file" (anything the user pointed at).
QString mediaSourceKind(const drift::Mask &mask)
{
    if (!mask.isMedia())
        return {};
    const QString mattes = QDir(drift::matteCacheDir()).absolutePath() + QLatin1Char('/');
    if (!QFileInfo(mask.mediaPath).absoluteFilePath().startsWith(mattes))
        return QStringLiteral("file");
    if (mask.mediaPath.endsWith(QStringLiteral(".png")))
        return QStringLiteral("brush");
    if (!mask.mediaFgrPath.isEmpty())
        return QStringLiteral("people");
    return QStringLiteral("object");
}


drift::Mask mediaMask(const QString &path, drift::TimeUs srcOffsetUs, drift::MaskMediaChannel channel,
                      const QString &name)
{
    drift::Mask mask = drift::fullFrameMediaMask(path, srcOffsetUs);
    mask.mediaChannel = channel;
    mask.mediaTimeBase = drift::MaskMediaTimeBase::Adjustment;
    mask.name = name;
    return mask;
}

// Dafin: a title or graphic may share a video row; it is no more paintable there than on its own.
bool holdsPicture(const drift::Clip &clip)
{
    return clip.type == drift::ClipType::Video || clip.type == drift::ClipType::Image
           || clip.type == drift::ClipType::Composite;
}

// The picture a matte on `trackIndex` acts on: the nearest video track below it, i.e. the next
// higher index.
int trackBelow(const drift::Project &project, int trackIndex)
{
    const QList<drift::Track> &tracks = project.tracks();
    for (int t = trackIndex + 1; t < tracks.size(); ++t) {
        if (tracks.at(t).type == drift::TrackType::Video)
            return t;
    }
    return -1;
}

// AppController::deleteSelectedClip's removal, minus the ripple: the matte takes the span the clip
// held, so the clips after it must stay where they are.
void removeClipWithPartners(drift::Project &project, int trackIndex, int clipIndex)
{
    QList<QPair<int, int>> pairs{{trackIndex, clipIndex}};
    const drift::Clip &clip = project.tracks().at(trackIndex).clips.at(clipIndex);
    for (const drift::ClipRef &ref : drift::linkedPartners(project, clip)) {
        const QPair<int, int> partner(ref.trackIndex, ref.clipIndex);
        if (!pairs.contains(partner))
            pairs.append(partner);
    }
    std::sort(pairs.begin(), pairs.end(), [](const QPair<int, int> &a, const QPair<int, int> &b) {
        if (a.first != b.first)
            return a.first > b.first;
        return a.second > b.second;
    });

    QSet<QString> removedClipIds;
    for (const QPair<int, int> &pair : std::as_const(pairs)) {
        removedClipIds.insert(project.tracks().at(pair.first).clips.at(pair.second).id);
        project.tracks()[pair.first].clips.removeAt(pair.second);
    }
    for (drift::Track &track : project.tracks()) {
        for (int i = track.transitions.size() - 1; i >= 0; --i) {
            const drift::Transition &transition = track.transitions.at(i);
            if (removedClipIds.contains(transition.fromClipId) || removedClipIds.contains(transition.toClipId))
                track.transitions.removeAt(i);
        }
    }
}

QVector<QPointF> verticesFrom(const QVariantList &points)
{
    QVector<QPointF> vertices;
    vertices.reserve(points.size());
    for (const QVariant &point : points) {
        const QVariantMap map = point.toMap();
        vertices.append(QPointF(map.value(QStringLiteral("x")).toDouble(),
                                map.value(QStringLiteral("y")).toDouble()));
    }
    return vertices;
}

// Writes `vertices` as the key at mask time `maskUs`. A key within half a frame of it is the same
// key, so it is replaced rather than duplicated.
void writePathKey(drift::Mask &mask, drift::TimeUs maskUs, drift::TimeUs halfFrameUs,
                  const QVector<QPointF> &vertices)
{
    const auto candidate = mask.pathKeys.lowerBound(maskUs - halfFrameUs);
    if (candidate != mask.pathKeys.end() && qAbs(candidate.key() - maskUs) <= halfFrameUs)
        candidate.value() = vertices;
    else
        mask.pathKeys.insert(maskUs, vertices);
    if (mask.pathKeys.size() == 1)
        mask.points = vertices;
}

const QStringList kMaskKeys{QStringLiteral("name"), QStringLiteral("op"), QStringLiteral("invert"),
                            QStringLiteral("enabled"), QStringLiteral("feather"),
                            QStringLiteral("mediaChannel")};

QVariantMap targetMap(const QString &kind, int trackIndex, int clipIndex, const QString &name)
{
    return QVariantMap{{QStringLiteral("kind"), kind},
                       {QStringLiteral("track"), trackIndex},
                       {QStringLiteral("clip"), clipIndex},
                       {QStringLiteral("name"), name}};
}

} // namespace

namespace drift::masking {

MatteSpace MatteSpace::of(const drift::Mask &mask, const QSizeF &frame, const QSizeF &matte)
{
    MatteSpace space;
    space.frame = frame;
    space.matte = matte;
    space.rotation = mask.rotation;
    // As GpuCompositor's maskMediaRect: the rect normalized to the frame, then the fit.
    const double w = mask.w * frame.width();
    const double h = mask.h * frame.height();
    const double cx = mask.x * frame.width();
    const double cy = mask.y * frame.height();
    QRectF box(cx - w * 0.5, cy - h * 0.5, w, h);
    if (mask.mediaFit != drift::MaskMediaFit::Stretch && !matte.isEmpty() && !box.isEmpty()) {
        const double sx = box.width() / matte.width();
        const double sy = box.height() / matte.height();
        const double scale = mask.mediaFit == drift::MaskMediaFit::Fill ? std::max(sx, sy) : std::min(sx, sy);
        const double fw = matte.width() * scale;
        const double fh = matte.height() * scale;
        box = QRectF(cx - fw * 0.5, cy - fh * 0.5, fw, fh);
    }
    space.rect = box;
    return space;
}

MatteSpace MatteSpace::fullFrame(const QSizeF &frame, const QSizeF &matte)
{
    MatteSpace space;
    space.frame = frame;
    space.matte = matte;
    space.rect = QRectF(QPointF(0, 0), frame);
    return space;
}

QPointF MatteSpace::toMatte(const QPointF &n) const
{
    if (rect.width() <= 0.0 || rect.height() <= 0.0)
        return QPointF(-1e9, -1e9);
    // Into the rect's own axes: undo the turn about its centre (clockwise on screen, y down).
    const QPointF c = rect.center();
    const double px = n.x() * frame.width() - c.x();
    const double py = n.y() * frame.height() - c.y();
    const double r = qDegreesToRadians(-rotation);
    const double lx = px * std::cos(r) - py * std::sin(r);
    const double ly = px * std::sin(r) + py * std::cos(r);
    return QPointF((lx / rect.width() + 0.5) * matte.width(), (ly / rect.height() + 0.5) * matte.height());
}

double MatteSpace::matteScale() const
{
    if (rect.width() <= 0.0 || rect.height() <= 0.0)
        return 1.0;
    return 0.5 * (matte.width() / rect.width() + matte.height() / rect.height());
}

bool MatteSpace::coversFrame() const
{
    const double tol = 1e-4 * std::max(1.0, std::max(frame.width(), frame.height()));
    return std::abs(rect.left()) <= tol && std::abs(rect.top()) <= tol
           && std::abs(rect.right() - frame.width()) <= tol && std::abs(rect.bottom() - frame.height()) <= tol
           && std::abs(std::remainder(rotation, 360.0)) < 1e-6;
}

QImage matteInFullFrame(const QImage &matte, const MatteSpace &space, const QSize &out)
{
    QImage canvas(out, QImage::Format_RGB32);
    canvas.fill(Qt::black);
    if (matte.isNull() || space.frame.isEmpty() || out.isEmpty())
        return canvas.convertToFormat(QImage::Format_Grayscale8);
    // `out` has the frame's aspect, so one scale takes frame px to out px and keeps angles.
    const double k = out.width() / space.frame.width();
    const QRectF rect(space.rect.x() * k, space.rect.y() * k, space.rect.width() * k, space.rect.height() * k);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(rect.center());
    painter.rotate(space.rotation);
    painter.translate(-rect.center());
    painter.drawImage(rect, matte.convertToFormat(QImage::Format_RGB32));
    painter.end();
    return canvas.convertToFormat(QImage::Format_Grayscale8);
}

namespace {

// A repeatable hash in 0..1: the grain of the chalk and spray tips, and the wander of size, angle
// and scatter. Repeatable matters because a save that fails is retried from the same stroke, and
// because the thumbnail in the panel must look like what the brush will paint.
inline double hashToUnit(quint32 x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return double(x & 0xffffffU) / double(0x1000000U);
}

inline double pixelNoise(int x, int y, quint32 seed)
{
    return hashToUnit(quint32(x) * 73856093U ^ quint32(y) * 19349663U ^ (seed * 83492791U));
}

// One stamp of the tip into the stroke's own coverage map. `strength` is how much of the dab lands
// (the flow, times a pen's pressure); with it at 1 the dab is laid by max, which is what keeps a
// hard brush from building a dark seam where a stroke crosses itself.
// `grain` is the stroke's own seed: what a bristle carries has to stay the same from dab to dab, or
// the streaks would not line up. `along` is how far along the stroke this dab is, written into
// `reached` (one float per pixel, -1 until a dab first lays paint there) when it is given.
void stampDab(QImage &coverage, const QPointF &centre, double radiusPx, double angleDeg,
              const drift::masking::BrushTip &tip, double strength, quint32 seed, QRect *bounds,
              quint32 grain = 0, double along = 0.0, float *reached = nullptr)
{
    using drift::masking::BrushTipShape;
    if (radiusPx <= 0.0 || strength <= 0.0)
        return;
    const double rMajor = std::max(0.35, radiusPx);
    const double rMinor = std::max(0.35, radiusPx * std::clamp(tip.roundness, 0.02, 1.0));
    const int width = coverage.width();
    const int height = coverage.height();
    const int x0 = std::max(0, int(std::floor(centre.x() - rMajor)) - 1);
    const int x1 = std::min(width - 1, int(std::ceil(centre.x() + rMajor)) + 1);
    const int y0 = std::max(0, int(std::floor(centre.y() - rMajor)) - 1);
    const int y1 = std::min(height - 1, int(std::ceil(centre.y() + rMajor)) + 1);
    if (x0 > x1 || y0 > y1)
        return;

    // Below 1 so the falloff keeps a ramp at full hardness.
    const double solidStop = std::clamp(tip.hardness, 0.0, 0.99);
    const double radians = qDegreesToRadians(angleDeg);
    const double ca = std::cos(radians);
    const double sa = std::sin(radians);
    const bool full = strength >= 0.999;
    // A bristle every couple of pixels across the tip, at least a handful on a small brush.
    const double bristles = std::max(5.0, rMajor / 1.6);

    for (int y = y0; y <= y1; ++y) {
        uchar *row = coverage.scanLine(y);
        const double dy = y + 0.5 - centre.y();
        for (int x = x0; x <= x1; ++x) {
            const double dx = x + 0.5 - centre.x();
            // Into the tip's own axes, then onto a unit circle: an ellipse turned by `angleDeg`.
            const double u = (dx * ca + dy * sa) / rMajor;
            const double v = (-dx * sa + dy * ca) / rMinor;
            double d = 0.0;
            switch (tip.shape) {
            case BrushTipShape::Square:
                d = std::max(std::abs(u), std::abs(v));
                break;
            case BrushTipShape::Round:
            case BrushTipShape::Chalk:
            case BrushTipShape::Spray:
            case BrushTipShape::Bristle:
                d = std::hypot(u, v);
                break;
            }
            if (d >= 1.0)
                continue;

            double a = d <= solidStop ? 1.0 : 1.0 - (d - solidStop) / (1.0 - solidStop);
            // A pixel's worth of ramp at the rim, so the edge is not a staircase.
            a *= std::clamp((1.0 - d) * rMinor + 0.5, 0.0, 1.0);

            if (tip.shape == BrushTipShape::Chalk) {
                // Grain over the whole dab, and the rim crumbles away rather than fading evenly.
                a *= 0.45 + 0.55 * pixelNoise(x, y, seed);
                if (d > solidStop && pixelNoise(x, y, seed ^ 0x9e3779b9U) < (d - solidStop) / (1.0 - solidStop))
                    continue;
            } else if (tip.shape == BrushTipShape::Spray) {
                // Speckles that thin out toward the rim: paint builds where the hand lingers.
                if (pixelNoise(x, y, seed) > std::pow(std::max(0.0, 1.0 - d), 0.7))
                    continue;
            } else if (tip.shape == BrushTipShape::Bristle) {
                // Across the tip (its long axis) the bristles each carry their own load, blended
                // into their neighbours; a few run nearly dry. The same bristle lands in the same
                // place on every dab, so a stroke drags them into streaks.
                const double across = (u + 1.0) * 0.5 * bristles;
                const double cell = std::floor(across);
                const double t = across - cell;
                const double smooth = t * t * (3.0 - 2.0 * t);
                const quint32 i0 = quint32(int(cell) + 4096);
                const double h0 = hashToUnit(i0 * 2654435761U ^ grain);
                const double h1 = hashToUnit((i0 + 1U) * 2654435761U ^ grain);
                const double load = h0 + (h1 - h0) * smooth;
                // Most carry plenty; one in eight runs drier, which is what reads as a brush mark.
                a *= load < 0.12 ? 0.35 + load * 2.5 : 0.82 + 0.18 * load;
                // The bristles' tips fray the edge the stroke leads and trails with.
                if (std::abs(v) > 0.55 && pixelNoise(int(std::floor(across * 3.0)), int(std::abs(v) * 40.0), grain)
                                              < (std::abs(v) - 0.55) * 1.6)
                    continue;
            }
            if (a <= 0.0)
                continue;

            const double laid = a * strength;
            const uchar value = uchar(std::lround(std::clamp(laid, 0.0, 1.0) * 255.0));
            if (full) {
                if (value > row[x])
                    row[x] = value;
            } else {
                const double have = row[x] / 255.0;
                row[x] = uchar(std::lround(std::clamp(have + (1.0 - have) * laid, 0.0, 1.0) * 255.0));
            }
            if (reached && row[x] > 0) {
                float &first = reached[qsizetype(y) * width + x];
                if (first < 0.0f)
                    first = float(along);
            }
        }
    }
    const QRect touched(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    *bounds = bounds->isNull() ? touched : bounds->united(touched);
}

} // namespace

QString brushTipShapeToString(BrushTipShape shape)
{
    switch (shape) {
    case BrushTipShape::Square:
        return QStringLiteral("square");
    case BrushTipShape::Chalk:
        return QStringLiteral("chalk");
    case BrushTipShape::Spray:
        return QStringLiteral("spray");
    case BrushTipShape::Bristle:
        return QStringLiteral("bristle");
    case BrushTipShape::Round:
        break;
    }
    return QStringLiteral("round");
}

BrushTipShape brushTipShapeFromString(const QString &name)
{
    if (name == QLatin1String("square"))
        return BrushTipShape::Square;
    if (name == QLatin1String("chalk"))
        return BrushTipShape::Chalk;
    if (name == QLatin1String("spray"))
        return BrushTipShape::Spray;
    if (name == QLatin1String("bristle"))
        return BrushTipShape::Bristle;
    return BrushTipShape::Round;
}

bool BrushTip::operator==(const BrushTip &other) const
{
    const auto same = [](double a, double b) { return std::abs(a - b) < 1e-6; };
    return shape == other.shape && same(hardness, other.hardness) && same(roundness, other.roundness)
           && same(angle, other.angle) && same(spacing, other.spacing) && same(flow, other.flow)
           && same(scatter, other.scatter) && count == other.count && same(sizeJitter, other.sizeJitter)
           && same(angleJitter, other.angleJitter) && followDirection == other.followDirection;
}

void paintBrushStroke(QImage &image, const QVector<QPointF> &pixelPoints, double radiusPx, double hardness,
                      double opacity, bool erase)
{
    paintBrushStroke(image, pixelPoints, QVector<double>(pixelPoints.size(), radiusPx), hardness, opacity, erase);
}

void paintBrushStroke(QImage &image, const QVector<QPointF> &pixelPoints, const QVector<double> &radiiPx,
                      double hardness, double opacity, bool erase)
{
    BrushTip tip;
    tip.hardness = hardness;
    paintBrushStroke(image, pixelPoints, radiiPx, tip, opacity, erase);
}

void paintBrushStroke(QImage &image, const QVector<QPointF> &pixelPoints, const QVector<double> &radiiPx,
                      const BrushTip &tip, double opacity, bool erase, const QVector<double> &opacities,
                      quint32 seed)
{
    paintBrushStroke(image, pixelPoints, radiiPx, tip, opacity, erase, opacities, seed, nullptr);
}

void paintBrushStroke(QImage &image, const QVector<QPointF> &pixelPoints, const QVector<double> &radiiPx,
                      const BrushTip &tip, double opacity, bool erase, const QVector<double> &opacities,
                      quint32 seed, BrushStrokeTrace *trace)
{
    if (trace) {
        trace->reached.clear();
        trace->length = 0.0;
    }
    if (image.isNull() || pixelPoints.isEmpty() || radiiPx.size() != pixelPoints.size())
        return;
    if (image.format() != QImage::Format_Grayscale8)
        image = image.convertToFormat(QImage::Format_Grayscale8);

    // Dabs go into a coverage map of their own, so the stroke's opacity is applied once, when the
    // map is composited: a stroke never darkens itself past the opacity, whatever the flow built up.
    QImage coverage(image.size(), QImage::Format_Grayscale8);
    coverage.fill(0);
    QRect bounds;
    // Dafin: where the stroke went, for a mask that plays its strokes back.
    float *reached = nullptr;
    if (trace) {
        trace->reached = QVector<float>(qsizetype(image.width()) * image.height(), -1.0f);
        reached = trace->reached.data();
    }
    const quint32 grain = seed * 0x9e3779b9U + 0x7f4a7c15U;

    const double flow = std::clamp(tip.flow, 0.01, 1.0);
    const int count = std::clamp(tip.count, 1, 8);
    // As Photoshop's Spacing: a share of the dab's width, never below a pixel.
    const double spacing = std::clamp(tip.spacing, 0.01, 2.0);
    const double sizeJitter = std::clamp(tip.sizeJitter, 0.0, 1.0);
    const double angleJitter = std::clamp(tip.angleJitter, 0.0, 1.0);
    const double scatter = std::clamp(tip.scatter, 0.0, 4.0);

    quint32 dab = seed * 2654435761U + 1U;
    int stamped = 0;
    // A stroke is at most this many dabs: a hair-thin spacing on a long stroke must not freeze the
    // editor while the pointer waits.
    constexpr int kMaxDabs = 40000;

    // How far along the stroke the walk is, and which way it is going (degrees, on screen).
    double along = 0.0;
    double heading = 0.0;
    const auto emitAt = [&](const QPointF &centre, double radius, double pressure) {
        for (int k = 0; k < count && stamped < kMaxDabs; ++k, ++stamped) {
            ++dab;
            const double r = radius * (1.0 - sizeJitter * hashToUnit(dab * 3U));
            const double angle = (tip.followDirection ? heading : 0.0) + tip.angle
                                 + angleJitter * (hashToUnit(dab * 5U) * 360.0 - 180.0);
            QPointF p = centre;
            if (scatter > 0.0) {
                const double a = hashToUnit(dab * 7U) * 2.0 * M_PI;
                const double away = scatter * radius * hashToUnit(dab * 11U);
                p += QPointF(std::cos(a) * away, std::sin(a) * away);
            }
            stampDab(coverage, p, r, angle, tip, flow * std::clamp(pressure, 0.0, 1.0), dab, &bounds, grain,
                     along, reached);
        }
    };

    const auto pressureAt = [&](int i) { return opacities.isEmpty() ? 1.0 : opacities.value(i, 1.0); };

    // The first dab points the way the stroke sets off.
    for (int i = 1; i < pixelPoints.size(); ++i) {
        const QPointF step = pixelPoints.at(i) - pixelPoints.at(0);
        if (std::hypot(step.x(), step.y()) > 1e-9) {
            heading = qRadiansToDegrees(std::atan2(step.y(), step.x()));
            break;
        }
    }
    emitAt(pixelPoints.constFirst(), radiiPx.constFirst(), pressureAt(0));
    double sinceLast = 0.0;
    double before = 0.0; // the length of the segments already walked
    for (int i = 1; i < pixelPoints.size() && stamped < kMaxDabs; ++i) {
        const QPointF from = pixelPoints.at(i - 1);
        const QPointF to = pixelPoints.at(i);
        const double r0 = radiiPx.at(i - 1);
        const double r1 = radiiPx.at(i);
        const double o0 = pressureAt(i - 1);
        const double o1 = pressureAt(i);
        const double length = std::hypot(to.x() - from.x(), to.y() - from.y());
        if (length < 1e-9)
            continue;
        heading = qRadiansToDegrees(std::atan2(to.y() - from.y(), to.x() - from.x()));
        double walked = 0.0;
        while (stamped < kMaxDabs) {
            const double t = walked / length;
            const double step = std::max(1.0, spacing * 2.0 * (r0 + (r1 - r0) * t));
            const double need = step - sinceLast;
            if (walked + need > length) {
                sinceLast += length - walked;
                break;
            }
            walked += need;
            sinceLast = 0.0;
            const double u = walked / length;
            along = before + walked;
            emitAt(from + (to - from) * u, r0 + (r1 - r0) * u, o0 + (o1 - o0) * u);
        }
        before += length;
    }
    if (trace)
        trace->length = before;
    if (bounds.isNull())
        return;

    const double strength = std::clamp(opacity, 0.0, 1.0) / 255.0;
    for (int y = bounds.top(); y <= bounds.bottom(); ++y) {
        const uchar *src = coverage.constScanLine(y);
        uchar *dst = image.scanLine(y);
        for (int x = bounds.left(); x <= bounds.right(); ++x) {
            if (src[x] == 0)
                continue;
            const double a = src[x] * strength;
            dst[x] = uchar(std::lround(erase ? dst[x] * (1.0 - a) : dst[x] + (255 - dst[x]) * a));
        }
    }
}

QImage brushSampleStroke(const BrushTip &tip, double radiusPx, double opacity, int width, int height)
{
    QImage image(QSize(std::max(1, width), std::max(1, height)), QImage::Format_Grayscale8);
    image.fill(0);
    const double margin = std::min(radiusPx + 1.0, std::min(width, height) * 0.45);
    const double x0 = margin;
    const double x1 = std::max(x0 + 1.0, width - margin);
    const double mid = height / 2.0;
    const double swing = std::max(0.0, mid - margin) * 0.85;

    QVector<QPointF> points;
    QVector<double> radii;
    constexpr int kSteps = 64;
    for (int i = 0; i <= kSteps; ++i) {
        const double t = double(i) / kSteps;
        points.append(QPointF(x0 + (x1 - x0) * t, mid + std::sin(t * 2.0 * M_PI) * swing));
        // Tapered ends, the way a brush list draws its sample.
        radii.append(std::max(0.35, radiusPx * (0.18 + 0.82 * std::sin(t * M_PI))));
    }
    paintBrushStroke(image, points, radii, tip, opacity, false, {}, 7U);
    return image;
}
} // namespace drift::masking

MaskingController::MaskingController(AppController *app, QObject *parent)
    : QObject(parent)
    , m_app(app)
{
    m_brushPool.setMaxThreadCount(1);
    m_editSession = new MaskEditSession(app, this);
    m_stackModel = new MaskStackModel(app, this);
}

MaskingController::~MaskingController()
{
    m_brushPool.waitForDone();
}

void MaskingController::setBrushSize(double size)
{
    const double clamped = std::clamp(size, 0.002, 0.5);
    if (clamped == settings().size)
        return;
    settings().size = clamped;
    emit brushSettingsChanged();
}

void MaskingController::setBrushHardness(double hardness)
{
    const double clamped = std::clamp(hardness, 0.0, 1.0);
    if (clamped == tip().hardness)
        return;
    tip().hardness = clamped;
    emit brushSettingsChanged();
}

void MaskingController::setBrushOpacity(double opacity)
{
    const double clamped = std::clamp(opacity, 0.05, 1.0);
    if (clamped == settings().opacity)
        return;
    settings().opacity = clamped;
    emit brushSettingsChanged();
}

void MaskingController::setBrushPressureSize(bool on)
{
    if (on == settings().pressureSize)
        return;
    settings().pressureSize = on;
    emit brushSettingsChanged();
}

void MaskingController::setBrushOnHost(bool on)
{
    if (on == m_brushOnHost)
        return;
    m_brushOnHost = on;
    emit brushSettingsChanged();
}

void MaskingController::setBrushErase(bool erase)
{
    if (erase == m_brushErase)
        return;
    m_brushErase = erase;
    emit brushSettingsChanged();
}

namespace {

// Dafin: the brush presets the options panel lists — the Photoshop and Paint staples. A preset is
// how the brush paints, not how big it is: picking one keeps the size in hand, as picking a brush
// in Photoshop does.
struct BrushPresetDef
{
    const char *id;
    const char *name;
    const char *hint;
    drift::masking::BrushTipShape shape;
    double hardness;
    double roundness;
    double angle;
    double spacing;
    double flow;
    double scatter;
    int count;
    double sizeJitter;
    double angleJitter;
    bool pressureSize;
    bool pressureOpacity;
    double opacity;
    bool followDirection = false;
};

using Tip = drift::masking::BrushTipShape;

const BrushPresetDef kBrushPresets[] = {
    {"soft-round", QT_TRANSLATE_NOOP("MaskingController", "Soft Round"),
     QT_TRANSLATE_NOOP("MaskingController", "Fades out at the rim: the one to blend an edge with"),
     Tip::Round, 0.0, 1.0, 0.0, 0.10, 1.0, 0.0, 1, 0.0, 0.0, true, false, 1.0},
    {"hard-round", QT_TRANSLATE_NOOP("MaskingController", "Hard Round"),
     QT_TRANSLATE_NOOP("MaskingController", "A clean, crisp edge"),
     Tip::Round, 0.95, 1.0, 0.0, 0.08, 1.0, 0.0, 1, 0.0, 0.0, true, false, 1.0},
    {"soft-pressure", QT_TRANSLATE_NOOP("MaskingController", "Soft Round Pressure"),
     QT_TRANSLATE_NOOP("MaskingController", "A pen's pressure sets both the size and how much it lays down"),
     Tip::Round, 0.0, 1.0, 0.0, 0.08, 1.0, 0.0, 1, 0.0, 0.0, true, true, 1.0},
    {"airbrush", QT_TRANSLATE_NOOP("MaskingController", "Airbrush"),
     QT_TRANSLATE_NOOP("MaskingController", "Speckles that build up the longer you go over them"),
     Tip::Spray, 0.0, 1.0, 0.0, 0.05, 0.10, 0.35, 3, 0.0, 0.0, false, false, 1.0},
    {"calligraphy", QT_TRANSLATE_NOOP("MaskingController", "Calligraphy"),
     QT_TRANSLATE_NOOP("MaskingController", "A flat nib: wide across, thin along"),
     Tip::Round, 0.9, 0.18, -45.0, 0.04, 1.0, 0.0, 1, 0.0, 0.0, false, false, 1.0},
    {"marker", QT_TRANSLATE_NOOP("MaskingController", "Marker"),
     QT_TRANSLATE_NOOP("MaskingController", "A square chisel tip with a touch of build-up"),
     Tip::Square, 0.95, 0.55, 0.0, 0.06, 0.85, 0.0, 1, 0.0, 0.0, false, false, 0.9},
    {"chalk", QT_TRANSLATE_NOOP("MaskingController", "Chalk"),
     QT_TRANSLATE_NOOP("MaskingController", "A grainy, crumbling edge"),
     Tip::Chalk, 0.55, 0.9, 0.0, 0.10, 0.85, 0.0, 1, 0.20, 1.0, true, false, 1.0},
    {"spatter", QT_TRANSLATE_NOOP("MaskingController", "Spatter"),
     QT_TRANSLATE_NOOP("MaskingController", "Flicked drops of different sizes"),
     Tip::Round, 0.5, 1.0, 0.0, 0.55, 0.9, 1.6, 4, 0.70, 0.0, false, false, 1.0},
    {"pencil", QT_TRANSLATE_NOOP("MaskingController", "Pencil"),
     QT_TRANSLATE_NOOP("MaskingController", "Hard and thin, for picking out small bits"),
     Tip::Round, 1.0, 1.0, 0.0, 0.04, 1.0, 0.0, 1, 0.10, 0.0, true, false, 1.0},
    // Dafin: a flat oil brush. Its bristles turn with the stroke and drag into streaks along it.
    {"oil-paint", QT_TRANSLATE_NOOP("MaskingController", "Oil Paint"),
     QT_TRANSLATE_NOOP("MaskingController", "A flat bristle brush: streaks that follow the stroke, as oil paint leaves them"),
     Tip::Bristle, 0.75, 0.32, 90.0, 0.03, 1.0, 0.0, 1, 0.0, 0.0, false, false, 1.0, true},
    // Dafin: a spray can, harder and denser than the airbrush, with a few drops thrown wide.
    {"spray-can", QT_TRANSLATE_NOOP("MaskingController", "Spray Can"),
     QT_TRANSLATE_NOOP("MaskingController", "A spray can: a dense cloud of droplets with some flying wide"),
     Tip::Spray, 0.3, 1.0, 0.0, 0.04, 0.45, 0.25, 4, 0.15, 0.0, false, false, 1.0},
};

} // namespace

QString MaskingController::brushTip() const
{
    return drift::masking::brushTipShapeToString(tip().shape);
}

void MaskingController::setBrushTip(const QString &name)
{
    const drift::masking::BrushTipShape shape = drift::masking::brushTipShapeFromString(name);
    if (shape == tip().shape)
        return;
    tip().shape = shape;
    emit brushSettingsChanged();
}

void MaskingController::setBrushRoundness(double roundness)
{
    const double clamped = std::clamp(roundness, 0.02, 1.0);
    if (clamped == tip().roundness)
        return;
    tip().roundness = clamped;
    emit brushSettingsChanged();
}

void MaskingController::setBrushAngle(double angle)
{
    // Kept in -180..180 so the dial and the number field agree on which way round it went.
    double wrapped = std::fmod(angle + 180.0, 360.0);
    if (wrapped < 0.0)
        wrapped += 360.0;
    wrapped -= 180.0;
    if (wrapped == tip().angle)
        return;
    tip().angle = wrapped;
    emit brushSettingsChanged();
}

void MaskingController::setBrushSpacing(double spacing)
{
    const double clamped = std::clamp(spacing, 0.01, 2.0);
    if (clamped == tip().spacing)
        return;
    tip().spacing = clamped;
    emit brushSettingsChanged();
}

void MaskingController::setBrushFlow(double flow)
{
    const double clamped = std::clamp(flow, 0.01, 1.0);
    if (clamped == tip().flow)
        return;
    tip().flow = clamped;
    emit brushSettingsChanged();
}

void MaskingController::setBrushScatter(double scatter)
{
    const double clamped = std::clamp(scatter, 0.0, 4.0);
    if (clamped == tip().scatter)
        return;
    tip().scatter = clamped;
    emit brushSettingsChanged();
}

void MaskingController::setBrushCount(int count)
{
    const int clamped = std::clamp(count, 1, 8);
    if (clamped == tip().count)
        return;
    tip().count = clamped;
    emit brushSettingsChanged();
}

void MaskingController::setBrushSizeJitter(double jitter)
{
    const double clamped = std::clamp(jitter, 0.0, 1.0);
    if (clamped == tip().sizeJitter)
        return;
    tip().sizeJitter = clamped;
    emit brushSettingsChanged();
}

void MaskingController::setBrushAngleJitter(double jitter)
{
    const double clamped = std::clamp(jitter, 0.0, 1.0);
    if (clamped == tip().angleJitter)
        return;
    tip().angleJitter = clamped;
    emit brushSettingsChanged();
}

void MaskingController::setBrushFollowDirection(bool on)
{
    if (on == tip().followDirection)
        return;
    tip().followDirection = on;
    emit brushSettingsChanged();
}

void MaskingController::setBrushSmoothing(double smoothing)
{
    const double clamped = std::clamp(smoothing, 0.0, 1.0);
    if (clamped == settings().smoothing)
        return;
    settings().smoothing = clamped;
    emit brushSettingsChanged();
}

void MaskingController::setBrushPressureOpacity(bool on)
{
    if (on == settings().pressureOpacity)
        return;
    settings().pressureOpacity = on;
    emit brushSettingsChanged();
}

void MaskingController::setBrushEraserOwnSettings(bool on)
{
    if (on == m_eraserOwnSettings)
        return;
    // Turning it on hands the Eraser what the Brush has, so the first thing it does is what it did
    // before; from then on the two drift apart.
    if (on)
        m_brush[1] = m_brush[0];
    m_eraserOwnSettings = on;
    emit brushSettingsChanged();
}

QString MaskingController::brushPreset() const
{
    for (const BrushPresetDef &preset : kBrushPresets) {
        drift::masking::BrushTip candidate;
        candidate.shape = preset.shape;
        candidate.hardness = preset.hardness;
        candidate.roundness = preset.roundness;
        candidate.angle = preset.angle;
        candidate.spacing = preset.spacing;
        candidate.flow = preset.flow;
        candidate.scatter = preset.scatter;
        candidate.count = preset.count;
        candidate.sizeJitter = preset.sizeJitter;
        candidate.angleJitter = preset.angleJitter;
        candidate.followDirection = preset.followDirection;
        if (candidate == tip() && preset.pressureSize == settings().pressureSize
            && preset.pressureOpacity == settings().pressureOpacity) {
            return QString::fromLatin1(preset.id);
        }
    }
    return {};
}

QVariantList MaskingController::brushPresets() const
{
    QVariantList out;
    for (const BrushPresetDef &preset : kBrushPresets) {
        out.append(QVariantMap{
            {QStringLiteral("id"), QString::fromLatin1(preset.id)},
            {QStringLiteral("name"), tr(preset.name)},
            {QStringLiteral("hint"), tr(preset.hint)},
        });
    }
    return out;
}

void MaskingController::applyBrushPreset(const QString &id)
{
    for (const BrushPresetDef &preset : kBrushPresets) {
        if (id != QLatin1String(preset.id))
            continue;
        BrushToolSettings &set = settings();
        set.tip.shape = preset.shape;
        set.tip.hardness = preset.hardness;
        set.tip.roundness = preset.roundness;
        set.tip.angle = preset.angle;
        set.tip.spacing = preset.spacing;
        set.tip.flow = preset.flow;
        set.tip.scatter = preset.scatter;
        set.tip.count = preset.count;
        set.tip.sizeJitter = preset.sizeJitter;
        set.tip.angleJitter = preset.angleJitter;
        set.tip.followDirection = preset.followDirection;
        set.pressureSize = preset.pressureSize;
        set.pressureOpacity = preset.pressureOpacity;
        set.opacity = preset.opacity;
        emit brushSettingsChanged();
        return;
    }
}

QString MaskingController::brushSample(int width, int height, const QString &presetId) const
{
    const int w = std::clamp(width, 8, 1024);
    const int h = std::clamp(height, 8, 512);
    drift::masking::BrushTip sampleTip = tip();
    double opacity = settings().opacity;
    if (!presetId.isEmpty()) {
        bool found = false;
        for (const BrushPresetDef &preset : kBrushPresets) {
            if (presetId != QLatin1String(preset.id))
                continue;
            sampleTip.shape = preset.shape;
            sampleTip.hardness = preset.hardness;
            sampleTip.roundness = preset.roundness;
            sampleTip.angle = preset.angle;
            sampleTip.spacing = preset.spacing;
            sampleTip.flow = preset.flow;
            sampleTip.scatter = preset.scatter;
            sampleTip.count = preset.count;
            sampleTip.sizeJitter = preset.sizeJitter;
            sampleTip.angleJitter = preset.angleJitter;
            sampleTip.followDirection = preset.followDirection;
            opacity = preset.opacity;
            found = true;
            break;
        }
        if (!found)
            return {};
    }

    // A preset's sample is drawn at a size that reads in a chip; the brush in hand is drawn at its
    // own size, capped so a huge brush does not fill the strip with one blob.
    const double radius = presetId.isEmpty()
                              ? std::clamp(settings().size * 320.0, 2.0, h * 0.42)
                              : h * 0.3;
    const QImage grey = drift::masking::brushSampleStroke(sampleTip, radius, opacity, w, h);

    // White where the brush covers, clear elsewhere, so the panel can lay it on any background.
    QImage rgba(grey.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < grey.height(); ++y) {
        const uchar *src = grey.constScanLine(y);
        auto *dst = reinterpret_cast<QRgb *>(rgba.scanLine(y));
        for (int x = 0; x < grey.width(); ++x)
            dst[x] = qRgba(src[x], src[x], src[x], src[x]);
    }

    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    if (!rgba.save(&buffer, "PNG"))
        return {};
    return QStringLiteral("data:image/png;base64,") + QString::fromLatin1(png.toBase64());
}

QVariantMap MaskingController::brushAnimation(int trackIndex, int clipIndex, bool onHost) const
{
    QVariantMap out{{QStringLiteral("has"), false}, {QStringLiteral("recorded"), false},
                    {QStringLiteral("animate"), false}, {QStringLiteral("duration"), 2.0},
                    {QStringLiteral("delay"), 0.0}, {QStringLiteral("reverse"), false}};
    if (!m_app->isValidClipIndex(trackIndex, clipIndex))
        return out;
    const QPair<int, int> brush = onHost ? hostBrushMask(trackIndex, clipIndex) : selectedBrushMask(trackIndex, clipIndex);
    if (brush.first < 0)
        return out;
    const drift::Mask &mask = m_app->m_project.tracks().at(brush.first).clips.at(brush.second).mask;
    out.insert(QStringLiteral("has"), true);
    out.insert(QStringLiteral("recorded"), mask.hasBrushRecording());
    out.insert(QStringLiteral("animate"), mask.brushAnimate);
    out.insert(QStringLiteral("duration"), drift::usToSeconds(mask.brushAnimDurationUs));
    out.insert(QStringLiteral("delay"), drift::usToSeconds(mask.brushAnimDelayUs));
    out.insert(QStringLiteral("reverse"), mask.brushAnimReverse);
    return out;
}

void MaskingController::setBrushAnimation(int trackIndex, int clipIndex, bool onHost, const QString &key,
                                          const QVariant &value)
{
    if (!m_app->isValidClipIndex(trackIndex, clipIndex))
        return;
    const QPair<int, int> brush = onHost ? hostBrushMask(trackIndex, clipIndex) : selectedBrushMask(trackIndex, clipIndex);
    if (brush.first < 0)
        return;
    drift::Mask mask = m_app->m_project.tracks().at(brush.first).clips.at(brush.second).mask;
    const drift::Mask was = mask;
    if (key == QLatin1String("animate"))
        mask.brushAnimate = value.toBool();
    else if (key == QLatin1String("duration"))
        mask.brushAnimDurationUs = drift::secondsToUs(std::clamp(value.toDouble(), 0.1, 600.0));
    else if (key == QLatin1String("delay"))
        mask.brushAnimDelayUs = drift::secondsToUs(std::clamp(value.toDouble(), 0.0, 600.0));
    else if (key == QLatin1String("reverse"))
        mask.brushAnimReverse = value.toBool();
    else
        return;
    if (mask == was)
        return;
    const drift::Project before = m_app->m_project;
    m_app->writeClipMask(brush.first, brush.second, mask);
    m_app->pushProjectEdit(before, tr("Brush animation"));
    m_app->finishEdit(tr("Brush animation changed"));
    emit brushAnimationChanged();
}

QVector<QVector<QPointF>> MaskingController::brushPatternPaths(const QString &pattern, const QString &direction,
                                                              const QSizeF &frame, double diameterPx)
{
    QVector<QVector<QPointF>> paths;
    const double w = frame.width();
    const double h = frame.height();
    if (w <= 0.0 || h <= 0.0 || diameterPx <= 0.0)
        return paths;
    const double d = diameterPx;
    // Passes overlap by a third of the brush, so the strips between them leave no gap.
    const double pitch = 0.68 * d;
    const double margin = 0.5 * d;
    const double step = std::max(1.0, d / 3.0);
    const bool horizontal = direction == QLatin1String("down") || direction == QLatin1String("up");
    const bool backwards = direction == QLatin1String("up") || direction == QLatin1String("left");

    // A hand is never quite straight: a slow, small wave along each pass.
    const auto wave = [d](double along, int pass) {
        return 0.06 * d * std::sin(along / (3.3 * d) * 2.0 * M_PI + pass * 1.7);
    };

    if (pattern == QLatin1String("sweep")) {
        // One pass through the middle, travelling `direction`.
        const bool across = direction == QLatin1String("right") || direction == QLatin1String("left");
        const double length = across ? w : h;
        QVector<QPointF> path;
        for (double a = -margin; a <= length + margin + 1e-9; a += step) {
            const double t = backwards ? length - a : a;
            const double off = wave(a, 0);
            path.append(across ? QPointF(t, h / 2.0 + off) : QPointF(w / 2.0 + off, t));
        }
        paths.append(path);
        return paths;
    }

    if (pattern == QLatin1String("spiral")) {
        // From the centre out until the corners are covered; right and down turn clockwise (on
        // screen, y down), left and up the other way.
        const double sign = backwards ? -1.0 : 1.0;
        const QPointF centre(w / 2.0, h / 2.0);
        const double reach = std::hypot(w, h) / 2.0 + margin;
        const double perTurn = pitch / (2.0 * M_PI);
        QVector<QPointF> path;
        double theta = 0.0;
        double radius = 0.0;
        while (radius <= reach) {
            path.append(centre + QPointF(std::cos(theta) * radius, sign * std::sin(theta) * radius));
            // About `step` of arc each time, however far out.
            theta += step / std::max(radius, d * 0.5);
            radius = perTurn * theta;
            // One stroke per turn, ending where the next begins: each stays well inside the
            // engine's dab budget however big the frame.
            if (theta > 2.0 * M_PI * (paths.size() + 1)) {
                path.append(centre + QPointF(std::cos(theta) * radius, sign * std::sin(theta) * radius));
                paths.append(path);
                path = {path.constLast()};
            }
        }
        if (path.size() > 1)
            paths.append(path);
        return paths;
    }

    // Zigzag: passes across the frame, back and forth, the painting moving `direction`.
    const double cross = horizontal ? h : w;  // the way the painting advances
    const double length = horizontal ? w : h; // each pass
    int pass = 0;
    for (double c = 0.35 * d; c - 0.35 * d < cross && pass < 200; c += pitch, ++pass) {
        const double at = backwards ? cross - c : c;
        const bool forth = pass % 2 == 0;
        QVector<QPointF> path;
        for (double a = -margin; a <= length + margin + 1e-9; a += step) {
            const double t = forth ? a : length - a;
            const double off = at + wave(a, pass);
            path.append(horizontal ? QPointF(t, off) : QPointF(off, t));
        }
        paths.append(path);
    }
    return paths;
}

bool MaskingController::brushPattern(int trackIndex, int clipIndex, bool onHost, const QString &pattern,
                                     const QString &direction)
{
    if (!isBrushTarget(trackIndex, clipIndex) || m_effectPaint || m_stroke.active)
        return false;
    // A cutout's frame fix is painted by hand on one frame, not by a pattern over the clip.
    if (selectedCutoutMask(trackIndex, clipIndex).first >= 0)
        return false;
    const QSizeF frame = brushFrameSize(trackIndex, clipIndex);
    if (frame.isEmpty())
        return false;

    BrushPreviewStroke brush;
    brush.erase = m_brushErase;
    applySettingsToStroke(brush);
    // A brush too small to cover the frame in a reasonable number of passes is widened to a
    // twenty-fifth of its shorter side.
    const double shorter = std::min(frame.width(), frame.height());
    brush.size = std::max(brush.size, shorter / 25.0 / frame.width());
    const double diameter = brush.size * frame.width();

    // Each path is a stroke of its own when it is long: the engine stops a single stroke at its dab
    // budget, and a spray's several dabs a step would hit it on a big frame.
    const double spacingPx = std::max(1.0, std::clamp(brush.tip.spacing, 0.01, 2.0) * diameter);
    const double dabsPerPx = std::clamp(brush.tip.count, 1, 8) / spacingPx;
    const double maxLength = 30000.0 / dabsPerPx;

    QVector<BrushPreviewStroke> strokes;
    for (const QVector<QPointF> &path : brushPatternPaths(pattern, direction, frame, diameter)) {
        BrushPreviewStroke stroke = brush;
        double length = 0.0;
        for (int i = 0; i < path.size(); ++i) {
            if (i > 0)
                length += QLineF(path.at(i - 1), path.at(i)).length();
            stroke.points.append(QPointF(path.at(i).x() / frame.width(), path.at(i).y() / frame.height()));
            stroke.pressures.append(1.0);
            if (length >= maxLength && i + 1 < path.size()) {
                strokes.append(stroke);
                stroke = brush;
                stroke.points = {QPointF(path.at(i).x() / frame.width(), path.at(i).y() / frame.height())};
                stroke.pressures = {1.0};
                length = 0.0;
            }
        }
        if (stroke.points.size() > 1)
            strokes.append(stroke);
    }
    if (strokes.isEmpty())
        return false;

    // The commit reads brushOnHost synchronously, as the Video tab's Fill does.
    const bool was = m_brushOnHost;
    m_brushOnHost = onHost;
    paintMaskStrokes(trackIndex, clipIndex, strokes, 0, tr("Brush pattern"));
    m_brushOnHost = was;
    return true;
}

void MaskingController::applySettingsToStroke(BrushPreviewStroke &stroke) const
{
    const BrushToolSettings &set = settingsFor(stroke.erase);
    stroke.pressureSize = set.pressureSize;
    stroke.pressureOpacity = set.pressureOpacity;
    stroke.size = set.size;
    stroke.opacity = set.opacity;
    stroke.tip = set.tip;
    // Kept in step so BrushStrokeItem and the older callers read the same hardness.
    stroke.hardness = set.tip.hardness;
}

const drift::MediaAsset *MaskingController::assetAt(int assetIndex) const
{
    const QString id = m_app->m_assetLibrary ? m_app->m_assetLibrary->assetIdAt(assetIndex) : QString{};
    return id.isEmpty() ? nullptr : m_app->m_project.asset(id);
}

QString MaskingController::assetMaskRole(int assetIndex) const
{
    const drift::MediaAsset *asset = assetAt(assetIndex);
    return asset ? asset->maskRole : QString{};
}

void MaskingController::setAssetMaskRole(int assetIndex, const QString &role)
{
    const bool knownRole = role.isEmpty() || role == QLatin1String("luma") || role == QLatin1String("alpha");
    if (!m_app->m_assetLibrary || !knownRole)
        return;

    const drift::Project before = m_app->m_project.detachedCopy();
    if (!m_app->m_assetLibrary->setAssetMaskRole(assetIndex, role))
        return;

    m_app->pushProjectEdit(before, tr("Use as mask"));
    m_app->finishEdit(tr("Mask source updated"));
}

void MaskingController::addAssetMaskToClip(int trackIndex, int clipIndex, int assetIndex)
{
    const drift::MediaAsset *asset = assetAt(assetIndex);
    if (!asset)
        return;

    const drift::Mask mask = mediaMask(asset->path, 0,
                                       asset->maskRole == QLatin1String("alpha")
                                           ? drift::MaskMediaChannel::Alpha
                                           : drift::MaskMediaChannel::Luma,
                                       asset->name);
    const drift::Project before = m_app->m_project;
    const drift::ClipRef added = drift::addLinkedMask(m_app->m_project, trackIndex, clipIndex, mask);
    if (added.trackIndex < 0)
        return;
    const QString addedId = m_app->m_project.tracks().at(added.trackIndex).clips.at(added.clipIndex).id;

    m_app->pushProjectEdit(before, tr("Add mask"));
    m_app->finishEdit(tr("Mask added"));
    m_app->selectClipById(addedId);
}

void MaskingController::addAssetLaneMask(int trackIndex, int assetIndex, double atSeconds)
{
    const drift::MediaAsset *asset = assetAt(assetIndex);
    if (!asset)
        return;

    const drift::Mask mask = mediaMask(asset->path, 0,
                                       asset->maskRole == QLatin1String("alpha")
                                           ? drift::MaskMediaChannel::Alpha
                                           : drift::MaskMediaChannel::Luma,
                                       asset->name);
    const drift::Project before = m_app->m_project;
    const drift::ClipRef added = drift::addLaneMask(m_app->m_project, trackIndex, mask,
                                                    drift::secondsToUs(atSeconds),
                                                    assetMaskDurationUs(assetIndex));
    if (added.trackIndex < 0)
        return;
    const QString addedId = m_app->m_project.tracks().at(added.trackIndex).clips.at(added.clipIndex).id;

    m_app->pushProjectEdit(before, tr("Add mask"));
    m_app->finishEdit(tr("Mask added"));
    m_app->selectClipById(addedId);
}

drift::TimeUs MaskingController::assetMaskDurationUs(int assetIndex) const
{
    const drift::MediaAsset *asset = assetAt(assetIndex);
    if (asset && asset->kind == drift::MediaKind::Video && asset->durationUs > 0)
        return asset->durationUs;
    return drift::imageClipDurationUs();
}

bool MaskingController::canConvertClipToMask(int trackIndex, int clipIndex) const
{
    const drift::Project &project = m_app->m_project;
    if (trackIndex < 0 || trackIndex >= project.tracks().size())
        return false;
    const QList<drift::Clip> &clips = project.tracks().at(trackIndex).clips;
    if (clipIndex < 0 || clipIndex >= clips.size())
        return false;
    const drift::Clip &clip = clips.at(clipIndex);
    if (clip.type != drift::ClipType::Video && clip.type != drift::ClipType::Image)
        return false;
    // The matte plays at 1x forward from srcIn, so a retimed clip would convert to different timing.
    if (clip.effectiveSpeed() != 1.0 || clip.reverse || clip.hasSpeedCurve())
        return false;
    return trackBelow(project, trackIndex) >= 0;
}

QString MaskingController::convertClipToMaskBlocker(int trackIndex, int clipIndex) const
{
    if (canConvertClipToMask(trackIndex, clipIndex))
        return {};
    const drift::Project &project = m_app->m_project;
    if (trackIndex < 0 || trackIndex >= project.tracks().size())
        return {};
    const QList<drift::Clip> &clips = project.tracks().at(trackIndex).clips;
    if (clipIndex < 0 || clipIndex >= clips.size())
        return {};
    const drift::Clip &clip = clips.at(clipIndex);
    if (clip.type != drift::ClipType::Video && clip.type != drift::ClipType::Image)
        return {};
    if (clip.effectiveSpeed() != 1.0 || clip.reverse || clip.hasSpeedCurve())
        return tr("Remove speed changes first");
    return tr("Needs a video track below");
}

void MaskingController::convertClipToMask(int trackIndex, int clipIndex)
{
    if (!canConvertClipToMask(trackIndex, clipIndex))
        return;

    const drift::Clip clip = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex);
    const drift::Mask mask = mediaMask(clip.path, clip.srcIn, drift::MaskMediaChannel::Luma, clip.name);

    const drift::Project before = m_app->m_project;
    removeClipWithPartners(m_app->m_project, trackIndex, clipIndex);
    const int matteTrack = trackBelow(m_app->m_project, trackIndex);
    const drift::ClipRef added = drift::addLaneMask(m_app->m_project, matteTrack, mask,
                                                    clip.timelineStart, clip.timelineDuration);
    if (added.trackIndex < 0)
        return;
    const QString addedId = m_app->m_project.tracks().at(added.trackIndex).clips.at(added.clipIndex).id;

    m_app->pushProjectEdit(before, tr("Convert to mask"));
    m_app->finishEdit(tr("Clip converted to mask"));
    m_app->selectClipById(addedId);
}

QString MaskingController::moveMaskToEffectLayer(const QString &maskAdjustmentId, const QString &effectId)
{
    drift::Project &project = m_app->m_project;
    int maskTrack = -1;
    int maskIndex = -1;
    if (!drift::mcpdetail::findClipById(project, maskAdjustmentId, &maskTrack, &maskIndex))
        return {};
    const drift::Clip pinned = project.tracks().at(maskTrack).clips.at(maskIndex);
    int hostTrack = -1;
    int hostIndex = -1;
    if (pinned.adjustmentKind != drift::AdjustmentKind::Mask || pinned.linkedClipId.isEmpty()
        || !drift::mcpdetail::findClipById(project, pinned.linkedClipId, &hostTrack, &hostIndex))
        return {};
    if (pinned.mask.isMedia()) {
        m_app->setLastMessage(tr("Cutouts can't be moved yet"), QStringLiteral("warning"));
        return {};
    }
    QString why;
    if (!m_app->effectFitsTrack(-1, effectId, &why)) {
        m_app->setLastMessage(why, QStringLiteral("warning"));
        return {};
    }
    const drift::Clip host = project.tracks().at(hostTrack).clips.at(hostIndex);

    const drift::Project before = project;
    drift::Clip layer = m_app->buildAdjustmentClip(effectId, host.timelineStart, host.timelineDuration);
    const QString layerId = layer.id;

    drift::Mask mask = pinned.mask;
    const drift::TimeUs rest = qBound(host.timelineStart, m_app->m_playheadUs, host.timelineEnd() - 1);
    const auto canvasPoint = [&](drift::TimeUs at, QPointF p) {
        return drift::hostFrameToCanvas(project, host, at, p);
    };

    const QPointF centre = canvasPoint(rest, QPointF(pinned.mask.valueAt(QStringLiteral("x"), rest - pinned.timelineStart),
                                                     pinned.mask.valueAt(QStringLiteral("y"), rest - pinned.timelineStart)));
    const QSizeF size = drift::hostFrameSizeToCanvas(
        project, host, rest,
        QSizeF(pinned.mask.valueAt(QStringLiteral("w"), rest - pinned.timelineStart),
               pinned.mask.valueAt(QStringLiteral("h"), rest - pinned.timelineStart)));
    mask.x = centre.x();
    mask.y = centre.y();
    mask.w = size.width();
    mask.h = size.height();

    const bool animated = std::any_of(pinned.mask.keyframes.begin(), pinned.mask.keyframes.end(),
                                      [](const drift::KeyframeTrack<double> &k) { return !k.isEmpty(); });
    if (animated) {
        QSet<drift::TimeUs> centreKeys;
        QSet<drift::TimeUs> sizeKeys;
        for (const QString &key : {QStringLiteral("x"), QStringLiteral("y")}) {
            for (auto it = pinned.mask.keyframes.value(key).keyframes().constBegin();
                 it != pinned.mask.keyframes.value(key).keyframes().constEnd(); ++it)
                centreKeys.insert(it.key());
        }
        for (const QString &key : {QStringLiteral("w"), QStringLiteral("h")}) {
            for (auto it = pinned.mask.keyframes.value(key).keyframes().constBegin();
                 it != pinned.mask.keyframes.value(key).keyframes().constEnd(); ++it)
                sizeKeys.insert(it.key());
        }
        for (const drift::TimeUs t : std::as_const(centreKeys)) {
            const QPointF p = canvasPoint(host.timelineStart + t,
                                          QPointF(pinned.mask.valueAt(QStringLiteral("x"), t),
                                                  pinned.mask.valueAt(QStringLiteral("y"), t)));
            mask.keyframes[QStringLiteral("x")].setKeyframe(t, p.x());
            mask.keyframes[QStringLiteral("y")].setKeyframe(t, p.y());
        }
        for (const drift::TimeUs t : std::as_const(sizeKeys)) {
            const QSizeF s = drift::hostFrameSizeToCanvas(project, host, host.timelineStart + t,
                                                          QSizeF(pinned.mask.valueAt(QStringLiteral("w"), t),
                                                                 pinned.mask.valueAt(QStringLiteral("h"), t)));
            mask.keyframes[QStringLiteral("w")].setKeyframe(t, s.width());
            mask.keyframes[QStringLiteral("h")].setKeyframe(t, s.height());
        }
    }

    for (QPointF &p : mask.points)
        p = canvasPoint(rest, p);
    for (auto it = mask.pathKeys.begin(); it != mask.pathKeys.end(); ++it) {
        for (QPointF &p : it.value())
            p = canvasPoint(host.timelineStart + it.key(), p);
    }

    layer.mask = mask;
    const int at = drift::insertTrackAboveForClipType(project, hostTrack, drift::ClipType::Adjustment);
    project.tracks()[at].clips.append(layer);

    m_app->m_tracking->retargetMask(maskAdjustmentId, layerId);

    int removeTrack = -1;
    int removeIndex = -1;
    if (drift::mcpdetail::findClipById(project, maskAdjustmentId, &removeTrack, &removeIndex))
        removeClipWithPartners(project, removeTrack, removeIndex);

    m_app->pushProjectEdit(before, tr("Blur area"));
    m_app->finishEdit(tr("Mask moved to an effect layer"));
    m_app->selectClipById(layerId);
    return layerId;
}

QVariantMap MaskingController::maskTarget() const
{
    const drift::Project &project = m_app->m_project;
    const int trackIndex = m_app->m_selectedTrack;
    const int clipIndex = m_app->m_selectedClip;
    if (!m_app->isValidClipIndex(trackIndex, clipIndex))
        return targetMap(QStringLiteral("none"), -1, -1, {});

    const drift::Track &track = project.tracks().at(trackIndex);
    const drift::Clip &clip = track.clips.at(clipIndex);
    if (clip.type != drift::ClipType::Adjustment) {
        if (track.type != drift::TrackType::Video || !holdsPicture(clip))
            return targetMap(QStringLiteral("none"), -1, -1, {});
        return targetMap(QStringLiteral("clip"), trackIndex, clipIndex, clip.name);
    }

    if (track.isAdjustmentLane()) {
        // Dafin: while a brush effect is being painted, the adjustment carrying its stack resolves
        // to the clip under it just as a mask adjustment does, so the brush overlay has a frame to
        // paint in while the Effects tab stays open on the stack.
        const bool paintedStack = m_effectPaint && clip.id == m_effectHostId
                                  && clip.adjustmentKind == drift::AdjustmentKind::VideoEffects;
        if (clip.adjustmentKind != drift::AdjustmentKind::Mask && !paintedStack)
            return targetMap(QStringLiteral("none"), -1, -1, {});
        const int parent = drift::adjustmentLaneParentIndex(project, trackIndex);
        if (parent < 0)
            return targetMap(QStringLiteral("none"), -1, -1, {});
        const drift::Track &host = project.tracks().at(parent);
        if (!clip.linkedClipId.isEmpty()) {
            for (int c = 0; c < host.clips.size(); ++c) {
                if (host.clips.at(c).id == clip.linkedClipId)
                    return targetMap(QStringLiteral("clip"), parent, c, host.clips.at(c).name);
            }
            return targetMap(QStringLiteral("none"), -1, -1, {});
        }
        for (int c = 0; c < host.clips.size(); ++c) {
            const drift::Clip &media = host.clips.at(c);
            if (media.type != drift::ClipType::Adjustment && media.containsTime(m_app->m_playheadUs))
                return targetMap(QStringLiteral("clip"), parent, c, media.name);
        }
        return targetMap(QStringLiteral("none"), -1, -1, {});
    }

    if (clip.adjustmentKind != drift::AdjustmentKind::Mask
        && clip.adjustmentKind != drift::AdjustmentKind::VideoEffects) {
        return targetMap(QStringLiteral("none"), -1, -1, {});
    }
    return targetMap(QStringLiteral("adjustment"), trackIndex, clipIndex, maskLabel(clip.mask));
}

QVariantList MaskingController::maskStack(int trackIndex, int clipIndex) const
{
    const drift::Project &project = m_app->m_project;
    QVariantList out;
    if (!m_app->isValidClipIndex(trackIndex, clipIndex))
        return out;
    const drift::Clip &target = project.tracks().at(trackIndex).clips.at(clipIndex);

    const auto entry = [this](const drift::Clip &adjustment, int t, int c, bool pinned) {
        const drift::Mask &mask = adjustment.mask;
        const bool selected = t == m_app->m_selectedTrack && c == m_app->m_selectedClip;
        return QVariantMap{
            {QStringLiteral("track"), t},
            {QStringLiteral("clip"), c},
            {QStringLiteral("id"), adjustment.id},
            {QStringLiteral("name"), maskLabel(mask)},
            {QStringLiteral("shape"), drift::maskShapeToString(mask.shape)},
            {QStringLiteral("op"), drift::maskOpToString(mask.op)},
            {QStringLiteral("invert"), mask.invert},
            {QStringLiteral("enabled"), mask.enabled},
            {QStringLiteral("feather"), mask.feather},
            {QStringLiteral("mediaChannel"), drift::maskMediaChannelToString(mask.mediaChannel)},
            {QStringLiteral("isMedia"), mask.isMedia()},
            {QStringLiteral("mediaSource"), mediaSourceKind(mask)},
            {QStringLiteral("pinned"), pinned},
            {QStringLiteral("pathAnimated"), !mask.pathKeys.isEmpty()},
            {QStringLiteral("pathKeyCount"), int(mask.pathKeys.size())},
            {QStringLiteral("selected"), selected},
        };
    };

    if (target.type != drift::ClipType::Adjustment) {
        for (const int laneIndex : drift::adjustmentLaneIndexes(project, trackIndex)) {
            const drift::Track &lane = project.tracks().at(laneIndex);
            for (int c = 0; c < lane.clips.size(); ++c) {
                const drift::Clip &adjustment = lane.clips.at(c);
                if (adjustment.adjustmentKind != drift::AdjustmentKind::Mask)
                    continue;
                const bool pinned = !adjustment.linkedClipId.isEmpty() && adjustment.linkedClipId == target.id;
                const bool unpinnedOverlap = adjustment.linkedClipId.isEmpty()
                                             && adjustment.timelineStart < target.timelineEnd()
                                             && adjustment.timelineEnd() > target.timelineStart;
                if (pinned || unpinnedOverlap)
                    out.append(entry(adjustment, laneIndex, c, pinned));
            }
        }
        return out;
    }

    if (target.mask.shape != drift::MaskShape::None)
        out.append(entry(target, trackIndex, clipIndex, false));
    return out;
}

void MaskingController::addShapeMask(int trackIndex, int clipIndex, const QString &shape, double x, double y,
                                     double w, double h)
{
    if (!m_app->isValidClipIndex(trackIndex, clipIndex))
        return;
    if (shape != QLatin1String("rectangle") && shape != QLatin1String("ellipse"))
        return;

    drift::Mask mask = m_app->maskFromCatalogId(shape);
    mask.x = x;
    mask.y = y;
    mask.w = std::max(0.01, w);
    mask.h = std::max(0.01, h);

    const drift::Project before = m_app->m_project;
    if (m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).type == drift::ClipType::Adjustment) {
        // Assigned directly: writeClipMask would carry the replaced mask's keyframes onto the new one.
        m_app->m_project.tracks()[trackIndex].clips[clipIndex].mask = mask;
        m_app->pushProjectEdit(before, tr("Draw mask"));
        m_app->finishEdit(tr("Mask added"));
        return;
    }

    const drift::ClipRef added = drift::addLinkedMask(m_app->m_project, trackIndex, clipIndex, mask);
    if (added.trackIndex < 0)
        return;
    const QString addedId = m_app->m_project.tracks().at(added.trackIndex).clips.at(added.clipIndex).id;

    m_app->pushProjectEdit(before, tr("Draw mask"));
    m_app->finishEdit(tr("Mask added"));
    m_app->selectClipById(addedId);
}

void MaskingController::brushStroke(int trackIndex, int clipIndex, const QVariantList &points, bool erase)
{
    if (!isBrushTarget(trackIndex, clipIndex) || points.isEmpty())
        return;

    BrushPreviewStroke stroke;
    stroke.points = verticesFrom(points);
    stroke.pressures = QVector<double>(stroke.points.size(), 1.0);
    stroke.erase = erase;
    applySettingsToStroke(stroke);
    paintStroke(trackIndex, clipIndex, stroke, 0);
}

void MaskingController::paintStroke(int trackIndex, int clipIndex, const BrushPreviewStroke &stroke,
                                    quint64 strokeSeq)
{
    // Dafin: a brush effect is being painted, so the stroke goes into that effect's own matte
    // rather than into a mask. Only on the clip it was started on: the overlay paints whatever is
    // selected, and the selection can move while a stroke is in the air.
    if (m_effectPaint) {
        const QPair<int, int> painted = effectPaintClip();
        if (painted.first == trackIndex && painted.second == clipIndex) {
            paintEffectStroke(trackIndex, clipIndex, stroke, strokeSeq);
            return;
        }
        // The selection moved to another clip while painting was on. Painting a mask there
        // instead would be a surprise, so the stroke is dropped and the brush let go.
        dropPendingStroke(strokeSeq);
        endEffectPaint();
        return;
    }

    const QPair<int, int> cutout = selectedCutoutMask(trackIndex, clipIndex);
    if (cutout.first >= 0) {
        paintCutoutPatch(m_app->m_project.tracks().at(cutout.first).clips.at(cutout.second).id, stroke, strokeSeq);
        return;
    }
    paintMaskStrokes(trackIndex, clipIndex, {stroke}, strokeSeq, tr("Brush stroke"));
}

void MaskingController::paintMaskStrokes(int trackIndex, int clipIndex, const QVector<BrushPreviewStroke> &strokes,
                                         quint64 strokeSeq, const QString &undoText)
{
    if (strokes.isEmpty())
        return;
    const BrushPreviewStroke &stroke = strokes.constFirst();
    bool fromMemory = false;
    QImage image = brushImage(trackIndex, clipIndex, &fromMemory);
    const QSizeF frame = brushFrameSize(trackIndex, clipIndex);

    // Dafin: the Eraser takes the clip away where it is dragged, so on a clip with no painted
    // matte yet it has to start from the whole clip showing. It used to start from an empty one,
    // so the first erase stroke saved an all-black matte and the clip disappeared outright — the
    // "Erase wipes the whole clip" everyone hit before they had painted anything.
    if (stroke.erase && !fromMemory && selectedBrushMask(trackIndex, clipIndex).first < 0)
        image.fill(255);

    // Dafin: strokes are normalized to the clip's frame, but a brush matte sits in its mask's own
    // rect, which the Video tab's sliders (or a fill made when the rect was smaller) can shrink,
    // move or turn. Painting straight into the matte then put every dab off the cursor, scaled
    // toward the rect's corner. A still rect is redrawn into the whole frame once (the mask goes
    // back to full frame when the save lands); an animated one (a tracker driving it) keeps its
    // rect and the stroke is carried into it instead.
    drift::masking::MatteSpace space = drift::masking::MatteSpace::fullFrame(frame, image.size());
    bool resetGeometry = fromMemory && m_brushResetPending;
    // The matte was redrawn into the whole frame just now: the old recording no longer lines up.
    bool rebaked = false;
    const QPair<int, int> brush = selectedBrushMask(trackIndex, clipIndex);
    if (!resetGeometry && brush.first >= 0) {
        const drift::Clip &adjustment = m_app->m_project.tracks().at(brush.first).clips.at(brush.second);
        const drift::Mask resolved = adjustment.mask.isAnimated()
                                         ? adjustment.mask.resolvedAt(m_app->m_playheadUs - adjustment.timelineStart)
                                         : adjustment.mask;
        const drift::masking::MatteSpace placed = drift::masking::MatteSpace::of(resolved, frame, image.size());
        if (!placed.coversFrame()) {
            bool rectAnimated = false;
            for (const QString &key : {QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("w"),
                                       QStringLiteral("h"), QStringLiteral("rotation")})
                rectAnimated = rectAnimated || !adjustment.mask.keyframes.value(key).isEmpty();
            if (rectAnimated) {
                space = placed;
            } else {
                image = drift::masking::matteInFullFrame(image, placed, brushMatteSize(trackIndex, clipIndex));
                space = drift::masking::MatteSpace::fullFrame(frame, image.size());
                resetGeometry = true;
                rebaked = true;
            }
        }
    }

    // Dafin: every stroke is recorded as well as painted, so the mask can play its strokes back
    // (Mask::brushOrderPath) whenever the user asks, including for strokes painted before.
    BrushRecordingSave recording = brushRecordingFor(trackIndex, clipIndex, fromMemory, image, rebaked);

    int index = 0;
    for (const BrushPreviewStroke &each : strokes) {
        QVector<QPointF> pixels;
        QVector<double> radii;
        pixels.reserve(each.points.size());
        radii.reserve(each.points.size());
        // The brush size is a share of the frame's width: the dab is that many frame pixels across
        // on screen, whatever the matte's resolution or rect.
        const double radiusFramePx = each.size * frame.width() / 2.0;
        for (int i = 0; i < each.points.size(); ++i) {
            pixels.append(space.toMatte(each.points.at(i)));
            radii.append(radiusFramePx * space.matteScale()
                         * brushPressureScale(each.pressures.value(i, 1.0), each.pressureSize));
        }
        drift::masking::BrushStrokeTrace trace;
        drift::masking::paintBrushStroke(image, pixels, radii, each.tip, each.opacity, each.erase,
                                         brushStrokePressures(each), quint32(each.seq) + 1U + quint32(index++),
                                         recording.order.isNull() ? nullptr : &trace);
        if (!recording.order.isNull() && recording.order.size() == image.size()) {
            drift::brushreveal::Recording merged{recording.order, recording.length};
            drift::brushreveal::addStroke(merged, trace.reached, trace.length);
            recording.order = merged.order;
            recording.length = merged.length;
        }
    }
    commitBrushMatte(trackIndex, clipIndex, image, undoText, strokeSeq, resetGeometry, recording);
}

const BrushPreviewStroke *MaskingController::previewStroke(int index) const
{
    if (index < 0)
        return m_stroke.active ? &m_stroke.preview : nullptr;
    return index < m_pendingStrokes.size() ? &m_pendingStrokes.at(index) : nullptr;
}

QString MaskingController::clipIdAt(int trackIndex, int clipIndex) const
{
    return m_app->isValidClipIndex(trackIndex, clipIndex)
               ? m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).id
               : QString();
}

bool MaskingController::strokeBegin(const QString &clipId, double x, double y, double frameW, double frameH,
                                    bool erase, double pressure)
{
    strokeCancel();
    bool target = false;
    const QList<drift::Track> &tracks = m_app->m_project.tracks();
    for (int t = 0; t < tracks.size() && !target; ++t) {
        for (int c = 0; c < tracks.at(t).clips.size(); ++c) {
            if (tracks.at(t).clips.at(c).id == clipId) {
                target = isBrushTarget(t, c);
                break;
            }
        }
    }
    if (!target)
        return false;
    m_stroke = LiveStroke();
    m_stroke.active = true;
    m_stroke.clipId = clipId;
    m_stroke.frameW = std::max(1.0, frameW);
    m_stroke.frameH = std::max(1.0, frameH);
    m_stroke.raw = QPointF(x, y);
    BrushPreviewStroke &p = m_stroke.preview;
    p.erase = erase;
    applySettingsToStroke(p);
    p.points.append(QPointF(x / m_stroke.frameW, y / m_stroke.frameH));
    p.pressures.append(pressure);
    emit strokePreviewChanged();
    return true;
}

void MaskingController::strokeAdd(double x, double y, double pressure)
{
    if (!m_stroke.active)
        return;
    BrushPreviewStroke &p = m_stroke.preview;
    m_stroke.raw = QPointF(x, y);
    const QPointF last(p.points.constLast().x() * m_stroke.frameW,
                       p.points.constLast().y() * m_stroke.frameH);
    // Dafin (Photoshop's Smoothing): the line is pulled along behind the pointer rather than
    // following every tremor of it. At 0 it lands exactly where the pointer is, as before.
    const double smoothing = settingsFor(p.erase).smoothing;
    const double pull = std::clamp(1.0 - 0.92 * smoothing, 0.08, 1.0);
    const QPointF next = last + (QPointF(x, y) - last) * pull;
    const double moved = std::hypot(next.x() - last.x(), next.y() - last.y());
    if (moved < (smoothing > 0.0 ? 0.5 : 2.0))
        return;
    p.points.append(QPointF(next.x() / m_stroke.frameW, next.y() / m_stroke.frameH));
    p.pressures.append(pressure);
    emit strokePreviewChanged();
}

void MaskingController::strokeEnd()
{
    if (!m_stroke.active)
        return;
    BrushPreviewStroke stroke = std::move(m_stroke.preview);
    // A smoothed line lags behind the pointer, so it is walked the rest of the way to where the
    // button was let go: the stroke ends under the cursor, as Photoshop's smoothing catch-up does.
    if (settingsFor(stroke.erase).smoothing > 0.0 && !stroke.points.isEmpty()) {
        const QPointF end(m_stroke.raw.x() / m_stroke.frameW, m_stroke.raw.y() / m_stroke.frameH);
        if (end != stroke.points.constLast()) {
            stroke.points.append(end);
            stroke.pressures.append(stroke.pressures.isEmpty() ? 1.0 : stroke.pressures.constLast());
        }
    }
    const QString clipId = m_stroke.clipId;
    m_stroke = LiveStroke();

    int trackIndex = -1;
    int clipIndex = -1;
    const QList<drift::Track> &tracks = m_app->m_project.tracks();
    for (int t = 0; t < tracks.size() && trackIndex < 0; ++t) {
        for (int c = 0; c < tracks.at(t).clips.size(); ++c) {
            if (tracks.at(t).clips.at(c).id == clipId) {
                trackIndex = t;
                clipIndex = c;
                break;
            }
        }
    }
    if (trackIndex < 0 || !isBrushTarget(trackIndex, clipIndex)) {
        emit strokePreviewChanged();
        return;
    }
    stroke.seq = m_nextStrokeSeq++;
    m_pendingStrokes.append(stroke);
    emit strokePreviewChanged();
    paintStroke(trackIndex, clipIndex, stroke, stroke.seq);
}

void MaskingController::strokeCancel()
{
    if (!m_stroke.active)
        return;
    m_stroke = LiveStroke();
    emit strokePreviewChanged();
}

void MaskingController::clearStrokePreview()
{
    if (m_pendingStrokes.isEmpty())
        return;
    m_pendingStrokes.clear();
    emit strokePreviewChanged();
}

bool MaskingController::hasSelectedBrushMask(int trackIndex, int clipIndex) const
{
    if (!isBrushTarget(trackIndex, clipIndex))
        return false;
    return selectedBrushMask(trackIndex, clipIndex).first >= 0;
}

void MaskingController::brushFill(int trackIndex, int clipIndex, bool clear)
{
    if (!isBrushTarget(trackIndex, clipIndex))
        return;
    // Clearing a mask that does not exist would create one that hides the whole clip.
    if (clear && !hasSelectedBrushMask(trackIndex, clipIndex))
        return;

    // Dafin: in the whole frame, and the mask's rect goes back to it, so Fill shows the whole clip
    // (filling a shrunk rect left a strip uncovered along its edges).
    QImage image(brushMatteSize(trackIndex, clipIndex), QImage::Format_Grayscale8);
    image.fill(clear ? 0 : 255);
    // Dafin: the matte starts over, and so does its stroke recording.
    BrushRecordingSave recording;
    recording.clear = true;
    commitBrushMatte(trackIndex, clipIndex, image, clear ? tr("Clear mask") : tr("Fill mask"), 0,
                     /*resetGeometry=*/true, recording);
}

// ---------------------------------------------------------------------------------------------
// Dafin: painting a brush effect's own matte.
//
// A brush effect (Blur / Lighten / Darken Brush) carries its painted area as an "image" parameter
// of that one effect instance, named by "paints" in its package. That is why several of them can
// sit on one clip and look different: a mask-scoped effect would read the clip's whole mask stack,
// which every such effect on the clip shares. The matte is a gray PNG the size of the clip's frame
// — the same file a brush mask uses, painted by the same code — and the compositor binds it as an
// ordinary sampler parameter, so preview and export are the same path and keyframes, undo and the
// project file need nothing new.
// ---------------------------------------------------------------------------------------------

void MaskingController::dropPendingStroke(quint64 strokeSeq)
{
    for (int i = 0; strokeSeq != 0 && i < m_pendingStrokes.size(); ++i) {
        if (m_pendingStrokes.at(i).seq == strokeSeq) {
            m_pendingStrokes.removeAt(i);
            break;
        }
    }
    emit strokePreviewChanged();
}

QPair<int, int> MaskingController::effectPaintHost() const
{
    int trackIndex = -1;
    int clipIndex = -1;
    if (m_effectHostId.isEmpty()
        || !drift::mcpdetail::findClipById(m_app->m_project, m_effectHostId, &trackIndex, &clipIndex)) {
        return {-1, -1};
    }
    return {trackIndex, clipIndex};
}

QPair<int, int> MaskingController::effectPaintClip() const
{
    int trackIndex = -1;
    int clipIndex = -1;
    if (m_effectClipId.isEmpty()
        || !drift::mcpdetail::findClipById(m_app->m_project, m_effectClipId, &trackIndex, &clipIndex)) {
        return {-1, -1};
    }
    return {trackIndex, clipIndex};
}

const drift::Effect *MaskingController::paintedEffect() const
{
    const QPair<int, int> host = effectPaintHost();
    if (host.first < 0 || m_effectIndex < 0)
        return nullptr;
    const drift::Clip &clip = m_app->m_project.tracks().at(host.first).clips.at(host.second);
    if (m_effectIndex >= clip.effects.size()
        || clip.effects.at(m_effectIndex).catalogId != m_effectCatalogId) {
        return nullptr;
    }
    return &clip.effects.at(m_effectIndex);
}

QString MaskingController::paintedMatteKey() const
{
    const drift::Effect *effect = paintedEffect();
    if (!effect)
        return {};
    const EffectPresetEntry *def = effectDefForId(effect->catalogId);
    return def ? def->brushMatteParam : QString();
}

bool MaskingController::paintingEffect(int effectIndex) const
{
    return m_effectPaint && effectIndex >= 0 && effectIndex == m_effectIndex;
}

bool MaskingController::beginEffectPaint(int trackIndex, int clipIndex, int effectIndex)
{
    if (!m_app->isValidClipIndex(trackIndex, clipIndex) || effectIndex < 0)
        return false;

    // The stack lives on the VideoEffects adjustment pinned to the clip, so an index from the
    // Effects tab is an index into that; the media clip under it is what the matte covers.
    int hostTrack = trackIndex;
    int hostClip = clipIndex;
    if (!m_app->redirectToEffectHost(&hostTrack, &hostClip, drift::AdjustmentKind::VideoEffects,
                                     /*create=*/false)) {
        return false;
    }
    const drift::Clip &host = m_app->m_project.tracks().at(hostTrack).clips.at(hostClip);
    if (effectIndex >= host.effects.size())
        return false;
    const EffectPresetEntry *def = effectDefForId(host.effects.at(effectIndex).catalogId);
    if (!def || def->brushMatteParam.isEmpty())
        return false;

    const drift::ClipRef media = m_app->sourceClipRef(hostTrack, hostClip);
    if (media.trackIndex < 0 || !isBrushTarget(media.trackIndex, media.clipIndex))
        return false;

    strokeCancel();
    m_effectHostId = host.id;
    m_effectClipId = m_app->m_project.tracks().at(media.trackIndex).clips.at(media.clipIndex).id;
    m_effectIndex = effectIndex;
    m_effectCatalogId = host.effects.at(effectIndex).catalogId;
    m_effectPaint = true;
    emit effectPaintChanged();
    // The brush overlay, under its own tool name so picking a mask tool turns this off.
    if (m_app->preview())
        m_app->preview()->setMaskingTool(QStringLiteral("effectBrush"));
    return true;
}

void MaskingController::endEffectPaint()
{
    if (!m_effectPaint)
        return;
    strokeCancel();
    m_effectPaint = false;
    m_effectHostId.clear();
    m_effectClipId.clear();
    m_effectIndex = -1;
    m_effectCatalogId.clear();
    emit effectPaintChanged();
    if (m_app->preview() && m_app->preview()->maskingTool() == QLatin1String("effectBrush"))
        m_app->preview()->setMaskingTool(QString());
}

QImage MaskingController::effectMatte(int trackIndex, int clipIndex) const
{
    const QString key = m_effectHostId + QLatin1Char('#') + QString::number(m_effectIndex);
    // Saves in flight mean the effect's parameter still names an older file, so m_fxImage is the
    // only up-to-date copy; it is also the only copy before the first save.
    if ((m_fxSavesInFlight > 0 || m_fxSaveFailed) && !m_fxImage.isNull() && m_fxKey == key)
        return m_fxImage;

    const drift::Effect *effect = paintedEffect();
    const QString matteKey = paintedMatteKey();
    const QString path = effect && !matteKey.isEmpty()
                             ? effect->parameters.value(matteKey).toString()
                             : QString();
    if (!path.isEmpty()) {
        QImage image(path);
        if (!image.isNull())
            return image.convertToFormat(QImage::Format_Grayscale8);
    }
    QImage blank(brushMatteSize(trackIndex, clipIndex), QImage::Format_Grayscale8);
    blank.fill(0);
    return blank;
}

void MaskingController::paintEffectStroke(int trackIndex, int clipIndex, const BrushPreviewStroke &stroke,
                                          quint64 strokeSeq)
{
    if (paintedMatteKey().isEmpty()) {
        // The effect was removed or reordered under the brush: drop the stroke rather than
        // leaving its preview on screen or landing it on whatever sits at that index now.
        dropPendingStroke(strokeSeq);
        endEffectPaint();
        return;
    }

    QImage image = effectMatte(trackIndex, clipIndex);
    const QSizeF frame = brushFrameSize(trackIndex, clipIndex);
    // The matte always covers the whole frame — nothing moves it, as a mask's rect can be moved —
    // so the stroke maps straight across and the dab is the ring's size in frame pixels.
    const drift::masking::MatteSpace space = drift::masking::MatteSpace::fullFrame(frame, image.size());
    const double radiusFramePx = stroke.size * frame.width() / 2.0;

    QVector<QPointF> pixels;
    QVector<double> radii;
    pixels.reserve(stroke.points.size());
    radii.reserve(stroke.points.size());
    for (int i = 0; i < stroke.points.size(); ++i) {
        pixels.append(space.toMatte(stroke.points.at(i)));
        radii.append(radiusFramePx * space.matteScale()
                     * brushPressureScale(stroke.pressures.value(i, 1.0), stroke.pressureSize));
    }
    drift::masking::paintBrushStroke(image, pixels, radii, stroke.tip, stroke.opacity, stroke.erase,
                                     brushStrokePressures(stroke), quint32(stroke.seq) + 1U);
    commitEffectMatte(trackIndex, clipIndex, image, tr("Brush stroke"), strokeSeq);
}

void MaskingController::effectBrushFill(bool clear)
{
    const QPair<int, int> clip = effectPaintClip();
    if (!m_effectPaint || clip.first < 0 || paintedMatteKey().isEmpty())
        return;
    QImage image(brushMatteSize(clip.first, clip.second), QImage::Format_Grayscale8);
    image.fill(clear ? 0 : 255);
    commitEffectMatte(clip.first, clip.second, image,
                      clear ? tr("Clear painted area") : tr("Fill painted area"), 0);
}

void MaskingController::commitEffectMatte(int trackIndex, int clipIndex, const QImage &image,
                                          const QString &undoText, quint64 strokeSeq)
{
    Q_UNUSED(trackIndex);
    Q_UNUSED(clipIndex);
    const QString path = QDir(drift::matteCacheDir())
                             .filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".png"));
    m_fxImage = image;
    m_fxKey = m_effectHostId + QLatin1Char('#') + QString::number(m_effectIndex);
    m_fxPendingPath = path;
    m_fxSaveFailed = false;
    m_sessionBrushMattes.insert(QFileInfo(path).absoluteFilePath());
    ++m_fxSavesInFlight;
    setBrushSavesInFlight(m_brushSavesInFlight + 1);
    // The same single-thread pool as the mask brush, so saves land in stroke order and
    // waitForBrushSaves (which undo waits on) covers these too.
    (void)QtConcurrent::run(&m_brushPool, [this, image, path, undoText, strokeSeq] {
        const bool ok = image.convertToFormat(QImage::Format_Grayscale8).save(path, "PNG");
        QMetaObject::invokeMethod(this, [this, ok, path, undoText, strokeSeq] {
            finishEffectSave(ok, path, undoText, strokeSeq);
        }, Qt::QueuedConnection);
    });
}

void MaskingController::finishEffectSave(bool ok, const QString &path, const QString &undoText,
                                         quint64 strokeSeq)
{
    setBrushSavesInFlight(m_brushSavesInFlight - 1);
    m_fxSavesInFlight = std::max(0, m_fxSavesInFlight - 1);
    const auto applied = qScopeGuard([this, strokeSeq] {
        for (int i = 0; strokeSeq != 0 && i < m_pendingStrokes.size(); ++i) {
            if (m_pendingStrokes.at(i).seq == strokeSeq) {
                m_pendingStrokes.removeAt(i);
                break;
            }
        }
        emit strokePreviewChanged();
        emit brushApplied(m_effectClipId);
    });

    if (!ok) {
        // The strokes are still in m_fxImage, so the next save writes them out again.
        m_fxSaveFailed = true;
        m_app->setLastMessage(tr("Could not save the painted area"), QStringLiteral("warning"));
        return;
    }
    const QPair<int, int> host = effectPaintHost();
    const QString key = paintedMatteKey();
    if (host.first < 0 || key.isEmpty())
        return;

    // The copy comes first: the reference below writes into the project's own data, which the
    // copy must not be sharing by then.
    const drift::Project before = m_app->m_project;
    drift::Clip &clip = m_app->m_project.tracks()[host.first].clips[host.second];
    if (m_effectIndex < 0 || m_effectIndex >= clip.effects.size())
        return;
    clip.effects[m_effectIndex].parameters.insert(key, path);
    m_app->pushProjectEdit(before, undoText);
    m_app->finishEdit(tr("Area painted"));
}

bool MaskingController::isBrushTarget(int trackIndex, int clipIndex) const
{
    return m_app->isValidClipIndex(trackIndex, clipIndex)
           && m_app->m_project.tracks().at(trackIndex).type == drift::TrackType::Video
           && holdsPicture(m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex));
}

QPair<int, int> MaskingController::selectedCutoutMask(int trackIndex, int clipIndex) const
{
    const int selTrack = m_app->m_selectedTrack;
    const int selClip = m_app->m_selectedClip;
    if (!m_app->isValidClipIndex(selTrack, selClip) || !m_app->isValidClipIndex(trackIndex, clipIndex))
        return {-1, -1};
    const drift::Project &project = m_app->m_project;
    const drift::Clip &adjustment = project.tracks().at(selTrack).clips.at(selClip);
    if (adjustment.type != drift::ClipType::Adjustment || adjustment.adjustmentKind != drift::AdjustmentKind::Mask
        || adjustment.linkedClipId.isEmpty()
        || adjustment.linkedClipId != project.tracks().at(trackIndex).clips.at(clipIndex).id)
        return {-1, -1};
    const QString kind = mediaSourceKind(adjustment.mask);
    return kind == QLatin1String("object") || kind == QLatin1String("people") ? QPair<int, int>(selTrack, selClip)
                                                                              : QPair<int, int>(-1, -1);
}

bool MaskingController::hasSelectedCutoutMask(int trackIndex, int clipIndex) const
{
    return isBrushTarget(trackIndex, clipIndex) && selectedCutoutMask(trackIndex, clipIndex).first >= 0;
}

drift::TimeUs MaskingController::cutoutMediaUs(const QString &maskClipId) const
{
    const drift::Project &project = m_app->m_project;
    int t = -1;
    int c = -1;
    if (!drift::mcpdetail::findClipById(project, maskClipId, &t, &c))
        return -1;
    const drift::Clip &adjustment = project.tracks().at(t).clips.at(c);
    int ht = -1;
    int hc = -1;
    if (!drift::mcpdetail::findClipById(project, adjustment.linkedClipId, &ht, &hc))
        return -1;
    return FrameCompositor::maskMediaSourceTimeUs(project.tracks().at(ht).clips.at(hc), adjustment.mask,
                                                  adjustment.timelineStart, adjustment.srcIn, m_app->m_playheadUs);
}

bool MaskingController::hasCutoutPatchAtPlayhead(const QString &maskClipId) const
{
    int t = -1;
    int c = -1;
    const drift::TimeUs mediaUs = cutoutMediaUs(maskClipId);
    if (mediaUs < 0 || !drift::mcpdetail::findClipById(m_app->m_project, maskClipId, &t, &c))
        return false;
    return m_app->m_project.tracks().at(t).clips.at(c).mask.patchKeyAt(mediaUs, halfFrameUs()) >= 0;
}

void MaskingController::clearCutoutPatch(const QString &maskClipId)
{
    int t = -1;
    int c = -1;
    const drift::TimeUs mediaUs = cutoutMediaUs(maskClipId);
    if (mediaUs < 0 || !drift::mcpdetail::findClipById(m_app->m_project, maskClipId, &t, &c))
        return;
    const drift::TimeUs key = m_app->m_project.tracks().at(t).clips.at(c).mask.patchKeyAt(mediaUs, halfFrameUs());
    if (key < 0)
        return;
    const drift::Project before = m_app->m_project;
    // Straight into the clip: writeClipMask hands an emptied set back from the previous mask.
    m_app->m_project.tracks()[t].clips[c].mask.mediaPatches.remove(key);
    m_app->pushProjectEdit(before, tr("Clear cutout fix"));
    m_app->finishEdit(tr("Cutout fix cleared"));
}

void MaskingController::paintCutoutPatch(const QString &maskClipId, const BrushPreviewStroke &stroke,
                                         quint64 strokeSeq)
{
    int t = -1;
    int c = -1;
    const drift::TimeUs mediaUs = cutoutMediaUs(maskClipId);
    if (mediaUs < 0 || !drift::mcpdetail::findClipById(m_app->m_project, maskClipId, &t, &c))
        return;
    const drift::Mask &mask = m_app->m_project.tracks().at(t).clips.at(c).mask;
    int ht = -1;
    int hc = -1;
    drift::mcpdetail::findClipById(m_app->m_project, m_app->m_project.tracks().at(t).clips.at(c).linkedClipId, &ht, &hc);

    QImage image;
    if ((m_brushSavesInFlight > 0 || m_patchSaveFailed) && !m_patchImage.isNull() && m_patchMaskId == maskClipId
        && m_patchMediaUs == mediaUs) {
        image = m_patchImage;
    } else {
        const QString existing = mask.patchAt(mediaUs, halfFrameUs());
        if (!existing.isEmpty())
            image = QImage(existing).convertToFormat(QImage::Format_ARGB32);
    }
    if (image.isNull()) {
        image = QImage(brushMatteSize(ht, hc), QImage::Format_ARGB32);
        image.fill(Qt::transparent);
    }

    QVector<QPointF> pixels;
    QVector<double> radii;
    for (int i = 0; i < stroke.points.size(); ++i) {
        pixels.append(QPointF(stroke.points.at(i).x() * image.width(), stroke.points.at(i).y() * image.height()));
        radii.append(stroke.size * image.width() / 2.0
                     * brushPressureScale(stroke.pressures.value(i, 1.0), stroke.pressureSize));
    }
    QImage cover(image.size(), QImage::Format_Grayscale8);
    cover.fill(0);
    drift::masking::paintBrushStroke(cover, pixels, radii, stroke.tip, stroke.opacity, false,
                                     brushStrokePressures(stroke), quint32(stroke.seq) + 1U);

    // The stroke goes over the fix: alpha unions and the gray becomes the alpha-weighted mix of the
    // old fix and the stroke's target value.
    const int target = stroke.erase ? 0 : 255;
    for (int y = 0; y < image.height(); ++y) {
        QRgb *row = reinterpret_cast<QRgb *>(image.scanLine(y));
        const uchar *coverRow = cover.constScanLine(y);
        for (int x = 0; x < image.width(); ++x) {
            const double s = coverRow[x] / 255.0;
            if (s <= 0.0)
                continue;
            const double a = qAlpha(row[x]) / 255.0;
            const double merged = 1.0 - (1.0 - a) * (1.0 - s);
            const double gray = (qGray(row[x]) * a * (1.0 - s) + target * s) / merged;
            const int g = qBound(0, int(std::lround(gray)), 255);
            row[x] = qRgba(g, g, g, qBound(0, int(std::lround(merged * 255.0)), 255));
        }
    }

    const QString path = QDir(drift::matteCacheDir())
                             .filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".png"));
    m_patchImage = image;
    m_patchPendingPath = path;
    m_patchMaskId = maskClipId;
    m_patchMediaUs = mediaUs;
    m_sessionBrushMattes.insert(QFileInfo(path).absoluteFilePath());
    setBrushSavesInFlight(m_brushSavesInFlight + 1);
    (void)QtConcurrent::run(&m_brushPool, [this, image, path, maskClipId, mediaUs, strokeSeq] {
        const bool ok = image.save(path, "PNG");
        QMetaObject::invokeMethod(this, [this, ok, path, maskClipId, mediaUs, strokeSeq] {
            finishPatchSave(ok, path, maskClipId, mediaUs, strokeSeq);
        }, Qt::QueuedConnection);
    });
}

void MaskingController::finishPatchSave(bool ok, const QString &path, const QString &maskClipId,
                                        drift::TimeUs mediaUs, quint64 strokeSeq)
{
    setBrushSavesInFlight(m_brushSavesInFlight - 1);
    const auto applied = qScopeGuard([this, &maskClipId, strokeSeq] {
        for (int i = 0; strokeSeq != 0 && i < m_pendingStrokes.size(); ++i) {
            if (m_pendingStrokes.at(i).seq == strokeSeq) {
                m_pendingStrokes.removeAt(i);
                emit strokePreviewChanged();
                break;
            }
        }
        emit brushApplied(maskClipId);
    });
    if (path == m_patchPendingPath)
        m_patchSaveFailed = !ok;
    if (!ok) {
        qWarning() << "Could not save cutout fix" << path;
        m_app->setLastMessage(tr("Could not save the cutout fix. The next stroke will try again"),
                              QStringLiteral("error"));
        return;
    }

    int t = -1;
    int c = -1;
    if (!drift::mcpdetail::findClipById(m_app->m_project, maskClipId, &t, &c))
        return;
    const drift::Project before = m_app->m_project;
    drift::Mask mask = m_app->m_project.tracks().at(t).clips.at(c).mask;
    const drift::TimeUs old = mask.patchKeyAt(mediaUs, halfFrameUs());
    if (old >= 0)
        mask.mediaPatches.remove(old);
    mask.mediaPatches.insert(mediaUs, path);
    m_app->writeClipMask(t, c, mask);
    m_app->pushProjectEdit(before, tr("Fix cutout frame"));
    m_app->finishEdit(tr("Cutout frame fixed"));
}

QSizeF MaskingController::brushFrameSize(int trackIndex, int clipIndex) const
{
    const drift::Project &project = m_app->m_project;
    if (!m_app->isValidClipIndex(trackIndex, clipIndex))
        return QSizeF(std::max(1, project.width()), std::max(1, project.height()));
    const drift::Clip &clip = project.tracks().at(trackIndex).clips.at(clipIndex);
    // Same resolution as PreviewController::maskEditorState.
    const drift::TimeUs relative = m_app->m_playheadUs - clip.timelineStart;
    const auto value = [&](const drift::KeyframeTrack<double> &kt, double fallback) {
        return kt.isEmpty() ? fallback : kt.evaluateAt(relative);
    };
    double frameW = value(clip.transformW, project.width());
    double frameH = value(clip.transformH, project.height());
    if (frameW <= 0.0 || frameH <= 0.0) {
        frameW = project.width();
        frameH = project.height();
    }
    return QSizeF(std::max(1.0, frameW), std::max(1.0, frameH));
}

QSize MaskingController::brushMatteSize(int trackIndex, int clipIndex) const
{
    // The matte is stretched over the clip's frame, not its media, so its aspect has to be the
    // frame's or round dabs come out oval.
    const QSizeF frame = brushFrameSize(trackIndex, clipIndex);
    const double frameW = frame.width();
    const double frameH = frame.height();

    constexpr int kMaxSide = 2048;
    const int width = std::max(1, static_cast<int>(std::lround(std::min<double>(kMaxSide, frameW))));
    const int height = std::max(1, static_cast<int>(std::lround(width * frameH / frameW)));
    return QSize(width, height);
}

namespace {

// A matte the brush wrote: a PNG media mask inside the matte cache. An imported image is not one,
// so painting never overwrites a file the user picked.
bool isBrushMatte(const drift::Mask &mask)
{
    if (!mask.isMedia() || !mask.mediaPath.endsWith(QStringLiteral(".png")))
        return false;
    const QString mattes = QDir(drift::matteCacheDir()).absolutePath() + QLatin1Char('/');
    return QFileInfo(mask.mediaPath).absoluteFilePath().startsWith(mattes);
}

} // namespace

QPair<int, int> MaskingController::hostBrushMask(int trackIndex, int clipIndex) const
{
    const QPair<int, int> none(-1, -1);
    if (!m_app->isValidClipIndex(trackIndex, clipIndex))
        return none;
    const drift::ClipRef ref = m_app->effectHostRef(trackIndex, clipIndex, drift::AdjustmentKind::Mask,
                                                    /*create=*/false);
    if (ref.trackIndex < 0 || (ref.trackIndex == trackIndex && ref.clipIndex == clipIndex))
        return none;
    if (!isBrushMatte(m_app->m_project.tracks().at(ref.trackIndex).clips.at(ref.clipIndex).mask))
        return none;
    return {ref.trackIndex, ref.clipIndex};
}

QPair<int, int> MaskingController::selectedBrushMask(int trackIndex, int clipIndex) const
{
    const QPair<int, int> none(-1, -1);
    if (m_brushOnHost) {
        const QPair<int, int> host = hostBrushMask(trackIndex, clipIndex);
        if (host.first >= 0)
            return host;
    }
    const int selTrack = m_app->m_selectedTrack;
    const int selClip = m_app->m_selectedClip;
    if (!m_app->isValidClipIndex(selTrack, selClip))
        return none;

    const drift::Project &project = m_app->m_project;
    const drift::Clip &adjustment = project.tracks().at(selTrack).clips.at(selClip);
    if (adjustment.type != drift::ClipType::Adjustment || adjustment.adjustmentKind != drift::AdjustmentKind::Mask)
        return none;
    const drift::Clip &target = project.tracks().at(trackIndex).clips.at(clipIndex);
    if (adjustment.linkedClipId.isEmpty() || adjustment.linkedClipId != target.id)
        return none;
    if (!adjustment.mask.isMedia() || !adjustment.mask.mediaPath.endsWith(QStringLiteral(".png")))
        return none;

    const QString mattes = QDir(drift::matteCacheDir()).absolutePath() + QLatin1Char('/');
    if (!QFileInfo(adjustment.mask.mediaPath).absoluteFilePath().startsWith(mattes))
        return none;
    return {selTrack, selClip};
}

QImage MaskingController::brushImage(int trackIndex, int clipIndex, bool *fromMemory) const
{
    if (fromMemory)
        *fromMemory = false;
    // Saves in flight mean the project's mask still points at an older file, so m_brushImage is the
    // only up-to-date copy. It is also the only copy before the first save creates the mask.
    if ((m_brushSavesInFlight > 0 || m_brushSaveFailed) && !m_brushImage.isNull()
        && m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).id == m_brushClipId) {
        if (fromMemory)
            *fromMemory = true;
        return m_brushImage;
    }

    const QPair<int, int> brush = selectedBrushMask(trackIndex, clipIndex);

    QImage image;
    if (brush.first >= 0) {
        const QString &path = m_app->m_project.tracks().at(brush.first).clips.at(brush.second).mask.mediaPath;
        if (path == m_brushPendingPath && !m_brushImage.isNull())
            image = m_brushImage;
        else
            image = QImage(path).convertToFormat(QImage::Format_Grayscale8);
    }
    // An existing matte keeps its own size: rescaling it on every stroke resamples the paint
    // whenever the clip's frame size is keyframed.
    if (image.isNull()) {
        image = QImage(brushMatteSize(trackIndex, clipIndex), QImage::Format_Grayscale8);
        image.fill(0);
    }
    return image;
}

MaskingController::BrushRecordingSave MaskingController::brushRecordingFor(int trackIndex, int clipIndex,
                                                                         bool fromMemory, const QImage &before,
                                                                         bool restart) const
{
    BrushRecordingSave out;
    if (!restart && fromMemory) {
        // A save is still in flight: the project lags, so the copy kept with m_brushImage is the
        // only current one (null when the newest save was a Fill or Clear).
        // After a failed save the base it was to write may never have been written; the pool saves
        // in order, so a base still waiting in it is not missing, only a failed one is.
        const bool baseLost = m_brushSaveFailed && !QFileInfo::exists(m_brushRecording.basePath);
        if (!baseLost && !m_brushRecording.order.isNull() && m_brushRecording.order.size() == before.size()) {
            out.order = m_brushRecording.order;
            out.length = m_brushRecording.length;
            out.basePath = m_brushRecording.basePath;
        }
    } else if (!restart) {
        const QPair<int, int> brush = selectedBrushMask(trackIndex, clipIndex);
        if (brush.first >= 0) {
            const drift::Mask &mask = m_app->m_project.tracks().at(brush.first).clips.at(brush.second).mask;
            if (mask.hasBrushRecording() && QFileInfo::exists(mask.brushBasePath)) {
                const QImage order(mask.brushOrderPath);
                if (!order.isNull() && order.size() == before.size()) {
                    out.order = order.convertToFormat(QImage::Format_Grayscale16);
                    out.length = order.text(drift::brushreveal::lengthKey()).toDouble();
                    out.basePath = mask.brushBasePath;
                }
            }
        }
    }
    if (out.order.isNull()) {
        // A new recording: nothing reached yet, and what each pixel shows until it is reached is
        // the matte as it is now.
        out.order = QImage(before.size(), QImage::Format_Grayscale16);
        out.order.fill(0);
        out.length = 0.0;
        out.base = before.convertToFormat(QImage::Format_Grayscale8);
        out.basePath = QDir(drift::matteCacheDir())
                           .filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral("-base.png"));
    }
    out.orderPath = QDir(drift::matteCacheDir())
                        .filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral("-order.png"));
    return out;
}

void MaskingController::commitBrushMatte(int trackIndex, int clipIndex, const QImage &image, const QString &undoText,
                                         quint64 strokeSeq, bool resetGeometry, const BrushRecordingSave &recording)
{
    const QString path = QDir(drift::matteCacheDir())
                             .filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".png"));
    const QString clipId = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).id;
    // A reset still waiting to land stays wanted by every later save of the same clip: their image
    // is the full-frame one too.
    m_brushResetPending = resetGeometry || (m_brushResetPending && m_brushClipId == clipId
                                            && (m_brushSavesInFlight > 0 || m_brushSaveFailed));
    resetGeometry = m_brushResetPending;
    m_brushImage = image;
    m_brushPendingPath = path;
    m_brushClipId = clipId;
    m_sessionBrushMattes.insert(QFileInfo(path).absoluteFilePath());
    // Dafin: the recording rides along with the matte. Kept in memory under m_brushImage's rule;
    // the files go in m_sessionBrushMattes, so an unreachable one is swept like an old matte.
    m_brushRecording = recording.writes() ? recording : BrushRecordingSave();
    m_brushRecording.base = QImage(); // written once; later saves name the file
    if (recording.writes()) {
        m_sessionBrushMattes.insert(QFileInfo(recording.orderPath).absoluteFilePath());
        m_sessionBrushMattes.insert(QFileInfo(recording.basePath).absoluteFilePath());
    }
    setBrushSavesInFlight(m_brushSavesInFlight + 1);
    const bool onHost = m_brushOnHost;
    (void)QtConcurrent::run(&m_brushPool, [this, image, path, clipId, undoText, strokeSeq, onHost, resetGeometry,
                                           recording] {
        bool ok = image.convertToFormat(QImage::Format_Grayscale8).save(path, "PNG");
        if (ok && recording.writes()) {
            QImage order = recording.order;
            order.setText(drift::brushreveal::lengthKey(), QString::number(recording.length, 'g', 17));
            ok = order.save(recording.orderPath, "PNG");
            if (ok && !recording.base.isNull())
                ok = recording.base.save(recording.basePath, "PNG");
        }
        BrushRecordingSave landed = recording;
        landed.order = QImage(); // the files hold them now; nothing to carry back across threads
        landed.base = QImage();
        QMetaObject::invokeMethod(this, [this, ok, path, clipId, undoText, strokeSeq, onHost, resetGeometry, landed] {
            finishBrushSave(ok, path, clipId, undoText, strokeSeq, onHost, resetGeometry, landed);
        }, Qt::QueuedConnection);
    });
}

void MaskingController::setBrushSavesInFlight(int count)
{
    const bool wasSaving = m_brushSavesInFlight > 0;
    m_brushSavesInFlight = count;
    if (wasSaving != (count > 0))
        emit brushSavingChanged();
}

bool MaskingController::waitForBrushSaves(int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    m_brushPool.waitForDone(timeoutMs);
    while (m_brushSavesInFlight > 0 && timer.elapsed() < timeoutMs)
        QCoreApplication::processEvents();
    return m_brushSavesInFlight == 0;
}

void MaskingController::finishBrushSave(bool ok, const QString &path, const QString &clipId, const QString &undoText,
                                        quint64 strokeSeq, bool onHost, bool resetGeometry,
                                        const BrushRecordingSave &recording)
{
    // Dafin: the mask's stroke recording follows its matte: replaced by a new one, emptied by a Fill
    // or Clear, left alone otherwise. How it plays (brushAnimate and the rest) is the mask's own.
    const auto applyRecording = [&recording](drift::Mask &mask) {
        if (recording.clear) {
            mask.brushOrderPath.clear();
            mask.brushBasePath.clear();
        } else if (!recording.orderPath.isEmpty() && !recording.basePath.isEmpty()) {
            mask.brushOrderPath = recording.orderPath;
            mask.brushBasePath = recording.basePath;
        }
    };
    setBrushSavesInFlight(m_brushSavesInFlight - 1);
    // The newest save landed: the project now has the rect its image was painted in.
    if (ok && path == m_brushPendingPath)
        m_brushResetPending = false;
    const auto applied = qScopeGuard([this, &clipId, strokeSeq] {
        for (int i = 0; strokeSeq != 0 && i < m_pendingStrokes.size(); ++i) {
            if (m_pendingStrokes.at(i).seq == strokeSeq) {
                m_pendingStrokes.removeAt(i);
                emit strokePreviewChanged();
                break;
            }
        }
        emit brushApplied(clipId);
    });
    if (path == m_brushPendingPath)
        m_brushSaveFailed = !ok;
    if (!ok) {
        qWarning() << "Could not save brush matte" << path;
        m_app->setLastMessage(tr("Could not save the brush mask. The next stroke will try again"),
                              QStringLiteral("error"));
        return;
    }

    // The clip's indices may have moved since the stroke was made.
    int trackIndex = -1;
    int clipIndex = -1;
    const QList<drift::Track> &tracks = m_app->m_project.tracks();
    for (int t = 0; t < tracks.size() && trackIndex < 0; ++t) {
        for (int c = 0; c < tracks.at(t).clips.size(); ++c) {
            if (tracks.at(t).clips.at(c).id == clipId) {
                trackIndex = t;
                clipIndex = c;
                break;
            }
        }
    }
    if (trackIndex < 0)
        return;

    const drift::Project before = m_app->m_project;
    const QPair<int, int> brush = onHost ? hostBrushMask(trackIndex, clipIndex)
                                         : selectedBrushMask(trackIndex, clipIndex);
    if (brush.first >= 0) {
        drift::Mask mask = m_app->m_project.tracks().at(brush.first).clips.at(brush.second).mask;
        mask.mediaPath = path;
        applyRecording(mask);
        if (resetGeometry) {
            // The image was painted in the whole frame (paintStroke, brushFill).
            mask.x = 0.5;
            mask.y = 0.5;
            mask.w = 1.0;
            mask.h = 1.0;
            mask.rotation = 0.0;
            mask.mediaFit = drift::MaskMediaFit::Stretch;
            for (const QString &key : {QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("w"),
                                       QStringLiteral("h"), QStringLiteral("rotation")})
                mask.keyframes.remove(key);
        }
        m_app->writeClipMask(brush.first, brush.second, mask);
        m_app->pushProjectEdit(before, undoText);
        m_app->finishEdit(tr("Mask painted"));
        return;
    }

    drift::Mask mask = drift::fullFrameMediaMask(path);
    mask.name = tr("Brush");
    applyRecording(mask);

    // Draw Mask on the Video tab: the clip's own mask becomes the painted one (Filmora swaps the
    // mask type the same way), keeping its invert, blend and on/off, so the tab keeps showing it.
    if (onHost) {
        const drift::ClipRef own = m_app->effectHostRef(trackIndex, clipIndex, drift::AdjustmentKind::Mask,
                                                        /*create=*/false);
        if (own.trackIndex >= 0 && !(own.trackIndex == trackIndex && own.clipIndex == clipIndex)) {
            const drift::Mask &old = m_app->m_project.tracks().at(own.trackIndex).clips.at(own.clipIndex).mask;
            mask.invert = old.invert;
            mask.op = old.op;
            mask.enabled = old.enabled;
            m_app->writeClipMask(own.trackIndex, own.clipIndex, mask);
            m_app->pushProjectEdit(before, undoText);
            m_app->finishEdit(tr("Mask painted"));
            return;
        }
    }

    const drift::ClipRef added = drift::addLinkedMask(m_app->m_project, trackIndex, clipIndex, mask);
    if (added.trackIndex < 0)
        return;
    const QString addedId = m_app->m_project.tracks().at(added.trackIndex).clips.at(added.clipIndex).id;

    m_app->pushProjectEdit(before, undoText);
    m_app->finishEdit(tr("Mask added"));
    // The Video tab belongs to the media clip; selecting the new mask would close it mid-painting.
    if (!onHost)
        m_app->selectClipById(addedId);
}

void MaskingController::setMaskProperty(int trackIndex, int clipIndex, const QString &key, const QVariant &value)
{
    if (!canEditMask(trackIndex, clipIndex, key))
        return;
    const drift::Project before = m_app->m_project;
    applyMaskProperty(trackIndex, clipIndex, key, value);
    m_app->pushProjectEdit(before, tr("Edit mask"));
    m_app->finishEdit(tr("Mask changed"));
}

void MaskingController::previewSetMaskProperty(int trackIndex, int clipIndex, const QString &key,
                                               const QVariant &value)
{
    if (!canEditMask(trackIndex, clipIndex, key))
        return;
    if (!m_app->previewDragActive())
        m_app->beginPreviewDrag(tr("Edit mask"));
    applyMaskProperty(trackIndex, clipIndex, key, value);
    // Not emitPreviewFrame: a preview write has to mark the drag dirty, or commitPreviewDrag
    // drops it and the drag leaves no undo step.
    m_app->emitPreviewEdit(trackIndex, clipIndex, {QStringLiteral("mask.") + key});
}

void MaskingController::removeMask(int trackIndex, int clipIndex)
{
    if (!m_app->isValidClipIndex(trackIndex, clipIndex))
        return;
    const drift::Clip &clip = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (clip.type != drift::ClipType::Adjustment)
        return;

    const drift::Project before = m_app->m_project;
    if (clip.adjustmentKind == drift::AdjustmentKind::VideoEffects) {
        drift::Mask cleared = clip.mask;
        cleared.shape = drift::MaskShape::None;
        m_app->writeClipMask(trackIndex, clipIndex, cleared);
        m_app->pushProjectEdit(before, tr("Delete mask"));
        m_app->finishEdit(tr("Mask removed"));
        return;
    }
    if (clip.adjustmentKind != drift::AdjustmentKind::Mask)
        return;

    // Removing shifts the clips after it, so the selection is carried by id. A mask removed while
    // selected hands the selection to the clip it was pinned to, which is what the panel is showing.
    const QString removedId = clip.id;
    const QString linkedId = clip.linkedClipId;
    QString keepId;
    if (m_app->isValidClipIndex(m_app->m_selectedTrack, m_app->m_selectedClip)) {
        const QString selectedId =
            m_app->m_project.tracks().at(m_app->m_selectedTrack).clips.at(m_app->m_selectedClip).id;
        keepId = selectedId == removedId ? linkedId : selectedId;
    }

    m_app->m_project.tracks()[trackIndex].clips.removeAt(clipIndex);
    m_app->pushProjectEdit(before, tr("Delete mask"));
    m_app->finishEdit(tr("Mask deleted"));
    if (keepId.isEmpty())
        m_app->clearSelection();
    else
        m_app->selectClipById(keepId);
}

void MaskingController::addPolygonMask(int trackIndex, int clipIndex, const QVariantList &points)
{
    if (!m_app->isValidClipIndex(trackIndex, clipIndex) || points.size() < 3)
        return;

    drift::Mask mask;
    mask.shape = drift::MaskShape::Freeform;
    mask.points = verticesFrom(points);

    const drift::Project before = m_app->m_project;
    if (m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).type == drift::ClipType::Adjustment) {
        // Assigned directly: writeClipMask would carry the replaced mask's keyframes onto the new one.
        m_app->m_project.tracks()[trackIndex].clips[clipIndex].mask = mask;
        m_app->pushProjectEdit(before, tr("Draw polygon mask"));
        m_app->finishEdit(tr("Mask added"));
        return;
    }

    const drift::ClipRef added = drift::addLinkedMask(m_app->m_project, trackIndex, clipIndex, mask);
    if (added.trackIndex < 0)
        return;
    const QString addedId = m_app->m_project.tracks().at(added.trackIndex).clips.at(added.clipIndex).id;

    m_app->pushProjectEdit(before, tr("Draw polygon mask"));
    m_app->finishEdit(tr("Mask added"));
    m_app->selectClipById(addedId);
}

void MaskingController::addPenMask(int trackIndex, int clipIndex, const QVariantList &points,
                                   const QVariantList &handles)
{
    if (!m_app->isValidClipIndex(trackIndex, clipIndex))
        return;
    drift::Mask mask;
    mask.shape = drift::MaskShape::Freeform;
    mask.points = verticesFrom(points);
    mask.handles = verticesFrom(handles);
    if (!mask.hasCurves())
        mask.handles.clear();
    bool curved = false;
    for (const QPointF &h : std::as_const(mask.handles))
        curved = curved || !h.isNull();
    // Without a single curve this is a polygon, and a polygon needs three corners.
    if (!curved)
        mask.handles.clear();
    if (mask.points.size() < (curved ? 2 : 3))
        return;
    mask.name = tr("Pen");

    const drift::Project before = m_app->m_project;
    if (m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).type == drift::ClipType::Adjustment) {
        // Assigned directly: writeClipMask would carry the replaced mask's keyframes onto the new one.
        m_app->m_project.tracks()[trackIndex].clips[clipIndex].mask = mask;
        m_app->pushProjectEdit(before, tr("Draw pen mask"));
        m_app->finishEdit(tr("Mask added"));
        return;
    }

    // The Video tab's Pen: the clip's own mask (the first pinned to it) becomes the drawn shape,
    // keeping its invert, blend and on/off, and the clip stays selected so the tab stays open.
    if (m_penOnHost) {
        const drift::ClipRef own = m_app->effectHostRef(trackIndex, clipIndex, drift::AdjustmentKind::Mask,
                                                        /*create=*/false);
        if (own.trackIndex >= 0 && !(own.trackIndex == trackIndex && own.clipIndex == clipIndex)) {
            drift::Clip &host = m_app->m_project.tracks()[own.trackIndex].clips[own.clipIndex];
            mask.invert = host.mask.invert;
            mask.op = host.mask.op;
            mask.enabled = host.mask.enabled;
            mask.feather = host.mask.feather;
            // Assigned directly: the old shape's keyframes do not belong to the new one.
            host.mask = mask;
            m_app->pushProjectEdit(before, tr("Draw pen mask"));
            m_app->finishEdit(tr("Mask drawn"));
            return;
        }
    }

    const drift::ClipRef added = drift::addLinkedMask(m_app->m_project, trackIndex, clipIndex, mask);
    if (added.trackIndex < 0)
        return;
    const QString addedId = m_app->m_project.tracks().at(added.trackIndex).clips.at(added.clipIndex).id;

    m_app->pushProjectEdit(before, tr("Draw pen mask"));
    m_app->finishEdit(tr("Mask added"));
    if (!m_penOnHost)
        m_app->selectClipById(addedId);
}

void MaskingController::setSelectionBrushSize(double size)
{
    const double clamped = std::clamp(size, 0.005, 0.5);
    if (clamped == m_selectionBrushSize)
        return;
    m_selectionBrushSize = clamped;
    emit selectionBrushSizeChanged();
}

void MaskingController::setPenOnHost(bool on)
{
    if (m_penOnHost == on)
        return;
    m_penOnHost = on;
    emit penOnHostChanged();
}

bool MaskingController::writeMaskHandles(int trackIndex, int clipIndex, const QVariantList &handles)
{
    if (!isPolygonAdjustment(trackIndex, clipIndex))
        return false;
    drift::Mask &mask = m_app->m_project.tracks()[trackIndex].clips[clipIndex].mask;
    QVector<QPointF> next = verticesFrom(handles);
    if (next.size() != mask.points.size() * 2 || next == mask.handles)
        return false;
    // Every handle back on its point: a plain polygon again, which is what the file then says.
    bool curved = false;
    for (const QPointF &h : std::as_const(next))
        curved = curved || !h.isNull();
    if (!curved && mask.points.size() < 3)
        return false;
    mask.handles = curved ? next : QVector<QPointF>();
    return true;
}

void MaskingController::setMaskHandles(int trackIndex, int clipIndex, const QVariantList &handles)
{
    const drift::Project before = m_app->m_project;
    if (!writeMaskHandles(trackIndex, clipIndex, handles))
        return;
    m_app->pushProjectEdit(before, tr("Edit mask curve"));
    m_app->finishEdit(tr("Mask curve changed"));
}

void MaskingController::previewSetMaskHandles(int trackIndex, int clipIndex, const QVariantList &handles)
{
    if (!isPolygonAdjustment(trackIndex, clipIndex))
        return;
    if (!m_app->previewDragActive())
        m_app->beginPreviewDrag(tr("Edit mask curve"));
    if (!writeMaskHandles(trackIndex, clipIndex, handles))
        return;
    // Not emitPreviewFrame: see previewSetMaskProperty.
    m_app->emitPreviewEdit(trackIndex, clipIndex, {QStringLiteral("mask.handles")});
}

QVariantList MaskingController::maskPathKeyTimes(int trackIndex, int clipIndex) const
{
    QVariantList out;
    if (!isPolygonAdjustment(trackIndex, clipIndex))
        return out;
    const drift::Clip &clip = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex);
    for (auto it = clip.mask.pathKeys.constBegin(); it != clip.mask.pathKeys.constEnd(); ++it)
        out.append(drift::usToSeconds(clip.timelineStart + it.key()));
    return out;
}

void MaskingController::setMaskPathAnimated(int trackIndex, int clipIndex, bool animated)
{
    if (!isPolygonAdjustment(trackIndex, clipIndex))
        return;
    drift::Clip &clip = m_app->m_project.tracks()[trackIndex].clips[clipIndex];
    const bool alreadyAnimated = !clip.mask.pathKeys.isEmpty();
    if (animated == alreadyAnimated)
        return;

    const drift::Project before = m_app->m_project;
    const drift::TimeUs maskUs = m_app->m_playheadUs - clip.timelineStart;
    if (animated) {
        clip.mask.pathKeys.insert(maskUs, clip.mask.points);
    } else {
        clip.mask.points = clip.mask.resolvedAt(maskUs).points;
        clip.mask.pathKeys.clear();
    }

    m_app->pushProjectEdit(before, animated ? tr("Animate mask shape") : tr("Stop animating mask shape"));
    m_app->finishEdit(animated ? tr("Mask shape animated") : tr("Mask shape static"));
}

void MaskingController::setMaskPathKey(int trackIndex, int clipIndex, double atSeconds, const QVariantList &points)
{
    const QVector<QPointF> vertices = verticesFrom(points);
    if (!isPolygonAdjustment(trackIndex, clipIndex)
        || vertices.size() < (m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).mask.hasCurves() ? 2 : 3))
        return;

    const drift::Project before = m_app->m_project;
    drift::Clip &clip = m_app->m_project.tracks()[trackIndex].clips[clipIndex];
    const drift::TimeUs maskUs = drift::secondsToUs(atSeconds) - clip.timelineStart;
    writePathKey(clip.mask, maskUs, halfFrameUs(), vertices);

    m_app->pushProjectEdit(before, tr("Edit mask shape"));
    m_app->finishEdit(tr("Mask shape changed"));
}

void MaskingController::previewSetMaskPathKey(int trackIndex, int clipIndex, double atSeconds,
                                              const QVariantList &points)
{
    const QVector<QPointF> vertices = verticesFrom(points);
    if (!isPolygonAdjustment(trackIndex, clipIndex)
        || vertices.size() < (m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).mask.hasCurves() ? 2 : 3))
        return;

    if (!m_app->previewDragActive())
        m_app->beginPreviewDrag(tr("Edit mask shape"));
    drift::Clip &clip = m_app->m_project.tracks()[trackIndex].clips[clipIndex];
    const drift::TimeUs maskUs = drift::secondsToUs(atSeconds) - clip.timelineStart;
    writePathKey(clip.mask, maskUs, halfFrameUs(), vertices);
    // Not emitPreviewFrame: see previewSetMaskProperty.
    m_app->emitPreviewEdit(trackIndex, clipIndex, {QStringLiteral("mask.pathKeys")});
}

void MaskingController::removeMaskPathKey(int trackIndex, int clipIndex, double atSeconds)
{
    if (!isPolygonAdjustment(trackIndex, clipIndex))
        return;
    drift::Clip &clip = m_app->m_project.tracks()[trackIndex].clips[clipIndex];
    const drift::TimeUs halfFrame = halfFrameUs();
    const drift::TimeUs maskUs = drift::secondsToUs(atSeconds) - clip.timelineStart;
    const auto key = clip.mask.pathKeys.lowerBound(maskUs - halfFrame);
    if (key == clip.mask.pathKeys.end() || qAbs(key.key() - maskUs) > halfFrame)
        return;

    const drift::Project before = m_app->m_project;
    // Deleting the last key would otherwise snap the shape back to the stale static points.
    if (clip.mask.pathKeys.size() == 1)
        clip.mask.points = key.value();
    clip.mask.pathKeys.erase(key);

    m_app->pushProjectEdit(before, tr("Delete shape key"));
    m_app->finishEdit(tr("Mask shape key removed"));
}

void MaskingController::toggleMaskPathKeyAtPlayhead(const QString &clipId)
{
    const drift::Project &project = m_app->m_project;
    for (int t = 0; t < project.tracks().size(); ++t) {
        const auto &clips = project.tracks().at(t).clips;
        for (int c = 0; c < clips.size(); ++c) {
            if (clips.at(c).id != clipId)
                continue;
            if (!isPolygonAdjustment(t, c))
                return;
            const drift::Clip &clip = clips.at(c);
            const drift::TimeUs maskUs = m_app->m_playheadUs - clip.timelineStart;
            const drift::TimeUs half = halfFrameUs();
            const auto key = clip.mask.pathKeys.lowerBound(maskUs - half);
            if (key != clip.mask.pathKeys.end() && qAbs(key.key() - maskUs) <= half) {
                removeMaskPathKey(t, c, m_app->playheadSeconds());
                return;
            }
            QVariantList points;
            for (const QPointF &p : clip.mask.resolvedAt(maskUs).points)
                points.append(QVariantMap{{QStringLiteral("x"), p.x()}, {QStringLiteral("y"), p.y()}});
            setMaskPathKey(t, c, m_app->playheadSeconds(), points);
            return;
        }
    }
}

drift::TimeUs MaskingController::halfFrameUs() const
{
    return drift::frameDurationUs(m_app->m_projectFile->projectFps()) / 2;
}

bool MaskingController::isPolygonAdjustment(int trackIndex, int clipIndex) const
{
    if (!m_app->isValidClipIndex(trackIndex, clipIndex))
        return false;
    const drift::Clip &clip = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex);
    return clip.type == drift::ClipType::Adjustment && clip.mask.shape == drift::MaskShape::Freeform;
}

QString MaskingController::maskLabel(const drift::Mask &mask) const
{
    if (!mask.name.isEmpty())
        return mask.name;
    switch (mask.shape) {
    case drift::MaskShape::Rectangle:
        return tr("Rectangle");
    case drift::MaskShape::Ellipse:
        return tr("Ellipse");
    case drift::MaskShape::Freeform:
        return tr("Polygon");
    case drift::MaskShape::Star:
        return tr("Star");
    case drift::MaskShape::Heart:
        return tr("Heart");
    case drift::MaskShape::Bars:
        return tr("Bars");
    case drift::MaskShape::Media:
        return tr("Matte");
    case drift::MaskShape::None:
        break;
    }
    return tr("Mask");
}

bool MaskingController::canEditMask(int trackIndex, int clipIndex, const QString &key) const
{
    return kMaskKeys.contains(key) && m_app->isValidClipIndex(trackIndex, clipIndex)
           && m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).type == drift::ClipType::Adjustment;
}

void MaskingController::applyMaskProperty(int trackIndex, int clipIndex, const QString &key, const QVariant &value)
{
    drift::Mask mask = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).mask;
    if (key == QLatin1String("name"))
        mask.name = value.toString();
    else if (key == QLatin1String("op"))
        mask.op = drift::maskOpFromString(value.toString());
    else if (key == QLatin1String("invert"))
        mask.invert = value.toBool();
    else if (key == QLatin1String("enabled"))
        mask.enabled = value.toBool();
    else if (key == QLatin1String("feather"))
        mask.feather = value.toDouble();
    else
        mask.mediaChannel = drift::maskMediaChannelFromString(value.toString());
    m_app->writeClipMask(trackIndex, clipIndex, mask);
}

namespace {

constexpr double kMaxReframeZoom = 8.0;

// The largest window with `frame`'s shape that fits the source; zoom is measured against it, so a
// clip cropped to a 4:3 box still reads 1x at its widest 4:3 window.
QSizeF widestWindow(const QRectF &frame)
{
    const double ratio = frame.width() / frame.height();
    return ratio >= 1.0 ? QSizeF(1.0, 1.0 / ratio) : QSizeF(ratio, 1.0);
}

} // namespace

bool MaskingController::isFramedClip(int trackIndex, int clipIndex) const
{
    if (!m_app->isValidClipIndex(trackIndex, clipIndex))
        return false;
    const drift::ClipType type = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).type;
    return type == drift::ClipType::Video || type == drift::ClipType::Image;
}

QString MaskingController::clipShape(int trackIndex, int clipIndex) const
{
    if (!isFramedClip(trackIndex, clipIndex))
        return QStringLiteral("original");
    return drift::linkedClipShape(m_app->m_project, trackIndex, clipIndex);
}

void MaskingController::setClipShape(int trackIndex, int clipIndex, const QString &shape)
{
    if (!isFramedClip(trackIndex, clipIndex) || !drift::clipShapeIds().contains(shape)
        || shape == clipShape(trackIndex, clipIndex))
        return;

    const QString hostId = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).id;
    const drift::Project before = m_app->m_project;
    drift::setLinkedClipShape(m_app->m_project, trackIndex, clipIndex, shape);
    m_app->pushProjectEdit(before, tr("Set clip shape"));
    m_app->finishEdit(tr("Shape changed"));
    m_app->selectClipById(hostId);
}

QVariantMap MaskingController::reframe(int trackIndex, int clipIndex) const
{
    QVariantMap out{{QStringLiteral("zoom"), 1.0}, {QStringLiteral("x"), 0.5}, {QStringLiteral("y"), 0.5}};
    if (!isFramedClip(trackIndex, clipIndex))
        return out;
    const QRectF frame = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).sourceFrame;
    const QSizeF widest = widestWindow(frame);
    const double freeX = 1.0 - frame.width();
    const double freeY = 1.0 - frame.height();
    out[QStringLiteral("zoom")] = std::clamp(widest.width() / frame.width(), 1.0, kMaxReframeZoom);
    out[QStringLiteral("x")] = freeX > 1e-6 ? 1.0 - frame.x() / freeX : 0.5;
    out[QStringLiteral("y")] = freeY > 1e-6 ? 1.0 - frame.y() / freeY : 0.5;
    return out;
}

bool MaskingController::writeReframe(int trackIndex, int clipIndex, double zoom, double x, double y)
{
    if (!isFramedClip(trackIndex, clipIndex) || !std::isfinite(zoom))
        return false;
    drift::Clip &clip = m_app->m_project.tracks()[trackIndex].clips[clipIndex];
    const QRectF old = clip.sourceFrame;
    const QSizeF widest = widestWindow(old);
    zoom = std::clamp(zoom, 1.0, kMaxReframeZoom);
    const double w = widest.width() / zoom;
    const double h = widest.height() / zoom;

    double left = old.center().x() - w / 2.0;
    double top = old.center().y() - h / 2.0;
    if (std::isfinite(x))
        left = (1.0 - std::clamp(x, 0.0, 1.0)) * (1.0 - w);
    if (std::isfinite(y))
        top = (1.0 - std::clamp(y, 0.0, 1.0)) * (1.0 - h);

    const QRectF frame = drift::normalizedSourceFrame(left, top, w, h);
    if (frame == old)
        return false;
    clip.sourceFrame = frame;
    return true;
}

void MaskingController::previewReframe(int trackIndex, int clipIndex, double zoom, double x, double y)
{
    if (!isFramedClip(trackIndex, clipIndex))
        return;
    if (!m_app->previewDragActive())
        m_app->beginPreviewDrag(tr("Reframe clip"));
    if (writeReframe(trackIndex, clipIndex, zoom, x, y))
        m_app->emitPreviewEdit(trackIndex, clipIndex, {QStringLiteral("sourceFrame")});
}

void MaskingController::setReframe(int trackIndex, int clipIndex, double zoom, double x, double y)
{
    if (!isFramedClip(trackIndex, clipIndex))
        return;
    const drift::Project before = m_app->m_project;
    if (!writeReframe(trackIndex, clipIndex, zoom, x, y))
        return;
    m_app->pushProjectEdit(before, tr("Reframe clip"));
    m_app->finishEdit(tr("Reframed"));
}

void MaskingController::nudgeReframe(int trackIndex, int clipIndex, double dx, double dy)
{
    if (!isFramedClip(trackIndex, clipIndex))
        return;
    const QRectF frame = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).sourceFrame;
    const QVariantMap state = reframe(trackIndex, clipIndex);
    const double freeX = 1.0 - frame.width();
    const double freeY = 1.0 - frame.height();
    const double x = freeX > 1e-6 ? state.value(QStringLiteral("x")).toDouble() + dx * frame.width() / freeX : 0.5;
    const double y = freeY > 1e-6 ? state.value(QStringLiteral("y")).toDouble() + dy * frame.height() / freeY : 0.5;
    setReframe(trackIndex, clipIndex, state.value(QStringLiteral("zoom")).toDouble(), x, y);
}

void MaskingController::centerReframe(int trackIndex, int clipIndex)
{
    setReframe(trackIndex, clipIndex, reframe(trackIndex, clipIndex).value(QStringLiteral("zoom")).toDouble(), 0.5, 0.5);
}

void MaskingController::showWholeVideo(int trackIndex, int clipIndex)
{
    if (!isFramedClip(trackIndex, clipIndex)
        || m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).sourceFrame == QRectF(0, 0, 1, 1))
        return;

    const QString hostId = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).id;
    const QString shape = clipShape(trackIndex, clipIndex);
    const drift::Project before = m_app->m_project;
    const double turn = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).sourceFrameAngle;
    m_app->writeClipSourceFrame(trackIndex, clipIndex, QRectF(0, 0, 1, 1), turn);
    if (shape != QLatin1String("original"))
        drift::setLinkedClipShape(m_app->m_project, trackIndex, clipIndex, shape);
    m_app->pushProjectEdit(before, tr("Show whole video"));
    m_app->finishEdit(tr("Showing whole video"));
    m_app->selectClipById(hostId);
}

#include "moc_MaskingController.cpp"
