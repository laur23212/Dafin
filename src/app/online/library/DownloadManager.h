#pragma once

#include "app/online/library/AssetProvider.h"

#include <QHash>
#include <QFile>
#include <QObject>
#include <QPointer>
#include <QQueue>

#include <functional>

class QLockFile;
class QNetworkAccessManager;
class QSaveFile;
class QTimer;

namespace dafin::assets {

class LocalAssetDatabase;
class ProviderRegistry;

// Fetches full assets: asks the provider what to download (download()), streams it to disk,
// checks it, records it in the local asset database and imports it into the media bin.
//
// Where files go: a per-session temporary folder that is deleted when Dafin quits (sessions left
// by a crash are swept a day later), or — with "Keep downloaded assets" on — a permanent library
// folder. Session files a saved project uses are embedded into the .drift file on save
// (ProjectFileController::captureSave asks isSessionFile()).
class DownloadManager : public QObject
{
    Q_OBJECT
public:
    using Importer = std::function<QStringList(const QStringList &paths)>;
    enum class State { None, Queued, Resolving, Downloading, Done, Failed };

    DownloadManager(QNetworkAccessManager *network, ProviderRegistry *registry, LocalAssetDatabase *database,
                    QObject *parent = nullptr);
    ~DownloadManager() override;

    void setImporter(Importer importer) { m_importer = std::move(importer); }
    void setKeepDownloads(bool keep);
    bool keepDownloads() const { return m_keep; }

    void enqueue(const AssetItem &item);
    void cancel(const QString &key);

    // Dafin: download again a file that was cleaned away, to the very path it had, so a project
    // that names it finds it without being edited. Not imported into Media (the project already
    // lists it). canRestore(): missing, downloaded through Dafin and inside its download folders.
    bool canRestore(const QString &path) const;
    void restore(const QString &path);

    State state(const QString &key) const;
    double progress(const QString &key) const;
    QString message(const QString &key) const;
    // Dafin: the downloaded file of a finished item that is still on disk and still in Media,
    // empty otherwise. What a "ready" card drags onto the timeline.
    QString localPath(const QString &key) const;
    int revision() const { return m_revision; }
    // Dafin: the transfers in flight or failed (finished ones leave the list), for the agent API.
    QStringList jobKeys() const { return m_jobs.keys(); }
    AssetItem jobItem(const QString &key) const { return m_jobs.value(key).item; }
    // Dafin: re-announces every state (a record changed outside a download, e.g. removed from Media).
    void refresh() { bump(); }

    // Lottie preview: fetch the JSON (small) into the session folder; previewReady() answers.
    void fetchPreview(const AssetItem &item);
    QString previewPath(const QString &key) const;

    // Session folder management (static: also used by the project save path and tests).
    static QString sessionRoot();
    static QString libraryRoot();
    static bool isSessionFile(const QString &path);
    static void removeSession();
    static void sweepStaleSessions();

    static bool looksLikeLottie(const QByteArray &head);

signals:
    void revisionChanged();
    void downloaded(const QString &key, const QString &binAssetId, const QString &path);
    void failed(const QString &key, const QString &message);
    void previewReady(const QString &key, const QString &path);
    // Dafin: the preview could not be had (the file is gone, the answer is not a Lottie, a copy
    // failed). Favorites hide such a card instead of showing an empty box.
    void previewFailed(const QString &key);
    void restored(const QString &path);
    void restoreFailed(const QString &path, const QString &message);

private:
    struct Job
    {
        AssetItem item;
        QStringList restoreTo; // Dafin: non-empty for restore(); every path that wants this file
        State state = State::Queued;
        double progress = 0;
        QString message;
        int attempts = 0;
        RequestHandle resolve;
        QPointer<QNetworkReply> reply;
        // Bytes go to "<target>.part"; it is renamed over the target only when complete, so a
        // half-downloaded file is never left under the real name. A transient failure keeps it
        // so the next attempt resumes with a Range request.
        QFile *file = nullptr;
        QString partPath;
        qint64 resumeFrom = 0;
        bool gotHeaders = false;
        QTimer *stall = nullptr;
    };

    void pump();
    void start(const QString &key);
    void transfer(const QString &key, const DownloadSpec &spec);
    void complete(const QString &key, const QString &path, qint64 bytes);
    // Fetches `list[index..]` into `dir` one after another, then calls done(); fails the job otherwise.
    void fetchCompanions(const QString &key, const QString &dir, const QList<QPair<QString, QUrl>> &list,
                         int index, std::function<void()> done);
    void fail(const QString &key, const ProviderError &error);
    void cleanupJob(Job &job);
    void bump();
    QString targetPath(const AssetItem &item, const QString &suggestedName) const;

    QNetworkAccessManager *m_network;
    ProviderRegistry *m_registry;
    LocalAssetDatabase *m_database;
    Importer m_importer;
    bool m_keep = false;
    QHash<QString, Job> m_jobs;
    QQueue<QString> m_queue;
    int m_running = 0;
    int m_revision = 0;
    QHash<QString, QString> m_previews;
    QHash<QString, QPointer<QNetworkReply>> m_previewReplies;
};

} // namespace dafin::assets
