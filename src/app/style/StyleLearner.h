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
// computer: the summary goes into the style folder (StyleStore), where the user and, over MCP, an
// AI they have connected can read it. Only edits are noted, never media, names or paths.
class StyleLearner : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool learning READ learning NOTIFY learningChanged)
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY categoryChanged)
    Q_PROPERTY(QStringList categories READ categories NOTIFY categoriesChanged)
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(bool hasProfiles READ hasProfiles NOTIFY categoriesChanged)
    Q_PROPERTY(int sessionEdits READ sessionEdits NOTIFY sessionChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    explicit StyleLearner(AppController *app, QObject *parent = nullptr);

    bool learning() const { return m_learning; }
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

signals:
    void learningChanged();
    void categoryChanged();
    void categoriesChanged();
    void folderChanged();
    void sessionChanged();
    void statusChanged();

private:
    void onHistoryChanged();
    void setStatus(const QString &text);
    QJsonObject sessionSummary() const;

    AppController *m_app = nullptr;
    bool m_learning = false;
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
