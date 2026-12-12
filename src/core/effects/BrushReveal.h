#pragma once

#include "core/base/Time.h"

#include <QImage>
#include <QString>
#include <QVector>

namespace drift {

struct Mask;

// Dafin: a painted (brush) mask playing its strokes back.
//
// Every stroke painted into a brush mask also records, per pixel, how far along all the strokes
// recorded so far the brush first reached it: a 16-bit "order" map the size of the matte, holding a
// share of the whole length (1..65535; 0 where the brush never went). With the matte as it was before
// the first recorded stroke (the "base"), any moment of the painting can be rebuilt from the finished
// matte alone: a pixel the brush has reached shows its finished value, one it has not reached yet
// still shows the base. So the Eraser over a video wipes it away along the strokes, the way a brush
// painting the picture below in would, and a Brush stroke paints the clip in.
//
// "First" reached rather than last: strokes laid side by side overlap, and the strip they share
// belongs to the stroke that got there first. A pixel painted and then erased by a later stroke shows
// its final (erased) value from the first stroke on, which is the honest answer a single map can give.
namespace brushreveal {

constexpr quint16 kUnreached = 0;
constexpr quint16 kMaxOrder = 65535;

// The share of the whole length (0..1) stored as an order value, and back (-1 for kUnreached).
quint16 encodeShare(double share);
double decodeShare(quint16 value);

// The PNG text key holding the recorded strokes' whole length, in matte pixels.
QString lengthKey();

// How far through its painting a mask is, `maskTimeUs` after the mask's own start: 0 until the
// delay has passed, 1 once the whole duration has. 1 when the mask does not play its strokes.
double progressAt(const Mask &mask, TimeUs maskTimeUs);

// The matte `progress` of the way through the painting. `finished` and `base` are the same size and
// either Grayscale8 or RGBA8888 with the coverage in R (as decodedStillImage hands them out); `order`
// is a Grayscale16 order map of that size. A pixel reached by `progress` shows `finished`, one
// further along `base`, and over `edge` (a share of the whole length) ahead of the brush it blends,
// so the brush's leading edge is soft rather than a stair of whole pixels. `reverse` plays the
// strokes from their end back to their start. Null when the inputs do not fit together.
QImage frameAt(const QImage &finished, const QImage &base, const QImage &order, double progress,
               bool reverse, double edge);

// An order map resized to `size`, nearest pixel: times must not be blended across a stroke's edge.
QImage resizedOrder(const QImage &order, const QSize &size);

// A recording in progress: the order map, and the whole length of the strokes it holds.
struct Recording
{
    QImage order; // Grayscale16
    double length = 0.0;
};

// Adds one stroke to `recording`. `touched` has one entry per pixel of the order map: the distance
// along this stroke (in the same pixels as `strokeLength`) at which the brush first reached that
// pixel, or a negative number where it did not. Pixels the recording had already reached keep their
// time (rescaled, since the whole length grew); the rest that this stroke reached get theirs.
void addStroke(Recording &recording, const QVector<float> &touched, double strokeLength);

} // namespace brushreveal
} // namespace drift
