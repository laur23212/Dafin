#include "ui/color/ColorWarpPlot.h"

#include <QCursor>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace cw = drift::colorwarp;

namespace {

constexpr double kTau = 6.28318530717958647692;
constexpr double kDragStart = 2.0; // pixels before a press becomes a drag

double degreesOf(const cw::Point &plane)
{
    const double t = std::atan2(plane.y, plane.x) / kTau;
    return (t - std::floor(t)) * 360.0;
}

} // namespace

// ---- Ground --------------------------------------------------------------------------------------

ColorWarpGround::ColorWarpGround(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    connect(this, &ColorWarpGround::lookChanged, this, [this] {
        m_image = QImage();
        update();
    });
}

void ColorWarpGround::paint(QPainter *painter)
{
    if (m_image.isNull()) {
        // Smooth all over, so a small picture scaled up is enough.
        constexpr int side = 128;
        m_image = QImage(side, side, QImage::Format_RGB32);
        for (int y = 0; y < side; ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(m_image.scanLine(y));
            for (int x = 0; x < side; ++x) {
                const double fx = (x + 0.5) / side;
                const double fy = 1.0 - (y + 0.5) / side;
                double rgb[3];
                if (m_tone) {
                    const double across = fx * 2.0 - 1.0;
                    const double hue = (across >= 0.0 ? m_axis : m_axis + 180.0) / 360.0;
                    cw::fromHsb({hue, std::abs(across) * 0.55, 0.08 + 0.38 * fy}, cw::Model::Hsv, rgb);
                } else {
                    const cw::Point p = cw::viewToWeb({(fx * 2.0 - 1.0) / cw::kWebReach, (fy * 2.0 - 1.0) / cw::kWebReach});
                    const double r = std::min(std::hypot(p.x, p.y), 1.0);
                    cw::fromHsb({degreesOf(p) / 360.0, 0.35 + 0.6 * r, 0.08 + 0.42 * r}, cw::Model::Hsv, rgb);
                }
                line[x] = qRgb(int(rgb[0] * 255), int(rgb[1] * 255), int(rgb[2] * 255));
            }
        }
    }
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawImage(QRectF(0, 0, width(), height()), m_image);
}

// ---- Grid ----------------------------------------------------------------------------------------

ColorWarpPlot::ColorWarpPlot(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setActiveFocusOnTab(true);
    setAntialiasing(true);
    setCursor(QCursor(Qt::CrossCursor));
    for (const auto signal : {&ColorWarpPlot::styleChanged, &ColorWarpPlot::specChanged, &ColorWarpPlot::toneChanged,
                              &ColorWarpPlot::selectionChanged})
        connect(this, signal, this, [this] { update(); });
}

void ColorWarpPlot::setText(const QString &text)
{
    if (text == m_text)
        return;
    m_text = text;
    emit textChanged();
    if (m_gesture)
        return;
    const int before = nodeCount();
    m_spec = cw::parse(text);
    if (nodeCount() != before) {
        m_selected.clear();
        m_lead = -1;
    }
    emit specChanged();
    emit selectionChanged();
}

void ColorWarpPlot::setTone(bool tone)
{
    if (tone == m_tone)
        return;
    closeGesture();
    m_tone = tone;
    m_selected.clear();
    m_lead = -1;
    emit toneChanged();
    emit specChanged();
    emit selectionChanged();
}

bool ColorWarpPlot::changedHere() const
{
    for (int k = 0; k < nodeCount(); ++k) {
        if (node(k).moved() || node(k).pinned)
            return true;
    }
    return false;
}

QVariantMap ColorWarpPlot::selection() const
{
    QVariantMap out{{QStringLiteral("count"), int(m_selected.size())}};
    if (m_lead < 0 || m_lead >= nodeCount())
        return out;
    const cw::Node &n = node(m_lead);
    out.insert(QStringLiteral("pinned"), n.pinned);
    out.insert(QStringLiteral("moved"), n.moved());
    out.insert(QStringLiteral("lum"), n.lum);
    if (m_tone) {
        const cw::Point from = m_spec.tone.home(m_lead);
        const cw::Point to = m_spec.tone.target(m_lead);
        out.insert(QStringLiteral("satFrom"), from.x * 2.0 - 1.0);
        out.insert(QStringLiteral("satTo"), to.x * 2.0 - 1.0);
        out.insert(QStringLiteral("brightFrom"), from.y);
        out.insert(QStringLiteral("brightTo"), to.y);
    } else {
        const cw::Point from = m_spec.web.home(m_lead);
        const cw::Point to = m_spec.web.target(m_lead);
        out.insert(QStringLiteral("hueFrom"), degreesOf(from));
        out.insert(QStringLiteral("hueTo"), degreesOf(to));
        out.insert(QStringLiteral("satFrom"), std::hypot(from.x, from.y));
        out.insert(QStringLiteral("satTo"), std::hypot(to.x, to.y));
    }
    return out;
}

// ---- Coordinates ---------------------------------------------------------------------------------

cw::Point ColorWarpPlot::toGridDelta(double dx, double dy) const
{
    if (m_tone)
        return {dx / std::max(1.0, width()), -dy / std::max(1.0, height())};
    const double half = std::max(1.0, std::min(width(), height()) / 2.0 * cw::kWebReach);
    return cw::viewToWeb({dx / half, -dy / half});
}

cw::Point ColorWarpPlot::toGrid(const QPointF &pos) const
{
    if (m_tone)
        return {pos.x() / std::max(1.0, width()), 1.0 - pos.y() / std::max(1.0, height())};
    return toGridDelta(pos.x() - width() / 2.0, pos.y() - height() / 2.0);
}

QPointF ColorWarpPlot::toScreen(const cw::Point &p) const
{
    if (m_tone)
        return {p.x * width(), (1.0 - p.y) * height()};
    const double half = std::min(width(), height()) / 2.0 * cw::kWebReach;
    const cw::Point v = cw::webToView(p);
    return {width() / 2.0 + v.x * half, height() / 2.0 - v.y * half};
}

QPointF ColorWarpPlot::homePos(int k) const
{
    return toScreen(m_tone ? m_spec.tone.home(k) : m_spec.web.home(k));
}

QPointF ColorWarpPlot::nodePos(int k) const
{
    return toScreen(m_tone ? m_spec.tone.target(k) : m_spec.web.target(k));
}

int ColorWarpPlot::nearest(const QPointF &pos) const
{
    const cw::Point at = toGrid(pos);
    return m_tone ? cw::nearestNode(m_spec.tone, at) : cw::nearestNode(m_spec.web, at);
}

// ---- Editing -------------------------------------------------------------------------------------

void ColorWarpPlot::openGesture()
{
    if (m_gesture)
        return;
    m_gesture = true;
    emit began();
}

void ColorWarpPlot::closeGesture()
{
    m_dragging = false;
    m_picture = false;
    setKeepMouseGrab(false);
    setKeepTouchGrab(false);
    if (!m_gesture)
        return;
    emit ended();
    // Whoever owns the text has it now; show what it really kept.
    m_gesture = false;
    m_spec = cw::parse(m_text);
    emit specChanged();
    emit selectionChanged();
}

void ColorWarpPlot::publish()
{
    emit changed(cw::format(m_spec));
    emit specChanged();
    emit selectionChanged();
}

void ColorWarpPlot::commit()
{
    openGesture();
    publish();
    closeGesture();
}

void ColorWarpPlot::take(int k, bool more)
{
    const auto it = std::find(m_selected.begin(), m_selected.end(), k);
    if (more) {
        if (it != m_selected.end()) {
            m_selected.erase(it);
            m_lead = m_selected.empty() ? -1 : m_selected.back();
            emit selectionChanged();
            return;
        }
        m_selected.push_back(k);
    } else if (it == m_selected.end()) {
        m_selected = {k};
    }
    m_lead = k;
    emit selectionChanged();
}

void ColorWarpPlot::startDrag()
{
    m_start = m_spec;
    m_weights = m_tone ? cw::dragWeights(m_spec.tone, m_selected, m_lock)
                       : cw::dragWeights(m_spec.web, m_selected, m_lock);
    m_dragging = true;
}

void ColorWarpPlot::dragBy(double dx, double dy)
{
    openGesture();
    const cw::Point d = toGridDelta(dx, dy);
    if (m_tone)
        m_spec.tone = cw::dragged(m_start.tone, m_weights, d.x, d.y);
    else
        m_spec.web = cw::dragged(m_start.web, m_weights, d.x, d.y);
    publish();
}

void ColorWarpPlot::setGrid(int across, int up)
{
    if (across == this->across() && up == this->up())
        return;
    if (m_tone)
        m_spec.tone = cw::resampled(m_spec.tone, across, up);
    else
        m_spec.web = cw::resampled(m_spec.web, across, up);
    m_selected.clear();
    m_lead = -1;
    commit();
}

void ColorWarpPlot::setModel(const QString &name)
{
    if (name == model())
        return;
    m_spec.model = cw::modelFromName(name);
    commit();
}

void ColorWarpPlot::setAxis(qreal degrees)
{
    if (degrees == m_spec.tone.axis)
        return;
    m_spec.tone.axis = degrees;
    commit();
}

void ColorWarpPlot::beginLum()
{
    if (m_tone || m_selected.empty())
        return;
    startDrag();
    openGesture();
}

void ColorWarpPlot::setLum(qreal stops)
{
    if (m_tone || m_selected.empty())
        return;
    const bool alone = !m_gesture;
    if (alone)
        beginLum();
    const double change = std::clamp(double(stops), -1.0, 1.0) - m_start.web.nodes[size_t(m_lead)].lum;
    for (int k = 0; k < m_spec.web.count(); ++k) {
        cw::Node &n = m_spec.web.nodes[size_t(k)];
        n.lum = std::clamp(m_start.web.nodes[size_t(k)].lum + m_weights[size_t(k)] * change, -1.0, 1.0);
    }
    publish();
    if (alone)
        endLum();
}

void ColorWarpPlot::endLum()
{
    closeGesture();
}

void ColorWarpPlot::togglePins()
{
    if (m_selected.empty())
        return;
    const bool pin = !node(m_lead).pinned;
    for (const int k : m_selected)
        node(k).pinned = pin;
    commit();
}

void ColorWarpPlot::selectMore(const QString &what)
{
    if (what == QLatin1String("all")) {
        m_selected.clear();
        for (int k = 0; k < nodeCount(); ++k)
            m_selected.push_back(k);
        m_lead = m_lead < 0 ? nodeCount() - 1 : m_lead;
        emit selectionChanged();
        return;
    }
    if (m_lead < 0)
        return;
    const bool ring = what == QLatin1String("ring");
    m_selected.clear();
    for (int k = 0; k < nodeCount(); ++k) {
        const bool same = m_tone ? (ring ? m_spec.tone.rowOf(k) == m_spec.tone.rowOf(m_lead)
                                         : m_spec.tone.colOf(k) == m_spec.tone.colOf(m_lead))
                                 : (ring ? m_spec.web.ringOf(k) == m_spec.web.ringOf(m_lead)
                                         : k > 0 && m_spec.web.hueOf(k) == m_spec.web.hueOf(m_lead));
        if (same || k == m_lead)
            m_selected.push_back(k);
    }
    emit selectionChanged();
}

void ColorWarpPlot::resetSelected()
{
    if (m_selected.empty())
        return;
    for (const int k : m_selected) {
        const bool pinned = node(k).pinned;
        node(k) = cw::Node{};
        node(k).pinned = pinned;
    }
    commit();
}

void ColorWarpPlot::resetGrid()
{
    for (int k = 0; k < nodeCount(); ++k)
        node(k) = cw::Node{};
    m_selected.clear();
    m_lead = -1;
    commit();
}

// ---- From the picture ----------------------------------------------------------------------------

bool ColorWarpPlot::pictureBegin(const QColor &color)
{
    if (color.alpha() == 0)
        return false;
    closeGesture();
    const double rgb[3] = {color.redF(), color.greenF(), color.blueF()};
    const cw::Hsb c = cw::toHsb(rgb, m_spec.model);
    // The picture shows warped colours, so look among the points where they are now.
    take(m_tone ? cw::nearestNode(m_spec.tone, cw::tonePointOf(c, m_spec.tone.axis))
                : cw::nearestNode(m_spec.web, cw::planeOf(c)),
         false);
    m_picture = true;
    startDrag();
    return true;
}

void ColorWarpPlot::pictureMove(qreal dx, qreal dy)
{
    if (m_picture)
        dragBy(dx, dy);
}

void ColorWarpPlot::pictureEnd()
{
    if (m_picture)
        closeGesture();
}

// ---- Events --------------------------------------------------------------------------------------

void ColorWarpPlot::mousePressEvent(QMouseEvent *event)
{
    forceActiveFocus(Qt::MouseFocusReason);
    event->accept();
    const int k = nearest(event->position());
    if (event->button() == Qt::RightButton) {
        take(k, false);
        togglePins();
        return;
    }
    const bool more = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
    take(k, more);
    if (more)
        return;
    setKeepMouseGrab(true);
    setKeepTouchGrab(true);
    m_pressPos = event->position();
    startDrag();
}

void ColorWarpPlot::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging || m_picture)
        return;
    const QPointF d = event->position() - m_pressPos;
    if (!m_gesture && std::hypot(d.x(), d.y()) < kDragStart)
        return;
    dragBy(d.x(), d.y());
    event->accept();
}

void ColorWarpPlot::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_picture)
        closeGesture();
    event->accept();
}

void ColorWarpPlot::mouseUngrabEvent()
{
    if (!m_picture)
        closeGesture();
}

void ColorWarpPlot::touchUngrabEvent()
{
    if (!m_picture)
        closeGesture();
}

void ColorWarpPlot::mouseDoubleClickEvent(QMouseEvent *event)
{
    event->accept();
    if (event->button() != Qt::LeftButton || event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)) {
        mousePressEvent(event);
        return;
    }
    closeGesture();
    take(nearest(event->position()), false);
    resetSelected();
}

void ColorWarpPlot::keyPressEvent(QKeyEvent *event)
{
    const double step = event->modifiers() & Qt::ShiftModifier ? 10.0 : 1.0;
    const auto nudge = [&](double dx, double dy) {
        if (m_selected.empty())
            return;
        startDrag();
        dragBy(dx * step, dy * step);
        closeGesture();
    };
    switch (event->key()) {
    case Qt::Key_Left:
        nudge(-1, 0);
        break;
    case Qt::Key_Right:
        nudge(1, 0);
        break;
    case Qt::Key_Up:
        nudge(0, -1);
        break;
    case Qt::Key_Down:
        nudge(0, 1);
        break;
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        resetSelected();
        break;
    default:
        QQuickPaintedItem::keyPressEvent(event);
        return;
    }
    event->accept();
}

// ---- Drawing -------------------------------------------------------------------------------------

void ColorWarpPlot::paint(QPainter *painter)
{
    if (width() < 8 || height() < 8)
        return;
    painter->setRenderHint(QPainter::Antialiasing);

    const int n = nodeCount();
    std::vector<QPointF> at;
    at.reserve(size_t(n));
    for (int k = 0; k < n; ++k)
        at.push_back(nodePos(k));
    const auto isSelected = [this](int k) {
        return std::find(m_selected.cbegin(), m_selected.cend(), k) != m_selected.cend();
    };

    QPainterPath still;
    QPainterPath stretched;
    const auto edge = [&](int a, int b) {
        QPainterPath &path = node(a).moved() || node(b).moved() ? stretched : still;
        path.moveTo(at[size_t(a)]);
        path.lineTo(at[size_t(b)]);
    };
    if (m_tone) {
        const cw::Tone &t = m_spec.tone;
        for (int k = 0; k < n; ++k) {
            if (t.colOf(k) < t.cols)
                edge(k, k + 1);
            if (t.rowOf(k) < t.rows)
                edge(k, k + t.cols + 1);
        }
    } else {
        const cw::Web &w = m_spec.web;
        for (int k = 1; k < n; ++k) {
            edge(k, w.index(w.hueOf(k) + 1, w.ringOf(k)));
            edge(k, w.index(w.hueOf(k), w.ringOf(k) - 1));
        }
    }
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(m_lineColor, 1.0));
    painter->drawPath(still);
    painter->setPen(QPen(m_accentColor, 1.0));
    painter->drawPath(stretched);

    // Where a selected point came from.
    for (const int k : m_selected) {
        if (k < n && node(k).moved()) {
            painter->setPen(QPen(m_lineColor, 1.0, Qt::DotLine));
            painter->drawLine(homePos(k), at[size_t(k)]);
        }
    }

    // A dense web on a small panel needs smaller dots.
    const double room = std::min(width(), height()) / (m_tone ? std::max(m_spec.tone.cols, m_spec.tone.rows)
                                                              : 2.0 * m_spec.web.sats);
    const double radius = std::clamp(room * 0.22, 1.5, double(m_handleRadius));
    for (int k = 0; k < n; ++k) {
        const bool selected = isSelected(k);
        const cw::Node &nd = node(k);
        const double r = selected ? radius + 1.5 : nd.moved() || nd.pinned ? radius : radius * 0.75;
        painter->setPen(QPen(selected ? m_pointColor : m_pinColor, selected ? 1.5 : 0.5));
        painter->setBrush(selected || nd.moved() ? m_accentColor : m_pointColor);
        if (nd.pinned) {
            // A pin is a square.
            painter->setPen(QPen(m_pointColor, 1.5));
            painter->setBrush(selected ? m_accentColor : m_pinColor);
            painter->drawRect(QRectF(at[size_t(k)].x() - r, at[size_t(k)].y() - r, 2 * r, 2 * r));
        } else {
            painter->drawEllipse(at[size_t(k)], r, r);
        }
    }
}

#include "moc_ColorWarpPlot.cpp"
