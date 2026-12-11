#include "app/style/StyleStore.h"

#include "app/style/StyleProfile.h"
#include "app/style/StyleSyncPlan.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

namespace dafin::style {
namespace {

constexpr qint64 kMaxImportBytes = 20 * 1024 * 1024;
const QString kExportFormat = QStringLiteral("dafin-style");

void setError(QString *error, const QString &text)
{
    if (error)
        *error = text;
}

QJsonObject readJson(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > kMaxImportBytes)
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

} // namespace

StyleStore::StyleStore(QString folder)
    : m_folder(folder.trimmed().isEmpty() ? defaultFolder() : QDir::cleanPath(folder.trimmed()))
{
}

QString StyleStore::defaultFolder()
{
    QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (docs.isEmpty())
        docs = QDir::homePath();
    return QDir(docs).filePath(QStringLiteral("Dafin Style"));
}

QString StyleStore::configuredFolder()
{
    const QString saved = QSettings().value(QStringLiteral("style/folder")).toString().trimmed();
    return saved.isEmpty() ? defaultFolder() : saved;
}

QString StyleStore::profilePath(const QString &category) const
{
    return QDir(m_folder).filePath(QStringLiteral("profiles/%1.json").arg(sanitizeCategory(category)));
}

QString StyleStore::sessionsDir(const QString &category) const
{
    return QDir(m_folder).filePath(QStringLiteral("sessions/%1").arg(sanitizeCategory(category)));
}

bool StyleStore::writeJson(const QString &path, const QJsonObject &object, QString *error) const
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        setError(error, QStringLiteral("Could not create the folder for %1").arg(path));
        return false;
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        setError(error, QStringLiteral("Could not write %1").arg(path));
        return false;
    }
    f.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        setError(error, QStringLiteral("Could not save %1").arg(path));
        return false;
    }
    return true;
}

QStringList StyleStore::categories() const
{
    QStringList out;
    const QDir dir(QDir(m_folder).filePath(QStringLiteral("profiles")));
    for (const QString &name : dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name))
        out << name.left(name.size() - 5);
    return out;
}

QJsonObject StyleStore::profile(const QString &category) const
{
    return readJson(profilePath(category));
}

QJsonArray StyleStore::sessions(const QString &category) const
{
    QJsonArray out;
    const QDir dir(sessionsDir(category));
    for (const QString &name : dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
        const QJsonObject s = readJson(dir.filePath(name));
        if (!s.isEmpty())
            out.append(s);
    }
    return out;
}

QString StyleStore::markdown(const QString &category) const
{
    const QJsonObject p = profile(category);
    return p.isEmpty() ? QString() : toMarkdown(p);
}

bool StyleStore::saveSession(const QString &category, const QJsonObject &sessionIn, QString *error)
{
    const QString cat = sanitizeCategory(category);
    QJsonObject session = sessionIn;
    session.insert(QStringLiteral("category"), cat);
    session.insert(QStringLiteral("version"), kFormatVersion);
    const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmsszzz"));
    if (!writeJson(QDir(sessionsDir(cat)).filePath(stamp + QStringLiteral(".json")), session, error))
        return false;
    return writeJson(profilePath(cat), mergeSession(profile(cat), session), error);
}

QStringList StyleStore::sessionNames(const QString &category) const
{
    return QDir(sessionsDir(category)).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
}

QStringList StyleStore::sessionCategories() const
{
    return QDir(QDir(m_folder).filePath(QStringLiteral("sessions"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
}

namespace {
QByteArray readBytes(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > kMaxImportBytes)
        return {};
    return f.readAll();
}
} // namespace

QByteArray StyleStore::sessionBytes(const QString &category, const QString &name) const
{
    return readBytes(QDir(sessionsDir(category)).filePath(name));
}

QByteArray StyleStore::profileBytes(const QString &category) const
{
    return readBytes(profilePath(category));
}

bool StyleStore::addSyncedSession(const QString &category, const QString &name, const QJsonObject &sessionIn,
                                  bool *added, QString *error)
{
    *added = false;
    if (!sync::isSafeSessionName(name)) {
        setError(error, QStringLiteral("Unsafe session file name: %1").arg(name));
        return false;
    }
    const QString cat = sanitizeCategory(category);
    const QString path = QDir(sessionsDir(cat)).filePath(name);
    if (QFileInfo::exists(path))
        return true; // already here, and already in the profile
    QJsonObject session = sessionIn;
    session.insert(QStringLiteral("category"), cat);
    if (!writeJson(path, session, error))
        return false;
    if (!writeJson(profilePath(cat), mergeSession(profile(cat), session), error))
        return false;
    *added = true;
    return true;
}

bool StyleStore::exportTo(const QString &path, bool includeSessions, const QStringList &categories,
                          QString *error) const
{
    QStringList wanted;
    for (const QString &c : categories)
        wanted << sanitizeCategory(c);
    if (wanted.isEmpty())
        wanted = this->categories();
    QJsonObject cats;
    for (const QString &cat : std::as_const(wanted)) {
        const QJsonObject p = profile(cat);
        if (p.isEmpty())
            continue;
        QJsonObject entry{{QStringLiteral("profile"), p}};
        if (includeSessions)
            entry.insert(QStringLiteral("sessions"), sessions(cat));
        cats.insert(cat, entry);
    }
    if (cats.isEmpty()) {
        setError(error, QStringLiteral("There is no learned style to export yet."));
        return false;
    }
    const QJsonObject doc{{QStringLiteral("format"), kExportFormat},
                          {QStringLiteral("version"), kFormatVersion},
                          {QStringLiteral("exportedAt"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                          {QStringLiteral("categories"), cats}};
    return writeJson(path, doc, error);
}

int StyleStore::importFrom(const QString &path, bool replace, QString *error)
{
    const QJsonObject doc = readJson(path);
    if (doc.value(QStringLiteral("format")).toString() != kExportFormat) {
        setError(error, QStringLiteral("This is not a Dafin style file."));
        return -1;
    }
    if (doc.value(QStringLiteral("version")).toInt() > kFormatVersion) {
        setError(error, QStringLiteral("This style file is from a newer Dafin. Update Dafin to read it."));
        return -1;
    }
    const QJsonObject cats = doc.value(QStringLiteral("categories")).toObject();
    int imported = 0;
    for (auto it = cats.begin(); it != cats.end(); ++it) {
        const QString cat = sanitizeCategory(it.key());
        QJsonObject incoming = it.value().toObject().value(QStringLiteral("profile")).toObject();
        if (incoming.isEmpty())
            continue;
        incoming.insert(QStringLiteral("category"), cat);
        const QJsonObject current = replace ? QJsonObject() : profile(cat);
        if (!writeJson(profilePath(cat), mergeProfiles(current, incoming), error))
            return -1;
        const QJsonArray sessions = it.value().toObject().value(QStringLiteral("sessions")).toArray();
        int i = 0;
        for (const QJsonValue &s : sessions) {
            if (!s.isObject())
                continue;
            const QString name = QStringLiteral("import-%1-%2.json")
                                     .arg(QDateTime::currentMSecsSinceEpoch()).arg(i++);
            if (!writeJson(QDir(sessionsDir(cat)).filePath(name), s.toObject(), error))
                return -1;
        }
        ++imported;
    }
    if (imported == 0) {
        setError(error, QStringLiteral("The file holds no style profiles."));
        return -1;
    }
    return imported;
}

bool StyleStore::deleteAll(QString *error)
{
    bool ok = true;
    for (const char *sub : {"profiles", "sessions"}) {
        const QString dir = QDir(m_folder).filePath(QLatin1String(sub));
        if (QFileInfo::exists(dir) && !QDir(dir).removeRecursively())
            ok = false;
    }
    if (!ok)
        setError(error, QStringLiteral("Some style files could not be deleted."));
    return ok;
}

bool StyleStore::deleteCategory(const QString &category, QString *error)
{
    bool ok = true;
    const QString profile = profilePath(category);
    if (QFileInfo::exists(profile) && !QFile::remove(profile))
        ok = false;
    const QString sessions = sessionsDir(category);
    if (QFileInfo::exists(sessions) && !QDir(sessions).removeRecursively())
        ok = false;
    if (!ok)
        setError(error, QStringLiteral("Some files of this style could not be deleted."));
    return ok;
}

} // namespace dafin::style
