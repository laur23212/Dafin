#include "FlatpakUpdater.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QProcess>

#ifdef DAFIN_HAVE_QTDBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

namespace {
const QString kAppId = QStringLiteral("io.github.laur23212.Dafin");
const QString kPagesUrl = QStringLiteral("https://laur23212.github.io/dafin/");

#ifdef DAFIN_HAVE_QTDBUS
const QString kPortalService = QStringLiteral("org.freedesktop.portal.Flatpak");
const QString kPortalPath = QStringLiteral("/org/freedesktop/portal/Flatpak");
const QString kPortalInterface = QStringLiteral("org.freedesktop.portal.Flatpak");
const QString kMonitorInterface = QStringLiteral("org.freedesktop.portal.Flatpak.UpdateMonitor");

// Progress status values of org.freedesktop.portal.Flatpak.UpdateMonitor.
enum ProgressStatus : uint { Running = 0, Empty = 1, Done = 2, Failed = 3 };
#endif
} // namespace

FlatpakUpdater::FlatpakUpdater(bool flatpakBuild, QObject *parent)
    : QObject(parent)
{
    const bool sandboxed = !qEnvironmentVariableIsEmpty("FLATPAK_ID");
    m_active = flatpakBuild && sandboxed;
    m_converted = !flatpakBuild && sandboxed;
    if (qApp)
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
            if (m_relaunch)
                launchLatestVersion();
        });
}

QString FlatpakUpdater::updateCommand() const
{
    return QStringLiteral("flatpak update %1").arg(kAppId);
}

QString FlatpakUpdater::installCommands() const
{
    return QStringLiteral(
               "flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo\n"
               "flatpak remote-add --user --if-not-exists dafin %1Dafin.flatpakrepo\n"
               "flatpak install --user dafin %2")
        .arg(kPagesUrl, kAppId);
}

QString FlatpakUpdater::instructionsUrl() const
{
    return kPagesUrl;
}

void FlatpakUpdater::setState(const QString &state, const QString &error)
{
    if (m_state == state && m_error == error)
        return;
    m_state = state;
    m_error = error;
    emit stateChanged();
}

void FlatpakUpdater::start()
{
    if (!m_active)
        return;
#ifdef DAFIN_HAVE_QTDBUS
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    setState(QStringLiteral("checking"));
    QDBusMessage call = QDBusMessage::createMethodCall(kPortalService, kPortalPath, kPortalInterface,
                                                       QStringLiteral("CreateUpdateMonitor"));
    call << QVariantMap();
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QDBusObjectPath> reply = *w;
        if (reply.isError()) {
            // No portal, or one older than update monitors (xdg-desktop-portal's Flatpak portal
            // version 2): Settings offers the command instead.
            qInfo("Flatpak update portal unavailable: %s", qPrintable(reply.error().message()));
            setState(QStringLiteral("unsupported"));
            return;
        }
        m_monitorPath = reply.value().path();
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.connect(kPortalService, m_monitorPath, kMonitorInterface, QStringLiteral("UpdateAvailable"),
                    this, SLOT(onUpdateAvailable(QVariantMap)));
        bus.connect(kPortalService, m_monitorPath, kMonitorInterface, QStringLiteral("Progress"),
                    this, SLOT(onProgress(QVariantMap)));
        setState(QStringLiteral("idle"));
    });
#endif
}

void FlatpakUpdater::onUpdateAvailable(const QVariantMap &info)
{
    if (m_state == QLatin1String("updating") || m_state == QLatin1String("done"))
        return;
    m_progress = 0;
    setState(QStringLiteral("available"));
    const QString commit = info.value(QStringLiteral("remote-commit")).toString();
    if (commit.isEmpty() || commit != m_announcedCommit) {
        m_announcedCommit = commit;
        emit updateFound();
    }
}

void FlatpakUpdater::update()
{
#ifdef DAFIN_HAVE_QTDBUS
    if (m_monitorPath.isEmpty() || m_state == QLatin1String("updating"))
        return;
    QDBusMessage call = QDBusMessage::createMethodCall(kPortalService, m_monitorPath, kMonitorInterface,
                                                       QStringLiteral("Update"));
    call << QString() << QVariantMap();
    m_progress = 0;
    setState(QStringLiteral("updating"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<> reply = *w;
        if (reply.isError())
            setState(QStringLiteral("failed"), reply.error().message());
        // Otherwise the Progress signal reports the rest.
    });
#endif
}

void FlatpakUpdater::onProgress(const QVariantMap &info)
{
    const uint status = info.value(QStringLiteral("status")).toUInt();
#ifdef DAFIN_HAVE_QTDBUS
    const uint ops = info.value(QStringLiteral("n_ops")).toUInt();
    const uint op = info.value(QStringLiteral("op")).toUInt();
    const uint percent = info.value(QStringLiteral("progress")).toUInt();
    switch (status) {
    case Running:
        m_progress = ops > 0 ? qBound(0.0, (op + percent / 100.0) / ops, 1.0) : percent / 100.0;
        if (m_state == QLatin1String("updating"))
            emit stateChanged();
        else
            setState(QStringLiteral("updating"));
        return;
    case Empty:
        // Nothing to install after all: whatever was found is already running.
        setState(QStringLiteral("idle"));
        return;
    case Done:
        m_progress = 1;
        setState(QStringLiteral("done"));
        return;
    case Failed: {
        const QString message = info.value(QStringLiteral("error_message")).toString();
        setState(QStringLiteral("failed"), message.isEmpty() ? tr("The update could not be installed.") : message);
        return;
    }
    default:
        return;
    }
#else
    Q_UNUSED(status);
#endif
}

void FlatpakUpdater::restart()
{
    m_relaunch = true;
    emit quitRequested();
}

void FlatpakUpdater::launchLatestVersion()
{
    // flatpak-spawn asks the Flatpak portal to start the newest installed version of this app in
    // a new sandbox, which outlives this process.
    const QString program = QCoreApplication::applicationFilePath();
    if (!QProcess::startDetached(QStringLiteral("flatpak-spawn"),
                                 {QStringLiteral("--latest-version"), QStringLiteral("--"), program}))
        qWarning("Could not start the updated Dafin; start it again from the applications menu.");
}

void FlatpakUpdater::copyToClipboard(const QString &text) const
{
    if (QClipboard *clipboard = QGuiApplication::clipboard())
        clipboard->setText(text);
}
