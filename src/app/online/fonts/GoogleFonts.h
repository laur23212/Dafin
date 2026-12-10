#pragma once

#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <memory>

class QJsonDocument;
class QNetworkAccessManager;
class QTemporaryDir;

namespace dafin::fonts {

// Dafin: Google Fonts, through Fontsource's open API (api.fontsource.org), which lists every
// family and serves its .ttf files from a CDN, so no key is needed. A family is installed into the
// same store as "Add font file…" (importUserFontFile), so it shows up in the font picker and works
// in exports like any font the user added.
//
// The list is fetched once per session. Parsing and picking are static so tests feed them stored
// answers.
class GoogleFonts : public QObject
{
    Q_OBJECT
public:
    struct Entry
    {
        QString id;       // "open-sans"
        QString family;   // "Open Sans"
        QString category; // "sans-serif"
        QList<int> weights;
        QStringList styles; // "normal", "italic"
        QString defSubset;  // usually "latin"
    };
    struct File
    {
        QString name; // "<id>-<weight>-<style>.ttf"
        QUrl url;
    };

    explicit GoogleFonts(QObject *parent = nullptr);

    // Starts fetching the list unless it is loaded or on its way.
    void ensureLoaded();
    bool loaded() const { return m_loaded; }
    // The family whose name the typed text names: an exact name first, then the shortest name that
    // starts with it. Empty id when there is none (or the list is not loaded yet).
    Entry match(const QString &typed) const;
    // Fetches the family's faces and installs them. Ends with installed() or failed().
    void install(const QString &typed);

    static QList<Entry> parseList(const QJsonDocument &doc);
    static Entry findMatch(const QList<Entry> &all, const QString &typed);
    // The family's regular weights worth installing (every weight it has, at most `maxFiles`
    // files; normal before italic, 400 and 700 first) from a /v1/fonts/<id> answer.
    static QList<File> chooseFiles(const QJsonDocument &detail, int maxFiles = 12);

signals:
    void listLoaded();
    void installed(const QStringList &families);
    void failed(const QString &message);

private:
    void fetchNext(const QString &family, const QList<File> &files, int index, const std::shared_ptr<QTemporaryDir> &dir,
                   const std::shared_ptr<QStringList> &done);

    QNetworkAccessManager *m_network = nullptr;
    QList<Entry> m_entries;
    bool m_loaded = false;
    bool m_loading = false;
    bool m_busy = false;
};

} // namespace dafin::fonts
