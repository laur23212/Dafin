// Dafin: Google Fonts (Fontsource) answers -> families and the .ttf files to fetch. No network.
#include "app/online/fonts/GoogleFonts.h"

#include <QJsonDocument>
#include <QtTest>

#include "tst_googlefonts_fixtures.h"

using dafin::fonts::GoogleFonts;

// GoogleFonts installs through the font store, which this test does not link.
QStringList importUserFontFile(const QString &, QString *) { return {}; }

class TstGoogleFonts : public QObject
{
    Q_OBJECT
private slots:
    void listKeepsGoogleFamilies()
    {
        const auto all = GoogleFonts::parseList(QJsonDocument::fromJson(kJson0));
        QCOMPARE(all.size(), 2);
        QCOMPARE(GoogleFonts::findMatch(all, QStringLiteral("open sans")).id, QStringLiteral("open-sans"));
        QCOMPARE(GoogleFonts::findMatch(all, QStringLiteral("open")).id, QStringLiteral("open-sans")); // shortest prefix match
        QCOMPARE(GoogleFonts::findMatch(all, QStringLiteral("Open Sans C")).id, QStringLiteral("open-sans-condensed"));
        QVERIFY(GoogleFonts::findMatch(all, QStringLiteral("nope")).id.isEmpty());
        QVERIFY(GoogleFonts::findMatch(all, QString()).id.isEmpty());
    }

    void chooseFilesPrefersCommonWeights()
    {
        const auto files = GoogleFonts::chooseFiles(QJsonDocument::fromJson(kJson1), 3);
        QCOMPARE(files.size(), 3);
        QCOMPARE(files.at(0).name, QStringLiteral("abel-400-normal.ttf"));
        QCOMPARE(files.at(1).name, QStringLiteral("abel-700-normal.ttf"));
        QCOMPARE(files.at(2).name, QStringLiteral("abel-300-normal.ttf")); // upright first, then the italic
        QVERIFY(GoogleFonts::chooseFiles(QJsonDocument::fromJson("{}")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TstGoogleFonts)
#include "tst_googlefonts.moc"
