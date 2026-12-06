#pragma once

#include "core/base/Time.h"

#include <QAtomicInt>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantMap>

class AppController;

// Face landmark tracking and Face Swap source ingest, reached from QML as EditorState.faces.
class FaceTrackingController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool detecting READ detecting NOTIFY detectingChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    // Bumped whenever a clip's picked face changes, so QML bindings that call activeFace() can
    // depend on it (`void EditorState.faces.activeFaceRevision`).
    Q_PROPERTY(int activeFaceRevision READ activeFaceRevision NOTIFY activeFaceChanged)

public:
    explicit FaceTrackingController(AppController *app, QObject *parent = nullptr);

    bool detecting() const { return m_detecting; }
    double progress() const { return m_progress; }
    QString status() const { return m_status; }
    int activeFaceRevision() const { return m_activeFaceRevision; }

    // Bakes the clip's face landmarks to a sidecar so the face warp effects have something to
    // follow. Runs off the GUI thread; the result lands on the clip through the undo stack.
    Q_INVOKABLE void detect(int trackIndex, int clipIndex);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void clearTrack(int trackIndex, int clipIndex);
    Q_INVOKABLE bool available();

    // The person the next face effect added to this clip follows: picked on the preview (the
    // numbered face boxes) or in the Face tracking section. Slots are FaceTrack slots, 0-based.
    // (trackIndex, clipIndex) may be the media clip or the adjustment pinned to it.
    //
    // Kept per media clip id for the session, not in the project: it is a working choice, like
    // the selection, so it is not an undo step and does not dirty the project. Each effect keeps
    // its own `faceIndex` parameter, which is what renders and what is saved.
    Q_INVOKABLE int activeFace(int trackIndex, int clipIndex) const;
    Q_INVOKABLE void setActiveFace(int trackIndex, int clipIndex, int faceIndex);
    int activeFaceForClipId(const QString &clipId) const;

    // What the preview's face picker draws for (trackIndex, clipIndex) at the playhead:
    //   hasFrame   false when the clip has no face track, is off the playhead or is not media
    //   track/clip the media clip the faces belong to (for PreviewController::trackerFrameOf)
    //   faceCount  slots the track uses anywhere in the clip (the most faces any frame holds)
    //   active     activeFace()
    //   faces      [{index, x, y, rx, ry, angle}] for every slot found at the playhead.
    //              x, y: the face centre in 0..1 of the clip's frame on the canvas, after the
    //              clip's crop and flips. rx, ry: the face oval's half axes in units of that
    //              frame's width. angle: degrees, clockwise, the head's tilt as shown.
    //   effects    [{index, label, face, enabled}] for every face effect in the clip's stack, in
    //              stack order, with the slot it follows at the playhead.
    Q_INVOKABLE QVariantMap facesAtPlayhead(int trackIndex, int clipIndex) const;

    // Landmark a Face Swap source photo in the background and cache the result. Cheap enough
    // (one still, sub-second once the session is warm) that it gets no progress UI of its own —
    // the effect renders pass-through until the landmarks land, then the preview refreshes.
    void ingestSwapSource(const QString &photoPath);
    // Every Face Swap photo in the project that has no cached landmarks. Runs on open, because
    // the sidecar is derived and does not travel with the bundle.
    void ingestSwapSourcesInProject();

signals:
    void detectingChanged();
    void progressChanged();
    void statusChanged();
    void finished(bool ok, const QString &message);
    void activeFaceChanged();

private:
    void finalize(const QString &clipId, const QString &trackPath, drift::TimeUs srcOffsetUs);

    AppController *m_app = nullptr;
    bool m_detecting = false;
    double m_progress = 0.0;
    QString m_status;
    QAtomicInt m_cancel = 0;
    // Photos with an ingest in flight, so a slider nudge or a second clip using the same photo
    // does not queue the landmarker twice.
    QSet<QString> m_swapIngesting;
    // Media clip id -> picked face slot. A clip that is not here follows face 0, as before.
    QHash<QString, int> m_activeFace;
    int m_activeFaceRevision = 0;
};
