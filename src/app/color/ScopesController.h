#pragma once

#include "core/effects/ColorWarp.h"

#include <QImage>
#include <QMetaObject>
#include <QObject>
#include <QVariantList>

class AppController;

// The Scopes panel's source: while a scope is open, the preview's frames arrive here and the
// histogram, waveform and vectorscope are drawn for each one as image://color/scope/<kind>.
class ScopesController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int serial READ serial NOTIFY serialChanged)
    Q_PROPERTY(bool parade READ parade WRITE setParade NOTIFY paradeChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    // The Video Scopes under the preview: one map per scope shown, {kind, channels, skin}; slot i is
    // drawn as image://color/scope/slot<i>.
    Q_PROPERTY(QVariantList videoSlots READ videoSlots WRITE setVideoSlots NOTIFY videoSlotsChanged)

public:
    explicit ScopesController(AppController *app, QObject *parent = nullptr);

    int serial() const { return m_serial; }
    bool parade() const { return m_parade; }
    void setParade(bool on);
    bool active() const { return m_count > 0; }
    QVariantList videoSlots() const { return m_slots; }
    void setVideoSlots(const QVariantList &videoSlots);

    Q_INVOKABLE void acquire();
    Q_INVOKABLE void release();
    // The Video Scopes' hold on the frames, apart from the Scopes panel's: while only this one is
    // held the Scopes panel's three images are not drawn.
    Q_INVOKABLE void acquireVideo();
    Q_INVOKABLE void releaseVideo();
    // Dafin: the Color Warper's hold. While held, the picture's colours are drawn as clouds for its
    // two views: image://color/scope/warp-web and image://color/scope/warp-tone.
    Q_INVOKABLE void acquireWarp();
    Q_INVOKABLE void releaseWarp();
    // The warp text the clouds are drawn for (its colour model and tone axis).
    Q_INVOKABLE void setWarpText(const QString &text);

signals:
    void serialChanged();
    void paradeChanged();
    void activeChanged();
    void videoSlotsChanged();

private:
    void onScopeFrame(const QImage &frame);
    void startJob(const QImage &frame);
    void onJobFinished();

    AppController *m_app = nullptr;
    void hold();
    void unhold();

    int m_count = 0;
    int m_panelHolders = 0;
    int m_videoHolders = 0;
    int m_warpHolders = 0;
    drift::colorwarp::Model m_warpModel = drift::colorwarp::Model::Hsp;
    double m_warpAxis = 240.0;
    QVariantList m_slots;
    int m_serial = 0;
    bool m_parade = false;
    bool m_jobRunning = false;
    QImage m_pending;
    QImage m_last;
    QMetaObject::Connection m_frameConnection;
};
