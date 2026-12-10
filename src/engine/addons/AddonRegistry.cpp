#include "engine/addons/AddonRegistry.h"

#include "core/base/SafeMode.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QSaveFile>
#include <QStandardPaths>

namespace drift::addon {
namespace {

constexpr int kRegistrySchema = 1;

QMutex g_mutex;
QList<InstalledAddon> g_addons;
bool g_initialized = false;

// Dafin: an add-on can live outside <AppData>/addons (a model on a second drive). The folder is
// kept per id, saved in installed.json ("dir") once the add-on is recorded. Own mutex: it is read
// from addonInstallDir(), which runs while g_mutex is held.
QMutex g_dirMutex;
QHash<QString, QString> g_dirOverrides;
// installed.json entries whose folder is not there right now (a drive that is unplugged). They are
// kept and written back unchanged, so the record is not lost while the drive is away.
QJsonArray g_offline;

QString overrideDirFor(const QString &id)
{
    QMutexLocker lock(&g_dirMutex);
    return g_dirOverrides.value(id);
}

QString registryFilePath()
{
    return QDir(addonsDir()).filePath(QStringLiteral("installed.json"));
}

InstalledAddon parseEntry(const QJsonObject &object)
{
    InstalledAddon addon;
    addon.id = object.value(QStringLiteral("id")).toString();
    addon.version = object.value(QStringLiteral("version")).toString();
    addon.name = object.value(QStringLiteral("name")).toString();
    addon.installedAt =
        QDateTime::fromString(object.value(QStringLiteral("installedAt")).toString(), Qt::ISODate);
    addon.sizeBytes = quint64(object.value(QStringLiteral("sizeBytes")).toDouble());
    addon.unofficial = object.value(QStringLiteral("unofficial")).toBool();
    addon.dir = addonInstallDir(addon.id);

    const QDir installDir(addon.dir);
    const QJsonArray provides = object.value(QStringLiteral("provides")).toArray();
    for (const QJsonValue &value : provides) {
        const QJsonObject entry = value.toObject();
        InstalledProvide provide;
        provide.kind = entry.value(QStringLiteral("kind")).toString();
        provide.root = installDir.filePath(entry.value(QStringLiteral("root")).toString());
        if (!provide.kind.isEmpty())
            addon.provides.append(provide);
    }
    return addon;
}

QJsonObject serializeEntry(const InstalledAddon &addon)
{
    const QDir installDir(addonInstallDir(addon.id));
    QJsonArray provides;
    for (const InstalledProvide &provide : addon.provides) {
        provides.append(QJsonObject{
            {QStringLiteral("kind"), provide.kind},
            // Stored relative so a moved or renamed AppData directory still resolves.
            {QStringLiteral("root"), installDir.relativeFilePath(provide.root)},
        });
    }
    QJsonObject entry{
        {QStringLiteral("id"), addon.id},
        {QStringLiteral("version"), addon.version},
        {QStringLiteral("name"), addon.name},
        {QStringLiteral("installedAt"), addon.installedAt.toString(Qt::ISODate)},
        {QStringLiteral("sizeBytes"), double(addon.sizeBytes)},
        {QStringLiteral("provides"), provides},
    };
    if (addon.unofficial)
        entry.insert(QStringLiteral("unofficial"), true);
    if (const QString dir = overrideDirFor(addon.id); !dir.isEmpty())
        entry.insert(QStringLiteral("dir"), dir);
    return entry;
}

void scanCustomLocked()
{
    const QDir root(customAddonsDir());
    const QStringList folders = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &folder : folders) {
        // A zip install in progress, or one a crash left behind.
        if (folder.endsWith(QLatin1String(".partial")))
            continue;
        const QDir dir(root.filePath(folder));
        QFile file(dir.filePath(QStringLiteral("manifest.json")));
        if (!file.open(QIODevice::ReadOnly))
            continue;

        QString error;
        const auto info = parseFolderManifest(file.readAll(), &error);
        if (!info || !checkCompatible(*info, &error)) {
            qWarning() << "AddonRegistry: skipping custom addon" << dir.path() << "—" << error;
            continue;
        }
        const bool taken = std::any_of(g_addons.cbegin(), g_addons.cend(),
                                       [&](const InstalledAddon &a) { return a.id == info->id; });
        if (taken) {
            qWarning() << "AddonRegistry: skipping custom addon" << dir.path() << "— id" << info->id
                       << "is already installed";
            continue;
        }

        InstalledAddon addon;
        addon.id = info->id;
        addon.version = info->version;
        addon.name = info->name.isEmpty() ? info->id : info->name;
        addon.installedAt = QFileInfo(file).lastModified();
        addon.sizeBytes = info->installedSize;
        addon.dir = dir.absolutePath();
        addon.unofficial = true;
        addon.custom = true;
        for (const PackageProvide &provide : info->provides)
            addon.provides.append({provide.kind, dir.filePath(provide.root)});
        g_addons.append(addon);
    }
}

void readRegistryLocked()
{
    QFile file(registryFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return; // no addons installed yet — a normal state

    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    if (root.value(QStringLiteral("schema")).toInt() != kRegistrySchema)
        return;

    const QJsonArray addons = root.value(QStringLiteral("addons")).toArray();
    for (const QJsonValue &value : addons) {
        const QJsonObject object = value.toObject();
        const QString id = object.value(QStringLiteral("id")).toString();
        const QString dir = object.value(QStringLiteral("dir")).toString();
        if (!id.isEmpty() && !dir.isEmpty() && QDir::isAbsolutePath(dir)) {
            QMutexLocker dirLock(&g_dirMutex);
            g_dirOverrides.insert(id, QDir::cleanPath(dir));
        }
        const InstalledAddon addon = parseEntry(object);
        // An entry whose directory was deleted behind our back is stale, not fatal.
        if (!addon.id.isEmpty() && QDir(addonInstallDir(addon.id)).exists())
            g_addons.append(addon);
        else if (!id.isEmpty() && !dir.isEmpty())
            g_offline.append(object); // on another drive that is not connected: keep the record
    }
}

void rebuildLocked()
{
    g_addons.clear();
    g_offline = QJsonArray();
    g_initialized = true;
    // Safe mode: no add-ons (they can bring their own effects and code paths). Nothing is
    // deleted, and writeRegistryLocked refuses so the empty list is never saved over the real one.
    if (drift::safemode::active())
        return;
    readRegistryLocked();
    scanCustomLocked();
}

void ensureLoadedLocked()
{
    if (!g_initialized)
        rebuildLocked();
}

bool writeRegistryLocked(QString *error)
{
    if (drift::safemode::active()) {
        if (error)
            *error = QStringLiteral("add-ons cannot be changed in safe mode");
        return false;
    }
    if (!QDir().mkpath(addonsDir())) {
        if (error)
            *error = QStringLiteral("cannot create %1").arg(addonsDir());
        return false;
    }

    QJsonArray addons;
    for (const InstalledAddon &addon : std::as_const(g_addons)) {
        if (!addon.custom)
            addons.append(serializeEntry(addon));
    }
    for (const QJsonValue &offline : std::as_const(g_offline))
        addons.append(offline);

    const QJsonDocument doc(QJsonObject{
        {QStringLiteral("schema"), kRegistrySchema},
        {QStringLiteral("addons"), addons},
    });

    QSaveFile file(registryFilePath());
    if (!file.open(QIODevice::WriteOnly) || file.write(doc.toJson(QJsonDocument::Indented)) < 0
        || !file.commit()) {
        if (error)
            *error = QStringLiteral("cannot write installed.json: %1").arg(file.errorString());
        return false;
    }
    return true;
}

} // namespace

QString addonsDir()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(base).filePath(QStringLiteral("addons"));
}

QString addonInstallDir(const QString &id)
{
    if (const QString custom = overrideDirFor(id); !custom.isEmpty())
        return custom;
    return QDir(addonsDir()).filePath(id);
}

void setAddonInstallDir(const QString &id, const QString &dir)
{
    QMutexLocker lock(&g_dirMutex);
    if (dir.isEmpty() || !QDir::isAbsolutePath(dir))
        g_dirOverrides.remove(id);
    else
        g_dirOverrides.insert(id, QDir::cleanPath(dir));
}

QString addonDownloadCacheDir()
{
    return QDir(addonsDir()).filePath(QStringLiteral("cache"));
}

QString addonDownloadCacheDir(const QString &id)
{
    // Beside the install folder, so finishing an install is a rename on the same drive. For an
    // add-on in the usual place this is <addonsDir>/cache, as before.
    return QDir(QFileInfo(addonInstallDir(id)).absolutePath()).filePath(QStringLiteral("cache"));
}

QString customAddonsDir()
{
    return QDir(addonsDir()).filePath(QStringLiteral("custom"));
}

const QList<InstalledAddon> &installedAddons()
{
    QMutexLocker lock(&g_mutex);
    ensureLoadedLocked();
    return g_addons;
}

const InstalledAddon *installedAddon(const QString &id)
{
    QMutexLocker lock(&g_mutex);
    ensureLoadedLocked();
    for (const InstalledAddon &addon : std::as_const(g_addons)) {
        if (addon.id == id)
            return &addon;
    }
    return nullptr;
}

QStringList addonRootsForKind(const QString &kind)
{
    QMutexLocker lock(&g_mutex);
    ensureLoadedLocked();

    QStringList roots;
    for (const InstalledAddon &addon : std::as_const(g_addons)) {
        for (const InstalledProvide &provide : addon.provides) {
            if (provide.kind == kind && QDir(provide.root).exists())
                roots.append(provide.root);
        }
    }
    return roots;
}

const InstalledAddon *addonForPath(const QString &path)
{
    if (path.isEmpty())
        return nullptr;

    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());

    QMutexLocker lock(&g_mutex);
    ensureLoadedLocked();
    for (const InstalledAddon &addon : std::as_const(g_addons)) {
        const QString root = QDir::cleanPath(addon.dir);
        if (clean == root || clean.startsWith(root + QLatin1Char('/')))
            return &addon;
    }
    return nullptr;
}

void reloadAddonRegistry()
{
    QMutexLocker lock(&g_mutex);
    rebuildLocked();
}

bool recordInstalledAddon(const PackageInfo &info, QString *error, bool unofficial)
{
    QMutexLocker lock(&g_mutex);
    ensureLoadedLocked();

    InstalledAddon addon;
    addon.id = info.id;
    addon.version = info.version;
    addon.name = info.name;
    addon.installedAt = QDateTime::currentDateTimeUtc();
    addon.sizeBytes = info.installedSize;
    addon.dir = addonInstallDir(info.id);
    addon.unofficial = unofficial;
    const QDir installDir(addon.dir);
    for (const PackageProvide &provide : info.provides)
        addon.provides.append({provide.kind, installDir.filePath(provide.root)});

    // A custom folder of the same id would otherwise shadow nothing yet still list twice.
    g_addons.removeIf([&](const InstalledAddon &a) { return a.custom && a.id == info.id; });
    const auto existing = std::find_if(g_addons.begin(), g_addons.end(),
                                       [&](const InstalledAddon &a) { return a.id == info.id; });
    if (existing != g_addons.end())
        *existing = addon;
    else
        g_addons.append(addon);

    return writeRegistryLocked(error);
}

bool forgetInstalledAddon(const QString &id, QString *error)
{
    QMutexLocker lock(&g_mutex);
    ensureLoadedLocked();

    g_addons.removeIf([&](const InstalledAddon &addon) { return addon.id == id; });
    for (int i = g_offline.size() - 1; i >= 0; --i)
        if (g_offline.at(i).toObject().value(QStringLiteral("id")).toString() == id)
            g_offline.removeAt(i);
    const bool ok = writeRegistryLocked(error);
    if (ok)
        setAddonInstallDir(id, QString());
    return ok;
}

} // namespace drift::addon
