#pragma once

#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <algorithm>
#include <cmath>

// Dafin: the AI selection tools (Object Selection, Quick Selection, selection layers) turn pointer
// input into SAM2 prompts here. Pure functions on the session's prompt list, [{x, y, include,
// label}] normalized to the clip frame, so they can be tested without a model.
//
// SAM2's prompt encoder takes one label per point: 1 include, 0 exclude, and a box as two corner
// points labelled 2 (top-left) and 3 (bottom-right). The decoder graph Dafin ships takes the raw
// labels (it pads with -1 itself), so a box needs nothing more than these two points.
namespace drift::selection {

enum Label : int { Exclude = 0, Include = 1, BoxTopLeft = 2, BoxBottomRight = 3 };

// How a click, hover, box or stroke combines with the prompt already there, as in Photoshop:
// plain starts a new selection, Shift adds to it, Ctrl takes away (Alt is the window manager's on
// Linux).
enum class Mode { New, Add, Subtract };

// Points more than this and SAM2's answer stops improving while each decode gets slower; strokes
// are thinned to stay under it.
constexpr int kMaxPromptPoints = 32;
// A box smaller than this share of the frame on either side is a click that wobbled.
constexpr double kMinBoxSide = 0.01;

inline Mode modeFromModifiers(bool shift, bool ctrl)
{
    return ctrl ? Mode::Subtract : (shift ? Mode::Add : Mode::New);
}

inline Mode modeFromString(const QString &mode)
{
    if (mode == QLatin1String("add"))
        return Mode::Add;
    if (mode == QLatin1String("subtract"))
        return Mode::Subtract;
    return Mode::New;
}

// The SAM2 label of one prompt entry: "label" when it is one SAM2 knows, else from "include"
// (entries made before the box existed have only that, and default to include).
inline int labelOf(const QVariantMap &point)
{
    bool ok = false;
    const int label = point.value(QStringLiteral("label")).toInt(&ok);
    if (ok && label >= Exclude && label <= BoxBottomRight)
        return label;
    return point.value(QStringLiteral("include"), true).toBool() ? Include : Exclude;
}

inline bool isBoxCorner(const QVariantMap &point)
{
    const int label = labelOf(point);
    return label == BoxTopLeft || label == BoxBottomRight;
}

inline QVariantMap promptPoint(double x, double y, int label)
{
    return QVariantMap{{QStringLiteral("x"), x},
                       {QStringLiteral("y"), y},
                       {QStringLiteral("include"), label != Exclude},
                       {QStringLiteral("label"), label}};
}

// Include points and box corners: what the "Cut out" and "Keep as layer" buttons need.
inline bool hasSubject(const QVariantList &points)
{
    for (const QVariant &v : points) {
        if (labelOf(v.toMap()) != Exclude)
            return true;
    }
    return false;
}

inline QVariantList withoutBox(const QVariantList &points)
{
    QVariantList out;
    for (const QVariant &v : points) {
        if (!isBoxCorner(v.toMap()))
            out.append(v);
    }
    return out;
}

// The box as SAM2's two corner points, clamped to the frame and ordered; empty when too small.
inline QVariantList boxPrompt(const QRectF &normalized)
{
    const QRectF box = normalized.normalized().intersected(QRectF(0, 0, 1, 1));
    if (box.width() < kMinBoxSide || box.height() < kMinBoxSide)
        return {};
    return {promptPoint(box.left(), box.top(), BoxTopLeft),
            promptPoint(box.right(), box.bottom(), BoxBottomRight)};
}

// Object Selection click (and the hover preview of one): a new selection is just this point;
// Shift adds an include point, Ctrl an exclude point. Taking away from nothing changes nothing.
inline QVariantList applyClick(const QVariantList &current, double x, double y, Mode mode)
{
    switch (mode) {
    case Mode::New:
        return {promptPoint(x, y, Include)};
    case Mode::Add: {
        QVariantList out = current;
        out.append(promptPoint(x, y, Include));
        return out;
    }
    case Mode::Subtract: {
        if (!hasSubject(current))
            return current;
        QVariantList out = current;
        out.append(promptPoint(x, y, Exclude));
        return out;
    }
    }
    return current;
}

// Object Selection drag: SAM2 takes one box, so a new box replaces the old one. Ctrl-drag cannot
// subtract a box in SAM2, so it excludes the box's centre, which is usually the object in it.
inline QVariantList applyBox(const QVariantList &current, const QRectF &normalized, Mode mode)
{
    const QVariantList box = boxPrompt(normalized);
    if (box.isEmpty())
        return current;
    if (mode == Mode::Subtract) {
        const QPointF c = normalized.normalized().center();
        return applyClick(current, c.x(), c.y(), Mode::Subtract);
    }
    QVariantList out = mode == Mode::New ? QVariantList() : withoutBox(current);
    out.append(box);
    return out;
}

// Points along a stroke (normalized to a frameW x frameH frame) every `spacingPx` frame pixels of
// path length: the first point, then one per step, then the end when it is half a step past the
// last one kept.
inline QVector<QPointF> resampleStroke(const QVector<QPointF> &stroke, double spacingPx, double frameW,
                                       double frameH)
{
    QVector<QPointF> out;
    if (stroke.isEmpty())
        return out;
    const double w = std::max(1.0, frameW);
    const double h = std::max(1.0, frameH);
    const double spacing = std::max(1.0, spacingPx);
    out.append(stroke.first());
    double carried = 0.0; // path length since the last point kept
    for (int i = 1; i < stroke.size(); ++i) {
        const QPointF a = stroke.at(i - 1);
        const QPointF b = stroke.at(i);
        const double segment = std::hypot((b.x() - a.x()) * w, (b.y() - a.y()) * h);
        if (segment <= 0.0)
            continue;
        double along = spacing - carried;
        while (along <= segment) {
            const double t = along / segment;
            out.append(QPointF(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t));
            along += spacing;
        }
        carried = segment - (along - spacing);
    }
    if (carried >= spacing * 0.5 && stroke.size() > 1)
        out.append(stroke.last());
    return out;
}

// At most `maxPoints` entries: box corners always stay; the rest are thinned evenly, the newest
// always kept, order unchanged.
inline QVariantList capPrompt(const QVariantList &points, int maxPoints = kMaxPromptPoints)
{
    if (points.size() <= maxPoints)
        return points;
    QList<int> loose;
    int corners = 0;
    for (int i = 0; i < points.size(); ++i) {
        if (isBoxCorner(points.at(i).toMap()))
            ++corners;
        else
            loose.append(i);
    }
    const int budget = std::max(1, maxPoints - corners);
    QList<bool> keep(points.size(), false);
    for (int i = 0; i < points.size(); ++i)
        keep[i] = isBoxCorner(points.at(i).toMap());
    if (loose.size() <= budget) {
        for (int i : loose)
            keep[i] = true;
    } else {
        // Evenly through the loose points, ending exactly on the newest.
        for (int k = 0; k < budget; ++k) {
            const int pick = budget == 1 ? loose.size() - 1
                                         : int(std::lround(double(k) * (loose.size() - 1) / (budget - 1)));
            keep[loose.at(pick)] = true;
        }
    }
    QVariantList out;
    for (int i = 0; i < points.size(); ++i) {
        if (keep.at(i))
            out.append(points.at(i));
    }
    return out;
}

// Quick Selection: the stroke becomes include points (exclude with `subtract`) one brush radius
// apart, added to `base` (the prompt before the stroke began). `brushSize` is the brush diameter
// as a share of the frame's width, like the mask brush's.
inline QVariantList applyStroke(const QVariantList &base, const QVector<QPointF> &stroke, double brushSize,
                                bool subtract, double frameW, double frameH, int maxPoints = kMaxPromptPoints)
{
    if (stroke.isEmpty())
        return base;
    if (subtract && !hasSubject(base))
        return base;
    const double radiusPx = std::max(4.0, brushSize * std::max(1.0, frameW) * 0.5);
    QVariantList out = base;
    for (const QPointF &p : resampleStroke(stroke, radiusPx, frameW, frameH))
        out.append(promptPoint(p.x(), p.y(), subtract ? Exclude : Include));
    return capPrompt(out, maxPoints);
}

// A cache key for a prompt, with points snapped to a `grid` x `grid` lattice, so hovering back over
// a spot reuses its decode.
inline QString promptKey(const QVariantList &points, int grid = 256)
{
    QString key;
    for (const QVariant &v : points) {
        const QVariantMap p = v.toMap();
        key += QStringLiteral("%1,%2,%3;")
                   .arg(std::lround(p.value(QStringLiteral("x")).toDouble() * grid))
                   .arg(std::lround(p.value(QStringLiteral("y")).toDouble() * grid))
                   .arg(labelOf(p));
    }
    return key;
}

// "Selection 1", "Selection 2", …: one past the highest number already used with `stem`, so a
// deleted layer's number is not handed out twice in a row.
inline QString nextLayerName(const QStringList &existing, const QString &stem)
{
    int highest = 0;
    const QString prefix = stem + QLatin1Char(' ');
    for (const QString &name : existing) {
        if (!name.startsWith(prefix))
            continue;
        bool ok = false;
        const int n = name.mid(prefix.size()).toInt(&ok);
        if (ok)
            highest = std::max(highest, n);
    }
    return prefix + QString::number(highest + 1);
}

} // namespace drift::selection
