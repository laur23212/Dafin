#include <QtTest>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include "core/text/TitleIndex.h"

using namespace drift;

namespace {

QByteArray readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

QString source(const char *relative)
{
    return QDir(QStringLiteral(DAFIN_SOURCE_DIR)).filePath(QString::fromLatin1(relative));
}

QJsonObject readJson(const QString &path)
{
    return QJsonDocument::fromJson(readFile(path)).object();
}

struct Item
{
    QString id;
    QString name;
    QStringList tags;
    QString extra;
};

// The ids of the best matches, best first, the way the Titles panel ranks them.
QStringList rank(const QList<Item> &items, const QString &query)
{
    const QStringList words = titleQueryWords(query);
    QList<QPair<int, int>> scored; // score, original position
    for (int i = 0; i < items.size(); ++i) {
        const int s = titleMatchScore(words, items[i].name, items[i].tags, items[i].extra);
        if (s > 0)
            scored.append({s, i});
    }
    std::stable_sort(scored.begin(), scored.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    QStringList out;
    for (const auto &s : scored)
        out << items[s.second].id;
    return out;
}

} // namespace

class TitleIndexTest : public QObject
{
    Q_OBJECT

    TitleIndex m_index;
    QList<Item> m_builtin; // every bundled title with its index tags

private slots:
    void initTestCase()
    {
        QString error;
        QVERIFY2(m_index.load(readFile(source("presets/title-index.json")), &error), qPrintable(error));
        QVERIFY(m_index.categories().size() >= 10);
        const QDir styles(source("presets/text-styles"));
        for (const QString &f : styles.entryList({QStringLiteral("*.json")}, QDir::Files)) {
            const QJsonObject o = readJson(styles.filePath(f));
            const QString id = o.value(QStringLiteral("id")).toString();
            m_builtin.append({id, o.value(QStringLiteral("label")).toString(), m_index.tagsFor(id),
                              o.value(QStringLiteral("description")).toString()});
        }
        const QDir scenes(source("tools/scene-ref/scenes"));
        for (const QString &f : scenes.entryList({QStringLiteral("*.scene.json")}, QDir::Files)) {
            const QJsonObject o = readJson(scenes.filePath(f));
            const QString id = o.value(QStringLiteral("id")).toString();
            m_builtin.append({id, o.value(QStringLiteral("label")).toString(), m_index.tagsFor(id), {}});
        }
        // Drift's text packs are C++ (buildPresets in TextStyle.cpp): read their ids from there.
        const QString cpp = QString::fromUtf8(readFile(source("src/core/text/TextStyle.cpp")));
        const qsizetype from = cpp.indexOf(QLatin1String("QList<TextPreset> buildPresets()"));
        const qsizetype to = cpp.indexOf(QLatin1String("const QList<TextPreset> &textPresets()"));
        QVERIFY(from > 0 && to > from);
        static const QRegularExpression add(QStringLiteral("add\\(\"([^\"]+)\", \"([^\"]+)\""));
        auto it = add.globalMatch(cpp.mid(from, to - from));
        int packs = 0;
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            m_builtin.append({m.captured(1), m.captured(2), m_index.tagsFor(m.captured(1)), {}});
            ++packs;
        }
        QVERIFY(packs >= 30);
        QVERIFY(m_builtin.size() > 400);
    }

    // Every bundled title has an entry, in a category the panel knows, with tags to search by.
    // A new title without one: python3 tools/titles/build_title_index.py
    void everyBuiltinTitleIsIndexed()
    {
        for (const Item &t : std::as_const(m_builtin)) {
            QVERIFY2(m_index.contains(t.id), qPrintable(QStringLiteral("no index entry for %1").arg(t.id)));
            const QString cat = m_index.categoryFor(t.id);
            QVERIFY2(m_index.isCategory(cat), qPrintable(QStringLiteral("%1: unknown category %2").arg(t.id, cat)));
            QVERIFY2(t.tags.size() >= 5, qPrintable(QStringLiteral("%1 has too few tags").arg(t.id)));
        }
    }

    // A title with no entry of its own (installed later) goes by its own category field.
    void unknownTitlesUseTheCategoryMap()
    {
        QCOMPARE(m_index.categoryFor(QStringLiteral("someone.new-title"), QStringLiteral("lower-thirds")),
                 QStringLiteral("lower-thirds"));
        QCOMPARE(m_index.categoryFor(QStringLiteral("someone.new-scene"), QStringLiteral("Keyboard Shortcuts")),
                 QStringLiteral("shortcuts"));
        QCOMPARE(m_index.categoryFor(QStringLiteral("someone.other"), QStringLiteral("no-such-category")), QString());
        // the map only points at real categories
        const QJsonObject map = readJson(source("presets/title-index.json")).value(QStringLiteral("categoryMap")).toObject();
        for (auto it = map.begin(); it != map.end(); ++it)
            QVERIFY2(m_index.isCategory(it.value().toString()), qPrintable(it.key()));
    }

    void nameMatchesComeBeforeTagMatches()
    {
        const QList<Item> items{
            {QStringLiteral("tagged"), QStringLiteral("Desert Poster"), {QStringLiteral("neon"), QStringLiteral("glow")}, {}},
            {QStringLiteral("named"), QStringLiteral("Neon Nights"), {QStringLiteral("blue")}, {}},
            {QStringLiteral("word-start"), QStringLiteral("Neonlight Card"), {}, {}},
            {QStringLiteral("described"), QStringLiteral("Plain"), {}, QStringLiteral("A soft neon halo")},
            {QStringLiteral("none"), QStringLiteral("Clean Minimal"), {QStringLiteral("white")}, {}},
        };
        QCOMPARE(rank(items, QStringLiteral("neon")),
                 (QStringList{QStringLiteral("named"), QStringLiteral("word-start"), QStringLiteral("tagged"),
                              QStringLiteral("described")}));
    }

    void everyWordMustMatchAndPartsAreEnough()
    {
        const QList<Item> items{
            {QStringLiteral("west"), QStringLiteral("Frontier Card"),
             {QStringLiteral("yellow"), QStringLiteral("brown"), QStringLiteral("wild west"), QStringLiteral("cowboy")}, {}},
            {QStringLiteral("yellow-only"), QStringLiteral("Sun Pop"), {QStringLiteral("yellow")}, {}},
            {QStringLiteral("cowboy-only"), QStringLiteral("Ranch"), {QStringLiteral("cowboy")}, {}},
        };
        // "text" is a filler word; yellow and cowboy must both be found
        QCOMPARE(rank(items, QStringLiteral("yellow cowboy text")), QStringList{QStringLiteral("west")});
        QCOMPARE(rank(items, QStringLiteral("yel cowb")), QStringList{QStringLiteral("west")}); // word starts
        QCOMPARE(rank(items, QStringLiteral("wild west")), QStringList{QStringLiteral("west")});
        QCOMPARE(rank(items, QStringLiteral("ellow")).size(), 2); // inside a word, 3+ letters
        QVERIFY(rank(items, QStringLiteral("purple")).isEmpty());
        QVERIFY(rank(items, QStringLiteral("")).isEmpty());
    }

    void spellingIsForgiving()
    {
        const QList<Item> items{{QStringLiteral("t"), QStringLiteral("Grey Box Title"), {QStringLiteral("colorful")}, {}},
                                {QStringLiteral("r"), QStringLiteral("Șapte Zile"), {}, {}}};
        QCOMPARE(rank(items, QStringLiteral("gray boxes")), QStringList{QStringLiteral("t")});
        QCOMPARE(rank(items, QStringLiteral("colourful")), QStringList{QStringLiteral("t")});
        QCOMPARE(rank(items, QStringLiteral("sapte")), QStringList{QStringLiteral("r")});
        QCOMPARE(rank(items, QStringLiteral("title")), QStringList{QStringLiteral("t")}); // only filler: kept
    }

    // The bundled tags at work: words that are in no title's name still find the right titles.
    void bundledTagsFindTitlesByLook()
    {
        const QStringList neon = rank(m_builtin, QStringLiteral("neon"));
        QVERIFY(!neon.isEmpty());
        QCOMPARE(neon.first(), QStringLiteral("neon")); // the pack named Neon leads
        const QStringList gold = rank(m_builtin, QStringLiteral("gold serif"));
        QVERIFY(gold.contains(QStringLiteral("chatgpt.cinematic-reveal")));
        QVERIFY(gold.contains(QStringLiteral("gold-luxe")));
        const QStringList mac = rank(m_builtin, QStringLiteral("keyboard mac"));
        QVERIFY(mac.size() >= 3);
        for (const QString &id : mac)
            QCOMPARE(m_index.categoryFor(id), QStringLiteral("shortcuts"));
        const QStringList western = rank(m_builtin, QStringLiteral("yellow cowboy text"));
        QVERIFY(!western.isEmpty());
        for (const QString &id : western)
            QVERIFY(m_index.tagsFor(id).contains(QStringLiteral("western")));
    }
};

QTEST_GUILESS_MAIN(TitleIndexTest)
#include "tst_titleindex.moc"
