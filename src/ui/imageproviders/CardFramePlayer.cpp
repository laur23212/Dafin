#include "ui/imageproviders/CardFramePlayer.h"
#include "core/base/ResourceBudget.h"

#include "ui/imageproviders/LottieFramePreviewImageProvider.h"
#include "ui/imageproviders/SceneTitlePreviewImageProvider.h"
#include "ui/imageproviders/TextStylePreviewImageProvider.h"

#include <QAtomicInt>
#include <QCache>
#include <QCoreApplication>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QSGNode>
#include <QSGTexture>
#include <QThread>
#include <QThreadPool>

#include <atomic>
#include <cmath>
#include <memory>

namespace {

namespace cp = drift::cardpreview;

// A long animation is drawn at a lower rate rather than with unbounded memory: 12 s at 30 fps.
constexpr int kMaxFrames = 360;
// Frames are drawn no larger than this on their long side (a card is far smaller).
constexpr int kMaxFrameSide = 640;

QAtomicInt g_quitting;

// The workers every card shares. Created on first use, owned by the application; on quit the
// queue is dropped and the frames being drawn are waited for, before anything they use goes away.
QThreadPool *framePool()
{
    static QThreadPool *pool = [] {
        auto *p = new QThreadPool(QCoreApplication::instance());
        // One card plays at a time; a few threads keep it ahead without taking every core from
        // the editor's own playback.
        p->setMaxThreadCount(qBound(2, QThread::idealThreadCount() - 1, 4));
        if (QCoreApplication *app = QCoreApplication::instance()) {
            QObject::connect(app, &QCoreApplication::aboutToQuit, p, [p] {
                g_quitting.storeRelaxed(1);
                p->clear();
                p->waitForDone();
            });
        }
        return p;
    }();
    return pool;
}

// Finished frames by "<card>#<index>", cost in KB: about 128 MB, enough for a few dozen loops of
// card-sized frames. A playing card holds its own frames, so an eviction never shows on screen.
QMutex g_cacheMutex;
QCache<QString, QImage> g_frameCache(128 * 1024);

QImage cachedFrame(const QString &key)
{
    const QMutexLocker lock(&g_cacheMutex);
    const QImage *hit = g_frameCache.object(key);
    return hit ? *hit : QImage();
}

// Dafin: emptied when the system runs low on memory (drift::resources).
const bool g_trimRegistered = [] {
    drift::resources::addTrimHandler([] {
        const QMutexLocker lock(&g_cacheMutex);
        g_frameCache.clear();
    });
    return true;
}();

void storeFrame(const QString &key, const QImage &image)
{
    const QMutexLocker lock(&g_cacheMutex);
    // Dafin: sized to the machine (128 MB on a 16 GB one).
    const int budgetKiB = int(drift::resources::cacheBytes(drift::resources::current().cardFrameCacheBytes) / 1024);
    if (g_frameCache.maxCost() != budgetKiB)
        g_frameCache.setMaxCost(budgetKiB);
    g_frameCache.insert(key, new QImage(image), int(qMax<qsizetype>(1, image.sizeInBytes() / 1024)));
}

QString frameKey(const QString &base, int index)
{
    return base + QLatin1Char('#') + QString::number(index);
}

enum FrameState : quint8 { Missing = 0, Drawing = 1, Done = 2 };

} // namespace

CardFramePlayer::CardFramePlayer(QQuickItem *parent)
    : QQuickItem(parent), m_live(std::make_shared<std::atomic_int>(0))
{
    setFlag(ItemHasContents, true);
}

CardFramePlayer::~CardFramePlayer()
{
    // Queued work for this card is dropped by the generation check; work already running hands
    // its frame to the cache and to a QPointer that is null by then.
    m_live->store(-1);
}

// ── properties ─────────────────────────────────────────────────────────────────────────────

void CardFramePlayer::setSource(const QString &source)
{
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged();
    restart();
}

void CardFramePlayer::setKey(const QString &key)
{
    if (m_key == key)
        return;
    m_key = key;
    emit keyChanged();
    restart();
}

void CardFramePlayer::setRevision(int revision)
{
    if (m_revision == revision)
        return;
    m_revision = revision;
    emit revisionChanged();
    restart();
}

void CardFramePlayer::setPlaying(bool playing)
{
    if (m_playing == playing)
        return;
    m_playing = playing;
    emit playingChanged();
    restart();
}

void CardFramePlayer::setDuration(double seconds)
{
    if (qFuzzyCompare(m_duration + 1.0, seconds + 1.0))
        return;
    m_duration = seconds;
    emit durationChanged();
    if (m_active)
        restart();
}

void CardFramePlayer::setFps(double fps)
{
    fps = qBound(1.0, fps > 0.0 ? fps : 30.0, 60.0);
    if (qFuzzyCompare(m_fps, fps))
        return;
    m_fps = fps;
    emit fpsChanged();
    if (m_active)
        restart();
}

void CardFramePlayer::setStartAt(double seconds)
{
    if (qFuzzyCompare(m_startAt + 1.0, seconds + 1.0))
        return;
    m_startAt = seconds;
    emit startAtChanged();
    if (m_active)
        restart();
}

void CardFramePlayer::setStartFraction(double fraction)
{
    if (qFuzzyCompare(m_startFraction + 2.0, fraction + 2.0))
        return;
    m_startFraction = fraction;
    emit startFractionChanged();
    if (m_active)
        restart();
}

void CardFramePlayer::setFrameSize(const QSize &size)
{
    if (m_frameSize == size)
        return;
    m_frameSize = size;
    emit frameSizeChanged();
    if (m_active)
        restart();
}

void CardFramePlayer::setReady(bool ready)
{
    if (m_ready == ready)
        return;
    m_ready = ready;
    emit readyChanged();
}

// ── one hover ──────────────────────────────────────────────────────────────────────────────

void CardFramePlayer::restart()
{
    stop();
    start();
}

void CardFramePlayer::stop()
{
    m_live->store(++m_generation);
    m_active = false;
    m_running = false;
    watchWindow(nullptr);
    m_renderer = nullptr;
    m_frames.clear();
    m_state.clear();
    m_inFlightCount = 0;
    m_drawn = 0;
    m_shown = -1;
    m_pending = QImage();
    m_pendingDirty = false;
    setReady(false);
    update();
}

void CardFramePlayer::start()
{
    if (!m_playing || !isVisible() || !window() || m_source.isEmpty() || m_key.isEmpty())
        return;
    m_size = drawSize();
    if (m_size.isEmpty())
        return; // laid out later: geometryChange starts it then
    m_renderer = makeRenderer();
    if (!m_renderer)
        return;
    m_active = true;
    m_hoverClock.start();
    watchWindow(window());

    const double length = sourceDuration();
    if (length > 0.0) {
        begin(length);
        return;
    }
    if (m_source != QLatin1String("lottie"))
        return;

    // A Lottie's length comes from the file, which may take a moment to parse: off the GUI thread.
    const int generation = m_generation;
    const QString path = m_key;
    const QPointer<CardFramePlayer> self(this);
    const std::shared_ptr<std::atomic_int> live = m_live;
    framePool()->start([self, live, generation, path] {
        if (g_quitting.loadRelaxed() || live->load() != generation)
            return;
        double length = 0.0;
        const bool ok = LottieFramePreviewImageProvider::probe(path, &length, nullptr);
        if (g_quitting.loadRelaxed())
            return;
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, generation, ok, length] {
            if (self)
                self->probeDone(generation, ok, length);
        }, Qt::QueuedConnection);
    });
}

void CardFramePlayer::probeDone(int generation, bool ok, double durationSeconds)
{
    if (generation != m_generation || !m_active)
        return;
    if (!ok || durationSeconds <= 0.0) {
        // Nothing to play (a file that cannot be drawn, or a still): the card keeps its picture.
        m_active = false;
        watchWindow(nullptr);
        return;
    }
    begin(durationSeconds);
}

void CardFramePlayer::begin(double length)
{
    const double startAt = m_startFraction >= 0.0 ? qMin(1.0, m_startFraction) * length : m_startAt;
    m_loop = cp::makeLoop(length, m_fps, startAt, kMaxFrames);
    m_base = cacheBase();
    const int n = m_loop.frameCount;
    m_frames = QList<QImage>(n);
    m_state = QList<quint8>(n, Missing);
    m_inFlightCount = 0;
    m_drawn = 0;
    for (int i = 0; i < n; ++i) {
        const QImage hit = cachedFrame(frameKey(m_base, i));
        if (!hit.isNull()) {
            m_frames[i] = hit;
            m_state[i] = Done;
        }
    }
    m_drawClock.start();
    schedule();
    onWindowFrame(); // a loop drawn before starts on this very frame
}

void CardFramePlayer::schedule()
{
    if (!m_active || m_state.isEmpty())
        return;
    const int n = int(m_state.size());
    // A Lottie draws one frame at a time (its document is locked while it renders); a second one
    // in flight just keeps the next ready the moment the first is done.
    const int limit = m_source == QLatin1String("lottie") ? 2 : framePool()->maxThreadCount();
    // In play order from the frame on screen (or the first one), so the frames needed soonest
    // come first; a frame behind the playhead comes round again on the next loop.
    const int from = m_running && m_shown >= 0 ? m_shown : cp::firstFrame(m_loop);
    for (int k = 0; k < n && m_inFlightCount < limit; ++k) {
        const int index = (from + k) % n;
        if (m_state[index] != Missing)
            continue;
        m_state[index] = Drawing;
        ++m_inFlightCount;

        const int generation = m_generation;
        const double seconds = cp::frameTime(m_loop, index);
        const QSize size = m_size;
        const Renderer renderer = m_renderer;
        const QString key = frameKey(m_base, index);
        const QPointer<CardFramePlayer> self(this);
        const std::shared_ptr<std::atomic_int> live = m_live;
        framePool()->start([self, live, generation, index, seconds, size, renderer, key] {
            // A card no longer hovered skips the frames it had queued.
            if (g_quitting.loadRelaxed() || live->load() != generation)
                return;
            const QImage image = renderer(seconds, size);
            if (!image.isNull())
                storeFrame(key, image);
            if (g_quitting.loadRelaxed())
                return;
            QMetaObject::invokeMethod(QCoreApplication::instance(), [self, generation, index, image] {
                if (self)
                    self->frameDone(generation, index, image);
            }, Qt::QueuedConnection);
        });
    }
}

void CardFramePlayer::frameDone(int generation, int index, const QImage &image)
{
    if (generation != m_generation || !m_active || index < 0 || index >= m_state.size())
        return;
    m_state[index] = Done; // a frame that could not be drawn counts too: the card holds the one before
    m_frames[index] = image;
    m_inFlightCount = qMax(0, m_inFlightCount - 1);
    ++m_drawn;
    schedule();
}

int CardFramePlayer::bufferedFromStart() const
{
    const int n = int(m_state.size());
    const int first = cp::firstFrame(m_loop);
    int count = 0;
    while (count < n && m_state[(first + count) % n] == Done)
        ++count;
    return count;
}

void CardFramePlayer::onWindowFrame()
{
    if (!m_active || m_state.isEmpty())
        return;
    if (!m_running) {
        const double waited = m_hoverClock.nsecsElapsed() / 1e9;
        const double drawing = m_drawClock.nsecsElapsed() / 1e9;
        const double rate = m_drawn > 0 && drawing > 0.0 ? m_drawn / drawing : 0.0;
        if (cp::readyToStart(m_loop, bufferedFromStart(), rate, waited)) {
            m_running = true;
            m_playClock.start();
        }
    }
    if (m_running) {
        const int index = cp::frameAt(m_loop, m_playClock.nsecsElapsed() / 1e9);
        if (index != m_shown)
            show(index);
    }
    // Keeps the window's frame clock going while this card plays or waits for its frames; the
    // node itself only changes when the frame does.
    update();
}

void CardFramePlayer::show(int index)
{
    const bool moved = m_shown >= 0 && index != m_shown;
    m_shown = index;
    if (moved)
        schedule(); // the window ahead of the playhead moved on
    // The frame due, or while it is late the newest one before it: a held frame, never a blank.
    const int n = int(m_frames.size());
    for (int back = 0; back < n; ++back) {
        const QImage &frame = m_frames[((index - back) % n + n) % n];
        if (frame.isNull())
            continue;
        if (frame.cacheKey() != m_pending.cacheKey()) {
            m_pending = frame;
            m_pendingDirty = true;
        }
        setReady(true);
        return;
    }
}

// ── the window ─────────────────────────────────────────────────────────────────────────────

void CardFramePlayer::watchWindow(QQuickWindow *window)
{
    QObject::disconnect(m_windowFrames);
    m_windowFrames = {};
    if (window)
        m_windowFrames = connect(window, &QQuickWindow::afterAnimating, this, &CardFramePlayer::onWindowFrame);
    if (window)
        window->update();
}

void CardFramePlayer::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickItem::itemChange(change, value);
    if (change == ItemSceneChange || change == ItemVisibleHasChanged)
        restart();
    else if (change == ItemDevicePixelRatioHasChanged && m_active && m_frameSize.isEmpty())
        restart();
}

void CardFramePlayer::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() == oldGeometry.size())
        return;
    if (m_active) {
        // Frames drawn for the old size would be stretched; draw again only if the pixels differ.
        if (m_frameSize.isEmpty() && drawSize() != m_size)
            restart();
        else
            update();
    } else if (m_playing) {
        start(); // was waiting for a size
    }
}

QSGNode *CardFramePlayer::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    if (!m_ready || m_pending.isNull()) {
        delete oldNode;
        return nullptr;
    }
    // A plain root whose one child is the frame: a new frame replaces the child (it owns its
    // texture, so the old texture goes with it).
    QSGNode *root = oldNode ? oldNode : new QSGNode;
    auto *image = static_cast<QSGImageNode *>(root->firstChild());
    if (m_pendingDirty || !image) {
        QSGTexture *texture = window()->createTextureFromImage(m_pending);
        if (!texture)
            return root;
        auto *next = window()->createImageNode();
        next->setOwnsTexture(true);
        next->setTexture(texture);
        next->setFiltering(QSGTexture::Linear);
        if (image) {
            root->removeChildNode(image);
            delete image;
        }
        root->appendChildNode(next);
        image = next;
        m_pendingDirty = false;
    }
    // Contained and centred, like Image.PreserveAspectFit.
    const QSizeF frame = m_pending.size();
    const QRectF box = boundingRect();
    if (frame.width() > 0 && frame.height() > 0 && !box.isEmpty()) {
        const qreal s = qMin(box.width() / frame.width(), box.height() / frame.height());
        const QSizeF fitted(frame.width() * s, frame.height() * s);
        image->setRect(QRectF(box.x() + (box.width() - fitted.width()) / 2,
                              box.y() + (box.height() - fitted.height()) / 2, fitted.width(), fitted.height()));
    }
    image->setSourceRect(QRectF(QPointF(0, 0), frame));
    return root;
}

void CardFramePlayer::releaseResources()
{
    // The scene graph frees the nodes (and with them the texture); the next paint uploads again.
    m_pendingDirty = true;
}

// ── what is drawn ──────────────────────────────────────────────────────────────────────────

QSize CardFramePlayer::drawSize() const
{
    QSize size = m_frameSize;
    if (size.isEmpty()) {
        const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
        size = QSize(qRound(width() * dpr), qRound(height() * dpr));
    }
    if (size.width() <= 0 || size.height() <= 0)
        return {};
    const int side = qMax(size.width(), size.height());
    if (side > kMaxFrameSide)
        size = QSize(qMax(1, size.width() * kMaxFrameSide / side), qMax(1, size.height() * kMaxFrameSide / side));
    return size;
}

double CardFramePlayer::sourceDuration() const
{
    if (m_duration > 0.0)
        return m_duration;
    if (m_source == QLatin1String("textstyle"))
        return TextStylePreviewImageProvider::animatedCardSeconds();
    if (m_source == QLatin1String("textanim")) {
        const qsizetype slash = m_key.indexOf(QLatin1Char('/'));
        return slash < 0 ? 0.0 : TextAnimPreviewImageProvider::windowSeconds(m_key.left(slash), m_key.mid(slash + 1));
    }
    if (m_source == QLatin1String("scenetitle"))
        return 6.0;
    return 0.0; // a Lottie is probed
}

QString CardFramePlayer::cacheBase() const
{
    QString content;
    if (m_source == QLatin1String("scenetitle")) {
        content = SceneTitlePreviewImageProvider::contentKey(m_key);
    } else if (m_source == QLatin1String("lottie")) {
        const QFileInfo info(m_key);
        content = QString::number(info.size()) + QLatin1Char('@')
                + QString::number(info.lastModified().toMSecsSinceEpoch());
    }
    return m_source + QLatin1Char('|') + m_key + QLatin1Char('|') + QString::number(m_revision) + QLatin1Char('|')
         + content + QLatin1Char('|') + QString::number(m_size.width()) + QLatin1Char('x')
         + QString::number(m_size.height()) + QLatin1Char('|') + QString::number(m_loop.frameCount)
         + QLatin1Char('/') + QString::number(qRound64(m_loop.duration * 1000.0));
}

CardFramePlayer::Renderer CardFramePlayer::makeRenderer() const
{
    const QString key = m_key;
    if (m_source == QLatin1String("textstyle")) {
        return [key](double seconds, const QSize &size) {
            return TextStylePreviewImageProvider::renderAnimatedFrame(key, seconds, size);
        };
    }
    if (m_source == QLatin1String("textanim")) {
        const qsizetype slash = key.indexOf(QLatin1Char('/'));
        if (slash < 0)
            return {};
        const QString slot = key.left(slash);
        const QString preset = key.mid(slash + 1);
        return [slot, preset](double seconds, const QSize &size) {
            return TextAnimPreviewImageProvider::renderFrame(slot, preset, seconds, size);
        };
    }
    if (m_source == QLatin1String("scenetitle")) {
        return [key](double seconds, const QSize &size) {
            return SceneTitlePreviewImageProvider::render(
                key + QStringLiteral("?t=") + QString::number(seconds, 'f', 4), size, false);
        };
    }
    if (m_source == QLatin1String("lottie")) {
        return [key](double seconds, const QSize &size) {
            return LottieFramePreviewImageProvider::renderFrameAt(key, seconds, size);
        };
    }
    return {};
}
