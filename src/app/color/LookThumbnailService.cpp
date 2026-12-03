#include "app/color/LookThumbnailService.h"

#include "core/project/Project.h"
#include "engine/compositor/FrameCompositor.h"
#include "ui/imageproviders/color/ColorImageProvider.h"

#include <QFutureWatcher>
#include <QTimer>
#include <QtConcurrent>

#include <algorithm>
#include <exception>

namespace {

constexpr int kThumbnailWidth = 160;
constexpr int kDebounceMs = 300;
const QString kBaseKey = QStringLiteral("look/none");

// Only the base frame is rendered here; ColorImageProvider applies each look to it when a card
// asks for its image, so a pack of hundreds of looks costs nothing until they scroll into view.
QImage renderLookBase(std::shared_ptr<const drift::Project> project, qint64 timeUs)
{
    FrameCompositor::RenderOptions options;
    options.previewScale = std::min(1.0, double(kThumbnailWidth) / qMax(1, project->width()));
    FrameCompositor compositor;
    compositor.setProject(project.get());
    return compositor.compositeAt(timeUs, options).convertToFormat(QImage::Format_ARGB32);
}

} // namespace

LookThumbnailService::LookThumbnailService(std::function<drift::Project()> projectSnapshot, QObject *parent,
                                           Launcher launcher)
    : QObject(parent)
    , m_projectSnapshot(std::move(projectSnapshot))
    , m_launcher(std::move(launcher))
    , m_debounce(new QTimer(this))
{
    if (!m_launcher) {
        m_launcher = [](std::shared_ptr<const drift::Project> project, qint64 timeUs) {
            return QtConcurrent::run(renderLookBase, std::move(project), timeUs);
        };
    }
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(kDebounceMs);
    connect(m_debounce, &QTimer::timeout, this, &LookThumbnailService::fire);
}

LookThumbnailService::~LookThumbnailService()
{
    retire();
}

void LookThumbnailService::request(qint64 playheadUs, const QString &sourceClipId,
                                   const QString &gradeHostClipId, int gradeEffectIndex)
{
    if (!m_active || m_retired)
        return;
    m_playheadUs = playheadUs;
    m_target = {sourceClipId, gradeHostClipId, gradeEffectIndex};
    m_debounce->start();
}

void LookThumbnailService::setActive(bool active)
{
    if (m_retired || m_active == active)
        return;
    m_active = active;
    if (!active) {
        m_debounce->stop();
        m_queued = false;
        ++m_epoch;
    }
}

void LookThumbnailService::reset()
{
    if (m_retired)
        return;
    m_debounce->stop();
    m_queued = false;
    ++m_epoch;
    m_target = {};
    if (withdrawBase())
        emit baseChanged();
}

void LookThumbnailService::retire()
{
    if (m_retired)
        return;
    m_retired = true;
    m_active = false;
    m_queued = false;
    ++m_epoch;
    m_debounce->stop();
    // A render that has not started is dropped; one that has cannot be interrupted, and it uses
    // the GL runtime and the decoders, so wait for it while those still exist.
    m_future.cancel();
    try {
        m_future.waitForFinished();
    } catch (...) {
        qWarning("LookThumbnailService: the last render failed while closing");
    }
    withdrawBase();
}

void LookThumbnailService::fire()
{
    if (!m_active)
        return;
    if (m_rendering) {
        m_queued = true;
        return;
    }
    startRender();
}

void LookThumbnailService::startRender()
{
    const Target target = m_target;
    const quint64 epoch = m_epoch;
    try {
        drift::Project project = m_projectSnapshot();
        qint64 timeUs = m_playheadUs;
        for (drift::Track &track : project.tracks()) {
            for (drift::Clip &clip : track.clips) {
                if (clip.id == target.sourceClipId) {
                    if (timeUs < clip.timelineStart || timeUs >= clip.timelineEnd())
                        timeUs = clip.timelineStart + clip.timelineDuration / 2;
                }
                if (clip.id == target.gradeHostClipId && target.gradeEffectIndex >= 0
                    && target.gradeEffectIndex < clip.effects.size())
                    clip.effects[target.gradeEffectIndex].parameters.insert(QStringLiteral("look"), QString());
            }
        }
        if (!target.sourceClipId.isEmpty()) {
            for (drift::Track &track : project.tracks()) {
                track.clips.erase(std::remove_if(track.clips.begin(), track.clips.end(),
                                                 [&](const drift::Clip &clip) {
                                                     return clip.id != target.sourceClipId
                                                         && clip.id != target.gradeHostClipId;
                                                 }),
                                  track.clips.end());
                track.transitions.clear();
            }
        }
        m_future = m_launcher(std::make_shared<const drift::Project>(std::move(project)), timeUs);
    } catch (const std::exception &e) {
        renderFailed(target, e.what());
        return;
    } catch (...) {
        renderFailed(target, "could not start");
        return;
    }

    m_rendering = true;
    auto *watcher = new QFutureWatcher<QImage>(this);
    connect(watcher, &QFutureWatcher<QImage>::finished, this, [this, watcher, target, epoch]() {
        watcher->deleteLater();
        onRenderFinished(watcher->future(), target, epoch);
    });
    watcher->setFuture(m_future);
}

void LookThumbnailService::onRenderFinished(const QFuture<QImage> &future, const Target &target, quint64 epoch)
{
    m_rendering = false;
    if (m_retired)
        return;

    QImage base;
    const char *why = "no frame";
    try {
        QFuture<QImage> done = future;
        done.waitForFinished(); // rethrows what the worker threw
        if (done.isCanceled())
            why = "cancelled";
        else if (done.resultCount() > 0)
            base = done.result();
    } catch (...) {
        why = "the render threw";
    }
    m_future = {};

    if (epoch == m_epoch && target == m_target) {
        if (base.isNull()) {
            renderFailed(target, why);
        } else {
            publishColorImage(kBaseKey, base);
            m_publishedKey = base.cacheKey();
            m_publishedTarget = target;
            emit baseChanged();
        }
    }

    if (m_queued) {
        m_queued = false;
        if (m_active)
            startRender();
    }
}

// The frame already shown stays if it is of the same target. A frame of another target would pass
// for this one's, so it is withdrawn and the cards go blank until a render succeeds. Nothing is
// retried until the next request.
void LookThumbnailService::renderFailed(const Target &target, const char *why)
{
    qWarning("LookThumbnailService: look thumbnails not updated (%s)", why);
    if (!(m_publishedTarget == target) && withdrawBase())
        emit baseChanged();
}

bool LookThumbnailService::withdrawBase()
{
    if (m_publishedKey == 0)
        return false;
    // Only what this service put there.
    if (publishedColorImage(kBaseKey).cacheKey() == m_publishedKey)
        unpublishColorImage(kBaseKey);
    m_publishedKey = 0;
    m_publishedTarget = {};
    return true;
}

#include "moc_LookThumbnailService.cpp"
