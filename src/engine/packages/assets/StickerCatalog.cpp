#include "engine/packages/assets/StickerCatalog.h"

#include "engine/addons/PackageSearchPaths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QSet>
#include <QHash>

#include <algorithm>

namespace {

constexpr char kLegacyQrcPrefix[] = ":/qt/qml/Drift/resources/stickers/";

QMutex g_mutex;
QList<StickerPack> g_packs;
bool g_initialized = false;

// Dafin: whether a file exists, answered from one listing per folder rather than a disk query per
// file. A pack converted from a linked Filmora folder can hold thousands of stickers (every loose
// picture and video in it), each checked twice (file and thumbnail), all on the GUI thread the first
// time the Stickers tab asks; on Windows that was seconds of a frozen window.
class ExistsCache
{
public:
    bool exists(const QString &path)
    {
        const QFileInfo info(path);
        const QString dir = info.absolutePath();
        auto it = m_dirs.find(dir);
        if (it == m_dirs.end()) {
            QSet<QString> names;
            for (const QString &name : QDir(dir).entryList(QDir::Files | QDir::Hidden | QDir::System))
                names.insert(key(name));
            it = m_dirs.insert(dir, names);
        }
        return it->contains(key(info.fileName()));
    }

private:
    // As the file system compares names: QFileInfo::exists found "Star.PNG" for star.png on Windows.
    static QString key(const QString &name)
    {
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
        return name.toCaseFolded();
#else
        return name;
#endif
    }

    QHash<QString, QSet<QString>> m_dirs;
};

bool loadPackage(const QString &dir, StickerPack *out)
{
    QFile file(QDir(dir).filePath(QStringLiteral("pack.json")));
    if (!file.open(QIODevice::ReadOnly))
        return false;

    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    StickerPack pack;
    pack.id = root.value(QStringLiteral("id")).toString();
    pack.name = root.value(QStringLiteral("name")).toString();
    pack.license = root.value(QStringLiteral("license")).toString();
    pack.order = root.value(QStringLiteral("order")).toInt();
    pack.packageDir = dir;
    if (pack.id.isEmpty())
        return false;

    for (const QJsonValue &value : root.value(QStringLiteral("categories")).toArray()) {
        const QJsonObject object = value.toObject();
        StickerCategory category;
        category.id = object.value(QStringLiteral("id")).toString();
        category.label = object.value(QStringLiteral("label")).toString();
        if (!category.id.isEmpty())
            pack.categories.append(category);
    }

    ExistsCache files;
    for (const QJsonValue &value : root.value(QStringLiteral("stickers")).toArray()) {
        const QJsonObject object = value.toObject();
        const QString file = object.value(QStringLiteral("file")).toString();
        const QString id = object.value(QStringLiteral("id")).toString();
        if (file.isEmpty() || id.isEmpty())
            continue;

        const QString path = QDir(dir).filePath(file);
        if (!files.exists(path))
            continue;

        StickerEntry entry;
        entry.id = pack.id + QLatin1Char('/') + id;
        entry.label = object.value(QStringLiteral("label")).toString();
        entry.category = object.value(QStringLiteral("category")).toString();
        entry.path = path;
        const QString thumbnail = object.value(QStringLiteral("thumbnail")).toString();
        if (!thumbnail.isEmpty() && files.exists(QDir(dir).filePath(thumbnail)))
            entry.thumbnail = QDir(dir).filePath(thumbnail);
        pack.stickers.append(entry);
    }

    if (pack.stickers.isEmpty())
        return false;

    *out = pack;
    return true;
}

void rebuildLocked(const QStringList &packageRoots)
{
    g_packs.clear();
    g_initialized = true;

    const QStringList roots = packageRoots.isEmpty()
        ? PackageSearchPaths::defaultSearchPaths(QStringLiteral("DRIFT_STICKERS_DIR"),
                                                 QStringLiteral("stickers"),
                                                 QStringLiteral("stickers"))
        : packageRoots;

    for (const QString &root : roots) {
        QDir dir(root);
        if (!dir.exists())
            continue;
        const QStringList packages = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &name : packages) {
            StickerPack pack;
            if (!loadPackage(dir.filePath(name), &pack))
                continue;
            // First root wins, so DRIFT_STICKERS_DIR shadows an installed addon.
            const bool duplicate = std::any_of(g_packs.cbegin(), g_packs.cend(),
                                               [&](const StickerPack &p) { return p.id == pack.id; });
            if (!duplicate)
                g_packs.append(pack);
        }
    }

    std::stable_sort(g_packs.begin(), g_packs.end(),
                     [](const StickerPack &a, const StickerPack &b) { return a.order < b.order; });
}

void ensureLoadedLocked()
{
    if (!g_initialized)
        rebuildLocked({});
}

} // namespace

const QList<StickerPack> &stickerPacks()
{
    QMutexLocker lock(&g_mutex);
    ensureLoadedLocked();
    return g_packs;
}

QList<StickerCategory> stickerCategories()
{
    QMutexLocker lock(&g_mutex);
    ensureLoadedLocked();

    QList<StickerCategory> merged;
    for (const StickerPack &pack : std::as_const(g_packs)) {
        for (const StickerCategory &category : pack.categories) {
            const bool seen = std::any_of(merged.cbegin(), merged.cend(),
                                          [&](const StickerCategory &c) { return c.id == category.id; });
            if (!seen)
                merged.append(category);
        }
    }
    return merged;
}

QList<StickerEntry> stickers()
{
    QMutexLocker lock(&g_mutex);
    ensureLoadedLocked();

    QList<StickerEntry> merged;
    for (const StickerPack &pack : std::as_const(g_packs))
        merged.append(pack.stickers);
    return merged;
}

void reloadStickerCatalog(const QStringList &packageRoots)
{
    QMutexLocker lock(&g_mutex);
    rebuildLocked(packageRoots);
}

QString resolveLegacyStickerPath(const QString &qrcPath)
{
    if (!qrcPath.startsWith(QLatin1String(kLegacyQrcPrefix)))
        return {};

    const QString fileName = qrcPath.mid(int(sizeof(kLegacyQrcPrefix)) - 1);
    QMutexLocker lock(&g_mutex);
    ensureLoadedLocked();

    for (const StickerPack &pack : std::as_const(g_packs)) {
        const QString candidate = QDir(pack.packageDir).filePath(fileName);
        if (QFileInfo::exists(candidate))
            return candidate;
    }
    return {};
}
