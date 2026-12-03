#pragma once

#include <QFuture>
#include <QImage>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>

class QTimer;

namespace drift {
class Project;
}

// Publishes look/none: the target clip alone (plus the clip hosting its grade, when that is a
// separate adjustment) with the grade applied but no look. The frame is at the playhead when it is
// inside the clip, else the clip's midpoint.
// ColorImageProvider derives each look's thumbnail from it on demand. Requests are debounced, and
// a request that arrives mid-render is run once the render finishes.
//
// Rendering runs on a worker; publishing happens on the GUI thread, and only for a render that is
// still wanted: not after reset(), after the service was deactivated or retired, or when another
// target has been asked for since. A render for the same target is published even if a newer
// request is waiting, so continuous editing still shows progress.
//
// look/none is one process-wide image, so there is one live service at a time (one editor).
class LookThumbnailService : public QObject
{
    Q_OBJECT

public:
    // Starts one base render. The default composites on the global thread pool.
    using Launcher = std::function<QFuture<QImage>(std::shared_ptr<const drift::Project>, qint64 timeUs)>;

    // projectSnapshot is called on the GUI thread at render time for the timeline to thumbnail.
    explicit LookThumbnailService(std::function<drift::Project()> projectSnapshot,
                                  QObject *parent = nullptr, Launcher launcher = {});
    // Retires the service.
    ~LookThumbnailService() override;

    void request(qint64 playheadUs, const QString &sourceClipId, const QString &gradeHostClipId,
                 int gradeEffectIndex);
    void setActive(bool active);
    // The open project is being replaced: nothing rendered from it may be shown for the next one.
    void reset();
    // For good: refuses further requests, waits for the render in flight (only this service's,
    // not the rest of the thread pool) and withdraws the published frame. Safe to call twice.
    void retire();

signals:
    // look/none changed: a new frame, or it was withdrawn.
    void baseChanged();

private:
    struct Target
    {
        QString sourceClipId;
        QString gradeHostClipId;
        int gradeEffectIndex = -1;

        bool operator==(const Target &) const = default;
    };

    void fire();
    void startRender();
    void onRenderFinished(const QFuture<QImage> &future, const Target &target, quint64 epoch);
    void renderFailed(const Target &target, const char *why);
    bool withdrawBase();

    std::function<drift::Project()> m_projectSnapshot;
    Launcher m_launcher;
    QTimer *m_debounce = nullptr;
    qint64 m_playheadUs = 0;
    Target m_target;
    // The target and QImage::cacheKey of the frame this service published; 0 when none.
    Target m_publishedTarget;
    qint64 m_publishedKey = 0;
    QFuture<QImage> m_future;
    // Bumped to disown the render in flight.
    quint64 m_epoch = 0;
    bool m_active = false;
    bool m_retired = false;
    bool m_rendering = false;
    bool m_queued = false;
};
