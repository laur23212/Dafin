#include "app/online/library/LocalAssetDatabase.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace dafin::assets {

namespace {
QString pathKey(const QString &path)
{
    if (path.isEmpty())
        return {};
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#ifdef Q_OS_WIN
    return clean.toLower();
#else
    return clean;
#endif
}
} // namespace

QJsonObject AssetRecord::toJson() const
{
    return {
        {QStringLiteral("key"), key},
        {QStringLiteral("providerId"), providerId},
        {QStringLiteral("assetId"), assetId},
        {QStringLiteral("kind"), kindToString(kind)},
        {QStringLiteral("title"), title},
        {QStringLiteral("author"), author},
        {QStringLiteral("license"), license},
        {QStringLiteral("licenseUrl"), licenseUrl},
        {QStringLiteral("attribution"), attribution},
        {QStringLiteral("pageUrl"), pageUrl},
        {QStringLiteral("localPath"), localPath},
        {QStringLiteral("bytes"), bytes},
        {QStringLiteral("storage"), storage},
        {QStringLiteral("downloadedAt"), downloadedAt.toString(Qt::ISODate)},
        {QStringLiteral("lastUsedAt"), lastUsedAt.toString(Qt::ISODate)},
        {QStringLiteral("removedFromMedia"), removedFromMedia},
        {QStringLiteral("item"), item},
    };
}

AssetRecord AssetRecord::fromJson(const QJsonObject &o)
{
    AssetRecord r;
    r.key = o.value(QStringLiteral("key")).toString();
    r.providerId = o.value(QStringLiteral("providerId")).toString();
    r.assetId = o.value(QStringLiteral("assetId")).toString();
    r.kind = kindFromString(o.value(QStringLiteral("kind")).toString());
    r.title = o.value(QStringLiteral("title")).toString();
    r.author = o.value(QStringLiteral("author")).toString();
    r.license = o.value(QStringLiteral("license")).toString();
    r.licenseUrl = o.value(QStringLiteral("licenseUrl")).toString();
    r.attribution = o.value(QStringLiteral("attribution")).toString();
    r.pageUrl = o.value(QStringLiteral("pageUrl")).toString();
    r.localPath = o.value(QStringLiteral("localPath")).toString();
    r.bytes = o.value(QStringLiteral("bytes")).toInteger();
    r.storage = o.value(QStringLiteral("storage")).toString(QStringLiteral("session"));
    r.downloadedAt = QDateTime::fromString(o.value(QStringLiteral("downloadedAt")).toString(), Qt::ISODate);
    r.lastUsedAt = QDateTime::fromString(o.value(QStringLiteral("lastUsedAt")).toString(), Qt::ISODate);
    r.removedFromMedia = o.value(QStringLiteral("removedFromMedia")).toBool(false);
    r.item = o.value(QStringLiteral("item")).toObject();
    return r;
}

LocalAssetDatabase::LocalAssetDatabase(QString path, QObject *parent)
    : QObject(parent)
    , m_path(std::move(path))
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(400);
    connect(&m_saveTimer, &QTimer::timeout, this, &LocalAssetDatabase::flush);
}

LocalAssetDatabase::~LocalAssetDatabase()
{
    if (m_saveTimer.isActive())
        flush();
}

void LocalAssetDatabase::load()
{
    m_records.clear();
    m_gone.clear();
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const int version = root.value(QStringLiteral("schemaVersion")).toInt(0);
    if (version > kSchemaVersion)
        return; // written by a newer Dafin: read nothing rather than lose fields on save
    // Migrations from older schema versions go here (version < kSchemaVersion).
    for (const QJsonValue &v : root.value(QStringLiteral("assets")).toArray()) {
        const AssetRecord r = AssetRecord::fromJson(v.toObject());
        if (!r.key.isEmpty())
            m_records.insert(r.key, r);
    }
    for (const QJsonValue &v : root.value(QStringLiteral("gone")).toArray()) {
        const AssetRecord r = AssetRecord::fromJson(v.toObject());
        rememberGone(r);
    }
}

void LocalAssetDatabase::rememberGone(const AssetRecord &record)
{
    if (record.key.isEmpty() || record.localPath.isEmpty() || record.item.isEmpty())
        return;
    m_gone.insert(pathKey(record.localPath), record);
    while (m_gone.size() > kMaxGone) {
        auto oldest = m_gone.begin();
        for (auto it = m_gone.begin(); it != m_gone.end(); ++it) {
            if (it->lastUsedAt < oldest->lastUsedAt)
                oldest = it;
        }
        m_gone.erase(oldest);
    }
}

std::optional<AssetRecord> LocalAssetDatabase::findByPath(const QString &path) const
{
    const QString key = pathKey(path);
    if (key.isEmpty())
        return std::nullopt;
    for (const AssetRecord &r : m_records) {
        if (pathKey(r.localPath) == key)
            return r;
    }
    const auto it = m_gone.constFind(key);
    if (it == m_gone.constEnd())
        return std::nullopt;
    return *it;
}

int LocalAssetDatabase::reconcile()
{
    int removed = 0;
    for (auto it = m_records.begin(); it != m_records.end();) {
        if (!QFileInfo::exists(it->localPath)) {
            rememberGone(*it);
            it = m_records.erase(it);
            ++removed;
        } else {
            ++it;
        }
    }
    if (removed)
        scheduleSave();
    return removed;
}

std::optional<AssetRecord> LocalAssetDatabase::find(const QString &key) const
{
    const auto it = m_records.constFind(key);
    if (it == m_records.constEnd())
        return std::nullopt;
    return *it;
}

void LocalAssetDatabase::upsert(const AssetRecord &record)
{
    // Downloaded again somewhere else: the old path may still be named by a project.
    if (const auto old = m_records.constFind(record.key);
        old != m_records.constEnd() && pathKey(old->localPath) != pathKey(record.localPath)
        && !QFileInfo::exists(old->localPath))
        rememberGone(*old);
    m_gone.remove(pathKey(record.localPath));
    m_records.insert(record.key, record);
    scheduleSave();
    emit changed();
}

void LocalAssetDatabase::remove(const QString &key)
{
    if (m_records.remove(key)) {
        scheduleSave();
        emit changed();
    }
}

QStringList LocalAssetDatabase::setRemovedFromMedia(const QString &path, bool removed)
{
    QStringList changedKeys;
    if (path.isEmpty())
        return changedKeys;
    const QString wanted = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#ifdef Q_OS_WIN
    const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
    const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif
    for (auto it = m_records.begin(); it != m_records.end(); ++it) {
        if (it->removedFromMedia == removed || it->localPath.isEmpty())
            continue;
        if (QDir::cleanPath(QFileInfo(it->localPath).absoluteFilePath()).compare(wanted, cs) != 0)
            continue;
        it->removedFromMedia = removed;
        changedKeys << it.key();
    }
    if (!changedKeys.isEmpty()) {
        scheduleSave();
        emit changed();
    }
    return changedKeys;
}

void LocalAssetDatabase::scheduleSave()
{
    m_saveTimer.start();
}

void LocalAssetDatabase::flush()
{
    m_saveTimer.stop();
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QJsonArray assets;
    for (const AssetRecord &r : std::as_const(m_records))
        assets.append(r.toJson());
    QJsonArray gone;
    for (const AssetRecord &r : std::as_const(m_gone))
        gone.append(r.toJson());
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("schemaVersion"), kSchemaVersion},
                                      {QStringLiteral("assets"), assets},
                                      {QStringLiteral("gone"), gone}}).toJson(QJsonDocument::Indented));
    f.commit();
}

} // namespace dafin::assets
