#include "ui/imageproviders/LottieFramePreviewImageProvider.h"
#include "core/base/ResourceBudget.h"

#include "core/project/sources/VectorSource.h"
#include "engine/render2d/vector/VectorClipRenderer.h"
#include "engine/render2d/vector/VectorInspect.h"

#include <QHash>
#include <QMutexLocker>
#include <QUrl>
#include <QUrlQuery>

#include <cmath>

namespace {

// Probed documents by path, shared by the provider and the hover player. A file that cannot be
// drawn is remembered with an empty path, so it is not parsed again.
QMutex g_sourcesMutex;
QHash<QString, drift::VectorSource> g_sources;

drift::VectorSource probedSource(const QString &path)
{
    {
        const QMutexLocker lock(&g_sourcesMutex);
        const auto it = g_sources.constFind(path);
        if (it != g_sources.constEnd())
            return *it;
    }
    // Parsed outside the lock, so a big file does not hold up the other cards; two threads that
    // race on the same new path both probe it and store the same result.
    drift::VectorSource probe;
    probe.kind = drift::VectorKind::Lottie;
    probe.path = path;
    probe.fit = drift::VectorFit::Contain;
    probe.loop = drift::VectorLoop::Loop;
    if (!drift::vec::probeVectorSource(probe))
        probe.path.clear(); // remember the failure; draw nothing for it
    const QMutexLocker lock(&g_sourcesMutex);
    return *g_sources.insert(path, probe);
}

} // namespace

LottieFramePreviewImageProvider::LottieFramePreviewImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

bool LottieFramePreviewImageProvider::probe(const QString &path, double *durationSeconds, double *fps)
{
    const drift::VectorSource source = probedSource(path);
    if (durationSeconds)
        *durationSeconds = source.durationUs > 0 ? drift::usToSeconds(source.durationUs) : 0.0;
    if (fps)
        *fps = source.fps;
    return !source.path.isEmpty();
}

QImage LottieFramePreviewImageProvider::renderFrameAt(const QString &path, double seconds, const QSize &size)
{
    if (size.isEmpty())
        return {};
    const drift::VectorSource source = probedSource(path);
    if (source.path.isEmpty())
        return {};
    const double length = source.durationUs > 0 ? drift::usToSeconds(source.durationUs) : 0.0;
    double fraction = 0.0;
    if (length > 0.0) {
        const double folded = std::fmod(qMax(0.0, seconds), length);
        fraction = folded / length;
    }
    return drift::vec::renderThumbnail(source, size, fraction);
}

QImage LottieFramePreviewImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const int q = id.indexOf('?');
    const QString path = QUrl::fromPercentEncoding((q < 0 ? id : id.left(q)).toUtf8());
    const double t = q < 0 ? 0.35 : qBound(0.0, QUrlQuery(id.mid(q + 1)).queryItemValue(QStringLiteral("t")).toDouble(), 1.0);

    const QSize target(requestedSize.width() > 0 ? requestedSize.width() : 192,
                       requestedSize.height() > 0 ? requestedSize.height() : 108);

    // Rounding t keeps the cache useful without changing what is drawn.
    const QString frameKey = path + QLatin1Char('|') + QString::number(qRound(t * 1000)) + QLatin1Char('|')
                           + QString::number(target.width()) + QLatin1Char('x') + QString::number(target.height());
    {
        QMutexLocker lock(&m_mutex);
        if (const QImage *hit = m_frames.object(frameKey)) {
            if (size)
                *size = hit->size();
            return *hit;
        }
    }

    const drift::VectorSource source = probedSource(path);
    QImage image;
    if (!source.path.isEmpty())
        image = drift::vec::renderThumbnail(source, target, t);
    // A file that cannot be drawn gives no picture at all, so the card keeps its placeholder icon
    // (a transparent frame used to count as "ready" and left an empty card).
    if (image.isNull()) {
        if (size)
            *size = QSize();
        return QImage();
    }
    if (size)
        *size = image.size();
    {
        QMutexLocker lock(&m_mutex);
        // Dafin: sized to the machine (48 MB on a 16 GB one; cost is bytes here).
        if (m_frames.maxCost() != qsizetype(drift::resources::cacheBytes(drift::resources::current().lottieFrameCacheBytes)))
            m_frames.setMaxCost(qsizetype(drift::resources::cacheBytes(drift::resources::current().lottieFrameCacheBytes)));
        m_frames.insert(frameKey, new QImage(image), int(image.sizeInBytes()));
    }
    return image;
}
