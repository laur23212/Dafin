#include "app/color/ScopesController.h"

#include "app/editor/AppController.h"
#include "engine/color/ScopeAnalysis.h"
#include "playback/PlaybackEngine.h"
#include "ui/imageproviders/color/ColorImageProvider.h"

#include <QFutureWatcher>
#include <QtConcurrent>

ScopesController::ScopesController(AppController *app, QObject *parent)
    : QObject(parent)
    , m_app(app)
{
}

void ScopesController::setParade(bool on)
{
    if (m_parade == on)
        return;
    m_parade = on;
    emit paradeChanged();
}

void ScopesController::hold()
{
    if (m_count++ > 0)
        return;
    PlaybackEngine *playback = m_app->playback();
    m_frameConnection = connect(playback, &PlaybackEngine::scopeFrame, this, &ScopesController::onScopeFrame);
    playback->acquireScopes();
    emit activeChanged();
}

void ScopesController::unhold()
{
    if (m_count == 0)
        return;
    if (--m_count > 0)
        return;
    disconnect(m_frameConnection);
    m_pending = QImage();
    m_last = QImage();
    m_app->playback()->releaseScopes();
    emit activeChanged();
}

void ScopesController::acquire()
{
    ++m_panelHolders;
    hold();
}

void ScopesController::release()
{
    if (m_panelHolders == 0)
        return;
    --m_panelHolders;
    unhold();
}

void ScopesController::acquireVideo()
{
    ++m_videoHolders;
    hold();
}

void ScopesController::releaseVideo()
{
    if (m_videoHolders == 0)
        return;
    --m_videoHolders;
    unhold();
}

void ScopesController::acquireWarp()
{
    ++m_warpHolders;
    hold();
    // Another scope already has the frame of a paused preview.
    if (m_warpHolders == 1 && !m_last.isNull())
        onScopeFrame(m_last);
}

void ScopesController::releaseWarp()
{
    if (m_warpHolders == 0)
        return;
    --m_warpHolders;
    unhold();
}

void ScopesController::setWarpText(const QString &text)
{
    const drift::colorwarp::Spec spec = drift::colorwarp::parse(text);
    if (spec.model == m_warpModel && spec.tone.axis == m_warpAxis)
        return;
    m_warpModel = spec.model;
    m_warpAxis = spec.tone.axis;
    if (m_warpHolders > 0 && !m_last.isNull())
        onScopeFrame(m_last);
}

void ScopesController::setVideoSlots(const QVariantList &videoSlots)
{
    if (m_slots == videoSlots)
        return;
    m_slots = videoSlots;
    emit videoSlotsChanged();
    // A paused preview sends no new frame, so redraw the last one with the new choice.
    if (m_videoHolders > 0 && !m_last.isNull())
        onScopeFrame(m_last);
}

void ScopesController::onScopeFrame(const QImage &frame)
{
    m_last = frame;
    if (m_jobRunning) {
        m_pending = frame;
        return;
    }
    startJob(frame);
}

void ScopesController::startJob(const QImage &frame)
{
    m_jobRunning = true;
    auto *watcher = new QFutureWatcher<void>(this);
    connect(watcher, &QFutureWatcher<void>::finished, this, [this, watcher]() {
        watcher->deleteLater();
        onJobFinished();
    });
    const bool parade = m_parade;
    const bool panel = m_panelHolders > 0;
    const bool warp = m_warpHolders > 0;
    const drift::colorwarp::Model model = m_warpModel;
    const double axis = m_warpAxis;
    const QVariantList slotList = m_videoHolders > 0 ? m_slots : QVariantList();
    watcher->setFuture(QtConcurrent::run([frame, parade, panel, warp, model, axis, slotList]() {
        if (panel) {
            publishColorImage(QStringLiteral("scope/histogram"),
                              drift::renderHistogram(drift::computeHistogram(frame)));
            publishColorImage(QStringLiteral("scope/waveform"), drift::renderWaveform(frame, parade));
            publishColorImage(QStringLiteral("scope/vectorscope"), drift::renderVectorscope(frame));
        }
        if (warp) {
            publishColorImage(QStringLiteral("scope/warp-web"), drift::renderWarpCloud(frame, model, false, axis));
            publishColorImage(QStringLiteral("scope/warp-tone"), drift::renderWarpCloud(frame, model, true, axis));
        }
        for (int i = 0; i < slotList.size(); ++i) {
            const QVariantMap slot = slotList.at(i).toMap();
            const QString kind = slot.value(QStringLiteral("kind")).toString();
            if (kind == QLatin1String("warper"))
                continue; // the Color Warper draws its own picture
            const QSize size = kind == QLatin1String("histogram") ? QSize(256, 128) : QSize(256, 256);
            publishColorImage(QStringLiteral("scope/slot%1").arg(i),
                              drift::renderScope(frame, kind, slot.value(QStringLiteral("channels")).toString(),
                                                 slot.value(QStringLiteral("skin"), true).toBool(), size));
        }
    }));
}

void ScopesController::onJobFinished()
{
    m_jobRunning = false;
    ++m_serial;
    emit serialChanged();
    if (m_pending.isNull())
        return;
    QImage next = std::move(m_pending);
    m_pending = QImage();
    startJob(next);
}

#include "moc_ScopesController.cpp"
