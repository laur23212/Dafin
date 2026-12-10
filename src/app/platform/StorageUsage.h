#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

#include <atomic>
#include <memory>

// Dafin: Settings > Storage. Measures what Dafin keeps on this computer (installed add-ons and AI
// models, converted copies of linked effect folders, downloads, project leftovers, cache) with
// real folder sizes, off the GUI thread, and reports it as rows the Storage page draws.
//
// Nothing here deletes anything: the page calls the owners (Addons.uninstall, LocalAi.uninstall,
// preferences.clearCache) and asks for a fresh count when they finish.
//
// An item is {id, category, name, detail, bytes, path, kind, addonId}:
//   category: "addons" | "ai" | "linked" | "downloads" | "projects" | "cache" | "other"
//   kind:     "addon" (Addons / LocalAi uninstall it), "cache" (Clear cache), "folder" (only opened)
// `external` holds the folders the user linked, which stay where they are and are not counted in
// totalBytes: same item shape, kind "folder".
class StorageUsage : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // True once a count has finished at least once, so the page can tell "counting" from "empty".
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(qint64 totalBytes READ totalBytes NOTIFY changed)
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(QVariantList external READ external NOTIFY changed)

public:
    explicit StorageUsage(QObject *parent = nullptr);
    ~StorageUsage() override;

    bool busy() const { return m_running; }
    bool ready() const { return m_ready; }
    qint64 totalBytes() const { return m_totalBytes; }
    QVariantList items() const { return m_items; }
    QVariantList external() const { return m_external; }

    // addons: [{id, name, category, fallbackBytes}] for every installed add-on (the page decides
    // the category, since it already knows which kinds are AI). linkedFolders: the folder paths
    // from LinkedLibraries.folders (their "key"). A call while a count is running restarts it.
    Q_INVOKABLE void refresh(const QVariantList &addons, const QStringList &linkedFolders);
    // A folder as a URL for Qt.openUrlExternally, created if it is missing.
    Q_INVOKABLE QUrl folderUrl(const QString &path) const;

signals:
    void changed();

private:
    struct Item
    {
        QString id;
        QString category;
        QString name;
        QString detail;
        qint64 bytes = 0;
        QString path;
        QString kind;
        QString addonId;
    };
    struct Request
    {
        QVariantList addons;
        QStringList linkedFolders;
        QString cacheRoot;
        QString appData;
    };
    struct Result
    {
        QList<Item> items;
        QList<Item> external;
        bool cancelled = false;
    };

    static Result scan(const Request &request, const std::shared_ptr<std::atomic_bool> &cancel);
    static QVariantList toVariants(const QList<Item> &items);
    void start(const Request &request);
    void finished();

    QFutureWatcher<Result> m_watcher;
    std::shared_ptr<std::atomic_bool> m_cancel;
    bool m_running = false;
    bool m_ready = false;
    bool m_hasPending = false;
    Request m_pending;
    qint64 m_totalBytes = 0;
    QVariantList m_items;
    QVariantList m_external;
};
