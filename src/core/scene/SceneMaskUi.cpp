#include "core/scene/SceneMaskUi.h"

#include "core/scene/SceneMaskEdit.h"
#include "core/scene/SceneMaskKernel.h"
#include "core/scene/SceneMotion.h"
#include "core/scene/SceneTitle.h"

#include <algorithm>
#include <cmath>

namespace drift::scene::ui {

namespace {

namespace mk = maskkernel;

QString shapeWord(const QString &shape)
{
    if (shape == QLatin1String("ellipse"))
        return QStringLiteral("Ellipse");
    if (shape == QLatin1String("path"))
        return QStringLiteral("Path");
    return QStringLiteral("Rectangle");
}

const char *shapeName(mk::Shape s)
{
    return s == mk::Shape::Ellipse ? "ellipse" : s == mk::Shape::Path ? "path" : "rect";
}

const char *modeName(mk::Mode m)
{
    return m == mk::Mode::Subtract ? "subtract" : m == mk::Mode::Intersect ? "intersect" : "add";
}

QString pxText(double v)
{
    return QString::number(v, 'f', std::abs(v - std::round(v)) < 1e-9 ? 0 : 1);
}

QJsonArray pt(double x, double y)
{
    return QJsonArray{x, y};
}

QJsonArray toArray(const mk::Poly &p)
{
    QJsonArray a;
    for (const mk::Pt &q : p)
        a.append(pt(q[0], q[1]));
    return a;
}

const motion::Node *nodeOf(const std::optional<Scene> &sc, const QString &id)
{
    if (!sc || !sc->motion)
        return nullptr;
    const auto it = sc->motion->nodes.constFind(id);
    return it == sc->motion->nodes.constEnd() ? nullptr : &*it;
}

QString layerLabel(const QJsonObject &doc, const QString &id)
{
    for (const QJsonValue &v : doc.value(QStringLiteral("actors")).toArray()) {
        const QJsonObject a = v.toObject();
        if (a.value(QStringLiteral("id")).toString() == id) {
            const QString label = a.value(QStringLiteral("name")).toString();
            return label.isEmpty() ? id : label;
        }
    }
    return id;
}

} // namespace

QJsonArray maskRows(const QJsonObject &doc, const QString &actorId, double t, const QJsonObject &params)
{
    QJsonArray rows;
    const std::optional<Scene> sc = loadScene(doc, params);
    const motion::Node *node = nodeOf(sc, actorId);
    if (!node)
        return rows;
    QHash<QString, int> perShape;
    int index = 0;
    for (const motion::MaskDef &d : node->masks) {
        const mk::Mask m = motion::maskAt(d, t);
        const QString shape = QLatin1String(shapeName(m.shape));
        const int n = ++perShape[shape];
        QJsonArray keyed;
        const auto keyedIf = [&](const motion::Track &tr, const char *name) {
            if (!tr.keys.isEmpty())
                keyed.append(QLatin1String(name));
        };
        keyedIf(d.box, "box");
        keyedIf(d.center, "center");
        keyedIf(d.radii, "radii");
        keyedIf(d.points, "points");
        keyedIf(d.rotationDeg, "rotationDeg");
        keyedIf(d.feather, "feather");
        keyedIf(d.expansion, "expansion");
        keyedIf(d.opacity, "opacity");
        const QString label = QStringLiteral("%1 %2").arg(shapeWord(shape)).arg(n);
        const QString mode = QLatin1String(modeName(m.mode));
        QString sentence = index == 0 ? QStringLiteral("Shows the inside of the shape.")
                           : mode == QLatin1String("subtract") ? QStringLiteral("Cuts this shape out of the masks above.")
                           : mode == QLatin1String("intersect") ? QStringLiteral("Keeps only where it overlaps the masks above.")
                                                                : QStringLiteral("Adds the inside of the shape to the masks above.");
        if (m.invert)
            sentence = QStringLiteral("Shows everything except the shape.");
        if (m.feather > 0)
            sentence += QStringLiteral(" Soft edge of %1 px.").arg(pxText(m.feather));
        if (m.expansion != 0)
            sentence += QStringLiteral(" %1 by %2 px.").arg(m.expansion > 0 ? QStringLiteral("Grown") : QStringLiteral("Shrunk"), pxText(std::abs(m.expansion)));
        QJsonArray warnings;
        if (!d.enabled)
            warnings.append(QStringLiteral("This mask is switched off, so it does not cut anything."));
        if (m.opacity <= 0.0)
            warnings.append(QStringLiteral("This mask has 0 opacity, so it has no effect."));
        QJsonObject row{{QStringLiteral("id"), d.id},
                        {QStringLiteral("shape"), shape},
                        {QStringLiteral("label"), label},
                        {QStringLiteral("index"), index},
                        {QStringLiteral("mode"), mode},
                        {QStringLiteral("modeLocked"), index == 0},
                        {QStringLiteral("enabled"), d.enabled},
                        {QStringLiteral("invert"), m.invert},
                        {QStringLiteral("feather"), m.feather},
                        {QStringLiteral("expansion"), m.expansion},
                        {QStringLiteral("opacity"), m.opacity},
                        {QStringLiteral("rotationDeg"), m.rotationDeg},
                        {QStringLiteral("keyed"), keyed},
                        {QStringLiteral("summary"), sentence},
                        {QStringLiteral("warnings"), warnings}};
        if (m.shape == mk::Shape::Path)
            row.insert(QStringLiteral("points"), toArray(m.points));
        rows.append(row);
        ++index;
    }
    return rows;
}

QJsonObject mattePanel(const QJsonObject &doc, const QString &actorId, const QHash<QString, QRectF> &rest, const QJsonObject &params)
{
    QJsonObject out{{QStringLiteral("has"), false}, {QStringLiteral("above"), edit::layerAbove(doc, actorId)}};
    QJsonArray candidates, warnings;
    for (const QJsonValue &v : doc.value(QStringLiteral("actors")).toArray()) {
        const QJsonObject a = v.toObject();
        const QString id = a.value(QStringLiteral("id")).toString(), type = a.value(QStringLiteral("type")).toString();
        if (id == actorId || type == QLatin1String("camera") || type == QLatin1String("null"))
            continue;
        const edit::Result r = edit::setMatte(doc, actorId, id, QStringLiteral("alpha"), false, true, true, params);
        QJsonObject c{{QStringLiteral("id"), id}, {QStringLiteral("label"), layerLabel(doc, id)}, {QStringLiteral("ok"), r.ok}};
        if (!r.ok)
            c.insert(QStringLiteral("reason"), r.error);
        candidates.append(c);
    }
    out.insert(QStringLiteral("candidates"), candidates);
    const std::optional<Scene> sc = loadScene(doc, params);
    const motion::Node *node = nodeOf(sc, actorId);
    if (node && node->matte) {
        const motion::MatteDef &m = *node->matte;
        const bool luma = m.mode == mk::MatteMode::Luma;
        const QString src = layerLabel(doc, m.source);
        QString sentence = luma ? (m.invert ? QStringLiteral("Shows this layer where \"%1\" is dark.") : QStringLiteral("Shows this layer where \"%1\" is bright."))
                                : (m.invert ? QStringLiteral("Shows this layer where \"%1\" is empty.") : QStringLiteral("Shows this layer only where \"%1\" is drawn."));
        sentence = sentence.arg(src);
        if (!m.enabled)
            warnings.append(QStringLiteral("The matte is switched off, so the whole layer shows."));
        if (m.hideSource)
            sentence += QStringLiteral(" \"%1\" itself is not drawn.").arg(src);
        out.insert(QStringLiteral("has"), true);
        out.insert(QStringLiteral("source"), m.source);
        out.insert(QStringLiteral("sourceLabel"), src);
        out.insert(QStringLiteral("mode"), luma ? QStringLiteral("luma") : QStringLiteral("alpha"));
        out.insert(QStringLiteral("invert"), m.invert);
        out.insert(QStringLiteral("hideSource"), m.hideSource);
        out.insert(QStringLiteral("enabled"), m.enabled);
        out.insert(QStringLiteral("summary"), sentence);
        if (rest.contains(m.source)) {
            const QRectF b = rest.value(m.source);
            out.insert(QStringLiteral("sourceBox"), QJsonArray{b.x(), b.y(), b.width(), b.height()});
        }
    } else {
        out.insert(QStringLiteral("summary"), QStringLiteral("No matte: the layer shows as it is. Pick a layer to cut it with."));
    }
    // A layer that is itself a matte for others is not drawn: say so where the person looks for it.
    if (sc && sc->motion && motion::isHiddenMatteSource(*sc->motion, actorId))
        warnings.append(QStringLiteral("This layer is used as a matte, so it is not drawn itself."));
    out.insert(QStringLiteral("warnings"), warnings);
    return out;
}

QJsonObject maskGizmo(const QJsonObject &doc, const QString &actorId, const QString &maskId, double t, const QJsonObject &params)
{
    const std::optional<Scene> sc = loadScene(doc, params);
    const motion::Node *node = nodeOf(sc, actorId);
    if (!node)
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no top-level actor '%1'").arg(actorId)}};
    for (const motion::MaskDef &d : node->masks) {
        if (d.id != maskId)
            continue;
        const mk::Mask m = motion::maskAt(d, t);
        const mk::Poly shape = mk::flatten(m);
        mk::Poly edge = shape, soft;
        if (m.expansion != 0.0) {
            mk::Poly o;
            if (mk::offset(shape, m.expansion, &o))
                edge = o;
        }
        if (m.feather > 0.0) {
            mk::Poly o;
            if (mk::offset(edge, m.feather, &o))
                soft = o;
        }
        QJsonArray handles;
        double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
        for (const mk::Pt &q : edge) {
            x0 = std::min(x0, q[0]);
            y0 = std::min(y0, q[1]);
            x1 = std::max(x1, q[0]);
            y1 = std::max(y1, q[1]);
        }
        if (m.shape == mk::Shape::Path) {
            for (int i = 0; i < int(m.points.size()); ++i)
                handles.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("point")}, {QStringLiteral("index"), i},
                                           {QStringLiteral("x"), m.points[size_t(i)][0]}, {QStringLiteral("y"), m.points[size_t(i)][1]}});
        } else {
            const double cx = m.shape == mk::Shape::Rect ? (m.box[0] + m.box[2]) / 2.0 : m.center[0];
            const double cy = m.shape == mk::Shape::Rect ? (m.box[1] + m.box[3]) / 2.0 : m.center[1];
            handles.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("move")}, {QStringLiteral("x"), cx}, {QStringLiteral("y"), cy}});
            for (int i = 0; i < 4 && m.shape == mk::Shape::Rect; ++i) {
                const mk::Pt c = shape[size_t(i)];
                handles.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("corner")}, {QStringLiteral("index"), i},
                                           {QStringLiteral("x"), c[0]}, {QStringLiteral("y"), c[1]}});
            }
        }
        // The feather handle sits on the right of the edge, its drag distance is the feather.
        if (x1 > x0) {
            const double hy = (y0 + y1) / 2.0;
            handles.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("feather")}, {QStringLiteral("x"), x1 + m.feather},
                                       {QStringLiteral("y"), hy}, {QStringLiteral("edgeX"), x1}});
        }
        // The geometry as the file keeps it at t, for a drag that moves the whole shape.
        QJsonObject geometry{{QStringLiteral("shape"), QLatin1String(shapeName(m.shape))}, {QStringLiteral("rotationDeg"), m.rotationDeg}};
        if (m.shape == mk::Shape::Rect)
            geometry.insert(QStringLiteral("box"), QJsonArray{m.box[0], m.box[1], m.box[2], m.box[3]});
        else if (m.shape == mk::Shape::Ellipse) {
            geometry.insert(QStringLiteral("center"), pt(m.center[0], m.center[1]));
            geometry.insert(QStringLiteral("radii"), pt(m.radii[0], m.radii[1]));
        } else {
            geometry.insert(QStringLiteral("points"), toArray(m.points));
        }
        return {{QStringLiteral("ok"), true},
                {QStringLiteral("geometry"), geometry},
                {QStringLiteral("feather"), m.feather},
                {QStringLiteral("outline"), toArray(shape)},
                {QStringLiteral("edge"), toArray(edge)},
                {QStringLiteral("featherOutline"), toArray(soft)},
                {QStringLiteral("handles"), handles},
                {QStringLiteral("bounds"), x1 > x0 ? QJsonArray{x0, y0, x1 - x0, y1 - y0} : QJsonArray{}}};
    }
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("no mask '%1' on %2").arg(maskId, actorId)}};
}

double featherFromDrag(double startFeather, double dragPx)
{
    const double v = std::min(double(mk::kMaxFeather), std::max(0.0, startFeather + dragPx));
    return std::round(v * 2.0) / 2.0;
}

QJsonObject shapeFromDrag(const QString &shape, double x0, double y0, double x1, double y1, bool fromCenter, bool square)
{
    double dx = x1 - x0, dy = y1 - y0;
    if (std::hypot(dx, dy) < 2.0)
        return {};
    if (square) {
        const double s = std::max(std::abs(dx), std::abs(dy));
        dx = dx < 0 ? -s : s;
        dy = dy < 0 ? -s : s;
    }
    double ax = x0, ay = y0, bx = x0 + dx, by = y0 + dy;
    if (fromCenter) {
        ax = x0 - dx;
        ay = y0 - dy;
    }
    const double lx = std::min(ax, bx), rx = std::max(ax, bx), ty = std::min(ay, by), by2 = std::max(ay, by);
    if (rx - lx < 1.0 || by2 - ty < 1.0)
        return {};
    const auto r1 = [](double v) { return std::round(v * 10.0) / 10.0; };
    if (shape == QLatin1String("ellipse"))
        return {{QStringLiteral("center"), pt(r1((lx + rx) / 2.0), r1((ty + by2) / 2.0))},
                {QStringLiteral("radii"), pt(r1((rx - lx) / 2.0), r1((by2 - ty) / 2.0))}};
    return {{QStringLiteral("box"), QJsonArray{r1(lx), r1(ty), r1(rx), r1(by2)}}};
}

} // namespace drift::scene::ui
