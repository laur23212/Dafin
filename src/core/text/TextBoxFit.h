#pragma once

#include <QPointF>
#include <QString>
#include <QtMath>

#include <cmath>
#include <functional>

#include "core/text/TextStyle.h"

// Dafin: the box of a text clip wraps its text. When the text is typed or pasted over, the box is
// fitted to the new text: taller or shorter, and narrower or wider, so there is no empty row under
// the last line and nothing hangs outside the box. All lengths are project pixels.
namespace drift {

struct TextBox
{
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
};

struct TextMeasure
{
    double widest = 0.0;      // the longest laid-out line
    double height = 0.0;      // all lines together
    bool softWrapped = false; // at least one line broke because it ran out of width
    int lines = 0;            // how many lines it was laid out in
};

// `ref` and `oldText` are the box and the text as they were before the edit. `rotation` is degrees
// about the box centre.
inline TextBox fitTextBox(const TextBox &ref, const QString &oldText, const QString &newText, double frameW,
                          double frameH, double rotation, TextAlign align, TextVAlign valign,
                          const std::function<TextMeasure(const QString &, double)> &measure)
{
    if (newText == oldText || newText.trimmed().isEmpty() || ref.w <= 0.0 || frameW <= 0.0 || frameH <= 0.0)
        return ref;

    // The widest a box may get on its own.
    const double widestAllowed = qMax(ref.w, 0.95 * frameW);
    // A box whose old text was wrapping is a column the user chose: keep its width. One that held
    // only whole lines was hugging them, so the new text may spread out, leaving on the far side
    // the margin the box has on its anchored side.
    const bool column = measure(oldText, ref.w).softWrapped;
    double wrap = ref.w;
    if (!column) {
        const double margin = align == TextAlign::Right   ? frameW - ref.x - ref.w
                              : align == TextAlign::Center ? 0.05 * frameW
                                                           : ref.x;
        const double preferred = qBound(0.5 * frameW, frameW - 2.0 * margin, 0.95 * frameW);
        wrap = qMax(ref.w, preferred);
    }
    TextMeasure m = measure(newText, wrap);
    // Taller than the picture: spread sideways before letting it run off.
    if (m.height > frameH && wrap < widestAllowed) {
        wrap = widestAllowed;
        m = measure(newText, wrap);
    }
    if (m.height <= 0.0)
        return ref;

    TextBox box;
    // Wrapped text keeps the width it wrapped at (shrinking to the longest line would creep
    // narrower with every paste); whole lines are hugged.
    box.w = m.softWrapped ? wrap : qMax(1.0, std::ceil(m.widest) + 1.0);
    box.h = std::ceil(m.height);

    // The text stays where it is: the edge or centre it is aligned to does not move.
    const double fx = align == TextAlign::Right ? 1.0 : align == TextAlign::Center ? 0.5 : 0.0;
    const double fy = valign == TextVAlign::Bottom ? 1.0 : valign == TextVAlign::Middle ? 0.5 : 0.0;
    const double radians = qDegreesToRadians(rotation);
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    const auto turned = [&](const QPointF &p) { return QPointF(c * p.x() - s * p.y(), s * p.x() + c * p.y()); };
    const QPointF oldAnchor((fx - 0.5) * ref.w, (fy - 0.5) * ref.h);
    const QPointF newAnchor((fx - 0.5) * box.w, (fy - 0.5) * box.h);
    const QPointF centre = QPointF(ref.x + ref.w * 0.5, ref.y + ref.h * 0.5) + turned(oldAnchor) - turned(newAnchor);
    box.x = centre.x() - box.w * 0.5;
    box.y = centre.y() - box.h * 0.5;

    // A box that started inside the picture stays inside it when it can.
    const auto keepInside = [](double pos, double size, double frame, double oldPos, double oldSize) {
        const bool wasInside = oldPos >= -0.5 && oldPos + oldSize <= frame + 0.5;
        if (!wasInside || size > frame || (pos >= 0.0 && pos + size <= frame))
            return pos;
        const double margin = qMin(0.02 * frame, (frame - size) * 0.5);
        return qBound(margin, pos, frame - size - margin);
    };
    if (qFuzzyIsNull(rotation)) {
        box.x = keepInside(box.x, box.w, frameW, ref.x, ref.w);
        box.y = keepInside(box.y, box.h, frameH, ref.y, ref.h);
    }
    return box;
}

} // namespace drift
