#include "engine/color/ScopeAnalysis.h"

#include <QColor>
#include <QPainter>
#include <QPointF>
#include <QPolygonF>

#include <algorithm>
#include <cmath>
#include <vector>

namespace drift {
namespace {

constexpr double kLumaR = 0.2126;
constexpr double kLumaG = 0.7152;
constexpr double kLumaB = 0.0722;
constexpr double kCbScale = 1.8556;
constexpr double kCrScale = 1.5748;

int lumaOf(QRgb px)
{
    return qRound(kLumaR * qRed(px) + kLumaG * qGreen(px) + kLumaB * qBlue(px));
}

// Each pixel's (Cb, Cr) in [-0.5, 0.5] on BT.709 scales.
QPointF chromaOf(double r, double g, double b)
{
    const double y = kLumaR * r + kLumaG * g + kLumaB * b;
    return {(b - y) / kCbScale, (r - y) / kCrScale};
}

QImage blankImage(QSize size)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    return img;
}

} // namespace

HistogramData computeHistogram(const QImage &frame)
{
    HistogramData h;
    const QImage img = frame.convertToFormat(QImage::Format_RGB32);
    for (int row = 0; row < img.height(); ++row) {
        const QRgb *px = reinterpret_cast<const QRgb *>(img.constScanLine(row));
        for (int x = 0; x < img.width(); ++x) {
            h.r[qRed(px[x])]++;
            h.g[qGreen(px[x])]++;
            h.b[qBlue(px[x])]++;
            h.y[lumaOf(px[x])]++;
        }
    }
    return h;
}

QImage renderHistogram(const HistogramData &data, QSize size, bool withLuma)
{
    QImage img = blankImage(size);

    // The ends are where clipped pixels pile up; leaving them out keeps the rest readable.
    quint32 peak = 1;
    for (int i = 1; i < 255; ++i) {
        peak = std::max({peak, data.r[i], data.g[i], data.b[i], data.y[i]});
    }

    const int w = size.width();
    const int h = size.height();
    auto outline = [&](const std::array<quint32, 256> &bins) {
        QPolygonF poly;
        poly << QPointF(0, h);
        for (int x = 0; x < w; ++x) {
            const double v = std::min(1.0, double(bins[x * 256 / w]) / peak);
            poly << QPointF(x, h - v * h);
        }
        poly << QPointF(w - 1, h);
        return poly;
    };

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 60, 60, 110));
    p.drawPolygon(outline(data.r));
    p.setBrush(QColor(60, 255, 60, 110));
    p.drawPolygon(outline(data.g));
    p.setBrush(QColor(70, 120, 255, 110));
    p.drawPolygon(outline(data.b));

    if (!withLuma)
        return img;

    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    p.setBrush(Qt::NoBrush);
    p.setPen(QColor(220, 220, 220, 200));
    QPolygonF luma = outline(data.y);
    luma.remove(0);
    luma.remove(luma.size() - 1);
    p.drawPolyline(luma);
    return img;
}

QImage renderWaveform(const QImage &frame, bool parade, QSize size)
{
    const QImage img = frame.convertToFormat(QImage::Format_RGB32);
    const int w = size.width();
    const int h = size.height();
    const int third = std::max(1, w / 3);
    const int cols = parade ? third : w;

    // Source column -> waveform column, and value -> row (0 at the bottom).
    std::vector<int> colOf(std::max(1, img.width()));
    for (int x = 0; x < img.width(); ++x)
        colOf[x] = std::min(cols - 1, x * cols / img.width());
    std::array<int, 256> rowOf{};
    for (int v = 0; v < 256; ++v)
        rowOf[v] = qRound((h - 1) * (1.0 - v / 255.0));

    std::vector<float> counts(size_t(w) * h, 0.f);
    for (int sy = 0; sy < img.height(); ++sy) {
        const QRgb *px = reinterpret_cast<const QRgb *>(img.constScanLine(sy));
        for (int sx = 0; sx < img.width(); ++sx) {
            if (parade) {
                const int values[3] = {qRed(px[sx]), qGreen(px[sx]), qBlue(px[sx])};
                for (int c = 0; c < 3; ++c) {
                    const int col = std::min(w - 1, c * third + colOf[sx]);
                    counts[size_t(rowOf[values[c]]) * w + col] += 1.f;
                }
            } else {
                counts[size_t(rowOf[lumaOf(px[sx])]) * w + colOf[sx]] += 1.f;
            }
        }
    }

    float peak = 1.f;
    for (float c : counts)
        peak = std::max(peak, c);
    const float logPeak = std::log1p(peak);

    QImage out = blankImage(size);
    for (int row = 0; row < h; ++row) {
        for (int col = 0; col < w; ++col) {
            const float c = counts[size_t(row) * w + col];
            if (c <= 0.f)
                continue;
            const float intensity = std::log1p(c) / logPeak;
            QColor tint(200, 255, 200);
            if (parade) {
                const int channel = std::min(2, col / third);
                tint = channel == 0   ? QColor(255, 70, 70)
                       : channel == 1 ? QColor(70, 255, 70)
                                      : QColor(90, 140, 255);
            }
            tint.setAlphaF(intensity);
            out.setPixelColor(col, row, tint);
        }
    }

    QPainter p(&out);
    p.setPen(QColor(255, 255, 255, 40));
    for (double frac : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        const double y = std::round((h - 1) * (1.0 - frac)) + 0.5;
        p.drawLine(QPointF(0, y), QPointF(w - 1, y));
    }
    return out;
}

QImage renderVectorscope(const QImage &frame, QSize size, bool skinTone)
{
    const QImage img = frame.convertToFormat(QImage::Format_RGB32);
    const int w = size.width();
    const int h = size.height();
    const int side = std::max(1, std::min(w, h));
    const double half = side / 2.0;
    const double cx = w / 2.0;
    const double cy = h / 2.0;

    // Map Cb/Cr in [-0.5, 0.5] onto the square, with Cr pointing up.
    auto binOf = [&](double v) { return std::clamp(int(std::floor((v + 0.5) * side)), 0, side - 1); };

    const size_t bins = size_t(side) * side;
    std::vector<float> count(bins, 0.f);
    std::vector<float> sum(bins * 3, 0.f);
    for (int sy = 0; sy < img.height(); ++sy) {
        const QRgb *px = reinterpret_cast<const QRgb *>(img.constScanLine(sy));
        for (int sx = 0; sx < img.width(); ++sx) {
            const double r = qRed(px[sx]) / 255.0;
            const double g = qGreen(px[sx]) / 255.0;
            const double b = qBlue(px[sx]) / 255.0;
            const QPointF c = chromaOf(r, g, b);
            const int bx = binOf(c.x());
            const int by = side - 1 - binOf(c.y());
            const size_t i = size_t(by) * side + bx;
            count[i] += 1.f;
            sum[i * 3] += float(r);
            sum[i * 3 + 1] += float(g);
            sum[i * 3 + 2] += float(b);
        }
    }

    float peak = 1.f;
    for (float c : count)
        peak = std::max(peak, c);
    const float logPeak = std::log1p(peak);

    QImage out = blankImage(size);
    for (int by = 0; by < side; ++by) {
        for (int bx = 0; bx < side; ++bx) {
            const size_t i = size_t(by) * side + bx;
            if (count[i] <= 0.f)
                continue;
            const float n = count[i];
            QColor tint(int(sum[i * 3] / n * 255), int(sum[i * 3 + 1] / n * 255),
                        int(sum[i * 3 + 2] / n * 255));
            tint.setAlphaF(std::log1p(n) / logPeak);
            out.setPixelColor(int(cx - half) + bx, int(cy - half) + by, tint);
        }
    }

    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor grat(255, 255, 255, 60);
    p.setPen(grat);
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(cx, cy), half - 0.5, half - 0.5);
    p.drawLine(QPointF(cx, cy - half), QPointF(cx, cy + half));
    p.drawLine(QPointF(cx - half, cy), QPointF(cx + half, cy));

    // Targets at 75% for the primaries and secondaries, and the skin-tone line from the same formula.
    const double sat = 0.75;
    const double targets[6][3] = {
        {sat, 0, 0}, {sat, 0, sat}, {0, 0, sat}, {0, sat, sat}, {0, sat, 0}, {sat, sat, 0},
    };
    const double box = std::max(4.0, side / 32.0);
    for (const auto &t : targets) {
        const QPointF c = chromaOf(t[0], t[1], t[2]);
        const QPointF at(cx + c.x() * side, cy - c.y() * side);
        p.drawRect(QRectF(at.x() - box / 2, at.y() - box / 2, box, box));
    }

    const QPointF skin = chromaOf(224 / 255.0, 172 / 255.0, 138 / 255.0);
    const double skinLen = std::hypot(skin.x(), skin.y());
    if (skinTone && skinLen > 0.0) {
        const QPointF dir(skin.x() / skinLen, -skin.y() / skinLen);
        p.drawLine(QPointF(cx, cy), QPointF(cx, cy) + dir * half);
    }
    return out;
}

namespace {

int redOf(QRgb px) { return qRed(px); }
int greenOf(QRgb px) { return qGreen(px); }
int blueOf(QRgb px) { return qBlue(px); }
int cbOf(QRgb px)
{
    const QPointF c = chromaOf(qRed(px) / 255.0, qGreen(px) / 255.0, qBlue(px) / 255.0);
    return std::clamp(qRound((c.x() + 0.5) * 255.0), 0, 255);
}
int crOf(QRgb px)
{
    const QPointF c = chromaOf(qRed(px) / 255.0, qGreen(px) / 255.0, qBlue(px) / 255.0);
    return std::clamp(qRound((c.y() + 0.5) * 255.0), 0, 255);
}

// One line of a waveform: which value of each pixel is plotted, and its colour.
struct Trace
{
    int (*value)(QRgb);
    QColor tint;
};

// Panels side by side; the traces of one panel are drawn on top of each other (an RGB overlay),
// each panel gets an equal slice of the width.
QImage renderTraces(const QImage &frame, const std::vector<std::vector<Trace>> &panels, QSize size)
{
    const QImage img = frame.convertToFormat(QImage::Format_RGB32);
    const int w = std::max(1, size.width());
    const int h = std::max(1, size.height());
    const int np = std::max(1, int(panels.size()));
    const int pw = std::max(1, w / np);

    std::vector<int> colOf(std::max(1, img.width()));
    for (int x = 0; x < img.width(); ++x)
        colOf[x] = std::min(pw - 1, x * pw / img.width());
    std::array<int, 256> rowOf{};
    for (int v = 0; v < 256; ++v)
        rowOf[v] = qRound((h - 1) * (1.0 - v / 255.0));

    std::vector<size_t> first;
    size_t traceCount = 0;
    for (const auto &panel : panels) {
        first.push_back(traceCount);
        traceCount += panel.size();
    }
    const size_t plane = size_t(w) * h;
    std::vector<float> counts(traceCount * plane, 0.f);
    for (int sy = 0; sy < img.height(); ++sy) {
        const QRgb *px = reinterpret_cast<const QRgb *>(img.constScanLine(sy));
        for (int sx = 0; sx < img.width(); ++sx) {
            for (int p = 0; p < np; ++p) {
                const int col = std::min(w - 1, p * pw + colOf[sx]);
                size_t t = first[p];
                for (const Trace &trace : panels[p])
                    counts[t++ * plane + size_t(rowOf[trace.value(px[sx])]) * w + col] += 1.f;
            }
        }
    }

    float peak = 1.f;
    for (float c : counts)
        peak = std::max(peak, c);
    const float logPeak = std::log1p(peak);

    QImage out = blankImage(QSize(w, h));
    for (int row = 0; row < h; ++row) {
        for (int col = 0; col < w; ++col) {
            const int p = std::min(np - 1, col / pw);
            const size_t idx = size_t(row) * w + col;
            float alpha = 0.f, pr = 0.f, pg = 0.f, pb = 0.f;
            for (size_t k = 0; k < panels[p].size(); ++k) {
                const float c = counts[(first[p] + k) * plane + idx];
                if (c <= 0.f)
                    continue;
                const float intensity = std::log1p(c) / logPeak;
                const QColor &tint = panels[p][k].tint;
                alpha += intensity;
                pr += tint.red() * intensity;
                pg += tint.green() * intensity;
                pb += tint.blue() * intensity;
            }
            if (alpha <= 0.f)
                continue;
            QColor px(std::min(255, int(pr / alpha)), std::min(255, int(pg / alpha)),
                      std::min(255, int(pb / alpha)));
            px.setAlphaF(std::min(1.f, alpha));
            out.setPixelColor(col, row, px);
        }
    }

    QPainter painter(&out);
    painter.setPen(QColor(255, 255, 255, 40));
    for (double frac : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        const double y = std::round((h - 1) * (1.0 - frac)) + 0.5;
        painter.drawLine(QPointF(0, y), QPointF(w - 1, y));
    }
    for (int p = 1; p < np; ++p)
        painter.drawLine(QPointF(p * pw, 0), QPointF(p * pw, h - 1));
    return out;
}

} // namespace

QImage renderScope(const QImage &frame, const QString &kind, const QString &channels, bool skinTone,
                   QSize size)
{
    const Trace luma{lumaOf, QColor(200, 255, 200)};
    const Trace red{redOf, QColor(255, 70, 70)};
    const Trace green{greenOf, QColor(70, 255, 70)};
    const Trace blue{blueOf, QColor(90, 140, 255)};
    const Trace cb{cbOf, QColor(90, 140, 255)};
    const Trace cr{crOf, QColor(255, 70, 70)};

    if (kind == QLatin1String("histogram"))
        return renderHistogram(computeHistogram(frame), size, channels == QLatin1String("yrgb"));
    if (kind == QLatin1String("vectorscope"))
        return renderVectorscope(frame, size, skinTone);
    if (kind == QLatin1String("parade")) {
        if (channels == QLatin1String("yrgb"))
            return renderTraces(frame, {{luma}, {red}, {green}, {blue}}, size);
        if (channels == QLatin1String("ycbcr"))
            return renderTraces(frame, {{luma}, {cb}, {cr}}, size);
        return renderTraces(frame, {{red}, {green}, {blue}}, size);
    }
    if (channels == QLatin1String("rgb"))
        return renderTraces(frame, {{red, green, blue}}, size);
    if (channels == QLatin1String("red"))
        return renderTraces(frame, {{red}}, size);
    if (channels == QLatin1String("green"))
        return renderTraces(frame, {{green}}, size);
    if (channels == QLatin1String("blue"))
        return renderTraces(frame, {{blue}}, size);
    if (channels == QLatin1String("cbcr"))
        return renderTraces(frame, {{cb, cr}}, size);
    return renderTraces(frame, {{luma}}, size);
}

QImage renderWarpCloud(const QImage &frame, colorwarp::Model model, bool tone, double axisDegrees, QSize size)
{
    QImage img = frame.convertToFormat(QImage::Format_RGB32);
    // Enough points for a cloud, and the same cost for every preview size.
    if (img.width() > 480)
        img = img.scaledToWidth(480, Qt::FastTransformation);
    const int w = std::max(1, size.width());
    const int h = std::max(1, size.height());
    const double half = std::min(w, h) / 2.0 * colorwarp::kWebReach;
    std::vector<float> count(size_t(w) * h, 0.f);
    std::vector<float> sum(count.size() * 3, 0.f);
    for (int sy = 0; sy < img.height(); ++sy) {
        const QRgb *px = reinterpret_cast<const QRgb *>(img.constScanLine(sy));
        for (int sx = 0; sx < img.width(); ++sx) {
            const double rgb[3] = {qRed(px[sx]) / 255.0, qGreen(px[sx]) / 255.0, qBlue(px[sx]) / 255.0};
            const colorwarp::Hsb c = colorwarp::toHsb(rgb, model);
            double x = 0.0;
            double y = 0.0;
            if (tone) {
                const colorwarp::Point p = colorwarp::tonePointOf(c, axisDegrees);
                x = p.x * (w - 1);
                y = (1.0 - p.y) * (h - 1);
            } else {
                const colorwarp::Point p = colorwarp::webToView(colorwarp::planeOf(c));
                x = w / 2.0 + p.x * half;
                y = h / 2.0 - p.y * half;
            }
            const size_t i = size_t(std::clamp(int(y), 0, h - 1)) * w + std::clamp(int(x), 0, w - 1);
            count[i] += 1.f;
            for (int k = 0; k < 3; ++k)
                sum[i * 3 + k] += float(rgb[k]);
        }
    }
    float peak = 1.f;
    for (const float c : count)
        peak = std::max(peak, c);
    const float logPeak = std::log1p(peak);
    QImage out(w, h, QImage::Format_ARGB32);
    out.fill(Qt::transparent);
    for (int y = 0; y < h; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * w + x;
            if (count[i] <= 0.f)
                continue;
            // Halfway to white, so a cloud of dark colours shows on the dark web.
            const auto channel = [&](int k) { return int(127.5f + 127.5f * sum[i * 3 + k] / count[i]); };
            const float alpha = 0.5f + 0.5f * std::log1p(count[i]) / logPeak;
            line[x] = qRgba(channel(0), channel(1), channel(2), int(alpha * 255));
        }
    }
    return out;
}

} // namespace drift
