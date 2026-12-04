#pragma once

#include <QCache>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>

// One frame of a Lottie file on disk, drawn by Drift's own vector renderer, for the Stock Media
// tab's cards. Requested as image://lottieframe/<percent-encoded path>?t=<0..1>. Probed documents
// are cached per path, and so are the finished frames (a small memory cache), so scrolling a grid
// back over cards it has already drawn costs no new render.
//
// Dafin: a hovered card plays through CardFramePlayer, which uses the static calls below (the
// animation's real length and frame rate, and a frame at a time in seconds), so it runs at the
// speed the clip will have on the timeline.
class LottieFramePreviewImageProvider : public QQuickImageProvider
{
public:
    LottieFramePreviewImageProvider();

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    // Probes `path` once (kept for every later call, failures too). False when it cannot be drawn.
    // Thread-safe; the first call parses the file.
    static bool probe(const QString &path, double *durationSeconds, double *fps);
    // The frame `seconds` into the animation (folded into its length), contained in `size`.
    // Thread-safe and uncached. A null image when the file cannot be drawn.
    static QImage renderFrameAt(const QString &path, double seconds, const QSize &size);

private:
    QMutex m_mutex;
    // Finished frames by path, time and size; about 48 MB at most.
    QCache<QString, QImage> m_frames{48 * 1024 * 1024};
};
