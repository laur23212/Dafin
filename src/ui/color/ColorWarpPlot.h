#pragma once

#include "core/effects/ColorWarp.h"

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QQuickPaintedItem>
#include <QVariantMap>

#include <vector>

// Dafin: what the Color Warper's grid lies on. The web: every hue around, darker towards the grey
// middle. The tone grid: the axis colour on the right, its opposite on the left, brightness up.
class ColorWarpGround : public QQuickPaintedItem
{
    Q_OBJECT

    Q_PROPERTY(bool tone MEMBER m_tone NOTIFY lookChanged)
    Q_PROPERTY(qreal axis MEMBER m_axis NOTIFY lookChanged)

public:
    explicit ColorWarpGround(QQuickItem *parent = nullptr);
    void paint(QPainter *painter) override;

signals:
    void lookChanged();

private:
    bool m_tone = false;
    qreal m_axis = 240;
    QImage m_image;
};

// Dafin: the Color Warper's grid and all of its editing. `text` is the grade's "warp" value
// (core/effects/ColorWarp.h); edits come back through changed(), one undo step between began() and
// ended(). Drag a point to move its colours, Shift+click selects more, right click pins, double click
// puts a point back, arrows nudge. pictureBegin/Move/End drag the point of a colour that was pressed
// in the picture instead.
class ColorWarpPlot : public QQuickPaintedItem
{
    Q_OBJECT

    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    // The tone grid (one colour axis x brightness) in place of the web (hue x saturation).
    Q_PROPERTY(bool tone READ tone WRITE setTone NOTIFY toneChanged)
    // Auto Lock: 0 lets the grid stretch, n keeps points n or more steps away still.
    Q_PROPERTY(int lock MEMBER m_lock NOTIFY lockChanged)
    Q_PROPERTY(QString model READ model NOTIFY specChanged)
    Q_PROPERTY(int across READ across NOTIFY specChanged)
    Q_PROPERTY(int up READ up NOTIFY specChanged)
    Q_PROPERTY(qreal axis READ axis NOTIFY specChanged)
    Q_PROPERTY(bool changedHere READ changedHere NOTIFY specChanged)
    // {count, pinned, moved, lum, hueFrom, hueTo, satFrom, satTo, brightFrom, brightTo}, for the
    // point last taken; count is the number selected.
    Q_PROPERTY(QVariantMap selection READ selection NOTIFY selectionChanged)
    Q_PROPERTY(QColor lineColor MEMBER m_lineColor NOTIFY styleChanged)
    Q_PROPERTY(QColor pointColor MEMBER m_pointColor NOTIFY styleChanged)
    Q_PROPERTY(QColor accentColor MEMBER m_accentColor NOTIFY styleChanged)
    Q_PROPERTY(QColor pinColor MEMBER m_pinColor NOTIFY styleChanged)
    Q_PROPERTY(qreal handleRadius MEMBER m_handleRadius NOTIFY styleChanged)

public:
    explicit ColorWarpPlot(QQuickItem *parent = nullptr);

    QString text() const { return m_text; }
    void setText(const QString &text);
    bool tone() const { return m_tone; }
    void setTone(bool tone);
    QString model() const { return drift::colorwarp::modelName(m_spec.model); }
    int across() const { return m_tone ? m_spec.tone.cols : m_spec.web.hues; }
    int up() const { return m_tone ? m_spec.tone.rows : m_spec.web.sats; }
    qreal axis() const { return m_spec.tone.axis; }
    bool changedHere() const;
    QVariantMap selection() const;

    // The warp keeps its effect on the picture as nearly as the new grid can hold it. Pins go.
    Q_INVOKABLE void setGrid(int across, int up);
    Q_INVOKABLE void setModel(const QString &name);
    Q_INVOKABLE void setAxis(qreal degrees);
    // Brightness of the selected web points, -1..1 stops. Between beginLum and endLum it is one
    // undo step.
    Q_INVOKABLE void beginLum();
    Q_INVOKABLE void setLum(qreal stops);
    Q_INVOKABLE void endLum();
    Q_INVOKABLE void togglePins();
    // "ring", "spoke" (row and column on the tone grid) or "all", around the point last taken.
    Q_INVOKABLE void selectMore(const QString &what);
    Q_INVOKABLE void resetSelected();
    Q_INVOKABLE void resetGrid();

    Q_INVOKABLE bool pictureBegin(const QColor &color);
    Q_INVOKABLE void pictureMove(qreal dx, qreal dy);
    Q_INVOKABLE void pictureEnd();

    void paint(QPainter *painter) override;

signals:
    void textChanged();
    void toneChanged();
    void lockChanged();
    void specChanged();
    void selectionChanged();
    void styleChanged();
    void began();
    void changed(const QString &text);
    void ended();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void touchUngrabEvent() override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    int nodeCount() const { return m_tone ? m_spec.tone.count() : m_spec.web.count(); }
    drift::colorwarp::Node &node(int k) { return m_tone ? m_spec.tone.nodes[size_t(k)] : m_spec.web.nodes[size_t(k)]; }
    const drift::colorwarp::Node &node(int k) const
    {
        return m_tone ? m_spec.tone.nodes[size_t(k)] : m_spec.web.nodes[size_t(k)];
    }
    drift::colorwarp::Point toGrid(const QPointF &pos) const;
    // A distance on screen as a distance on the grid.
    drift::colorwarp::Point toGridDelta(double dx, double dy) const;
    QPointF toScreen(const drift::colorwarp::Point &p) const;
    QPointF homePos(int k) const;
    QPointF nodePos(int k) const;
    int nearest(const QPointF &pos) const;

    void take(int k, bool more);
    void startDrag();
    void dragBy(double dx, double dy);
    void openGesture();
    void closeGesture();
    void publish();
    void commit();

    QString m_text;
    drift::colorwarp::Spec m_spec;
    bool m_tone = false;
    int m_lock = 0;
    std::vector<int> m_selected;
    int m_lead = -1;

    bool m_gesture = false;
    bool m_dragging = false;
    bool m_picture = false;
    QPointF m_pressPos;
    drift::colorwarp::Spec m_start;
    std::vector<double> m_weights;

    QColor m_lineColor = QColor(255, 255, 255, 150);
    QColor m_pointColor = Qt::white;
    QColor m_accentColor = QColor(255, 106, 61);
    QColor m_pinColor = Qt::black;
    qreal m_handleRadius = 4;
};
