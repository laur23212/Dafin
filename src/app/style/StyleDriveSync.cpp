#include "app/style/StyleDriveSync.h"

#include "app/online/library/SecretStore.h"
#include "app/style/StyleDriveClient.h"
#include "app/style/StyleStore.h"
#include "app/style/StyleSyncPlan.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QUrl>
#include <QUrlQuery>

#include <cstring>

// A Google client Dafin was built with. Empty in a normal build: the user then pastes their own
// Client ID and secret in Settings › Style. Google does not treat the secret of a desktop client as
// confidential, but it is still kept out of the source tree: pass both to CMake.
#ifndef DAFIN_GOOGLE_CLIENT_ID
#define DAFIN_GOOGLE_CLIENT_ID ""
#endif
#ifndef DAFIN_GOOGLE_CLIENT_SECRET
#define DAFIN_GOOGLE_CLIENT_SECRET ""
#endif

namespace dafin::style {
namespace {

const QString kAuthUrl = QStringLiteral("https://accounts.google.com/o/oauth2/v2/auth");
const QString kTokenUrl = QStringLiteral("https://oauth2.googleapis.com/token");
const QString kRevokeUrl = QStringLiteral("https://oauth2.googleapis.com/revoke");
const QString kAboutUrl = QStringLiteral("https://www.googleapis.com/drive/v3/about?fields=user(emailAddress,displayName)");
// Only the files and folders Dafin creates itself: not the rest of the user's Drive.
const QString kScope = QStringLiteral("https://www.googleapis.com/auth/drive.file");

const QString kRefreshKey = QStringLiteral("style-google-drive/refresh-token");
const QString kSecretKey = QStringLiteral("style-google-drive/client-secret");

constexpr int kConnectTimeoutMs = 5 * 60 * 1000;
constexpr int kDebounceMs = 5000;
constexpr int kStartupDelayMs = 10000;
constexpr int kPollMs = 10 * 60 * 1000;

QString settingsKey(const char *leaf)
{
    return QStringLiteral("style/drive/") + QLatin1String(leaf);
}

QString localizedNow()
{
    return QLocale().toString(QDateTime::currentDateTime(), QLocale::ShortFormat);
}

QByteArray htmlPage(const QString &message)
{
    const QByteArray body = "<!doctype html><meta charset=utf-8><title>Dafin</title>"
                            "<body style=\"font:16px system-ui,sans-serif;max-width:32em;margin:15vh auto;padding:0 1em\">"
                            "<h2>Dafin</h2><p>" + message.toHtmlEscaped().toUtf8() + "</p></body>";
    return "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: "
           + QByteArray::number(body.size()) + "\r\n\r\n" + body;
}

QByteArray plainReply(int code, const char *reason)
{
    return "HTTP/1.1 " + QByteArray::number(code) + " " + reason + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
}

} // namespace

StyleDriveSync::StyleDriveSync(QObject *parent)
    : QObject(parent)
{
    QSettings s;
    m_connected = s.value(settingsKey("connected"), false).toBool();
    m_account = s.value(settingsKey("account")).toString();
    m_autoSync = s.value(settingsKey("autoSync"), true).toBool();
    m_hasSecret = s.value(settingsKey("secretSaved"), false).toBool();
    const QDateTime last = QDateTime::fromString(s.value(settingsKey("lastSync")).toString(), Qt::ISODate);
    if (last.isValid())
        m_lastSync = QLocale().toString(last.toLocalTime(), QLocale::ShortFormat);

    m_debounce.setSingleShot(true);
    connect(&m_debounce, &QTimer::timeout, this, &StyleDriveSync::startSync);
    m_poll.setInterval(kPollMs);
    connect(&m_poll, &QTimer::timeout, this, [this] {
        if (m_connected && m_autoSync && !m_syncing)
            startSync();
    });
    m_connectTimeout.setSingleShot(true);
    m_connectTimeout.setInterval(kConnectTimeoutMs);
    connect(&m_connectTimeout, &QTimer::timeout, this, [this] {
        cancelConnect();
        setStatus(tr("Google did not answer in time, so Google Drive was not connected. Try again."));
    });

    if (QCoreApplication *core = QCoreApplication::instance())
        connect(core, &QCoreApplication::aboutToQuit, this, &StyleDriveSync::shutdown);

    if (m_connected && available()) {
        m_poll.start();
        if (m_autoSync)
            m_debounce.start(kStartupDelayMs); // after start-up has settled
    }
}

StyleDriveSync::~StyleDriveSync()
{
    shutdown();
}

void StyleDriveSync::shutdown()
{
    m_cancel = true;
    m_debounce.stop();
    m_poll.stop();
    if (m_thread) {
        // The run polls the flag about five times a second, so this is short.
        m_thread->wait(15000);
    }
}

bool StyleDriveSync::available()
{
#ifdef Q_OS_WASM
    return false; // a browser cannot listen on a local port for Google's answer
#else
    return true;
#endif
}

bool StyleDriveSync::builtInClient()
{
    return std::strlen(DAFIN_GOOGLE_CLIENT_ID) > 0 && std::strlen(DAFIN_GOOGLE_CLIENT_SECRET) > 0;
}

QString StyleDriveSync::clientId() const
{
    if (builtInClient())
        return QString::fromLatin1(DAFIN_GOOGLE_CLIENT_ID);
    return QSettings().value(settingsKey("clientId")).toString();
}

void StyleDriveSync::setClientId(const QString &id)
{
    if (builtInClient() || id.trimmed() == clientId())
        return;
    QSettings().setValue(settingsKey("clientId"), id.trimmed());
    emit clientChanged();
}

void StyleDriveSync::setClientSecret(const QString &secretIn)
{
    if (builtInClient())
        return;
    const QString secret = secretIn.trimmed();
    bool ok = true;
    if (secret.isEmpty())
        secrets()->remove(kSecretKey);
    else
        ok = secrets()->write(kSecretKey, secret.toUtf8());
    m_hasSecret = ok && !secret.isEmpty();
    QSettings().setValue(settingsKey("secretSaved"), m_hasSecret);
    emit clientChanged();
    if (!ok)
        setStatus(tr("Could not save the client secret in the credential store."));
}

QString StyleDriveSync::clientSecretValue()
{
    if (builtInClient())
        return QString::fromLatin1(DAFIN_GOOGLE_CLIENT_SECRET);
    return QString::fromUtf8(readSecret(kSecretKey).value_or(QByteArray()));
}

assets::SecretStore *StyleDriveSync::secrets()
{
    if (!m_secrets)
        m_secrets = assets::SecretStore::createBest(
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/credentials-style"));
    return m_secrets.get();
}

std::optional<QByteArray> StyleDriveSync::readSecret(const QString &key)
{
    return secrets()->read(key);
}

void StyleDriveSync::setAutoSync(bool on)
{
    if (on == m_autoSync)
        return;
    m_autoSync = on;
    QSettings().setValue(settingsKey("autoSync"), on);
    emit autoSyncChanged();
    if (on && m_connected)
        m_debounce.start(kDebounceMs);
}

void StyleDriveSync::setStatus(const QString &text)
{
    m_status = text;
    emit statusChanged();
}

void StyleDriveSync::setConnected(bool on, const QString &account)
{
    const bool changed = on != m_connected || account != m_account;
    m_connected = on;
    m_account = on ? account : QString();
    QSettings s;
    s.setValue(settingsKey("connected"), on);
    s.setValue(settingsKey("account"), m_account);
    if (on) {
        m_poll.start();
    } else {
        m_poll.stop();
        m_debounce.stop();
    }
    if (changed)
        emit connectedChanged();
}

// ---------------------------------------------------------------------------------------------
// Sign in

void StyleDriveSync::connectAccount()
{
    if (!available()) {
        setStatus(tr("Google Drive sync is not available in the browser version."));
        return;
    }
    if (m_waitingForBrowser || m_syncing)
        return;
    if (!credentialsReady()) {
        setStatus(tr("Enter the Client ID and Client secret of your Google Cloud app first (the steps are below)."));
        return;
    }

    m_server = new QTcpServer(this);
    // Google's own rule for desktop apps: a redirect to the loopback address, on any free port.
    if (!m_server->listen(QHostAddress::LocalHost, 0)) {
        setStatus(tr("Could not open a local port for Google's answer: %1").arg(m_server->errorString()));
        m_server->deleteLater();
        m_server = nullptr;
        return;
    }
    connect(m_server, &QTcpServer::newConnection, this, &StyleDriveSync::onNewConnection);

    m_verifier = sync::makeCodeVerifier();
    m_state = sync::makeState();
    m_redirectUri = QStringLiteral("http://127.0.0.1:%1").arg(m_server->serverPort());

    QUrlQuery q;
    q.addQueryItem(QStringLiteral("client_id"), clientId().trimmed());
    q.addQueryItem(QStringLiteral("redirect_uri"), m_redirectUri);
    q.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
    q.addQueryItem(QStringLiteral("scope"), kScope);
    q.addQueryItem(QStringLiteral("code_challenge"), sync::codeChallenge(m_verifier));
    q.addQueryItem(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
    q.addQueryItem(QStringLiteral("state"), m_state);
    q.addQueryItem(QStringLiteral("access_type"), QStringLiteral("offline")); // a refresh token
    q.addQueryItem(QStringLiteral("prompt"), QStringLiteral("consent"));      // even if allowed before
    QUrl url(kAuthUrl);
    url.setQuery(q);

    m_waitingForBrowser = true;
    emit busyChanged();
    m_connectTimeout.start();
    if (QDesktopServices::openUrl(url))
        setStatus(tr("Waiting for you to allow access in your browser…"));
    else
        setStatus(tr("Could not open your browser. Copy this address into it: %1").arg(url.toString()));
}

void StyleDriveSync::stopListening()
{
    m_connectTimeout.stop();
    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
    m_verifier.clear();
    m_state.clear();
    if (m_waitingForBrowser) {
        m_waitingForBrowser = false;
        emit busyChanged();
    }
}

void StyleDriveSync::cancelConnect()
{
    if (!m_waitingForBrowser)
        return;
    stopListening();
    setStatus(tr("Google Drive was not connected."));
}

void StyleDriveSync::onNewConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket *socket = m_server->nextPendingConnection();
        socket->setParent(this); // the answer page may still be flushing when the listener is closed
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { onCallbackData(socket); });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        // A probe that never sends anything must not hold the listener.
        QTimer::singleShot(15000, socket, [socket] {
            socket->abort();
            socket->deleteLater();
        });
    }
}

void StyleDriveSync::onCallbackData(QTcpSocket *socket)
{
    QByteArray buffer = socket->property("buffer").toByteArray() + socket->readAll();
    if (buffer.size() > 8192) {
        socket->write(plainReply(400, "Bad Request"));
        socket->disconnectFromHost();
        return;
    }
    socket->setProperty("buffer", buffer);
    const sync::Callback cb = sync::parseCallbackRequest(buffer);
    if (!cb.complete)
        return;
    if (cb.path != QLatin1String("/") || (cb.code.isEmpty() && cb.error.isEmpty())) {
        // A favicon request, or anything else that is not Google's answer: keep waiting.
        socket->write(plainReply(404, "Not Found"));
        socket->disconnectFromHost();
        return;
    }
    if (cb.state != m_state) {
        socket->write(plainReply(400, "Bad Request"));
        socket->disconnectFromHost();
        return;
    }
    if (!cb.error.isEmpty()) {
        socket->write(htmlPage(tr("Access was not granted. You can close this tab and go back to Dafin.")));
        socket->disconnectFromHost();
        stopListening();
        setStatus(tr("Google Drive was not connected (%1).").arg(cb.error));
        return;
    }
    socket->write(htmlPage(tr("Dafin can now use your Google Drive for your style. You can close this tab and go back to Dafin.")));
    socket->disconnectFromHost();
    finishConnect(cb.code);
}

void StyleDriveSync::finishConnect(const QString &code)
{
    const QString verifier = m_verifier;
    const QString redirect = m_redirectUri;
    stopListening();
    if (!m_nam)
        m_nam = new QNetworkAccessManager(this);
    m_syncing = true; // the buttons stay off until Google has answered
    emit busyChanged();
    setStatus(tr("Finishing the Google sign-in…"));

    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), clientId().trimmed());
    form.addQueryItem(QStringLiteral("client_secret"), clientSecretValue());
    form.addQueryItem(QStringLiteral("code"), code);
    form.addQueryItem(QStringLiteral("code_verifier"), verifier);
    form.addQueryItem(QStringLiteral("redirect_uri"), redirect);
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));
    QNetworkRequest req{QUrl(kTokenUrl)};
    req.setTransferTimeout(30000);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/x-www-form-urlencoded"));
    QNetworkReply *reply = m_nam->post(req, form.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_syncing = false;
        emit busyChanged();
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
        const QString refresh = o.value(QStringLiteral("refresh_token")).toString();
        const QString access = o.value(QStringLiteral("access_token")).toString();
        if (http != 200 || refresh.isEmpty()) {
            const QString why = o.value(QStringLiteral("error_description")).toString().isEmpty()
                                    ? reply->errorString()
                                    : o.value(QStringLiteral("error_description")).toString();
            setStatus(tr("Google Drive was not connected: %1").arg(why));
            return;
        }
        if (!secrets()->write(kRefreshKey, refresh.toUtf8())) {
            setStatus(tr("Google Drive was not connected: the sign-in could not be saved in the credential store."));
            return;
        }
        setConnected(true);
        setStatus(tr("Google Drive is connected."));
        fetchAccount(access);
        startSync();
    });
}

void StyleDriveSync::fetchAccount(const QString &accessToken)
{
    QNetworkRequest req{QUrl(kAboutUrl)};
    req.setTransferTimeout(30000);
    req.setRawHeader("Authorization", "Bearer " + accessToken.toUtf8());
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QJsonObject user = QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("user")).toObject();
        const QString who = user.value(QStringLiteral("emailAddress")).toString();
        if (m_connected && !who.isEmpty())
            setConnected(true, who);
    });
}

void StyleDriveSync::disconnectAccount()
{
    cancelConnect();
    m_cancel = true;
    m_debounce.stop();
    // Take the permission back at Google too, so it does not stay on the account page. Best effort.
    const std::optional<QByteArray> token = m_connected ? readSecret(kRefreshKey) : std::nullopt;
    if (token && !token->isEmpty()) {
        if (!m_nam)
            m_nam = new QNetworkAccessManager(this);
        QUrlQuery form;
        form.addQueryItem(QStringLiteral("token"), QString::fromUtf8(*token));
        QNetworkRequest req{QUrl(kRevokeUrl)};
        req.setTransferTimeout(15000);
        req.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/x-www-form-urlencoded"));
        QNetworkReply *reply = m_nam->post(req, form.toString(QUrl::FullyEncoded).toUtf8());
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    }
    secrets()->remove(kRefreshKey);
    setConnected(false);
    setStatus(tr("Signed out of Google Drive. Your files stay in Google Drive and in the style folder on this computer."));
}

// ---------------------------------------------------------------------------------------------
// Sync

void StyleDriveSync::requestSync()
{
    if (m_connected && m_autoSync && available())
        m_debounce.start(kDebounceMs);
}

void StyleDriveSync::syncNow()
{
    startSync();
}

void StyleDriveSync::startSync()
{
    if (!available() || !m_connected)
        return;
    if (m_syncing) {
        m_resync = true; // what changed after this run started goes in the next one
        return;
    }
    const QString id = clientId().trimmed();
    const QString secret = clientSecretValue();
    const std::optional<QByteArray> token = readSecret(kRefreshKey);
    if (!token || token->isEmpty() || id.isEmpty() || secret.isEmpty()) {
        setConnected(false);
        setStatus(tr("Google Drive is not signed in any more. Connect it again in Settings › Style."));
        return;
    }

    DriveSyncJob job;
    job.folder = StyleStore::configuredFolder();
    job.clientId = id;
    job.clientSecret = secret;
    job.refreshToken = QString::fromUtf8(*token);

    m_cancel = false;
    m_resync = false;
    m_syncing = true;
    emit busyChanged();
    setStatus(tr("Syncing with Google Drive…"));

    QThread *thread = QThread::create([this, job] {
        const DriveSyncResult result = runDriveSync(job, m_cancel);
        QMetaObject::invokeMethod(this, [this, result] { onSyncDone(result); }, Qt::QueuedConnection);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    m_thread = thread;
    thread->start();
}

void StyleDriveSync::onSyncDone(const DriveSyncResult &r)
{
    m_syncing = false;
    emit busyChanged();

    if (r.authLost) {
        secrets()->remove(kRefreshKey);
        setConnected(false);
        setStatus(r.error);
        return;
    }

    // What came from Drive is applied here, on the main thread, where the learner also writes, so
    // the two never write the profile at the same moment. If the style folder was changed while
    // the sync ran, what was fetched belongs to the old folder and is left for the next run.
    int added = 0;
    const bool sameFolder = r.folder == StyleStore::configuredFolder();
    if (sameFolder && !r.downloads.isEmpty()) {
        StyleStore store(r.folder);
        for (const DriveDownload &d : r.downloads) {
            const QJsonObject session = QJsonDocument::fromJson(d.bytes).object();
            if (session.isEmpty())
                continue; // not a session file
            bool isNew = false;
            if (store.addSyncedSession(d.category, d.name, session, &isNew) && isNew)
                ++added;
        }
    }
    if (added > 0)
        emit stylesChanged();

    if (!m_connected)
        return; // signed out while it ran: keep the sign-out message
    if (r.cancelled) {
        setStatus(tr("Google Drive sync stopped."));
        return;
    }
    if (!r.ok) {
        setStatus(tr("Could not sync with Google Drive: %1").arg(r.error));
    } else {
        QSettings().setValue(settingsKey("lastSync"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        m_lastSync = localizedNow();
        emit lastSyncChanged();
        if (r.uploaded == 0 && added == 0)
            setStatus(tr("Google Drive is up to date."));
        else
            setStatus(tr("Synced with Google Drive: sent %1, received %2.").arg(r.uploaded).arg(added));
    }
    if (m_resync || !sameFolder) {
        m_resync = false;
        m_debounce.start(kDebounceMs);
    }
}

} // namespace dafin::style
