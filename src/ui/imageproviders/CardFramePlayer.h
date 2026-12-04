#pragma once

#include "ui/imageproviders/CardPlaybackClock.h"

#include <QElapsedTimer>
#include <QImage>
#include <QList>
#include <QMetaObject>
#include <QQuickItem>
#include <QSize>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>

// Dafin: plays a library card's hover preview the way the clip will run in the big preview once
// it is on the timeline: at its real speed and at the project's frame rate (30 when unknown),
// in place of the 5–15 fps image-source stepping the cards used before.
//
// While `playing`, every frame of the loop is drawn in the background (a small shared thread
// pool, frames in play order, the ones right after the playhead first) by the same painters the
// card provider uses: `source` is "textstyle" (key = preset id), "textanim" (key =
// "<slot>/<preset id>"), "scenetitle" (key = scene id) or "lottie" (key = file path). Playback
// waits, showing whatever the card shows under it, until enough frames are ready that the rest
// keep ahead of the playhead (CardPlaybackClock.h), then runs on the window's own frame clock, so
// frames change on the display's refresh and never in timer jitter. A frame that is still late
// stays on the last one shown: the card never blinks. Finished frames are kept in a shared memory
// cache, so hovering the card again plays at once.
//
// `ready` is true while a frame of the animation is on screen (cards hide their still then).
class CardFramePlayer : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QString key READ key WRITE setKey NOTIFY keyChanged)
    Q_PROPERTY(int revision READ revision WRITE setRevision NOTIFY revisionChanged)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
    // Seconds one loop lasts; 0 asks the source (a Lottie's own length, a title's card length).
    Q_PROPERTY(double duration READ duration WRITE setDuration NOTIFY durationChanged)
    Q_PROPERTY(double fps READ fps WRITE setFps NOTIFY fpsChanged)
    // Seconds into the loop where playback begins.
    Q_PROPERTY(double startAt READ startAt WRITE setStartAt NOTIFY startAtChanged)
    // The same as a share of the loop (0..1), for sources whose length is only known once probed
    // (a Lottie: the pose its card rests on). Negative: use startAt.
    Q_PROPERTY(double startFraction READ startFraction WRITE setStartFraction NOTIFY startFractionChanged)
    // Pixel size frames are drawn at; empty means the item's size times the screen's pixel ratio.
    Q_PROPERTY(QSize frameSize READ frameSize WRITE setFrameSize NOTIFY frameSizeChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)

public:
    explicit CardFramePlayer(QQuickItem *parent = nullptr);
    ~CardFramePlayer() override;

    QString source() const { return m_source; }
    void setSource(const QString &source);
    QString key() const { return m_key; }
    void setKey(const QString &key);
    int revision() const { return m_revision; }
    void setRevision(int revision);
    bool playing() const { return m_playing; }
    void setPlaying(bool playing);
    double duration() const { return m_duration; }
    void setDuration(double seconds);
    double fps() const { return m_fps; }
    void setFps(double fps);
    double startAt() const { return m_startAt; }
    void setStartAt(double seconds);
    double startFraction() const { return m_startFraction; }
    void setStartFraction(double fraction);
    QSize frameSize() const { return m_frameSize; }
    void setFrameSize(const QSize &size);
    bool ready() const { return m_ready; }

    // A frame drawn on a worker, handed back on the GUI thread.
    void frameDone(int generation, int index, const QImage &image);
    // A Lottie's probe (length and frame rate), handed back on the GUI thread.
    void probeDone(int generation, bool ok, double durationSeconds);

signals:
    void sourceChanged();
    void keyChanged();
    void revisionChanged();
    void playingChanged();
    void durationChanged();
    void fpsChanged();
    void startAtChanged();
    void startFractionChanged();
    void frameSizeChanged();
    void readyChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void releaseResources() override;

private:
    using Renderer = std::function<QImage(double seconds, const QSize &size)>;

    void restart();
    void start();
    void stop();
    void begin(double duration);
    void schedule();
    void onWindowFrame();
    void watchWindow(QQuickWindow *window);
    void setReady(bool ready);
    void show(int index);
    int bufferedFromStart() const;
    QSize drawSize() const;
    QString cacheBase() const;
    Renderer makeRenderer() const;
    double sourceDuration() const;

    QString m_source;
    QString m_key;
    int m_revision = 0;
    bool m_playing = false;
    double m_duration = 0.0;
    double m_fps = 30.0;
    double m_startAt = 0.0;
    double m_startFraction = -1.0;
    QSize m_frameSize;
    bool m_ready = false;

    // One hover. A new generation drops whatever the workers of the last one hand back.
    int m_generation = 0;
    bool m_active = false;   // frames are being drawn for this hover
    bool m_running = false;  // the clock is going
    drift::cardpreview::Loop m_loop;
    QSize m_size;
    QString m_base;
    Renderer m_renderer;
    QList<QImage> m_frames;
    QList<quint8> m_state;      // per frame: missing, being drawn, done
    int m_inFlightCount = 0;
    int m_drawn = 0;            // frames the workers finished this hover
    QElapsedTimer m_hoverClock; // since the hover began: how long the card has waited
    QElapsedTimer m_drawClock;  // since drawing began: the draw rate
    QElapsedTimer m_playClock;  // since playback began
    // The generation workers may still draw for; anything else is skipped before it is drawn.
    std::shared_ptr<std::atomic_int> m_live;
    int m_shown = -1;
    QImage m_pending;       // the frame the next paint uploads
    bool m_pendingDirty = false;
    QMetaObject::Connection m_windowFrames;
};
