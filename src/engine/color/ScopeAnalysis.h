#pragma once

#include "core/effects/ColorWarp.h"

#include <array>

#include <QImage>
#include <QSize>
#include <QString>
#include <QtGlobal>

namespace drift {

struct HistogramData
{
    std::array<quint32, 256> r{}, g{}, b{}, y{};
};

HistogramData computeHistogram(const QImage &frame);
// withLuma draws the luma outline over the red, green and blue fills (the "YRGB" histogram).
QImage renderHistogram(const HistogramData &data, QSize size = {256, 128}, bool withLuma = true);
QImage renderWaveform(const QImage &frame, bool parade, QSize size = {256, 256});
// skinTone draws the skin-tone line from the centre.
QImage renderVectorscope(const QImage &frame, QSize size = {256, 256}, bool skinTone = true);

// The Video Scopes under the preview. kind: "parade", "waveform", "vectorscope" or "histogram".
// channels: parade "rgb" | "yrgb" | "ycbcr"; waveform "y" | "cbcr" | "rgb" | "red" | "green" |
// "blue"; histogram "rgb" | "yrgb"; vectorscope takes none (skinTone shows its skin-tone line).
// An unknown channel set falls back to the kind's first one.
QImage renderScope(const QImage &frame, const QString &kind, const QString &channels, bool skinTone,
                   QSize size = {256, 256});

// Dafin: the picture's colours as a cloud on the Color Warper's web, or on its tone grid (`tone`):
// the colour at `axisDegrees` to the right, brightness up. Only the cloud, on a clear ground.
QImage renderWarpCloud(const QImage &frame, colorwarp::Model model, bool tone, double axisDegrees,
                       QSize size = {320, 320});

} // namespace drift
