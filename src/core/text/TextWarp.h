#pragma once

#include <QCoreApplication>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QtMath>

#include <cmath>

// Dafin: Filmora's text shapes. The letters of a title are warped as one piece into an arc, a
// wave, a flag and so on (Photoshop's "Warp Text" family). The warp is a map of the plane: every
// point of every glyph outline is moved by it, so strokes, shadows and glows drawn from the
// outlines follow the shape. It is measured against the block's ink box (the box around the
// letters): `amount` is -100..100, 0 leaves the text straight and a negative amount bends the
// other way. Header only, no Skia, so the maths is tested on its own (tst_textwarp).
namespace drift {

enum class TextWarpShape {
    None,
    Arc,
    ArcLower,
    ArcUpper,
    Arch,
    Bulge,
    Pinch,
    Flag,
    Wave,
    Fish,
    Rise,
    Fisheye,
    Inflate,
    Twist,
    Circle,
};

struct TextWarpShapeInfo
{
    TextWarpShape shape;
    const char *id;
    const char *label; // translated through QCoreApplication::translate("TextWarp", label)
};

inline const QList<TextWarpShapeInfo> &textWarpShapes()
{
    static const QList<TextWarpShapeInfo> shapes{
        {TextWarpShape::None, "none", QT_TRANSLATE_NOOP("TextWarp", "None")},
        {TextWarpShape::Arc, "arc", QT_TRANSLATE_NOOP("TextWarp", "Arc")},
        {TextWarpShape::ArcLower, "arcLower", QT_TRANSLATE_NOOP("TextWarp", "Arc lower")},
        {TextWarpShape::ArcUpper, "arcUpper", QT_TRANSLATE_NOOP("TextWarp", "Arc upper")},
        {TextWarpShape::Arch, "arch", QT_TRANSLATE_NOOP("TextWarp", "Arch")},
        {TextWarpShape::Bulge, "bulge", QT_TRANSLATE_NOOP("TextWarp", "Bulge")},
        {TextWarpShape::Pinch, "pinch", QT_TRANSLATE_NOOP("TextWarp", "Pinch")},
        {TextWarpShape::Flag, "flag", QT_TRANSLATE_NOOP("TextWarp", "Flag")},
        {TextWarpShape::Wave, "wave", QT_TRANSLATE_NOOP("TextWarp", "Wave")},
        {TextWarpShape::Fish, "fish", QT_TRANSLATE_NOOP("TextWarp", "Fish")},
        {TextWarpShape::Rise, "rise", QT_TRANSLATE_NOOP("TextWarp", "Rise")},
        {TextWarpShape::Fisheye, "fisheye", QT_TRANSLATE_NOOP("TextWarp", "Fisheye")},
        {TextWarpShape::Inflate, "inflate", QT_TRANSLATE_NOOP("TextWarp", "Inflate")},
        {TextWarpShape::Twist, "twist", QT_TRANSLATE_NOOP("TextWarp", "Twist")},
        {TextWarpShape::Circle, "circle", QT_TRANSLATE_NOOP("TextWarp", "Circle")},
    };
    return shapes;
}

inline QString textWarpShapeToString(TextWarpShape shape)
{
    for (const TextWarpShapeInfo &info : textWarpShapes())
        if (info.shape == shape)
            return QString::fromLatin1(info.id);
    return QStringLiteral("none");
}

// Unknown names (a newer project, a typo in a template) read as no shape.
inline TextWarpShape textWarpShapeFromString(const QString &id)
{
    for (const TextWarpShapeInfo &info : textWarpShapes())
        if (id.compare(QLatin1String(info.id), Qt::CaseInsensitive) == 0)
            return info.shape;
    return TextWarpShape::None;
}

inline QString textWarpShapeLabel(TextWarpShape shape)
{
    for (const TextWarpShapeInfo &info : textWarpShapes())
        if (info.shape == shape)
            return QCoreApplication::translate("TextWarp", info.label);
    return QString();
}

// Whether this shape and amount move anything at all.
inline bool textWarpActive(TextWarpShape shape, double amount)
{
    return shape != TextWarpShape::None && std::abs(amount) >= 0.5;
}

namespace textwarp_detail {

// Text laid round a circle whose centre sits below the box (above it for a negative amount). The
// box's middle line keeps its length; `sweep` is the angle that line takes.
inline QPointF polar(const QRectF &box, const QPointF &p, double sweep, bool down)
{
    const double cx = box.center().x();
    const double cy = box.center().y();
    // A negative amount is the same arc drawn upside down: mirror, bend, mirror back.
    const double y = down ? 2.0 * cy - p.y() : p.y();
    const double radius = box.width() / sweep;
    const double theta = (p.x() - cx) / radius;
    const double r = radius + (cy - y);
    const double x2 = cx + r * std::sin(theta);
    double y2 = cy + radius - r * std::cos(theta);
    if (down)
        y2 = 2.0 * cy - y2;
    return QPointF(x2, y2);
}

} // namespace textwarp_detail

// Where the point `p` of a block whose letters fill `box` goes. Every shape is the identity at
// amount 0 and continuous in the amount, so keyframing the amount animates the shape smoothly.
inline QPointF warpTextPoint(TextWarpShape shape, double amount, const QRectF &box, const QPointF &p)
{
    if (!textWarpActive(shape, amount) || box.width() < 1.0 || box.height() < 1.0)
        return p;
    const double k = qBound(-100.0, amount, 100.0) / 100.0;
    const double w = box.width();
    const double h = box.height();
    const double cx = box.center().x();
    const double cy = box.center().y();
    const double u = (p.x() - cx) / (w * 0.5); // -1 at the left edge, 1 at the right
    const double v = (p.y() - cy) / (h * 0.5); // -1 at the top, 1 at the bottom
    const double t = (v + 1.0) * 0.5;          // 0 at the top, 1 at the bottom
    const double hump = 1.0 - u * u;           // 1 in the middle, 0 at both ends
    double dx = 0.0;
    double dy = 0.0;
    switch (shape) {
    case TextWarpShape::None:
        return p;
    case TextWarpShape::Arc:
    case TextWarpShape::Circle: {
        // Arc: up to half a circle; Circle: up to the whole way round.
        const double sweep = std::abs(k) * (shape == TextWarpShape::Circle ? 2.0 * M_PI : M_PI);
        if (sweep < 1e-3)
            return p;
        return textwarp_detail::polar(box, p, sweep, k < 0.0);
    }
    case TextWarpShape::ArcLower:
        dy = k * h * 0.8 * hump * t; // the bottom edge sags, the top stays
        break;
    case TextWarpShape::ArcUpper:
        dy = -k * h * 0.8 * hump * (1.0 - t); // the top edge rises, the bottom stays
        break;
    case TextWarpShape::Arch:
        dy = -k * h * 1.0 * hump; // the whole line lifts in the middle
        break;
    case TextWarpShape::Bulge:
        dy = k * h * 0.7 * hump * v; // taller in the middle
        break;
    case TextWarpShape::Pinch:
        dy = -k * h * 0.35 * hump * v; // thinner in the middle (0.5 flattened the middle to nothing)
        break;
    case TextWarpShape::Flag:
        dy = -k * h * 0.45 * std::sin(M_PI * u); // one ripple, top and bottom together
        break;
    case TextWarpShape::Wave: {
        // One and a half ripples, with the letters swelling and thinning as they go.
        const double phase = 1.5 * M_PI * u;
        dy = -k * h * 0.4 * std::sin(phase) + k * h * 0.15 * std::cos(phase) * v;
        break;
    }
    case TextWarpShape::Fish: {
        // A body swelling left of centre that narrows to a tail at the right.
        const double b = (u + 0.2) / 0.55;
        const double body = std::exp(-b * b) - 0.35 * qMax(0.0, u);
        dy = k * h * 0.6 * v * body;
        break;
    }
    case TextWarpShape::Rise:
        dy = -k * h * 0.6 * std::sin(M_PI * 0.5 * qBound(-1.0, u, 1.0)); // climbs left to right
        break;
    case TextWarpShape::Fisheye: {
        // A lens over the middle: everything near the centre is magnified.
        const double s = k * 0.45 * std::exp(-1.2 * (u * u + 0.25 * v * v));
        dx = (p.x() - cx) * s;
        dy = (p.y() - cy) * s;
        break;
    }
    case TextWarpShape::Inflate:
        dy = k * h * 0.55 * hump * v;
        dx = k * w * 0.04 * u * (1.0 - qMin(1.0, v * v));
        break;
    case TextWarpShape::Twist: {
        // The block turns about its middle line, more towards each end.
        const double angle = k * (M_PI / 3.0) * qBound(-1.0, u, 1.0);
        const double yy = p.y() - cy;
        dx = -yy * std::sin(angle) * 0.5;
        dy = yy * (std::cos(angle) - 1.0);
        break;
    }
    }
    return QPointF(p.x() + dx, p.y() + dy);
}

// The box the warped letters can reach, sampled over `box` (a little beyond it, for strokes).
// Used to make the picture big enough before anything is drawn.
inline QRectF textWarpBounds(TextWarpShape shape, double amount, const QRectF &box)
{
    if (!textWarpActive(shape, amount) || box.width() < 1.0 || box.height() < 1.0)
        return box;
    const QRectF probe = box.adjusted(-box.width() * 0.02, -box.height() * 0.1, box.width() * 0.02,
                                      box.height() * 0.1);
    double left = box.left(), right = box.right(), top = box.top(), bottom = box.bottom();
    const int cols = 32;
    const int rows = 8;
    for (int i = 0; i <= cols; ++i) {
        for (int j = 0; j <= rows; ++j) {
            const QPointF p(probe.left() + probe.width() * i / cols, probe.top() + probe.height() * j / rows);
            const QPointF q = warpTextPoint(shape, amount, box, p);
            left = qMin(left, q.x());
            right = qMax(right, q.x());
            top = qMin(top, q.y());
            bottom = qMax(bottom, q.y());
        }
    }
    return QRectF(QPointF(left, top), QPointF(right, bottom));
}

} // namespace drift
