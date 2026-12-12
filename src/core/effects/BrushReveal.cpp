#include "core/effects/BrushReveal.h"

#include "core/effects/Mask.h"

#include <algorithm>
#include <cmath>

namespace drift::brushreveal {

quint16 encodeShare(double share)
{
    const double clamped = std::clamp(share, 0.0, 1.0);
    return quint16(1 + std::lround(clamped * double(kMaxOrder - 1)));
}

double decodeShare(quint16 value)
{
    if (value == kUnreached)
        return -1.0;
    return double(value - 1) / double(kMaxOrder - 1);
}

QString lengthKey()
{
    return QStringLiteral("DafinStrokeLength");
}

double progressAt(const Mask &mask, TimeUs maskTimeUs)
{
    if (!mask.brushAnimate)
        return 1.0;
    const TimeUs into = maskTimeUs - std::max<TimeUs>(0, mask.brushAnimDelayUs);
    if (into <= 0)
        return 0.0;
    const TimeUs duration = std::max<TimeUs>(1, mask.brushAnimDurationUs);
    if (into >= duration)
        return 1.0;
    return double(into) / double(duration);
}

QImage resizedOrder(const QImage &order, const QSize &size)
{
    if (order.isNull() || size.isEmpty())
        return {};
    const QImage source = order.format() == QImage::Format_Grayscale16
                              ? order
                              : order.convertToFormat(QImage::Format_Grayscale16);
    if (source.size() == size)
        return source;
    QImage out(size, QImage::Format_Grayscale16);
    const int sw = source.width();
    const int sh = source.height();
    QVector<int> columns(size.width());
    for (int x = 0; x < size.width(); ++x)
        columns[x] = std::min(sw - 1, int((x + 0.5) * sw / size.width()));
    for (int y = 0; y < size.height(); ++y) {
        const int sy = std::min(sh - 1, int((y + 0.5) * sh / size.height()));
        const auto *src = reinterpret_cast<const quint16 *>(source.constScanLine(sy));
        auto *dst = reinterpret_cast<quint16 *>(out.scanLine(y));
        for (int x = 0; x < size.width(); ++x)
            dst[x] = src[columns[x]];
    }
    return out;
}

QImage frameAt(const QImage &finished, const QImage &base, const QImage &order, double progress,
               bool reverse, double edge)
{
    if (finished.isNull() || base.isNull() || order.isNull())
        return {};
    if (finished.size() != base.size() || finished.size() != order.size())
        return {};
    const QImage::Format format = finished.format();
    if (format != QImage::Format_Grayscale8 && format != QImage::Format_RGBA8888)
        return {};
    if (base.format() != format || order.format() != QImage::Format_Grayscale16)
        return {};

    // How much of the finished value each order value shows at this moment, 0..256, worked out once
    // per frame for all 65536 of them so the pixel loop is a lookup and a blend.
    const double soft = std::max(1e-6, edge);
    QVector<quint16> weight(int(kMaxOrder) + 1);
    weight[kUnreached] = 256; // the brush never went there: finished and base agree
    for (int v = 1; v <= int(kMaxOrder); ++v) {
        double share = decodeShare(quint16(v));
        if (reverse)
            share = 1.0 - share;
        const double k = std::clamp((progress - share) / soft + 1.0, 0.0, 1.0);
        weight[v] = quint16(std::lround(k * 256.0));
    }

    QImage out(finished.size(), format);
    const int width = finished.width();
    for (int y = 0; y < finished.height(); ++y) {
        const uchar *f = finished.constScanLine(y);
        const uchar *b = base.constScanLine(y);
        const auto *o = reinterpret_cast<const quint16 *>(order.constScanLine(y));
        uchar *d = out.scanLine(y);
        if (format == QImage::Format_Grayscale8) {
            for (int x = 0; x < width; ++x) {
                const int k = weight[o[x]];
                d[x] = uchar(b[x] + (((int(f[x]) - int(b[x])) * k + 128) >> 8));
            }
        } else {
            for (int x = 0; x < width; ++x) {
                const int k = weight[o[x]];
                const int fv = f[4 * x];
                const int bv = b[4 * x];
                const uchar v = uchar(bv + (((fv - bv) * k + 128) >> 8));
                d[4 * x] = v;
                d[4 * x + 1] = v;
                d[4 * x + 2] = v;
                d[4 * x + 3] = f[4 * x + 3];
            }
        }
    }
    return out;
}

void addStroke(Recording &recording, const QVector<float> &touched, double strokeLength)
{
    if (recording.order.isNull())
        return;
    if (recording.order.format() != QImage::Format_Grayscale16)
        recording.order = recording.order.convertToFormat(QImage::Format_Grayscale16);
    const int width = recording.order.width();
    const int height = recording.order.height();
    if (touched.size() != width * height)
        return;

    // A click is a stroke too: it gets a pixel of length, so it still has a place in the order.
    const double stroke = std::max(1.0, strokeLength);
    const double before = std::max(0.0, recording.length);
    const double total = before + stroke;
    const double rescale = before / total;

    for (int y = 0; y < height; ++y) {
        auto *row = reinterpret_cast<quint16 *>(recording.order.scanLine(y));
        const float *reached = touched.constData() + qsizetype(y) * width;
        for (int x = 0; x < width; ++x) {
            if (row[x] != kUnreached) {
                // Already reached by an earlier stroke: keep that time, in the longer whole.
                row[x] = encodeShare(decodeShare(row[x]) * rescale);
            } else if (reached[x] >= 0.0f) {
                row[x] = encodeShare((before + std::min(double(reached[x]), stroke)) / total);
            }
        }
    }
    recording.length = total;
}

} // namespace drift::brushreveal
