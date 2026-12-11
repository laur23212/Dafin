#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QTimer>

#include <QPointer>

#include <atomic>
#include <memory>
#include <optional>

class QNetworkAccessManager;
class QTcpServer;
class QTcpSocket;
class QThread;

namespace dafin::assets {
class SecretStore;
}

namespace dafin::style {

struct DriveSyncResult; // defined in the .cpp

// Dafin: keeps the learned style the same on every computer through the user's own Google Drive
// (Settings › Style › Google Drive).
//
// The user signs in once in their browser. Dafin asks for the `drive.file` permission only, which
// lets it see the files and the folder it created itself and nothing else in the Drive. It creates
// a folder named Dafin_my_style and mirrors the style folder into it (see StyleSyncPlan.h):
// every session summary one computer learns is uploaded, every session another computer uploaded
// is downloaded and folded into this computer's profile. The style folder on disk stays the one
// place Dafin reads, so nothing changes for a user who never connects, and a computer that is
// offline simply catches up at the next sync.
//
// The sign-in token is kept in the credential store (the same kind of store as the asset-provider
// keys). The sync itself runs on its own thread; its results are applied on the main thread.
class StyleDriveSync : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool waitingForBrowser READ waitingForBrowser NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString account READ account NOTIFY connectedChanged)
    Q_PROPERTY(QString lastSync READ lastSync NOTIFY lastSyncChanged)
    Q_PROPERTY(bool autoSync READ autoSync WRITE setAutoSync NOTIFY autoSyncChanged)
    Q_PROPERTY(bool builtInClient READ builtInClient CONSTANT)
    Q_PROPERTY(QString clientId READ clientId WRITE setClientId NOTIFY clientChanged)
    Q_PROPERTY(bool hasClientSecret READ hasClientSecret NOTIFY clientChanged)
    Q_PROPERTY(bool credentialsReady READ credentialsReady NOTIFY clientChanged)

public:
    explicit StyleDriveSync(QObject *parent = nullptr);
    ~StyleDriveSync() override;

    // False where Dafin cannot open a local port (a browser build).
    static bool available();
    bool connected() const { return m_connected; }
    bool busy() const { return m_syncing || m_waitingForBrowser; }
    bool waitingForBrowser() const { return m_waitingForBrowser; }
    QString status() const { return m_status; }
    QString account() const { return m_account; }
    QString lastSync() const { return m_lastSync; }
    bool autoSync() const { return m_autoSync; }
    void setAutoSync(bool on);
    // Dafin can be built with a Google client of its own (cmake -DDAFIN_GOOGLE_CLIENT_ID=... and
    // -DDAFIN_GOOGLE_CLIENT_SECRET=...). Without one, the user pastes their own in Settings › Style.
    static bool builtInClient();
    QString clientId() const;
    void setClientId(const QString &id);
    bool hasClientSecret() const { return builtInClient() || m_hasSecret; }
    bool credentialsReady() const { return !clientId().trimmed().isEmpty() && hasClientSecret(); }

    // Opens the browser for Google's sign-in; on success the first sync starts by itself.
    Q_INVOKABLE void connectAccount();
    Q_INVOKABLE void cancelConnect();
    // Signs out: the permission is revoked at Google and the token is deleted here. The files in
    // Drive and in the style folder are not touched.
    Q_INVOKABLE void disconnectAccount();
    Q_INVOKABLE void syncNow();
    Q_INVOKABLE void setClientSecret(const QString &secret);

public slots:
    // Called when the style folder changed (a session was saved, an import ran, the folder moved).
    // Syncs a few seconds later, once, however many changes arrive, and only when connected with
    // automatic sync on.
    void requestSync();

signals:
    void availableChanged();
    void connectedChanged();
    void busyChanged();
    void statusChanged();
    void lastSyncChanged();
    void autoSyncChanged();
    void clientChanged();
    // Sessions from another computer were added to the style folder.
    void stylesChanged();

private:
    void setStatus(const QString &text);
    void setConnected(bool on, const QString &account = QString());
    QString clientSecretValue();
    // The credential store is opened the first time it is needed, so a user who never connects
    // never touches the system keyring.
    assets::SecretStore *secrets();
    std::optional<QByteArray> readSecret(const QString &key);

    // Sign-in
    void onNewConnection();
    void onCallbackData(QTcpSocket *socket);
    void finishConnect(const QString &code);
    void fetchAccount(const QString &accessToken);
    void stopListening();

    // Sync
    void startSync();
    void onSyncDone(const DriveSyncResult &result);
    void shutdown();

    std::unique_ptr<assets::SecretStore> m_secrets;
    QNetworkAccessManager *m_nam = nullptr;
    QTcpServer *m_server = nullptr;
    QString m_verifier;
    QString m_state;
    QString m_redirectUri;
    QTimer m_connectTimeout;
    QTimer m_debounce;
    QTimer m_poll;

    QPointer<QThread> m_thread;
    std::atomic_bool m_cancel{false};
    bool m_syncing = false;
    bool m_resync = false;
    bool m_waitingForBrowser = false;

    bool m_connected = false;
    bool m_autoSync = true;
    bool m_hasSecret = false;
    QString m_account;
    QString m_lastSync;
    QString m_status;
};

} // namespace dafin::style
