#include "app/online/updates/UpdateChecker.h"
#include "core/base/CacheRetention.h"
#include "core/base/CacheRoot.h"

#include "app/online/updates/UpdateAsset.h"
#include "app/online/updates/UpdateSafety.h"
#include "core/base/VersionCompare.h"
#include "app/platform/RunningInstances.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_WASM)
#include <QMessageBox>
#include <QPushButton>
#endif
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#if !defined(Q_OS_WASM)
#include <QProcess>
#endif
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>
#include <QUrl>

#include <QGuiApplication>
#include <QIcon>
#include <QPixmap>
#include <functional>
#include <memory>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// Configured in CMakeLists.txt (DRIFT_UPDATE_FEED_URL) and injected as a compile definition, the
// same way the addon service is, so a fork points at its own repository without touching code.
// A translation unit built outside the `drift` target gets no feed rather than a stale one.
#ifndef DRIFT_UPDATE_FEED_URL
#define DRIFT_UPDATE_FEED_URL ""
#endif

#ifndef DRIFT_DISTRIBUTION
#define DRIFT_DISTRIBUTION "source"
#endif

namespace {

// Once a day. The feed is GitHub's own API and the check is a single conditional-ish GET, but
// there is no reason to ask more often than releases happen.
constexpr qint64 kCheckIntervalSeconds = 24 * 60 * 60;

// Dafin: Settings > Updates chooses the interval; once a day stays the default. While Dafin runs
// it looks again whenever the interval has passed, checked every half hour.
constexpr int kDefaultIntervalHours = 24;
constexpr int kMaxIntervalHours = 24 * 31;
constexpr int kPeriodicCheckMs = 30 * 60 * 1000;

// Long enough that the first frame, the project restore and the addon index refresh are all past
// before a socket is opened. Nothing in the app waits on this.
constexpr int kStartupDelayMs = 5000;
// Long enough that a start which fails early (missing library, bad install) never gets here.
constexpr int kStartedOkDelayMs = 8000;

constexpr int kTransferTimeoutMs = 15000;

// Aborts a download that stops moving. Large installers are fine; a hung socket is not.
constexpr int kDownloadIdleTimeoutMs = 60 * 1000;

// Dafin: a helper's running marker older than this is a leftover (the helper was killed), not
// an install still in progress. Generous: a UAC prompt can wait in the taskbar for a while.
constexpr qint64 kHelperMarkerMaxAgeSeconds = 2 * 60 * 60;

const QString kFeedUrl = QStringLiteral(DRIFT_UPDATE_FEED_URL);
const QString kCurrentVersion = QStringLiteral(DRIFT_VERSION);
const QString kDistribution = QStringLiteral(DRIFT_DISTRIBUTION);

// Dafin: the newest version is the tag of the feed's own latest release. Upstream reads it from
// a TXT record on drift-version.cutwire.org, which names Drift's releases, not Dafin's.
QString userAgent()
{
    return QLatin1String("Dafin/") + kCurrentVersion;
}

#if defined(Q_OS_WIN)
// The installer leaves its uninstaller beside dafin.exe; the portable zip and a build tree have
// none. Only an installed copy looks for updates: the update is that installer, and running it
// would install a second copy in Program Files rather than replace a portable one.
bool installedCopy()
{
    static const bool installed = !QDir(QCoreApplication::applicationDirPath())
                                           .entryList({QStringLiteral("unins*.exe")}, QDir::Files)
                                           .isEmpty();
    return installed;
}
#endif

QString settingsKey(const char *name)
{
    return QLatin1String("updates/") + QLatin1String(name);
}

QString shellSingleQuote(const QString &text)
{
    QString out = QStringLiteral("'");
    for (const QChar c : text) {
        if (c == QLatin1Char('\''))
            out += QLatin1String("'\\''");
        else
            out += c;
    }
    out += QLatin1Char('\'');
    return out;
}

QString powerShellQuote(const QString &text)
{
    // PowerShell also ends a single-quoted string at ’ ‘ ‚ ‛ (a folder named "Ana’s"), so those
    // are doubled as well.
    QString out = QStringLiteral("'");
    for (const QChar c : text) {
        out += c;
        if (c == QLatin1Char('\'') || c == QChar(0x2018) || c == QChar(0x2019) || c == QChar(0x201A)
            || c == QChar(0x201B))
            out += c;
    }
    out += QLatin1Char('\'');
    return out;
}

QString updatePlatform()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    return QStringLiteral("linux");
#else
    return {};
#endif
}

} // namespace

UpdateChecker::UpdateChecker(QObject *parent)
    : QObject(parent), m_network(new QNetworkAccessManager(this))
{
    QSettings settings;
    m_skippedVersion = settings.value(settingsKey("skippedVersion")).toString();
    m_announcedVersion = settings.value(settingsKey("announcedVersion")).toString();
    // Before restorePending(), which forgets the release this version was installed from.
    detectUpdatedVersion();
    restorePending();
    restoreStaged();

    // The helper has to be started from aboutToQuit: the installer cannot replace a binary that
    // is still mapped, and the unsaved-changes prompt has to be allowed to cancel the quit.
    if (qApp) {
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { launchStagedInstall(); });
    }

    for (auto changed : {&UpdateChecker::activityChanged, &UpdateChecker::progressChanged,
                         &UpdateChecker::statusChanged, &UpdateChecker::resultChanged})
        connect(this, changed, this, &UpdateChecker::downloadJobChanged);
    for (auto changed : {&UpdateChecker::activityChanged, &UpdateChecker::statusChanged,
                         &UpdateChecker::resultChanged})
        connect(this, changed, this, &UpdateChecker::phaseChanged);

    // A restored "ready" update shows in Downloads from the start, and a failed attempt is
    // announced once the window is up (Main.qml's toast has a Retry).
    QTimer::singleShot(0, this, [this] {
        if (m_readyToInstall)
            emit downloadJobChanged();
    });
    if (!m_pendingAttemptFailure.isEmpty()) {
        QTimer::singleShot(kStartupDelayMs, this, [this] {
            emit installAttemptFailed(m_pendingAttemptFailure);
            m_pendingAttemptFailure.clear();
        });
    }

    scheduleStartup();

    // Tells an install helper that is watching this start that the copy came up: one that dies
    // before this file appears is rolled back to the version it replaced.
    QTimer::singleShot(kStartedOkDelayMs, this, [this] {
        QFile marker(startedMarkerPath());
        if (marker.open(QIODevice::WriteOnly | QIODevice::Truncate))
            marker.write(kCurrentVersion.toUtf8());
    });

    m_periodic = new QTimer(this);
    m_periodic->setInterval(kPeriodicCheckMs);
    connect(m_periodic, &QTimer::timeout, this, [this] {
        if (canCheck() && enabled() && intervalHours() > 0 && checkDue())
            check(false);
    });
    if (canCheck())
        m_periodic->start();
}

UpdateChecker::~UpdateChecker()
{
    // Dafin: closing Dafin mid-download keeps the partial file; the next download of the same
    // release continues it (beginDownload) instead of starting from the first byte.
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
    }
    if (m_downloadFile)
        m_downloadFile->close();
}

bool UpdateChecker::supported() const
{
    return !portable() && !kFeedUrl.isEmpty();
}

bool UpdateChecker::portable() const
{
#if defined(Q_OS_WIN)
    return !installedCopy();
#else
    return false;
#endif
}

bool UpdateChecker::flatpak() const
{
    return kDistribution == QLatin1String("flatpak") || kDistribution == QLatin1String("flathub");
}

QString UpdateChecker::releasesUrl() const
{
    return drift::releasesPageUrl(kFeedUrl);
}

bool UpdateChecker::installSupported() const
{
#if defined(Q_OS_WIN)
    return supported() && kDistribution == QLatin1String("windows");
#elif defined(Q_OS_MACOS)
    return supported() && kDistribution == QLatin1String("macos");
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    // The AppImage is replaced in place, so the folder holding it has to be writable.
    const QString path = appImagePath();
    return supported() && kDistribution == QLatin1String("appimage") && !path.isEmpty()
            && QFileInfo(QFileInfo(path).absolutePath()).isWritable();
#else
    return false;
#endif
}

bool UpdateChecker::enabled() const
{
    return QSettings().value(settingsKey("enabled"), true).toBool();
}

void UpdateChecker::setEnabled(bool enabled)
{
    if (enabled == this->enabled())
        return;
    QSettings().setValue(settingsKey("enabled"), enabled);
    emit enabledChanged();
}

bool UpdateChecker::canCheck() const
{
#if defined(Q_OS_ANDROID)
    return false;
#else
    return !kFeedUrl.isEmpty();
#endif
}

int UpdateChecker::intervalHours() const
{
    bool ok = false;
    const int hours = QSettings().value(settingsKey("intervalHours"), kDefaultIntervalHours).toInt(&ok);
    return ok ? qBound(0, hours, kMaxIntervalHours) : kDefaultIntervalHours;
}

void UpdateChecker::setIntervalHours(int hours)
{
    hours = qBound(0, hours, kMaxIntervalHours);
    if (hours == intervalHours())
        return;
    QSettings().setValue(settingsKey("intervalHours"), hours);
    emit intervalChanged();
}

QDateTime UpdateChecker::lastChecked() const
{
    return QSettings().value(settingsKey("lastCheck")).toDateTime();
}

bool UpdateChecker::checkDue() const
{
    const int hours = intervalHours();
    if (hours <= 0)
        return true;
    const QDateTime last = lastChecked();
    return !last.isValid() || last.secsTo(QDateTime::currentDateTimeUtc()) >= qint64(hours) * 3600;
}

// ─── What's new (Dafin) ──────────────────────────────────────────────────────────────────────
//
// The version that ran last is remembered. When this one is newer, it was just updated: the notes
// of its release are shown once. They come from the release the updater found (kept in the pending
// settings until this start), or else from the release page on GitHub.

void UpdateChecker::detectUpdatedVersion()
{
    QSettings settings;
    const QString last = settings.value(settingsKey("lastRunVersion")).toString();
    settings.setValue(settingsKey("lastRunVersion"), kCurrentVersion);
    if (settings.value(settingsKey("pendingVersion")).toString() == kCurrentVersion)
        m_keptNotes = settings.value(settingsKey("pendingNotes")).toString();
    bool updated = false;
    if (!last.isEmpty())
        updated = drift::compareVersions(kCurrentVersion, last) > 0;
    else
        // Copies from before this was remembered: one that has checked for updates before ran an
        // older version; a fresh install has never checked.
        updated = settings.contains(settingsKey("lastCheck"));
    if (!updated || kCurrentVersion.contains(QLatin1String("nightly")))
        return;
    if (settings.value(settingsKey("whatsNewSeen")).toString() == kCurrentVersion)
        return;
    m_whatsNewVersion = kCurrentVersion;
    // Shown once the window is up and the startup prompts have had their turn (Main.qml).
    m_whatsNewPending = true;
}

void UpdateChecker::loadWhatsNew()
{
    m_whatsNewVersion = kCurrentVersion;
    if (!m_keptNotes.trimmed().isEmpty()) {
        m_whatsNewNotes = m_keptNotes;
        m_whatsNewLoading = false;
        emit whatsNewChanged();
        emit whatsNewReady();
        return;
    }
    const QString pageUrl = drift::releasePageUrl(kFeedUrl, kCurrentVersion);
    QString apiUrl = kFeedUrl;
    if (apiUrl.endsWith(QLatin1String("/releases/latest")))
        apiUrl.chop(int(qstrlen("latest")));
    else
        apiUrl.clear();
    if (apiUrl.isEmpty() || kCurrentVersion.isEmpty()) {
        m_whatsNewNotes.clear();
        emit whatsNewChanged();
        emit whatsNewReady();
        return;
    }
    apiUrl += QStringLiteral("tags/v") + kCurrentVersion;
    m_whatsNewLoading = true;
    emit whatsNewChanged();

    QNetworkRequest request{QUrl(apiUrl)};
    request.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(kTransferTimeoutMs);
    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, pageUrl] {
        reply->deleteLater();
        QString notes;
        if (reply->error() == QNetworkReply::NoError)
            notes = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("body")).toString();
        if (notes.trimmed().isEmpty() && !pageUrl.isEmpty())
            notes = tr("Read about this version on its [release page](%1).").arg(pageUrl);
        m_whatsNewNotes = notes;
        m_keptNotes = notes;
        m_whatsNewLoading = false;
        emit whatsNewChanged();
        emit whatsNewReady();
    });
}

void UpdateChecker::dismissWhatsNew()
{
    QSettings().setValue(settingsKey("whatsNewSeen"), kCurrentVersion);
    if (m_whatsNewPending) {
        m_whatsNewPending = false;
        emit whatsNewChanged();
    }
}

bool UpdateChecker::checking() const
{
    return m_checking;
}

bool UpdateChecker::downloading() const
{
    return m_downloading;
}

bool UpdateChecker::preparing() const
{
    return m_preparing;
}

bool UpdateChecker::readyToInstall() const
{
    return m_readyToInstall;
}

bool UpdateChecker::installScheduled() const
{
    return m_installOnQuit;
}

qreal UpdateChecker::progress() const
{
    return m_progress;
}

bool UpdateChecker::updateAvailable() const
{
    return !m_latestVersion.isEmpty() && m_latestVersion != m_skippedVersion;
}

bool UpdateChecker::canInstall() const
{
    return installSupported() && !m_assetUrl.isEmpty() && !m_assetName.isEmpty()
            && !m_assetSha256.isEmpty();
}

QString UpdateChecker::currentVersion() const
{
    return kCurrentVersion;
}

QString UpdateChecker::latestVersion() const
{
    return m_latestVersion;
}

QString UpdateChecker::releaseNotes() const
{
    return m_releaseNotes;
}

QString UpdateChecker::releaseUrl() const
{
    return m_releaseUrl;
}

QString UpdateChecker::status() const
{
    return m_status;
}

QString UpdateChecker::error() const
{
    return m_error.isEmpty() ? m_installError : m_error;
}

QString UpdateChecker::phase() const
{
    if (m_downloading)
        return QStringLiteral("downloading");
    if (m_preparing)
        return QStringLiteral("preparing");
    if (m_readyToInstall)
        return m_installError.isEmpty() ? QStringLiteral("ready") : QStringLiteral("failed");
    if (m_downloadOutcome == QLatin1String("failed"))
        return QStringLiteral("failed");
    if (m_checking)
        return QStringLiteral("checking");
    if (updateAvailable())
        return QStringLiteral("available");
    return QStringLiteral("idle");
}

QVariantMap UpdateChecker::downloadJob() const
{
    QString status;
    if (m_downloading)
        status = QStringLiteral("downloading");
    else if (m_preparing)
        status = QStringLiteral("preparing");
    else if (m_downloadPaused)
        status = QStringLiteral("paused");
    else if (m_readyToInstall)
        status = m_installError.isEmpty() ? QStringLiteral("done") : QStringLiteral("failed");
    else
        status = m_downloadOutcome;
    if (status.isEmpty())
        return {};

    const bool running = m_downloading || m_preparing;
    const double seconds = m_downloadClock.isValid() ? m_downloadClock.elapsed() / 1000.0 : 0;
    return {
        {QStringLiteral("itemId"), QStringLiteral("drift-update")},
        {QStringLiteral("kind"), QStringLiteral("update")},
        {QStringLiteral("mediaKind"), QStringLiteral("update")},
        {QStringLiteral("title"), tr("Dafin %1 update").arg(m_latestVersion)},
        {QStringLiteral("status"), status},
        {QStringLiteral("running"), running},
        {QStringLiteral("finished"), !running},
        {QStringLiteral("retryable"), status == QLatin1String("failed")},
        {QStringLiteral("progress"), m_progress},
        {QStringLiteral("bytesReceived"), m_bytesReceived},
        {QStringLiteral("bytesTotal"), m_bytesTotal},
        {QStringLiteral("speed"), m_downloading && !m_reconnecting && seconds > 0.5
                                          ? (m_bytesReceived - m_downloadResumedFrom) / seconds : 0.0},
        {QStringLiteral("reconnecting"), m_reconnecting},
        {QStringLiteral("errorMessage"), error()},
        // Dafin: the installer is downloaded and verified; the row offers "Restart and update now".
        {QStringLiteral("readyToInstall"), m_readyToInstall},
        {QStringLiteral("phase"), tr("Preparing the update…")},
        {QStringLiteral("doneDetail"), m_installOnQuit ? tr("Ready to install · installs when you close Dafin")
                                                       : tr("Ready to install")},
        {QStringLiteral("destinationDir"), QString()},
    };
}

void UpdateChecker::setChecking(bool checking)
{
    if (m_checking == checking)
        return;
    m_checking = checking;
    emit activityChanged();
}

void UpdateChecker::setDownloading(bool downloading)
{
    if (m_downloading == downloading)
        return;
    m_downloading = downloading;
    emit activityChanged();
}

void UpdateChecker::setPreparing(bool preparing)
{
    if (m_preparing == preparing)
        return;
    m_preparing = preparing;
    emit activityChanged();
}

void UpdateChecker::setReadyToInstall(bool ready)
{
    if (m_readyToInstall == ready)
        return;
    m_readyToInstall = ready;
    emit activityChanged();
}

void UpdateChecker::setProgress(qreal progress)
{
    if (qAbs(m_progress - progress) < 0.005 && progress < 1.0)
        return;
    m_progress = progress;
    emit progressChanged();
}

void UpdateChecker::setStatus(const QString &status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void UpdateChecker::setError(const QString &error)
{
    if (m_error == error && (error.isEmpty() || m_status == error))
        return;
    m_error = error;
    if (!error.isEmpty())
        m_status = error;
    emit statusChanged();
}

void UpdateChecker::scheduleStartup()
{
    if (!canCheck() || !enabled())
        return;

    // Dafin: the interval chosen in Settings (0: every start) instead of upstream's fixed day.
    Q_UNUSED(kCheckIntervalSeconds);
    const bool due = checkDue();

    QTimer::singleShot(kStartupDelayMs, this, [this, due] {
        if (due)
            check(false);
        else
            announceIfNeeded();
    });
}

void UpdateChecker::checkNow()
{
    // Asking explicitly un-skips: the user wants to be told about whatever is out there.
    if (!m_skippedVersion.isEmpty()) {
        m_skippedVersion.clear();
        QSettings().remove(settingsKey("skippedVersion"));
        emit resultChanged();
    }
    check(true);
}

void UpdateChecker::skipVersion()
{
    cancelDownload();
    m_installOnQuit = false;
    m_restartWhenIdle = false;
    m_downloadOutcome.clear();
    discardStaged(true);
    setInstallError(QString());
    if (m_latestVersion.isEmpty())
        return;
    m_skippedVersion = m_latestVersion;
    QSettings().setValue(settingsKey("skippedVersion"), m_skippedVersion);
    emit resultChanged();
}

void UpdateChecker::openDownloadPage()
{
    if (!m_releaseUrl.isEmpty())
        QDesktopServices::openUrl(QUrl(m_releaseUrl));
}

void UpdateChecker::downloadAndInstall(bool installOnQuit)
{
    if (!canInstall() || m_downloading || m_preparing || m_readyToInstall)
        return;
    m_installOnQuit = installOnQuit;
    m_relaunch = false;
    setInstallError(QString());
    emit activityChanged();
    beginDownload();
}

void UpdateChecker::retryDownload()
{
    if (!canInstall() || m_downloading || m_preparing || m_readyToInstall)
        return;
    beginDownload();
}

void UpdateChecker::installNow()
{
    if (m_readyToInstall) {
        requestQuit();
        return;
    }
    if (m_downloading || m_preparing)
        return;
    if (!canInstall()) {
        openDownloadPage();
        return;
    }
    if (!m_downloadOutcome.isEmpty()) {
        m_downloadOutcome.clear();
        emit downloadJobChanged();
    }
    downloadAndInstall(false);
}

void UpdateChecker::retryUpdate()
{
    // The installer is still here and verified: only the install failed, so install it again.
    if (m_readyToInstall) {
        requestQuit();
        return;
    }
    if (!m_downloadOutcome.isEmpty()) {
        m_downloadOutcome.clear();
        emit downloadJobChanged();
    }
    retryDownload();
}

void UpdateChecker::clearDownloadState()
{
    if (m_downloadOutcome.isEmpty())
        return;
    m_downloadOutcome.clear();
    setError(QString());
    setStatus(QString());
    emit downloadJobChanged();
}

void UpdateChecker::requestQuit()
{
    if (!m_readyToInstall || m_stagedPath.isEmpty())
        return;
    setInstallError(QString());
    m_installOnQuit = true;
    m_relaunch = true;
    if (!drift::installAllowed(m_exportRunning)) {
        m_restartWhenIdle = true;
        setStatus(tr("Drift %1 will install as soon as the export finishes.").arg(m_latestVersion));
        emit activityChanged();
        return;
    }
    emit activityChanged();
    emit quitRequested();
}

void UpdateChecker::setExportRunning(bool running)
{
    if (m_exportRunning == running)
        return;
    m_exportRunning = running;
    if (!running && m_restartWhenIdle) {
        m_restartWhenIdle = false;
        emit quitRequested();
    }
}

void UpdateChecker::scheduleInstallOnQuit()
{
    if (m_installOnQuit && m_installError.isEmpty())
        return;
    setInstallError(QString());
    m_installOnQuit = true;
    QSettings().setValue(settingsKey("installOnQuit"), true);
    emit activityChanged();
    if (m_readyToInstall)
        setStatus(tr("Dafin %1 will install when you close Dafin.").arg(m_latestVersion));
}

void UpdateChecker::markAnnounced()
{
    if (m_latestVersion.isEmpty() || m_latestVersion == m_announcedVersion)
        return;
    m_announcedVersion = m_latestVersion;
    QSettings().setValue(settingsKey("announcedVersion"), m_announcedVersion);
}

void UpdateChecker::check(bool manual)
{
    if (m_checking || m_downloading || m_preparing || !canCheck())
        return;

    setChecking(true);
    if (manual)
        setStatus(QString());
    setError(QString());

    // Dafin: one request to the feed, GitHub's releases/latest for this repository. It answers
    // with the newest published release that is neither a draft nor a pre-release, its notes and
    // its files (each with a SHA-256 digest).
    QNetworkRequest request{QUrl(kFeedUrl)};
    // GitHub's API rejects requests that send no User-Agent, and pins response shape to an API
    // version so a future default cannot change the fields parsed below.
    request.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(kTransferTimeoutMs);

    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, manual] {
        reply->deleteLater();
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        // No release published yet: nothing newer than this build.
        if (httpStatus == 404) {
            QSettings().setValue(settingsKey("lastCheck"), QDateTime::currentDateTimeUtc());
            emit lastCheckedChanged();
            clearRelease();
            if (manual)
                setStatus(tr("Drift %1 is the latest version.").arg(kCurrentVersion));
            setChecking(false);
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            // A background check that failed says nothing: being offline is not an error the user
            // asked about. Only record the attempt when the feed actually answered, so a laptop
            // that launches offline all week still checks the day it has a connection.
            // Status is published before checking goes false, so a manual check's toast sees it.
            if (manual)
                setStatus(tr("Couldn’t check for updates: %1").arg(reply->errorString()));
            else
                announceIfNeeded();
            setChecking(false);
            return;
        }

        const QByteArray body = reply->readAll();
        const QJsonObject release = QJsonDocument::fromJson(body).object();
        const QString version
                = drift::parseVersionText(release.value(QStringLiteral("tag_name")).toString().toUtf8());
        if (version.isEmpty()) {
            if (manual)
                setStatus(tr("Couldn’t check for updates: unexpected response."));
            setChecking(false);
            return;
        }

        QSettings().setValue(settingsKey("lastCheck"), QDateTime::currentDateTimeUtc());
        emit lastCheckedChanged();
        if (drift::compareVersions(kCurrentVersion, version) >= 0) {
            clearRelease();
            if (manual)
                setStatus(tr("Drift %1 is the latest version.").arg(kCurrentVersion));
            setChecking(false);
            return;
        }

        if (applyRelease(body, manual, version))
            finishCheck(version, manual);
        else
            publishFromVersion(version, manual);
    });
}

void UpdateChecker::publishFromVersion(const QString &version, bool manual)
{
    const QString fileName = drift::installerFileName(updatePlatform(),
                                                      QSysInfo::currentCpuArchitecture(), version);
    publishRelease(version, QString(), drift::releasePageUrl(kFeedUrl, version), fileName,
                   drift::releaseDownloadUrl(kFeedUrl, version, fileName), QString(), 0);
    finishCheck(version, manual);
}

void UpdateChecker::finishCheck(const QString &version, bool manual)
{
    auto done = [this, version, manual] {
        if (manual)
            setStatus(tr("Drift %1 is available.").arg(version));
        announceIfNeeded();
        setChecking(false);
    };

    // An installer is only downloaded when its hash is known. GitHub's API gives one per asset;
    // when that request failed, or the asset has no digest, the release's SHA256SUMS is asked
    // instead. Without either, canInstall() stays false and the button opens the release page.
    if (!installSupported() || m_assetName.isEmpty() || !m_assetSha256.isEmpty()) {
        done();
        return;
    }

    QNetworkRequest request{QUrl(drift::releaseDownloadUrl(kFeedUrl, version,
                                                           QStringLiteral("SHA256SUMS")))};
    request.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(kTransferTimeoutMs);

    QNetworkReply *reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, version, done] {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError && m_latestVersion == version) {
            const QString sha = drift::sha256FromSums(reply->readAll(), m_assetName);
            if (!sha.isEmpty()) {
                m_assetSha256 = sha;
                storePending();
                emit resultChanged();
            }
        }
        done();
    });
}

bool UpdateChecker::applyRelease(const QByteArray &json, bool manual, const QString &expectedVersion)
{
    const QJsonObject release = QJsonDocument::fromJson(json).object();

    // releases/latest never answers with a draft or a pre-release; refusing them here as well
    // keeps a feed pointed at one tag from offering one.
    const QString tag = release.value(QStringLiteral("tag_name")).toString();
    const QString version = tag.startsWith(QLatin1Char('v')) ? tag.mid(1) : tag;
    const bool usable = version == expectedVersion && !release.value(QStringLiteral("draft")).toBool()
            && !release.value(QStringLiteral("prerelease")).toBool();
    if (!usable)
        return false;

    const drift::ReleaseAsset asset = drift::selectReleaseAsset(
            release.value(QStringLiteral("assets")).toArray(), updatePlatform(),
            QSysInfo::currentCpuArchitecture());
    const QString assetName = asset.name.isEmpty()
            ? drift::installerFileName(updatePlatform(), QSysInfo::currentCpuArchitecture(), version)
            : asset.name;
    const QString assetUrl = asset.url.isEmpty()
            ? drift::releaseDownloadUrl(kFeedUrl, version, assetName)
            : asset.url;
    publishRelease(version, release.value(QStringLiteral("body")).toString(),
                   release.value(QStringLiteral("html_url")).toString(), assetName, assetUrl,
                   asset.sha256, asset.size);
    return true;
}

void UpdateChecker::publishRelease(const QString &version, const QString &notes, const QString &htmlUrl,
                                   const QString &assetName, const QString &assetUrl,
                                   const QString &sha256, qint64 assetSize)
{
    // A newer release than the one downloaded: that installer is out of date.
    if (version != m_latestVersion) {
        if (m_readyToInstall)
            discardStaged(true);
        setInstallError(QString());
    }
    m_latestVersion = version;
    m_releaseNotes = notes;
    m_releaseUrl = htmlUrl;
    m_assetName = assetName;
    m_assetUrl = assetUrl;
    m_assetSha256 = sha256;
    m_assetSize = assetSize;
    storePending();
    emit resultChanged();
}

void UpdateChecker::clearRelease()
{
    if (m_readyToInstall)
        discardStaged(true);
    setInstallError(QString());
    m_latestVersion.clear();
    m_releaseNotes.clear();
    m_releaseUrl.clear();
    m_assetName.clear();
    m_assetUrl.clear();
    m_assetSha256.clear();
    m_assetSize = 0;
    clearPending();
    emit resultChanged();
}

void UpdateChecker::restorePending()
{
    QSettings settings;
    const QString version = settings.value(settingsKey("pendingVersion")).toString();
    if (version.isEmpty() || version == m_skippedVersion)
        return;
    if (drift::compareVersions(kCurrentVersion, version) >= 0) {
        clearPending();
        return;
    }
    m_latestVersion = version;
    m_releaseNotes = settings.value(settingsKey("pendingNotes")).toString();
    m_releaseUrl = settings.value(settingsKey("pendingUrl")).toString();
    m_assetName = settings.value(settingsKey("pendingAssetName")).toString();
    m_assetUrl = settings.value(settingsKey("pendingAssetUrl")).toString();
    m_assetSha256 = settings.value(settingsKey("pendingAssetSha256")).toString();
    m_assetSize = settings.value(settingsKey("pendingAssetSize")).toLongLong();
}

void UpdateChecker::storePending()
{
    QSettings settings;
    settings.setValue(settingsKey("pendingVersion"), m_latestVersion);
    settings.setValue(settingsKey("pendingNotes"), m_releaseNotes);
    settings.setValue(settingsKey("pendingUrl"), m_releaseUrl);
    settings.setValue(settingsKey("pendingAssetName"), m_assetName);
    settings.setValue(settingsKey("pendingAssetUrl"), m_assetUrl);
    settings.setValue(settingsKey("pendingAssetSha256"), m_assetSha256);
    settings.setValue(settingsKey("pendingAssetSize"), m_assetSize);
}

void UpdateChecker::clearPending()
{
    QSettings settings;
    settings.remove(settingsKey("pendingVersion"));
    settings.remove(settingsKey("pendingNotes"));
    settings.remove(settingsKey("pendingUrl"));
    settings.remove(settingsKey("pendingAssetName"));
    settings.remove(settingsKey("pendingAssetUrl"));
    settings.remove(settingsKey("pendingAssetSha256"));
    settings.remove(settingsKey("pendingAssetSize"));
}

// ─── Staged update across restarts (Dafin) ───────────────────────────────────────────────────
//
// The root cause of "closing and reopening never installs it": the downloaded installer, "install
// when I close" and the install attempt itself lived only in memory. If the first close did not
// get the update in (UAC prompt declined or left behind other windows, Dafin reopened while the
// installer waited), every later close did nothing, and each start verified the cached file again
// and showed it as downloaded. Now all three are in the settings and the helper writes how it
// went, so a start after an attempt either clears everything (the version changed) or says why
// not and offers Retry, and an install scheduled for close stays scheduled until it happens.

void UpdateChecker::restoreStaged()
{
    QSettings settings;
    const QString attempt = settings.value(settingsKey("attemptVersion")).toString();
    // An install helper still at work (this start came while it waits): judge it next time.
    const bool helperBusy = helperRunning();
    // Dafin: installers already installed or overtaken do not stay on disk.
    if (!helperBusy)
        drift::retention::removeOldInstallers(updatesDir(), kCurrentVersion);
    if (!attempt.isEmpty() && !helperBusy) {
        QString result;
        QFile resultFile(installResultPath());
        if (resultFile.open(QIODevice::ReadOnly))
            result = QString::fromUtf8(resultFile.readAll()).trimmed();
        resultFile.close();
        QFile::remove(installResultPath());
        settings.remove(settingsKey("attemptVersion"));
        if (drift::compareVersions(kCurrentVersion, attempt) < 0) {
            // Still the old version. Kept downloaded, not scheduled again on its own: the user
            // retries with "Restart and update now" (or picks "install when I close" again).
            settings.remove(settingsKey("installOnQuit"));
            QString message = drift::installResultMessage(result);
            if (message.isEmpty())
                message = tr("The update to Dafin %1 didn’t take effect.").arg(attempt);
            m_installError = message;
            m_pendingAttemptFailure = message;
        }
    }

    const QString stagedVersion = settings.value(settingsKey("stagedVersion")).toString();
    const QString stagedPath = settings.value(settingsKey("stagedPath")).toString();
    if (stagedVersion.isEmpty() || stagedPath.isEmpty()) {
        if (!m_installError.isEmpty() && updateAvailable())
            m_downloadOutcome = QStringLiteral("failed");
        else {
            m_installError.clear();
            m_pendingAttemptFailure.clear();
        }
        return;
    }
    const bool current = drift::compareVersions(kCurrentVersion, stagedVersion) >= 0;
    if (current || stagedVersion != m_latestVersion || !QFileInfo::exists(stagedPath)) {
        // Installed (or superseded, or the file is gone): the "downloaded" state ends here.
        m_stagedPath = stagedPath;
        discardStaged(!helperBusy);
        if (current) {
            m_installError.clear();
            m_pendingAttemptFailure.clear();
        } else if (!m_installError.isEmpty()) {
            // The attempt failed and its installer is gone: Retry downloads it again.
            m_downloadOutcome = QStringLiteral("failed");
        }
        return;
    }
    m_packagePath = stagedPath;
    m_stagedPath = stagedPath;
    m_readyToInstall = true;
    m_progress = 1;
    m_installOnQuit = settings.value(settingsKey("installOnQuit"), false).toBool();
    m_status = m_installOnQuit ? tr("Dafin %1 will install when you close Dafin.").arg(m_latestVersion)
                               : tr("Dafin %1 is ready to install.").arg(m_latestVersion);
}

void UpdateChecker::storeStaged()
{
    QSettings settings;
    settings.setValue(settingsKey("stagedVersion"), m_latestVersion);
    settings.setValue(settingsKey("stagedPath"), m_stagedPath);
    if (m_installOnQuit)
        settings.setValue(settingsKey("installOnQuit"), true);
    else
        settings.remove(settingsKey("installOnQuit"));
}

void UpdateChecker::discardStaged(bool deleteFile)
{
    QSettings settings;
    settings.remove(settingsKey("stagedVersion"));
    settings.remove(settingsKey("stagedPath"));
    settings.remove(settingsKey("installOnQuit"));
    if (deleteFile && !m_stagedPath.isEmpty()) {
        QFile::remove(m_stagedPath);
        QFile::remove(m_stagedPath + QStringLiteral(".part"));
    }
    m_stagedPath.clear();
    m_installOnQuit = false;
    if (m_readyToInstall) {
        m_readyToInstall = false;
        emit activityChanged();
    }
}

void UpdateChecker::setInstallError(const QString &message)
{
    if (m_installError == message)
        return;
    m_installError = message;
    emit statusChanged();
}

QString UpdateChecker::helperRunningPath()
{
    return updatesDir() + QStringLiteral("/install-running");
}

QString UpdateChecker::relaunchRequestPath()
{
    return updatesDir() + QStringLiteral("/relaunch-after-install");
}

QString UpdateChecker::installWindowPath()
{
    // Written while the progress window is up, by the Windows helper (drift::windowsInstallScript)
    // or the Linux window (InstallWindow_linux.cpp).
    return updatesDir() + QStringLiteral("/install-window");
}

QString UpdateChecker::installResultPath()
{
    return updatesDir() + QStringLiteral("/install-result");
}

bool UpdateChecker::helperRunning()
{
    const QFileInfo info(helperRunningPath());
    if (!info.exists())
        return false;
    if (info.lastModified().secsTo(QDateTime::currentDateTime()) > kHelperMarkerMaxAgeSeconds) {
        QFile::remove(info.absoluteFilePath());
        return false;
    }
    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return false;
    bool ok = false;
    const qint64 pid = QString::fromUtf8(file.readAll()).trimmed().toLongLong(&ok);
    if (!ok || pid <= 0 || pid == QCoreApplication::applicationPid())
        return false;
    return drift::instances::processAlive(pid);
}

bool UpdateChecker::continueWhileInstalling()
{
    if (kFeedUrl.isEmpty() || !helperRunning())
        return true;
#if defined(Q_OS_WIN) || (defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID))
    // Dafin: the helper shows its progress window (it writes its pid to install-window once the
    // window is up). No question then: this start asks the helper to bring the window forward,
    // lets it take the foreground, and closes. Open Dafin in that window opens the new version.
    {
        const auto readPid = [](const QString &path) {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly))
                return qint64(0);
            return QString::fromUtf8(file.readAll()).trimmed().toLongLong();
        };
#if defined(Q_OS_WIN)
        const qint64 helperPid = readPid(helperRunningPath());
        const bool windowUp = helperPid > 0 && readPid(installWindowPath()) == helperPid;
#else
        // On Linux the window and the script it runs are two processes.
        const qint64 windowPid = readPid(installWindowPath());
        const bool windowUp = windowPid > 0 && drift::instances::processAlive(windowPid);
#endif
        if (windowUp) {
            QFile request(relaunchRequestPath());
            if (request.open(QIODevice::WriteOnly | QIODevice::Truncate))
                request.write("1");
#if defined(Q_OS_WIN)
            AllowSetForegroundWindow(DWORD(helperPid));
#endif
            return false;
        }
    }
#endif
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_WASM)
    QMessageBox box;
    box.setIcon(QMessageBox::Information);
    box.setWindowTitle(QStringLiteral("Dafin"));
    box.setText(tr("Dafin is installing an update."));
#if defined(Q_OS_WIN)
    box.setInformativeText(tr("If Windows is asking for permission, approve it (look for a flashing "
                              "shield in the taskbar). Dafin opens by itself when the update is done."));
#else
    box.setInformativeText(tr("Dafin opens by itself when the update is done."));
#endif
    QPushButton *wait = box.addButton(tr("Wait for the update"), QMessageBox::AcceptRole);
    box.addButton(tr("Open Dafin now"), QMessageBox::RejectRole);
    box.setDefaultButton(wait);
    box.exec();
    if (box.clickedButton() != wait)
        return true;
    QFile request(relaunchRequestPath());
    if (request.open(QIODevice::WriteOnly | QIODevice::Truncate))
        request.write("1");
    return false;
#else
    return true;
#endif
}

void UpdateChecker::announceIfNeeded()
{
    // Dafin: a portable copy is told as well; its dialog opens the release page.
    if (!(installSupported() || (portable() && canCheck())) || !updateAvailable())
        return;
    if (m_latestVersion == m_announcedVersion)
        return;
    emit updateReady();
}

QString UpdateChecker::updatesDir()
{
    QString base = drift::cacheRoot();
    if (base.isEmpty())
        base = QDir::tempPath();
    const QString dir = base + QStringLiteral("/updates");
    QDir().mkpath(dir);
    return dir;
}

QString UpdateChecker::startedMarkerPath() const
{
    return updatesDir() + QStringLiteral("/started-ok");
}

QString UpdateChecker::appImagePath() const
{
    // Set by the AppImage runtime to the file that was launched.
    const QString path = qEnvironmentVariable("APPIMAGE");
    return path.isEmpty() ? QString() : QFileInfo(path).canonicalFilePath();
}

QString UpdateChecker::macBundleName() const
{
    if (kCurrentVersion.contains(QLatin1String("-nightly.")))
        return QStringLiteral("Drift Nightly");
    return QStringLiteral("Drift");
}

void UpdateChecker::pauseDownload()
{
    if (!m_downloading || (!m_reply && !(m_retryTimer && m_retryTimer->isActive())))
        return;
    m_pauseRequested = true;
    cancelDownload();
}

void UpdateChecker::resumeDownload()
{
    if (!m_downloadPaused)
        return;
    m_downloadPaused = false;
    retryDownload();
    emit downloadJobChanged();
}

void UpdateChecker::cancelDownload()
{
    if (m_downloadPaused) {
        m_downloadPaused = false;
        QFile::remove(m_partialPath);
        QFile::remove(m_partialPath + QStringLiteral(".for"));
        abandonInstall();
        m_downloadOutcome = QStringLiteral("cancelled");
        emit downloadJobChanged();
        return;
    }
    m_downloadCancelled = true;
    if (m_reply) {
        m_reply->abort();
        m_reply = nullptr;
        return;
    }
    // Waiting to reconnect: there is no request to abort, so end it here.
    if (m_retryTimer && m_retryTimer->isActive()) {
        m_retryTimer->stop();
        endDownloadFailed(QString(), true);
    }
}

void UpdateChecker::setReconnecting(bool reconnecting)
{
    if (m_reconnecting == reconnecting)
        return;
    m_reconnecting = reconnecting;
    emit activityChanged();
}

void UpdateChecker::beginDownload()
{
    setError(QString());
    setInstallError(QString());
    setReadyToInstall(false);
    m_downloadOutcome.clear();
    m_pauseRequested = false;
    m_downloadPaused = false;
    m_stagedPath.clear();
    m_packagePath = updatesDir() + QLatin1Char('/') + m_assetName;

    // A previous attempt that finished is reused once its hash checks out.
    QFile previous(m_packagePath);
    if (previous.open(QIODevice::ReadOnly)) {
        QCryptographicHash hash(QCryptographicHash::Sha256);
        hash.addData(&previous);
        previous.close();
        if (QString::fromLatin1(hash.result().toHex()) == m_assetSha256) {
            stagePackage();
            return;
        }
    }
    QFile::remove(m_packagePath);

    // Dafin: a partial file of this same release (closed mid-download, or a connection that gave
    // out) is continued instead of thrown away. Its bytes go through the hash first, so the
    // finished file is still checked end to end. `.for` names the release it belongs to.
    m_partialPath = m_packagePath + QStringLiteral(".part");
    const QString partialOwner = m_partialPath + QStringLiteral(".for");
    delete m_hasher;
    m_hasher = new QCryptographicHash(QCryptographicHash::Sha256);
    m_downloadWritten = 0;
    {
        QFile owner(partialOwner);
        const bool sameRelease = owner.open(QIODevice::ReadOnly)
                && QString::fromLatin1(owner.readAll()).trimmed() == m_assetSha256;
        QFile partial(m_partialPath);
        if (sameRelease && m_assetSize > 0 && partial.size() > 0 && partial.size() < m_assetSize
            && partial.open(QIODevice::ReadOnly) && m_hasher->addData(&partial)) {
            m_downloadWritten = partial.size();
        } else {
            m_hasher->reset();
            QFile::remove(m_partialPath);
        }
    }
    {
        QFile owner(partialOwner);
        if (owner.open(QIODevice::WriteOnly | QIODevice::Truncate))
            owner.write(m_assetSha256.toLatin1());
    }

    m_downloadFile = new QFile(m_partialPath, this);
    const QIODevice::OpenMode mode = m_downloadWritten > 0 ? QIODevice::Append
                                                           : (QIODevice::WriteOnly | QIODevice::Truncate);
    if (!m_downloadFile->open(mode)) {
        delete m_downloadFile;
        m_downloadFile = nullptr;
        delete m_hasher;
        m_hasher = nullptr;
        m_downloadOutcome = QStringLiteral("failed");
        setError(tr("Couldn’t download the update: the cache isn’t writable."));
        return;
    }

    m_downloadCancelled = false;
    m_downloadWriteFailed = false;
    m_retryCount = 0;
    m_bytesReceived = m_downloadWritten;
    m_downloadResumedFrom = m_downloadWritten;
    m_bytesTotal = m_assetSize;
    m_downloadClock.start();
    setProgress(m_assetSize > 0 ? qMin(1.0, double(m_downloadWritten) / double(m_assetSize)) : 0.0);
    setReconnecting(false);
    setDownloading(true);
    emit downloadStarted();
    startTransfer();
}

void UpdateChecker::startTransfer()
{
    QNetworkRequest request{QUrl(m_assetUrl)};
    request.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    // Not a limit on the whole download: it only ends a request that receives nothing for this
    // long. A slow connection that keeps moving is never cut, and a stalled one is picked up
    // again by finishDownload() from the byte it stopped at.
    request.setTransferTimeout(kDownloadIdleTimeoutMs);
    if (m_downloadWritten > 0)
        request.setRawHeader("Range", "bytes=" + QByteArray::number(m_downloadWritten) + '-');

    m_replyChecked = false;
    m_reply = m_network->get(request);
    connect(m_reply, &QNetworkReply::readyRead, this, [this] {
        if (!m_reply || !m_downloadFile)
            return;
        const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray chunk = m_reply->readAll();
        if (status != 0 && (status < 200 || status >= 300))
            return;
        if (!m_replyChecked) {
            m_replyChecked = true;
            // 206 must continue exactly where the file stops. Anything else (a server or proxy
            // that ignored the Range header and sends the whole file) starts the file over.
            const QByteArray range = m_reply->rawHeader("Content-Range");
            const QByteArray expected = "bytes " + QByteArray::number(m_downloadWritten) + '-';
            const bool continues = status == 206 && range.startsWith(expected);
            if (!continues && m_downloadWritten > 0) {
                if (status == 206) {
                    // Some other slice of the file: useless. Ask again for the whole file.
                    m_downloadWritten = -1;
                    m_reply->abort();
                    return;
                }
                m_downloadFile->resize(0);
                m_downloadFile->seek(0);
                if (m_hasher)
                    m_hasher->reset();
                m_downloadWritten = 0;
                m_downloadResumedFrom = 0;
            }
        }
        if (m_downloadFile->write(chunk) != chunk.size()) {
            m_downloadWriteFailed = true;
            m_reply->abort();
            return;
        }
        if (m_hasher)
            m_hasher->addData(chunk);
        m_downloadWritten += chunk.size();
        if (m_retryCount > 0 || m_reconnecting) {
            // Bytes are moving again.
            m_retryCount = 0;
            setReconnecting(false);
        }
        m_bytesReceived = m_downloadWritten;
        m_bytesTotal = m_assetSize;
        if (m_assetSize > 0)
            setProgress(qMin(1.0, double(m_downloadWritten) / double(m_assetSize)));
    });
    connect(m_reply, &QNetworkReply::finished, this, [this] { finishDownload(); });
}

void UpdateChecker::endDownloadFailed(const QString &message, bool cancelled)
{
    if (m_retryTimer)
        m_retryTimer->stop();
    if (m_downloadFile) {
        m_downloadFile->close();
        m_downloadFile->deleteLater();
        m_downloadFile = nullptr;
    }
    delete m_hasher;
    m_hasher = nullptr;
    m_downloadWritten = 0;
    if (cancelled && m_pauseRequested) {
        m_pauseRequested = false;
        m_downloadPaused = true;
        setReconnecting(false);
        setDownloading(false);
        emit downloadJobChanged();
        return;
    }
    m_pauseRequested = false;
    QFile::remove(m_partialPath);
    QFile::remove(m_partialPath + QStringLiteral(".for"));
    setReconnecting(false);
    setDownloading(false);
    abandonInstall();
    m_downloadOutcome = cancelled ? QStringLiteral("cancelled") : QStringLiteral("failed");
    emit downloadJobChanged();
    if (!cancelled && !message.isEmpty())
        setError(message);
}

void UpdateChecker::finishDownload()
{
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    if (reply)
        reply->deleteLater();

    if (m_downloadCancelled || !reply) {
        endDownloadFailed(QString(), true);
        return;
    }
    if (m_downloadWriteFailed) {
        endDownloadFailed(tr("Couldn’t download the update: the cache isn’t writable."), false);
        return;
    }

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool httpOk = status == 0 || (status >= 200 && status < 300);
    if (httpOk && reply->error() == QNetworkReply::NoError && m_downloadFile && m_downloadWritten >= 0) {
        const QByteArray tail = reply->readAll();
        if (!tail.isEmpty()) {
            if (m_downloadFile->write(tail) != tail.size()) {
                endDownloadFailed(tr("Couldn’t download the update: the cache isn’t writable."), false);
                return;
            }
            if (m_hasher)
                m_hasher->addData(tail);
            m_downloadWritten += tail.size();
        }
    }
    if (m_downloadFile)
        m_downloadFile->flush();

    // Dafin: a slow or dropped connection never ends the download. Whatever stopped it (a stall,
    // a reset, Wi-Fi gone, a busy server, or a reply that closed early), it waits a little and
    // asks for the rest of the file, for as long as it takes, until it is complete or Cancel is
    // pressed. Only answers that will not change by asking again end it: the file is gone (404
    // and the like) or the bytes do not match the release.
    const QNetworkReply::NetworkError error = reply->error();
    const bool serverBusy = status == 408 || status == 429 || status >= 500;
    const bool rangeRefused = status == 416 || m_downloadWritten < 0;
    const bool incomplete = httpOk && error == QNetworkReply::NoError && m_assetSize > 0
            && m_downloadWritten < m_assetSize;
    const bool permanent = !serverBusy && !rangeRefused
            && ((status >= 400 && status < 500) || error == QNetworkReply::ContentNotFoundError
                || error == QNetworkReply::ContentAccessDenied || error == QNetworkReply::ContentGoneError
                || error == QNetworkReply::AuthenticationRequiredError
                || error == QNetworkReply::ProtocolUnknownError
                || error == QNetworkReply::ProtocolInvalidOperationError);
    if (permanent) {
        endDownloadFailed(tr("Couldn’t download the update: %1").arg(reply->errorString()), false);
        return;
    }
    if (rangeRefused || error != QNetworkReply::NoError || !httpOk || incomplete) {
        if (rangeRefused) {
            // The server will not continue this file: start it over from the first byte.
            if (m_downloadFile) {
                m_downloadFile->resize(0);
                m_downloadFile->seek(0);
            }
            if (m_hasher)
                m_hasher->reset();
            m_downloadWritten = 0;
            m_downloadResumedFrom = 0;
        }
        ++m_retryCount;
        setReconnecting(true);
        // 2 s, 4 s, 8 s… then every 30 s.
        const int delayMs = qMin(30000, 1000 << qMin(m_retryCount, 5));
        if (!m_retryTimer) {
            m_retryTimer = new QTimer(this);
            m_retryTimer->setSingleShot(true);
            connect(m_retryTimer, &QTimer::timeout, this, [this] {
                if (!m_downloadCancelled && m_downloadFile)
                    startTransfer();
            });
        }
        m_retryTimer->start(delayMs);
        return;
    }

    const QByteArray digest = m_hasher ? m_hasher->result().toHex() : QByteArray();
    if (m_downloadFile) {
        m_downloadFile->close();
        m_downloadFile->deleteLater();
        m_downloadFile = nullptr;
    }
    delete m_hasher;
    m_hasher = nullptr;
    setReconnecting(false);

    if (QString::fromLatin1(digest) != m_assetSha256) {
        endDownloadFailed(tr("Couldn’t download the update: the file didn’t match the release."), false);
        return;
    }

    QFile::remove(m_packagePath);
    if (!QFile::rename(m_partialPath, m_packagePath)) {
        endDownloadFailed(tr("Couldn’t download the update: the cache isn’t writable."), false);
        return;
    }
    QFile::remove(m_partialPath + QStringLiteral(".for"));
    setDownloading(false);

    setProgress(1);
    stagePackage();
}

void UpdateChecker::stagePackage()
{
#if defined(Q_OS_MACOS)
    stageMacApp();
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    stageAppImage();
#else
    m_stagedPath = m_packagePath;
    finishStage();
#endif
}

void UpdateChecker::stageAppImage()
{
    QFile file(m_packagePath);
    if (!file.setPermissions(file.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeGroup
                             | QFileDevice::ExeOther)) {
        failPrepare(tr("Couldn’t prepare the update."));
        return;
    }
    m_stagedPath = m_packagePath;
    finishStage();
}

#if !defined(Q_OS_WASM)
void UpdateChecker::runStageStep(const QString &program, const QStringList &arguments,
                                 const std::function<void(int, const QString &)> &done)
{
    auto *process = new QProcess(this);
    auto state = std::make_shared<bool>(false);
    std::function<void(int)> finish = [process, done, state](int code) {
        if (*state)
            return;
        *state = true;
        const QString detail = QString::fromLocal8Bit(process->readAllStandardError());
        process->deleteLater();
        done(code, detail);
    };
    connect(process, &QProcess::finished, this,
            [finish](int code, QProcess::ExitStatus status) {
                finish(status == QProcess::NormalExit ? code : -1);
            });
    connect(process, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(-1);
    });
    process->start(program, arguments);
}

void UpdateChecker::stageMacApp()
{
    setPreparing(true);
    m_mountPoint = updatesDir() + QStringLiteral("/mount");
    QDir(m_mountPoint).removeRecursively();

    runStageStep(QStringLiteral("hdiutil"),
                 {QStringLiteral("attach"), QStringLiteral("-nobrowse"), QStringLiteral("-readonly"),
                  QStringLiteral("-mountpoint"), m_mountPoint, m_packagePath},
                 [this](int code, const QString &) {
                     if (code != 0) {
                         m_mountPoint.clear();
                         failPrepare(tr("Couldn’t prepare the update."));
                         return;
                     }
                     copyMacApp();
                 });
}

void UpdateChecker::copyMacApp()
{
    const QString bundle = macBundleName() + QStringLiteral(".app");
    QString source = m_mountPoint + QLatin1Char('/') + bundle;
    if (!QFileInfo::exists(source)) {
        const QStringList apps = QDir(m_mountPoint).entryList({QStringLiteral("*.app")}, QDir::Dirs);
        if (apps.size() == 1)
            source = m_mountPoint + QLatin1Char('/') + apps.first();
    }
    if (!QFileInfo::exists(source)) {
        detachMacImage(false);
        return;
    }

    const QString stagedDir = updatesDir() + QStringLiteral("/staged");
    QDir().mkpath(stagedDir);
    const QString dest = stagedDir + QLatin1Char('/') + QFileInfo(source).fileName();
    QDir(dest).removeRecursively();

    runStageStep(QStringLiteral("ditto"), {source, dest}, [this, dest](int code, const QString &) {
        if (code != 0) {
            detachMacImage(false);
            return;
        }
        m_stagedPath = dest;
        detachMacImage(true);
    });
}

void UpdateChecker::detachMacImage(bool thenInstall)
{
    const QString mount = m_mountPoint;
    m_mountPoint.clear();
    if (mount.isEmpty()) {
        if (thenInstall)
            finishStage();
        else
            failPrepare(tr("Couldn’t prepare the update."));
        return;
    }

    runStageStep(QStringLiteral("hdiutil"), {QStringLiteral("detach"), mount},
                 [this, thenInstall](int, const QString &) {
                     if (thenInstall)
                         finishStage();
                     else
                         failPrepare(tr("Couldn’t prepare the update."));
                 });
}

#endif

void UpdateChecker::abandonInstall()
{
    // A download or prepare step that failed leaves the running version exactly as it was: no
    // install waits for the next close, no restart waits for an export, nothing pops up. The
    // failure is only recorded where the user already looks (Settings > Updates, the downloads
    // list), and Retry starts over.
    m_installOnQuit = false;
    m_relaunch = false;
    m_restartWhenIdle = false;
    QSettings().remove(settingsKey("installOnQuit"));
    emit activityChanged();
}

void UpdateChecker::failPrepare(const QString &message)
{
    setPreparing(false);
    setDownloading(false);
    m_stagedPath.clear();
    abandonInstall();
    m_downloadOutcome = QStringLiteral("failed");
    setError(message);
}

void UpdateChecker::finishStage()
{
    setDownloading(false);
    setPreparing(false);
    setReadyToInstall(true);
    setProgress(1);
    storeStaged();
    if (m_installOnQuit) {
        setStatus(tr("Dafin %1 will install when you close Dafin.").arg(m_latestVersion));
    } else {
        setStatus(tr("Dafin %1 is ready to install.").arg(m_latestVersion));
        emit installReady();
    }
}

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
// Writes what the progress window needs (its job, the script it runs, the launcher) and returns
// the launcher's path, or an empty string when a file could not be written.
QString UpdateChecker::prepareLinuxInstallWindow(const QString &dir, const QString &target,
                                                 const QString &plainScript,
                                                 drift::InstallScriptArgs args) const
{
    const auto write = [](const QString &path, const QByteArray &data) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
    };
    const QString scriptPath = dir + QStringLiteral("/install-update-window.sh");
    const QString jobPath = dir + QStringLiteral("/install-window.json");
    const QString launcherPath = dir + QStringLiteral("/install-launcher.sh");
    const QString startedPath = dir + QStringLiteral("/install-window-started");
    const QString stepPath = dir + QStringLiteral("/install-step");
    QFile::remove(stepPath);
    QFile::remove(installWindowPath());

    args.window = true;
    args.step = shellSingleQuote(stepPath);
    QJsonObject texts;
    for (const auto &[key, value] : drift::installWindowTexts(m_latestVersion))
        texts.insert(key, value);
    texts.insert(QStringLiteral("FailedCopy"), drift::installResultMessage(QStringLiteral("failed:copy")));
    const QJsonObject job{{QStringLiteral("script"), scriptPath},
                          {QStringLiteral("step"), stepPath},
                          {QStringLiteral("started"), startedPath},
                          {QStringLiteral("window"), installWindowPath()},
                          {QStringLiteral("marker"), startedMarkerPath()},
                          {QStringLiteral("relaunchRequest"), relaunchRequestPath()},
                          {QStringLiteral("target"), target},
                          {QStringLiteral("staged"), m_stagedPath},
                          {QStringLiteral("previous"), target + QStringLiteral(".previous")},
                          {QStringLiteral("temp"), target + QStringLiteral(".drift-update")},
                          {QStringLiteral("texts"), texts}};
    const QString launcher = drift::linuxInstallLauncher(shellSingleQuote(target), shellSingleQuote(jobPath),
                                                         shellSingleQuote(startedPath), args.running,
                                                         shellSingleQuote(plainScript));
    if (!write(scriptPath, drift::linuxInstallScript(args).toUtf8())
        || !write(jobPath, QJsonDocument(job).toJson()) || !write(launcherPath, launcher.toUtf8()))
        return {};
    return launcherPath;
}
#endif

void UpdateChecker::launchStagedInstall()
{
    if (!m_installOnQuit || m_stagedPath.isEmpty() || !QFileInfo::exists(m_stagedPath))
        return;
    // Closing in the middle of an export: leave the verified installer in the cache for a later
    // start instead of running it.
    if (!drift::installAllowed(m_exportRunning))
        return;
    m_installOnQuit = false;

#if !defined(Q_OS_MACOS)
    // The installer sat in the cache between its download and now; run it only if it is still
    // the file whose hash was checked. A changed one is deleted and nothing is installed.
    if (!drift::fileMatchesSha256(m_stagedPath, m_assetSha256)) {
        discardStaged(true);
        return;
    }
#endif

    const QString dir = updatesDir();
    const qint64 pid = QCoreApplication::applicationPid();
    // Dafin: remembered so the next start can tell whether the version actually changed, and
    // say why not (the helper's result file) instead of showing "downloaded" again.
    {
        QSettings settings;
        settings.setValue(settingsKey("attemptVersion"), m_latestVersion);
        settings.remove(settingsKey("installOnQuit"));
        settings.sync();
    }
    QFile::remove(installResultPath());
    QFile::remove(relaunchRequestPath());

#if defined(Q_OS_WIN)
    const QString scriptPath = dir + QStringLiteral("/install-update.ps1");
    QFile script(scriptPath);
    if (!script.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    // The helper waits out this process, keeps the install folder as `previous`, then runs the
    // Inno installer (UAC prompt). See drift::windowsInstallScript for the rollback.
    drift::InstallScriptArgs args;
    args.pid = QString::number(pid);
    args.staged = powerShellQuote(QDir::toNativeSeparators(m_stagedPath));
    args.installDir = powerShellQuote(QDir::toNativeSeparators(QCoreApplication::applicationDirPath()));
    args.exe = powerShellQuote(QDir::toNativeSeparators(QCoreApplication::applicationFilePath()));
    args.previous = powerShellQuote(QDir::toNativeSeparators(dir + QStringLiteral("/previous")));
    args.marker = powerShellQuote(QDir::toNativeSeparators(startedMarkerPath()));
    args.result = powerShellQuote(QDir::toNativeSeparators(installResultPath()));
    args.running = powerShellQuote(QDir::toNativeSeparators(helperRunningPath()));
    args.relaunchRequest = powerShellQuote(QDir::toNativeSeparators(relaunchRequestPath()));
    args.version = m_latestVersion;
    args.relaunch = m_relaunch;
    // Dafin: the helper's progress window shows Dafin's own icon, sharper than the one it could
    // pull out of the exe.
    const QIcon appIcon = QGuiApplication::windowIcon();
    if (!appIcon.isNull())
        appIcon.pixmap(QSize(128, 128)).save(dir + QStringLiteral("/install-logo.png"), "PNG");
    else
        QFile::remove(dir + QStringLiteral("/install-logo.png"));
    // Windows PowerShell 5.1 reads a script without a byte-order mark in the ANSI code page, which
    // garbles any non-ASCII letter in a path (a user folder like C:\Users\Ștefan): the installer is
    // then "not found" and nothing installs. The BOM makes it read the file as UTF-8.
    script.write("\xEF\xBB\xBF");
    script.write(drift::windowsInstallScript(args).toUtf8());
    script.close();

    // Dafin is in front right now; this lets the helper's window come to the front in its place
    // instead of opening behind other windows.
    AllowSetForegroundWindow(ASFW_ANY);
    // -Sta: the progress window is WPF, which needs a single-threaded apartment.
    QProcess helper;
    helper.setProgram(QStringLiteral("powershell.exe"));
    helper.setArguments({QStringLiteral("-NoProfile"), QStringLiteral("-Sta"),
                         QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                         QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"),
                         QStringLiteral("-File"), scriptPath});
    helper.startDetached();
#elif defined(Q_OS_MACOS)
    const QString dest = QStringLiteral("/Applications/") + macBundleName() + QStringLiteral(".app");
    const QString copyPath = dir + QStringLiteral("/install-copy.sh");
    const QString waitPath = dir + QStringLiteral("/install-update.sh");

    QFile copyScript(copyPath);
    if (!copyScript.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    const QString copyBody = QStringLiteral(
            "#!/bin/bash\n"
            "set -euo pipefail\n"
            "rm -rf %1\n"
            "ditto %2 %1\n"
            "xattr -dr com.apple.quarantine %1 2>/dev/null || true\n")
                                     .arg(shellSingleQuote(dest), shellSingleQuote(m_stagedPath));
    copyScript.write(copyBody.toUtf8());
    copyScript.close();
    copyScript.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    QFile waitScript(waitPath);
    if (!waitScript.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    // Copying into /Applications fails when that app is owned by root (the usual case after an
    // admin install). The password dialog is the fallback, and it has to happen after we have
    // exited or ditto is replacing a bundle that is still running.
    const QString waitBody = QStringLiteral(
            "#!/bin/bash\n"
            "set -u\n"
            "while kill -0 %1 2>/dev/null; do\n"
            "  sleep 0.4\n"
            "done\n"
            "if ! /bin/bash %2; then\n"
            "  /usr/bin/osascript -e \"do shell script \\\"/bin/bash %3\\\" with administrator privileges\"\n"
            "fi\n"
            "%4\n")
                                     .arg(QString::number(pid), shellSingleQuote(copyPath),
                                          shellSingleQuote(copyPath),
                                          m_relaunch ? QStringLiteral("open ") + shellSingleQuote(dest)
                                                     : QString());
    waitScript.write(waitBody.toUtf8());
    waitScript.close();
    waitScript.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    QProcess::startDetached(QStringLiteral("/bin/bash"), {waitPath});
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    const QString target = appImagePath();
    if (target.isEmpty())
        return;
    const QString scriptPath = dir + QStringLiteral("/install-update.sh");
    QFile script(scriptPath);
    if (!script.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    // Copied next to the target first so the final mv is a rename on one filesystem. The old
    // AppImage stays beside it as `<name>.previous`; see drift::linuxInstallScript.
    drift::InstallScriptArgs args;
    args.pid = QString::number(pid);
    args.staged = shellSingleQuote(m_stagedPath);
    args.target = shellSingleQuote(target);
    args.temp = shellSingleQuote(target + QStringLiteral(".drift-update"));
    args.previous = shellSingleQuote(target + QStringLiteral(".previous"));
    args.marker = shellSingleQuote(startedMarkerPath());
    args.result = shellSingleQuote(installResultPath());
    args.running = shellSingleQuote(helperRunningPath());
    args.relaunchRequest = shellSingleQuote(relaunchRequestPath());
    args.relaunch = m_relaunch;
    script.write(drift::linuxInstallScript(args).toUtf8());
    script.close();
    // Dafin: the progress window, as on Windows. The script above stays as the way out when the
    // window cannot open.
    const QString launcherPath = prepareLinuxInstallWindow(dir, target, scriptPath, args);

    // The AppImage runtime and AppRun point these at this copy's mount, which is gone once we
    // exit. The relaunched AppImage sets its own.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const QString &name : drift::appImageEnvironment())
        env.remove(name);

    QProcess helper;
    helper.setProgram(QStringLiteral("/bin/sh"));
    helper.setArguments({launcherPath.isEmpty() ? scriptPath : launcherPath});
    helper.setProcessEnvironment(env);
    helper.startDetached();
#else
    Q_UNUSED(dir);
    Q_UNUSED(pid);
#endif
}

#include "moc_UpdateChecker.cpp"
