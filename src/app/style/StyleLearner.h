#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

class AppController;

namespace dafin::style {

// Learning mode. While the user has it switched on, Dafin notes what they do (the labels of their
// edits, how often they undo, the moments they flag as good) and, when it is switched off, reads
// numbers from the finished timeline. Nothing is recorded while it is off, and nothing leaves the
// computer (unless the user connects Google Drive, StyleDriveSync, which copies the style folder
// into their own Drive): the summary goes into the style folder (StyleStore), where the user and,
// over MCP, an AI they have connected can read it. Only edits are noted, never media, names or paths.
//
// Learning is off on every launch unless the user ticks "Always run ... in the background" in
// Settings › Style (alwaysLearn, kept in QSettings, off by default). With it on, learning starts by
// itself when Dafin opens, each project gets its own session (saved when another project is
// opened or Dafin closes), and the toolbar button still stops it for the rest of that run.
class StyleLearner : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool learning READ learning NOTIFY learningChanged)
    Q_PROPERTY(bool alwaysLearn READ alwaysLearn WRITE setAlwaysLearn NOTIFY alwaysLearnChanged)
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY categoryChanged)
    Q_PROPERTY(QStringList categories READ categories NOTIFY categoriesChanged)
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(bool hasProfiles READ hasProfiles NOTIFY categoriesChanged)
    Q_PROPERTY(int sessionEdits READ sessionEdits NOTIFY sessionChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    explicit StyleLearner(AppController *app, QObject *parent = nullptr);

    bool learning() const { return m_learning; }
    bool alwaysLearn() const { return m_alwaysLearn; }
    // Kept across restarts. Turning it on starts learning now; turning it off stops (and saves) it.
    void setAlwaysLearn(bool on);
    QString category() const { return m_category; }
    void setCategory(const QString &category);
    QStringList categories() const;
    QString folder() const;
    void setFolder(const QString &folder);
    bool hasProfiles() const;
    int sessionEdits() const { return m_edits; }
    QString status() const { return m_status; }

    // The built-in categories; the user can add their own by typing a name.
    static QStringList builtInCategories();
    // The category every removal falls back to; it cannot be removed itself.
    static QString fallbackCategory() { return QStringLiteral("general"); }

    Q_INVOKABLE bool start(const QString &category = QString());
    Q_INVOKABLE bool stop();
    Q_INVOKABLE void toggle();
    // "This is good": remembers the moment (playhead and the last action) for the session summary.
    Q_INVOKABLE void mark();
    Q_INVOKABLE QString profileMarkdown(const QString &category) const;
    Q_INVOKABLE int sessionCount(const QString &category) const;
    // Paths come from the file dialogs as URLs (file:///...) or plain paths.
    Q_INVOKABLE bool exportStyle(const QUrl &file, bool includeSessions, const QString &category = QString());
    Q_INVOKABLE bool exportMarkdown(const QUrl &file, const QString &category);
    Q_INVOKABLE bool importStyle(const QUrl &file, bool replace);
    Q_INVOKABLE bool deleteAll();
    // Creates a style (a category of your own), keeps it in the list even before anything has been
    // learned in it, and makes it the one being learned. False for an empty name.
    Q_INVOKABLE bool addStyle(const QString &name);
    // Takes a style out of the list and deletes what was learned in it. If it is the current one,
    // learning moves to "general" first. "general" itself cannot be removed.
    Q_INVOKABLE bool removeStyle(const QString &name);
    Q_INVOKABLE bool canRemoveStyle(const QString &name) const;
    // Moves a style one place up (delta -1) or down (+1) in the list and keeps that order across
    // restarts. False when it is already at that end or is not in the list.
    Q_INVOKABLE bool moveStyle(const QString &name, int delta);
    // Name as shown in the list (what addStyle would store), for the "already exists" check.
    Q_INVOKABLE bool hasStyle(const QString &name) const;

signals:
    void learningChanged();
    void alwaysLearnChanged();
    void categoryChanged();
    void categoriesChanged();
    void folderChanged();
    void sessionChanged();
    void statusChanged();
    // A session was saved or a style file imported: the style folder holds something new (StyleDriveSync listens).
    void styleFilesChanged();

private:
    void onHistoryChanged();
    // Opens a fresh session against the document that is open now.
    void beginSession();
    // Writes the open session to the style folder and closes it. skipEmpty leaves out a session in
    // which nothing was edited or marked (an automatic close should not add an empty session to
    // the profile). Returns false only on a write error; *saved says whether anything was written.
    bool closeSession(bool skipEmpty, bool *saved);
    // The document is about to be replaced (AppController::projectReset is emitted before the
    // swap): the old project's session is saved and a new one starts once the new one is loaded.
    void onProjectReset();
    void onAboutToQuit();
    void setStatus(const QString &text);
    QJsonObject sessionSummary() const;
    // Styles made by the user and built-in ones they removed. Kept in QSettings, so a style exists
    // from the moment it is made, not only after a first session was saved in it.
    QStringList customCategories() const;
    QStringList hiddenCategories() const;

    AppController *m_app = nullptr;
    bool m_learning = false;
    bool m_alwaysLearn = false;
    bool m_sessionOpen = false;
    bool m_restartPending = false;
    QString m_lastError;
    QString m_category;
    QString m_status;
    QElapsedTimer m_clock;
    QDateTime m_startedAt;
    int m_lastIndex = 0;
    int m_edits = 0;
    int m_undos = 0;
    QString m_lastAction;
    QJsonObject m_actions;
    QJsonArray m_markers;
    QMetaObject::Connection m_historyConnection;
};

} // namespace dafin::style
