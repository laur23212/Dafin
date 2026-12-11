#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace dafin::style {

// The style folder: one profile file per category plus a short summary per session. It lives where
// the user chooses (default Documents/Dafin Style), outside Dafin's own data, so it survives a
// reinstall or a new computer, and can sit inside a synced cloud folder.
//
//   <folder>/profiles/<category>.json
//   <folder>/sessions/<category>/<timestamp>.json
//
// Delete-all removes only those two subfolders, never anything else the user keeps in the folder.
class StyleStore
{
public:
    explicit StyleStore(QString folder);

    static QString defaultFolder();
    // The folder saved in the settings (key "style/folder"), else the default.
    static QString configuredFolder();

    QString folder() const { return m_folder; }
    QStringList categories() const; // categories that have a profile, sorted
    bool hasProfiles() const { return !categories().isEmpty(); }
    QJsonObject profile(const QString &category) const; // empty when there is none
    QJsonArray sessions(const QString &category) const;
    QString markdown(const QString &category) const;    // empty when there is no profile

    // Writes the session summary and folds it into the category's profile.
    bool saveSession(const QString &category, const QJsonObject &session, QString *error = nullptr);

    // Google Drive sync (StyleDriveSync). The file names of a category's sessions, sorted.
    QStringList sessionNames(const QString &category) const;
    // Categories that have a sessions/<category>/ folder, sorted.
    QStringList sessionCategories() const;
    // The raw bytes of a session or profile file, for upload. Empty when missing or too large.
    QByteArray sessionBytes(const QString &category, const QString &name) const;
    QByteArray profileBytes(const QString &category) const;
    // A session that arrived from another computer: written under the name it has there and folded
    // into the category's profile, but only when no session of that name exists here yet, so a
    // session is never counted twice. *added says whether it was new. The name must be a safe session name.
    bool addSyncedSession(const QString &category, const QString &name, const QJsonObject &session,
                          bool *added, QString *error = nullptr);

    // One .dafinstyle file (JSON). `categories` empty = all of them.
    bool exportTo(const QString &path, bool includeSessions, const QStringList &categories,
                  QString *error = nullptr) const;
    // replace: a category in the file overwrites the stored one; otherwise they are merged.
    // Returns the number of categories imported, or -1 with `error` set.
    int importFrom(const QString &path, bool replace, QString *error = nullptr);

    bool deleteAll(QString *error = nullptr);
    // Removes one category's profile and its session summaries. True when nothing is left of it
    // (also when there never was anything).
    bool deleteCategory(const QString &category, QString *error = nullptr);

private:
    QString profilePath(const QString &category) const;
    QString sessionsDir(const QString &category) const;
    bool writeJson(const QString &path, const QJsonObject &object, QString *error) const;

    QString m_folder;
};

} // namespace dafin::style
