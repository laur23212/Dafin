#include "ui/imageproviders/SceneTitlePreviewImageProvider.h"

#include "core/scene/SceneCatalog.h"
#include "core/scene/SceneTitle.h"
#ifdef DRIFT_WITH_SKIA
#include "engine/render2d/scene/ScenePainter.h"
#endif

#include <QCache>
#include <QMutex>
#include <QQuickTextureFactory>
#include <QRunnable>
#include <QUrlQuery>

#include <memory>

namespace {

// Drawn cards by "<id>|<w>x<h>": a hover loop is 30 frames of 384 × 216, about 10 MB a scene.
QMutex g_cardsMutex;
QCache<QString, QImage> g_cards(64 * 1024); // cost in KB

// What a response and its job share. The response clears `response` when Qt deletes it, so a job
// that finishes after that (a card scrolled away, Dafin closing) hands its picture to no one.
struct Handoff
{
    QMutex mutex;
    QQuickImageResponse *response = nullptr;
    QImage image;
    bool cancelled = false;
};

class SceneCardResponse final : public QQuickImageResponse
{
public:
    explicit SceneCardResponse(std::shared_ptr<Handoff> handoff) : m_handoff(std::move(handoff))
    {
        const QMutexLocker lock(&m_handoff->mutex);
        m_handoff->response = this;
    }
    ~SceneCardResponse() override
    {
        const QMutexLocker lock(&m_handoff->mutex);
        m_handoff->response = nullptr;
    }

    QQuickTextureFactory *textureFactory() const override
    {
        const QMutexLocker lock(&m_handoff->mutex);
        return QQuickTextureFactory::textureFactoryForImage(m_handoff->image);
    }

    // A card that is gone before its turn is not drawn; finished() still follows, as Qt requires.
    void cancel() override
    {
        const QMutexLocker lock(&m_handoff->mutex);
        m_handoff->cancelled = true;
    }

private:
    std::shared_ptr<Handoff> m_handoff;
};

class SceneCardJob final : public QRunnable
{
public:
    SceneCardJob(std::shared_ptr<Handoff> handoff, QString id, QSize requested)
        : m_handoff(std::move(handoff)), m_id(std::move(id)), m_requested(requested)
    {
    }

    void run() override
    {
        bool cancelled = false;
        {
            const QMutexLocker lock(&m_handoff->mutex);
            cancelled = m_handoff->cancelled || !m_handoff->response;
        }
        const QImage image = cancelled ? QImage() : SceneTitlePreviewImageProvider::render(m_id, m_requested);
        const QMutexLocker lock(&m_handoff->mutex);
        m_handoff->image = image;
        // Emitted from this thread: Qt queues it to the response's own (loader) thread, and the
        // response cannot be deleted while the lock is held.
        if (m_handoff->response)
            emit m_handoff->response->finished();
    }

private:
    std::shared_ptr<Handoff> m_handoff;
    QString m_id;
    QSize m_requested;
};

} // namespace

SceneTitlePreviewImageProvider::SceneTitlePreviewImageProvider()
{
    // Two: a hover loop keeps drawing while the grid's stills come in, without taking every core.
    m_pool.setMaxThreadCount(2);
}

SceneTitlePreviewImageProvider::~SceneTitlePreviewImageProvider()
{
    m_pool.clear();
    m_pool.waitForDone();
}

QQuickImageResponse *SceneTitlePreviewImageProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    auto handoff = std::make_shared<Handoff>();
    auto *response = new SceneCardResponse(handoff);
    m_pool.start(new SceneCardJob(std::move(handoff), id, requestedSize));
    return response;
}

QString SceneTitlePreviewImageProvider::contentKey(const QString &sceneId)
{
#ifdef DRIFT_WITH_SKIA
    if (const std::optional<drift::scene::SceneEntry> e = drift::scene::SceneCatalog::instance().find(sceneId))
        return QString::number(drift::scene::sceneKey(e->document, {}));
#else
    Q_UNUSED(sceneId);
#endif
    return {};
}

QImage SceneTitlePreviewImageProvider::render(const QString &id, const QSize &requestedSize, bool keep)
{
    const int q = id.indexOf(QLatin1Char('?'));
    const QString sceneId = q < 0 ? id : id.left(q);
    const QUrlQuery query(q < 0 ? QString() : id.mid(q + 1));
    const QSize card(requestedSize.width() > 0 ? requestedSize.width() : 384,
                     requestedSize.height() > 0 ? requestedSize.height() : 216);
    QImage out(card, QImage::Format_RGB32);
    out.fill(QColor(9, 12, 17));
#ifdef DRIFT_WITH_SKIA
    if (const std::optional<drift::scene::SceneEntry> e = drift::scene::SceneCatalog::instance().find(sceneId)) {
        // Keyed by the document's content too, so a scene installed again under the same id is redrawn.
        const QString key = id + QLatin1Char('|') + QString::number(drift::scene::sceneKey(e->document, {}))
                            + QLatin1Char('|') + QString::number(card.width()) + QLatin1Char('x')
                            + QString::number(card.height());
        if (keep) {
            const QMutexLocker lock(&g_cardsMutex);
            if (const QImage *cached = g_cards.object(key))
                return *cached;
        }
        const drift::skia::SceneBuild build = drift::skia::sceneRenderer(e->document);
        if (build.renderer) {
            const drift::scene::Scene &sc = drift::skia::sceneOf(*build.renderer);
            const double t = query.hasQueryItem(QStringLiteral("t"))
                                 ? query.queryItemValue(QStringLiteral("t")).toDouble()
                                 : (sc.holdStart + sc.holdEnd) / 2.0;
            const QImage frame = drift::skia::renderSceneFrame(build.renderer, t, card);
            out = drift::skia::compositeOverMatte(frame, drift::skia::sceneBaseMatte(card, sc.mixColor));
            if (keep) {
                const QMutexLocker lock(&g_cardsMutex);
                g_cards.insert(key, new QImage(out), qMax<qsizetype>(1, out.sizeInBytes() / 1024));
            }
        }
    }
#else
    Q_UNUSED(sceneId);
    Q_UNUSED(query);
#endif
    return out;
}
