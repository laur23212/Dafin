#include "app/platform/StorageUsage.h"

#include "core/base/CacheRoot.h"
#include "engine/addons/AddonRegistry.h"
#include "engine/packages/linked/FilmoraLibraryImporter.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSet>
#include <QStandardPaths>
#include <QVariantMap>
#include <QtConcurrent>

namespace {

// Total size of every file under `path` (a file counts as itself). Stops early when cancelled.
qint64 sizeOf(const QString &path, const std::atomic_bool &cancel)
{
    const QFileInfo info(path);
    if (!info.exists())
        return 0;
    if (!info.isDir())
        return info.size();
    qint64 total = 0;
    QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::System | QDir::NoSymLinks,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        if (cancel.load(std::memory_order_relaxed))
            return total;
        it.next();
        total += it.fileInfo().size();
    }
    return total;
}

bool samePath(const QString &a, const QString &b)
{
#ifdef Q_OS_WIN
    return QDir::cleanPath(a).compare(QDir::cleanPath(b), Qt::CaseInsensitive) == 0;
#else
    return QDir::cleanPath(a) == QDir::cleanPath(b);
#endif
}

bool isInside(const QString &inner, const QString &outer)
{
    const QString i = QDir::cleanPath(inner) + QLatin1Char('/');
    const QString o = QDir::cleanPath(outer) + QLatin1Char('/');
#ifdef Q_OS_WIN
    return i.startsWith(o, Qt::CaseInsensitive);
#else
    return i.startsWith(o);
#endif
}

// Owned by a live QNetworkDiskCache or an update download; "Clear cache" leaves them alone. Same
// list as PreferencesController, so what this page calls clearable is what that button clears.
bool isLiveCacheFolder(const QString &name)
{
    return name == QLatin1String("qml-http") || name == QLatin1String("marketplace")
        || name == QLatin1String("updates");
}

struct KnownFolder
{
    const char *name;
    const char *category;
    const char *title;
    const char *detail;
};

// Top-level entries of the app data folder that have a plain name for the user. Anything not
// listed (settings, sign-ins, small files) is counted once as "Other Dafin data".
const KnownFolder kKnownFolders[] = {
    {"marketplace", "downloads", QT_TRANSLATE_NOOP("StorageUsage", "Marketplace downloads"),
     QT_TRANSLATE_NOOP("StorageUsage", "Stock and community items you downloaded")},
    {"drift-assets", "downloads", QT_TRANSLATE_NOOP("StorageUsage", "Asset library downloads"),
     QT_TRANSLATE_NOOP("StorageUsage", "Items downloaded from the asset providers")},
    {"user-library", "downloads", QT_TRANSLATE_NOOP("StorageUsage", "Your asset library"),
     QT_TRANSLATE_NOOP("StorageUsage", "Assets you saved to the library")},
    {"mogrt", "downloads", QT_TRANSLATE_NOOP("StorageUsage", "Imported title templates"),
     QT_TRANSLATE_NOOP("StorageUsage", "Motion graphics templates you opened")},
    {"voices", "downloads", QT_TRANSLATE_NOOP("StorageUsage", "Saved voices"),
     QT_TRANSLATE_NOOP("StorageUsage", "Voices you saved for text to speech")},
    {"templates", "downloads", QT_TRANSLATE_NOOP("StorageUsage", "Saved templates"),
     QT_TRANSLATE_NOOP("StorageUsage", "Project templates you saved")},
    {"projects", "projects", QT_TRANSLATE_NOOP("StorageUsage", "Project media from opened archives"),
     QT_TRANSLATE_NOOP("StorageUsage", "Unpacked while a project archive is open")},
    {"zip-media", "projects", QT_TRANSLATE_NOOP("StorageUsage", "Media from opened zip files"),
     QT_TRANSLATE_NOOP("StorageUsage", "Unpacked from zip files you browsed")},
    {"imports", "projects", QT_TRANSLATE_NOOP("StorageUsage", "Imported files"),
     QT_TRANSLATE_NOOP("StorageUsage", "Copies Dafin made when importing")},
    {"history", "projects", QT_TRANSLATE_NOOP("StorageUsage", "Undo history"),
     QT_TRANSLATE_NOOP("StorageUsage", "Kept so undo survives a restart")},
    {"recovery", "projects", QT_TRANSLATE_NOOP("StorageUsage", "Crash recovery"),
     QT_TRANSLATE_NOOP("StorageUsage", "The autosave used to restore a crashed session")},
    {"thumbs", "projects", QT_TRANSLATE_NOOP("StorageUsage", "Project thumbnails"),
     QT_TRANSLATE_NOOP("StorageUsage", "Pictures shown in the recent projects list")},
};

QString leafName(const QString &path)
{
    const QString clean = QDir::cleanPath(path);
    const QString name = QFileInfo(clean).fileName();
    return name.isEmpty() ? QDir::toNativeSeparators(clean) : name;
}

} // namespace

StorageUsage::StorageUsage(QObject *parent)
    : QObject(parent)
{
    connect(&m_watcher, &QFutureWatcher<Result>::finished, this, &StorageUsage::finished);
}

StorageUsage::~StorageUsage()
{
    m_hasPending = false;
    if (m_cancel)
        m_cancel->store(true);
    m_watcher.waitForFinished();
}

void StorageUsage::refresh(const QVariantList &addons, const QStringList &linkedFolders)
{
    Request request;
    request.addons = addons;
    request.linkedFolders = linkedFolders;
    request.cacheRoot = drift::cacheRoot();
    request.appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (m_running) {
        // Whatever is being counted is out of date; count again with the newest list.
        m_pending = request;
        m_hasPending = true;
        if (m_cancel)
            m_cancel->store(true);
        return;
    }
    start(request);
}

QUrl StorageUsage::folderUrl(const QString &path) const
{
    if (path.isEmpty())
        return {};
    const QFileInfo info(path);
    const QString dir = info.isFile() ? info.absolutePath() : path;
    return QFileInfo(dir).isDir() ? QUrl::fromLocalFile(dir) : QUrl();
}

void StorageUsage::start(const Request &request)
{
    m_running = true;
    m_cancel = std::make_shared<std::atomic_bool>(false);
    m_watcher.setFuture(QtConcurrent::run(&StorageUsage::scan, request, m_cancel));
    emit changed();
}

void StorageUsage::finished()
{
    const Result result = m_watcher.result();
    m_running = false;
    if (m_hasPending) {
        m_hasPending = false;
        start(m_pending);
        return;
    }
    if (!result.cancelled) {
        qint64 total = 0;
        for (const Item &item : result.items)
            total += item.bytes;
        m_totalBytes = total;
        m_items = toVariants(result.items);
        m_external = toVariants(result.external);
        m_ready = true;
    }
    emit changed();
}

QVariantList StorageUsage::toVariants(const QList<Item> &items)
{
    QVariantList out;
    out.reserve(items.size());
    for (const Item &item : items) {
        out.append(QVariantMap{
            {QStringLiteral("id"), item.id},
            {QStringLiteral("category"), item.category},
            {QStringLiteral("name"), item.name},
            {QStringLiteral("detail"), item.detail},
            {QStringLiteral("bytes"), double(item.bytes)},
            {QStringLiteral("path"), item.path},
            {QStringLiteral("kind"), item.kind},
            {QStringLiteral("addonId"), item.addonId},
        });
    }
    return out;
}

StorageUsage::Result StorageUsage::scan(const Request &request, const std::shared_ptr<std::atomic_bool> &cancelFlag)
{
    const std::atomic_bool &cancel = *cancelFlag;
    Result out;
    const auto stop = [&] {
        out.cancelled = cancel.load(std::memory_order_relaxed);
        return out.cancelled;
    };
    const auto add = [&out](const QString &id, const QString &category, const QString &name,
                            const QString &detail, qint64 bytes, const QString &path,
                            const QString &kind, const QString &addonId = QString()) {
        Item item;
        item.id = id;
        item.category = category;
        item.name = name;
        item.detail = detail;
        item.bytes = bytes;
        item.path = path;
        item.kind = kind;
        item.addonId = addonId;
        out.items.append(item);
    };

    // ---- Installed add-ons and AI models: each one's own folder -----------------------------
    QSet<QString> addonIds;
    for (const QVariant &value : request.addons) {
        const QVariantMap addon = value.toMap();
        const QString id = addon.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            continue;
        addonIds.insert(id);
        const QString dir = drift::addon::addonInstallDir(id);
        qint64 bytes = sizeOf(dir, cancel);
        if (stop())
            return out;
        if (bytes <= 0)
            bytes = qint64(addon.value(QStringLiteral("fallbackBytes")).toDouble());
        QString name = addon.value(QStringLiteral("name")).toString();
        if (name.isEmpty())
            name = id;
        const QString category = addon.value(QStringLiteral("category")).toString();
        add(QStringLiteral("addon:") + id, category.isEmpty() ? QStringLiteral("addons") : category,
            name, QString(), bytes, dir, QStringLiteral("addon"), id);
    }

    // What else sits in the add-ons folder: the download cache, the user's own add-ons, and files
    // of add-ons the list did not name (counted in "Other").
    qint64 otherBytes = 0;
    const QFileInfoList addonEntries = QDir(drift::addon::addonsDir())
        .entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo &entry : addonEntries) {
        const QString name = entry.fileName();
        if (addonIds.contains(name))
            continue;
        const qint64 bytes = sizeOf(entry.absoluteFilePath(), cancel);
        if (stop())
            return out;
        if (name == QLatin1String("cache")) {
            add(QStringLiteral("addons-cache"), QStringLiteral("cache"), tr("Add-on download cache"),
                tr("Packages kept from add-on downloads"), bytes, entry.absoluteFilePath(),
                QStringLiteral("folder"));
        } else if (name == QLatin1String("custom")) {
            add(QStringLiteral("addons-custom"), QStringLiteral("addons"), tr("Your own add-ons"),
                tr("The custom add-ons folder: delete what you don't need there"), bytes,
                entry.absoluteFilePath(), QStringLiteral("folder"));
        } else {
            otherBytes += bytes;
        }
    }

    // ---- Linked effect folders: Dafin's converted copies, and the folders themselves ---------
    QSet<QString> usedOutputs;
    for (const QString &folder : request.linkedFolders) {
        const QString outDir = dafin::linked::outputDirFor(folder);
        usedOutputs.insert(QDir::cleanPath(outDir));
        const qint64 copyBytes = sizeOf(outDir, cancel);
        if (stop())
            return out;
        add(QStringLiteral("linked:") + folder, QStringLiteral("linked"), leafName(folder),
            tr("Converted copy of %1").arg(QDir::toNativeSeparators(folder)), copyBytes, outDir,
            QStringLiteral("folder"));

        Item external;
        external.id = QStringLiteral("external:") + folder;
        external.category = QStringLiteral("linked");
        external.name = leafName(folder);
        external.detail = QFileInfo(folder).isDir() ? QDir::toNativeSeparators(folder)
                                                    : tr("Folder not found: %1").arg(QDir::toNativeSeparators(folder));
        external.bytes = sizeOf(folder, cancel);
        if (stop())
            return out;
        external.path = folder;
        external.kind = QStringLiteral("folder");
        out.external.append(external);
    }
    const QString linkedRoot = dafin::linked::linkedLibrariesRoot();
    qint64 leftoverLinked = 0;
    const QFileInfoList linkedEntries = QDir(linkedRoot)
        .entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo &entry : linkedEntries) {
        if (usedOutputs.contains(QDir::cleanPath(entry.absoluteFilePath())))
            continue;
        leftoverLinked += sizeOf(entry.absoluteFilePath(), cancel);
        if (stop())
            return out;
    }
    if (leftoverLinked > 0) {
        add(QStringLiteral("linked-leftover"), QStringLiteral("linked"), tr("Converted copies of unlinked folders"),
            tr("Left from folders that are no longer linked"), leftoverLinked, linkedRoot,
            QStringLiteral("folder"));
    }

    // ---- Cache: what "Clear cache" removes, and what stays because it is open ---------------
    if (!request.cacheRoot.isEmpty() && QFileInfo(request.cacheRoot).isDir()) {
        qint64 clearable = 0;
        qint64 inUse = 0;
        const QFileInfoList cacheEntries = QDir(request.cacheRoot)
            .entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo &entry : cacheEntries) {
            const qint64 bytes = sizeOf(entry.absoluteFilePath(), cancel);
            if (stop())
                return out;
            (isLiveCacheFolder(entry.fileName()) ? inUse : clearable) += bytes;
        }
        add(QStringLiteral("cache"), QStringLiteral("cache"), tr("Cache"),
            tr("Thumbnails, proxies and previews. Dafin rebuilds them when it needs them."), clearable,
            request.cacheRoot, QStringLiteral("cache"));
        if (inUse > 0) {
            add(QStringLiteral("cache-in-use"), QStringLiteral("cache"), tr("Cache in use"),
                tr("Download caches that are open right now. Clearing the cache leaves them."), inUse,
                request.cacheRoot, QStringLiteral("folder"));
        }
    }

    // ---- The rest of the app data folder ----------------------------------------------------
    // An entry that holds the cache folder (a cache location chosen inside it) is skipped, so
    // the cache is not counted twice.
    const QFileInfoList dataEntries = QDir(request.appData)
        .entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo &entry : dataEntries) {
        const QString name = entry.fileName();
        if (name == QLatin1String("addons") || name == QLatin1String("linked-libraries"))
            continue;
        if (!request.cacheRoot.isEmpty()
            && (samePath(entry.absoluteFilePath(), request.cacheRoot)
                || isInside(request.cacheRoot, entry.absoluteFilePath())))
            continue;
        const qint64 bytes = sizeOf(entry.absoluteFilePath(), cancel);
        if (stop())
            return out;
        const KnownFolder *known = nullptr;
        for (const KnownFolder &candidate : kKnownFolders) {
            if (name == QLatin1String(candidate.name)) {
                known = &candidate;
                break;
            }
        }
        if (known) {
            add(QStringLiteral("data:") + name, QLatin1String(known->category),
                QCoreApplication::translate("StorageUsage", known->title),
                QCoreApplication::translate("StorageUsage", known->detail), bytes,
                entry.absoluteFilePath(), QStringLiteral("folder"));
        } else {
            otherBytes += bytes;
        }
    }
    if (otherBytes > 0) {
        add(QStringLiteral("other"), QStringLiteral("other"), tr("Other Dafin data"),
            tr("Settings, sign-ins and small files"), otherBytes, request.appData,
            QStringLiteral("folder"));
    }

    out.cancelled = false;
    return out;
}
