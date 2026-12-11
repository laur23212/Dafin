#include "app/StartupSplash.h"
#include "ui/theme/ThemeManager.h"

#include <QCoreApplication>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QScreen>
#include <QSettings>
#include <QStyleHints>

namespace {

constexpr int kWidth = 520;
constexpr int kHeight = 300;
constexpr int kMargin = 32;
constexpr int kLogoSize = 56;

// Mirrors Theme.qml's darkMode closely enough for a few seconds of splash: a pinned built-in,
// then the light/dark toggle, then the OS. A user theme gets the built-in of its OS side.
bool prefersLight()
{
    QSettings settings;
    const QString selection = settings.value(QStringLiteral("Theme/selection")).toString();
    if (selection == QLatin1String("light") || selection == QLatin1String("dark"))
        return selection == QLatin1String("light");
    const QVariant darkMode = settings.value(QStringLiteral("ui/darkMode"));
    if (darkMode.isValid())
        return !darkMode.toBool();
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light;
}

// True when the start-up window should be drawn in the Dafin Premium look: first launch (nothing
// chosen yet), a Premium theme or the Premium style chosen, or the old default that moves to
// Premium on this start (see main).
bool wantsPremiumLook()
{
    QSettings settings;
    const QString selection = settings.value(QStringLiteral("Theme/selection")).toString();
    if (selection.isEmpty() || selection.startsWith(QLatin1String("dafin-premium"))
        || settings.value(QStringLiteral("Theme/family")).toString() == QLatin1String("premium"))
        return true;
    return selection == QLatin1String("filmora")
           && !settings.value(QStringLiteral("Theme/premiumDefault")).toBool();
}

QString loadFontFamily(const char *resource, const QString &fallback)
{
    const int id = QFontDatabase::addApplicationFont(QString::fromLatin1(resource));
    const QStringList families = QFontDatabase::applicationFontFamilies(id);
    return families.isEmpty() ? fallback : families.constFirst();
}

} // namespace

StartupSplash::StartupSplash()
{
    m_premium = wantsPremiumLook();
    m_clock.start();
    const QVariantMap tokens = ThemeManager::builtinComponent(
        prefersLight() ? QStringLiteral("light") : QStringLiteral("dark"), QStringLiteral("startupSplash"));
    m_background = tokens.value(QStringLiteral("background")).value<QColor>();
    m_border = tokens.value(QStringLiteral("border")).value<QColor>();
    m_foreground = tokens.value(QStringLiteral("foreground")).value<QColor>();
    m_foregroundMuted = tokens.value(QStringLiteral("foregroundMuted")).value<QColor>();
    m_progressTrack = tokens.value(QStringLiteral("progressTrack")).value<QColor>();
    m_progressFill = tokens.value(QStringLiteral("progressFill")).value<QColor>();

    const QString body = loadFontFamily(":/qt/qml/Drift/resources/fonts/InterUI-Regular.ttf", font().family());
    const QString title = loadFontFamily(":/qt/qml/Drift/resources/fonts/InterUI-SemiBold.ttf", body);
    m_bodyFont = QFont(body);
    m_bodyFont.setPixelSize(12);
    m_titleFont = QFont(title);
    m_titleFont.setPixelSize(24);
    m_titleFont.setWeight(QFont::DemiBold);

    const qreal dpr = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;
    m_logo = QPixmap(QStringLiteral(":/app/drift.png"))
                 .scaled(QSize(kLogoSize, kLogoSize) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_logo.setDevicePixelRatio(dpr);

    // QSplashScreen sizes itself to its pixmap; the drawing all happens in drawContents.
    QPixmap canvas(QSize(kWidth, kHeight) * dpr);
    canvas.setDevicePixelRatio(dpr);
    if (m_premium) {
        // The card has rounded corners, so the window itself is transparent around them.
        canvas.fill(Qt::transparent);
        setAttribute(Qt::WA_TranslucentBackground);
    } else {
        canvas.fill(m_background);
    }
    setPixmap(canvas);
}

void StartupSplash::step(const QString &status, double progress)
{
    m_status = status;
    m_progress = qBound(0.0, progress, 1.0);
    // Synchronous: the event loop is not running yet, and pumping it here would deliver the
    // zero-timers that startup code queues for after the QML is loaded.
    repaint();
}

void StartupSplash::finishOn(QQuickWindow *window)
{
    if (!window) {
        close();
        deleteLater();
        return;
    }
    // frameSwapped comes from the render thread; queued, so the close runs on this one.
    connect(window, &QQuickWindow::frameSwapped, this, [this] {
        close();
        deleteLater();
    }, static_cast<Qt::ConnectionType>(Qt::QueuedConnection | Qt::SingleShotConnection));
}

#ifndef DAFIN_BUILD_LABEL
#define DAFIN_BUILD_LABEL ""
#endif

// "Version 0.9.1 · build 412 (a1b2c3d)", so a screenshot says exactly which build it was.
QString StartupSplash::versionLine()
{
    const QString build = QStringLiteral(DAFIN_BUILD_LABEL);
    const QString version = tr("Version %1").arg(QStringLiteral(DRIFT_VERSION));
    return build.isEmpty() ? version : version + QStringLiteral(" · ") + build;
}

// The look of the update window: a rounded navy card, the logo in a rounded tile, and a 10 px
// green-to-blue bar whose shine sweeps across the filled part. The shine moves each time the
// splash repaints (every start-up step), since the event loop is not running to animate it.
void StartupSplash::drawPremium(QPainter *painter)
{
    const QRectF bounds(0, 0, kWidth, kHeight);
    const QRectF card = bounds.adjusted(0.5, 0.5, -0.5, -0.5);

    QLinearGradient background(card.topLeft(), card.bottomRight());
    background.setColorAt(0.0, QColor(0x1B, 0x23, 0x37));
    background.setColorAt(1.0, QColor(0x0E, 0x13, 0x1F));
    painter->setPen(QPen(QColor(0x2C, 0x36, 0x50), 1));
    painter->setBrush(background);
    painter->drawRoundedRect(card, 18, 18);

    // Logo tile.
    constexpr int tile = 64;
    const QRectF tileRect(kMargin, kMargin, tile, tile);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0x1F, 0x29, 0x40));
    painter->drawRoundedRect(tileRect, 14, 14);
    const QSizeF logoSize = m_logo.deviceIndependentSize();
    painter->drawPixmap(QPointF(tileRect.center().x() - logoSize.width() / 2,
                                tileRect.center().y() - logoSize.height() / 2),
                        m_logo);

    const qreal textX = tileRect.right() + 16;
    painter->setFont(m_titleFont);
    painter->setPen(QColor(0xF4, 0xF7, 0xFB));
    painter->drawText(QRectF(textX, kMargin + 2, kWidth - textX - kMargin, 30), Qt::AlignLeft | Qt::AlignVCenter,
                      QStringLiteral("Dafin"));
    painter->setFont(m_bodyFont);
    painter->setPen(QColor(0x8C, 0x97, 0xAD));
    painter->drawText(QRectF(textX, kMargin + 32, kWidth - textX - kMargin, 20), Qt::AlignLeft | Qt::AlignVCenter,
                      versionLine());

    // Status line and bar.
    constexpr qreal barHeight = 10;
    const qreal barY = kHeight - kMargin - barHeight;
    const QRectF statusRect(kMargin, barY - 30, kWidth - 2 * kMargin, 20);
    painter->setFont(m_bodyFont);
    painter->setPen(QColor(0xD9, 0xE0, 0xEC));
    painter->drawText(statusRect, Qt::AlignLeft | Qt::AlignVCenter,
                      QFontMetrics(m_bodyFont).elidedText(m_status, Qt::ElideRight, int(statusRect.width())));

    const QRectF track(kMargin, barY, kWidth - 2 * kMargin, barHeight);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0x23, 0x2C, 0x42));
    painter->drawRoundedRect(track, barHeight / 2, barHeight / 2);

    const qreal fillWidth = track.width() * m_progress;
    if (fillWidth >= 1.0) {
        const QRectF fill(track.topLeft(), QSizeF(fillWidth, barHeight));
        QLinearGradient fillGradient(fill.topLeft(), fill.topRight());
        fillGradient.setColorAt(0.0, QColor(0x30, 0xC4, 0x8D));
        fillGradient.setColorAt(1.0, QColor(0x3E, 0x9B, 0xFF));
        painter->setBrush(fillGradient);
        painter->drawRoundedRect(fill, barHeight / 2, barHeight / 2);

        // The shine, clipped to the fill: one soft band every 1.8 s.
        QPainterPath clip;
        clip.addRoundedRect(fill, barHeight / 2, barHeight / 2);
        painter->save();
        painter->setClipPath(clip);
        const qreal bandWidth = qMax<qreal>(barHeight * 4, fillWidth * 0.5);
        const qreal phase = (m_clock.elapsed() % 1800) / 1800.0;
        const qreal bandX = fill.left() - bandWidth + phase * (fillWidth + bandWidth);
        QLinearGradient shine(QPointF(bandX, 0), QPointF(bandX + bandWidth, 0));
        shine.setColorAt(0.0, QColor(255, 255, 255, 0));
        shine.setColorAt(0.5, QColor(255, 255, 255, 102));
        shine.setColorAt(1.0, QColor(255, 255, 255, 0));
        painter->setBrush(shine);
        painter->drawRect(QRectF(bandX, fill.top(), bandWidth, barHeight));
        painter->restore();
    }
}

void StartupSplash::drawContents(QPainter *painter)
{
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::TextAntialiasing);
    if (m_premium) {
        drawPremium(painter);
        return;
    }
    const QRectF bounds(0, 0, kWidth, kHeight);

    painter->fillRect(bounds, m_background);
    painter->setPen(QPen(m_border, 1));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(bounds.adjusted(0.5, 0.5, -0.5, -0.5));

    painter->drawPixmap(QPointF(kMargin, kMargin), m_logo);

    const qreal textX = kMargin + kLogoSize + 16;
    painter->setFont(m_titleFont);
    painter->setPen(m_foreground);
    painter->drawText(QRectF(textX, kMargin, kWidth - textX - kMargin, 32), Qt::AlignLeft | Qt::AlignVCenter,
                      QStringLiteral("Dafin"));
    painter->setFont(m_bodyFont);
    painter->setPen(m_foregroundMuted);
    painter->drawText(QRectF(textX, kMargin + 32, kWidth - textX - kMargin, 20), Qt::AlignLeft | Qt::AlignVCenter,
                      versionLine());

    const qreal barY = kHeight - kMargin - 3;
    const QRectF statusRect(kMargin, barY - 28, kWidth - 2 * kMargin, 20);
    painter->drawText(statusRect, Qt::AlignLeft | Qt::AlignVCenter,
                      QFontMetrics(m_bodyFont).elidedText(m_status, Qt::ElideRight, int(statusRect.width())));

    const QRectF track(kMargin, barY, kWidth - 2 * kMargin, 3);
    painter->setPen(Qt::NoPen);
    painter->setBrush(m_progressTrack);
    painter->drawRoundedRect(track, 1.5, 1.5);
    if (m_progress > 0.0) {
        painter->setBrush(m_progressFill);
        painter->drawRoundedRect(QRectF(track.topLeft(), QSizeF(track.width() * m_progress, track.height())), 1.5, 1.5);
    }
}

void StartupSplash::mousePressEvent(QMouseEvent *)
{
}

#include "moc_StartupSplash.cpp"
