// Dafin: the editable texts of Scene Titles (core/scene/SceneTextSlots): which fields each shipped
// scene offers, where a key's token sits in its shortcut, the caret index under a click, and that an
// edit writes the right param (fixed words become a param of the clip's own copy). No Skia needed.

#include "core/scene/SceneKeycaps.h"
#include "core/scene/SceneTextSlots.h"
#include "core/scene/SceneTitle.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtTest>

using namespace drift::scene;

namespace {

QString scenesDir()
{
    return QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/scenes");
}

QJsonObject readScene(const QString &name)
{
    QFile f(QDir(scenesDir()).filePath(name));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

QStringList slotIds(const QList<TextSlot> &fields)
{
    QStringList ids;
    for (const TextSlot &s : fields)
        ids << s.id;
    return ids;
}

const TextSlot *slotById(const QList<TextSlot> &fields, const QString &id)
{
    for (const TextSlot &s : fields)
        if (s.id == id)
            return &s;
    return nullptr;
}

} // namespace

class TestSceneTextSlots : public QObject
{
    Q_OBJECT

private slots:
    void tokenSpansFollowTheGrammar_data()
    {
        QTest::addColumn<QString>("shortcut");
        QTest::addColumn<QStringList>("tokens");
        QTest::newRow("chord") << "Ctrl+Shift+S" << QStringList{"Ctrl", "Shift", "S"};
        QTest::newRow("single") << "F2" << QStringList{"F2"};
        QTest::newRow("spaces") << "  Ctrl + C  " << QStringList{"Ctrl", "C"};
        QTest::newRow("then") << "Ctrl+K THEN Ctrl+C" << QStringList{"Ctrl", "K", "Ctrl", "C"};
        QTest::newRow("or") << "Cmd+Q or Alt+F4" << QStringList{"Cmd", "Q", "Alt", "F4"};
        QTest::newRow("both") << "Ctrl+K THEN S OR F12" << QStringList{"Ctrl", "K", "S", "F12"};
        QTest::newRow("custom") << "Ctrl+custom:Layer" << QStringList{"Ctrl", "custom:Layer"};
        QTest::newRow("empty key") << "Ctrl++" << QStringList{};
        QTest::newRow("empty") << "" << QStringList{};
    }
    void tokenSpansFollowTheGrammar()
    {
        QFETCH(QString, shortcut);
        QFETCH(QStringList, tokens);
        const QList<QPair<int, int>> spans = shortcutTokenSpans(shortcut);
        QStringList got;
        for (const auto &s : spans)
            got << shortcut.mid(s.first, s.second - s.first);
        QCOMPARE(got, tokens);
        // Same keys, same order as the generator's parser.
        if (const auto parsed = keycaps::parseShortcut(shortcut)) {
            QStringList flat;
            for (const auto &alt : *parsed)
                for (const QStringList &chord : alt)
                    flat << chord;
            QCOMPARE(got, flat);
        }
    }

    void caretIndexIsTheNearestBoundary()
    {
        const QString text = QStringLiteral("abc");
        const QVector<double> b{0, 10, 20, 30};
        QCOMPARE(caretIndexAt(b, text, -5), 0);
        QCOMPARE(caretIndexAt(b, text, 4.9), 0);
        QCOMPARE(caretIndexAt(b, text, 5.1), 1);
        QCOMPARE(caretIndexAt(b, text, 16), 2);
        QCOMPARE(caretIndexAt(b, text, 26), 3);
        QCOMPARE(caretIndexAt(b, text, 500), 3);
        QCOMPARE(caretIndexAt({0, 10}, text, 3), -1); // bounds that do not fit the text
        // Never between the two halves of a surrogate pair (an emoji is one caret step).
        const QString emoji = QStringLiteral("a") + QString::fromUcs4(U"\U0001F600") + QStringLiteral("b");
        QCOMPARE(emoji.size(), 4);
        const QVector<double> eb{0, 10, 10, 30, 40};
        QCOMPARE(caretIndexAt(eb, emoji, 11), 1);
        QCOMPARE(caretIndexAt(eb, emoji, 25), 3);
    }

    void evenBoundsStepPerCodePoint()
    {
        QCOMPARE(evenBounds(0, 30, QStringLiteral("abc")), (QVector<double>{0, 10, 20, 30}));
        const QString emoji = QString::fromUcs4(U"\U0001F600") + QStringLiteral("b");
        QCOMPARE(evenBounds(0, 20, emoji), (QVector<double>{0, 0, 10, 20}));
        QCOMPARE(evenBounds(5, 5, QString()), (QVector<double>{5}));
    }

    void wordAtFindsTheWord()
    {
        const QString t = QStringLiteral("Save as copy");
        QCOMPARE(wordAt(t, 1), qMakePair(0, 4));
        QCOMPARE(wordAt(t, 4), qMakePair(0, 4)); // just after a word: that word
        QCOMPARE(wordAt(t, 6), qMakePair(5, 7));
        QCOMPARE(wordAt(t, 12), qMakePair(8, 12));
    }

    // The fields of one keyboard-shortcut title: its words, the label over the keys, every key.
    void shortcutTitleFields()
    {
        const QJsonObject doc = readScene(QStringLiteral("T02_two-key-chord.scene.json"));
        QString error;
        const std::optional<Scene> sc = loadScene(doc, {}, &error);
        QVERIFY2(sc, qPrintable(error));
        const QList<TextSlot> fields = textSlots(*sc);
        const QStringList ids = slotIds(fields);
        for (const char *id : {"t:eyebrow", "t:title", "t:keysWindowsLabel", "t:footer"})
            QVERIFY2(ids.contains(QLatin1String(id)), qPrintable(ids.join(QLatin1Char(' '))));
        QCOMPARE(slotById(fields, QStringLiteral("t:title"))->kind, QStringLiteral("param"));
        QCOMPARE(slotById(fields, QStringLiteral("t:title"))->value, QStringLiteral("Copy"));
        QVERIFY(slotById(fields, QStringLiteral("t:title"))->direct);
        QCOMPARE(slotById(fields, QStringLiteral("t:keysWindowsLabel"))->kind, QStringLiteral("literal"));
        QCOMPARE(slotById(fields, QStringLiteral("t:keysWindowsLabel"))->value, QStringLiteral("WINDOWS"));
        QStringList keys;
        for (const TextSlot &s : fields)
            if (s.kind == QLatin1String("key")) {
                keys << s.value;
                QCOMPARE(s.paramId, QStringLiteral("shortcut"));
                QVERIFY(sc->actor(s.actorId));
            }
        QCOMPARE(keys, (QStringList{"Ctrl", "C"}));
    }

    void editingAKeyRewritesItsToken()
    {
        const QJsonObject doc = readScene(QStringLiteral("T02_two-key-chord.scene.json"));
        const std::optional<Scene> sc = loadScene(doc);
        QVERIFY(sc);
        QString keyId;
        for (const TextSlot &s : textSlots(*sc))
            if (s.kind == QLatin1String("key") && s.value == QLatin1String("C"))
                keyId = s.id;
        QVERIFY(!keyId.isEmpty());
        QString error;
        const std::optional<TextSlotEdit> e = applyTextSlot(doc, {}, keyId, QStringLiteral("V"), &error);
        QVERIFY2(e, qPrintable(error));
        QCOMPARE(e->doc, doc); // a param: the design is untouched
        QCOMPARE(e->params.value(QStringLiteral("shortcut")).toString(), QStringLiteral("Ctrl+V"));
        // The same key, edited again, keeps its place.
        const std::optional<TextSlotEdit> again = applyTextSlot(e->doc, e->params, keyId, QStringLiteral("Shift"), &error);
        QVERIFY2(again, qPrintable(error));
        QCOMPARE(again->params.value(QStringLiteral("shortcut")).toString(), QStringLiteral("Ctrl+Shift"));
        // An empty key would not parse: refused with the generator's message, nothing changes.
        QVERIFY(!applyTextSlot(doc, {}, keyId, QString(), &error));
        QVERIFY(error.contains(QStringLiteral("keycaps")));
    }

    void editingFixedWordsMakesThemAParam()
    {
        const QJsonObject doc = readScene(QStringLiteral("T02_two-key-chord.scene.json"));
        QString error;
        const std::optional<TextSlotEdit> e =
            applyTextSlot(doc, {}, QStringLiteral("t:keysWindowsLabel"), QStringLiteral("LINUX"), &error);
        QVERIFY2(e, qPrintable(error));
        const std::optional<Scene> sc = loadScene(e->doc, e->params, &error);
        QVERIFY2(sc, qPrintable(error));
        QCOMPARE(sc->actor(QStringLiteral("keysWindowsLabel"))->text, QStringLiteral("LINUX"));
        // Same slot id afterwards, now a param whose default is the scene's own words.
        const std::optional<TextSlot> s = findTextSlot(*sc, QStringLiteral("t:keysWindowsLabel"));
        QVERIFY(s);
        QCOMPARE(s->kind, QStringLiteral("param"));
        QCOMPARE(s->value, QStringLiteral("LINUX"));
        bool found = false;
        for (const ParamSpec &p : sc->params)
            if (p.id == s->paramId) {
                found = true;
                QCOMPARE(p.defaultValue.toString(), QStringLiteral("WINDOWS"));
            }
        QVERIFY(found);
        // A second edit writes the param, without promoting again.
        const std::optional<TextSlotEdit> e2 =
            applyTextSlot(e->doc, e->params, QStringLiteral("t:keysWindowsLabel"), QStringLiteral("MAC"), &error);
        QVERIFY2(e2, qPrintable(error));
        QCOMPARE(e2->doc, e->doc);
        QCOMPARE(e2->params.value(s->paramId).toString(), QStringLiteral("MAC"));
    }

    // Every shipped scene: each visible text has a field (or is drawn from a param the inspector
    // shows), every key has one, and writing each field back loads.
    void everyShippedSceneHasItsFields()
    {
        const QStringList files = QDir(scenesDir()).entryList({QStringLiteral("*.scene.json")}, QDir::Files);
        QVERIFY(files.size() > 100);
        int loaded = 0, withKeys = 0;
        for (const QString &file : files) {
            const QJsonObject doc = readScene(file);
            const std::optional<Scene> sc = loadScene(doc);
            if (!sc)
                continue; // a scene the native loader refuses on purpose (docs/scene-titles.md)
            ++loaded;
            const QList<TextSlot> fields = textSlots(*sc);
            QSet<QString> drawn;
            int keySlots = 0;
            for (const TextSlot &s : fields) {
                for (const QString &a : s.drawn)
                    drawn.insert(a);
                keySlots += s.kind == QLatin1String("key");
                QVERIFY2(sc->actor(s.actorId), qPrintable(file + QLatin1Char(' ') + s.id));
                QString error;
                const std::optional<TextSlotEdit> e = applyTextSlot(doc, {}, s.id, s.value, &error);
                QVERIFY2(e, qPrintable(file + QLatin1Char(' ') + s.id + QStringLiteral(": ") + error));
                const std::optional<Scene> again = loadScene(e->doc, e->params);
                QVERIFY(again);
                QCOMPARE(slotIds(textSlots(*again)), slotIds(fields)); // ids are stable across an edit
            }
            int keys = 0;
            if (sc->keycaps) {
                for (const KeycapsPlan::Block &b : sc->keycaps->blocks)
                    for (const auto &alt : b.alts)
                        for (const KeycapsPlan::Chord &c : alt)
                            keys += int(c.keys.size());
            }
            QCOMPARE(keySlots, keys);
            withKeys += keys > 0;
            for (const Actor &a : sc->actors) {
                if (a.type != QLatin1String("text") || a.hidden || a.text.trimmed().isEmpty() || a.hasCounter
                    || !a.keycapsBlock.isEmpty() || drawn.contains(a.id))
                    continue;
                // Not a field of its own: a repeat's copies or a text of number params only, both
                // set in the inspector by the params they read.
                QJsonObject probe = doc;
                QVERIFY2(!QJsonDocument(probe).toJson().contains(QStringLiteral("\"id\": \"%1\"").arg(a.id).toUtf8())
                             || a.text.contains(QRegularExpression(QStringLiteral("\\d"))),
                         qPrintable(file + QStringLiteral(": text '%1' (%2) has no field").arg(a.id, a.text)));
            }
        }
        QVERIFY(loaded > 100);
        QVERIFY(withKeys >= 29); // the Keyboard Shortcuts titles
    }
};

QTEST_GUILESS_MAIN(TestSceneTextSlots)
#include "tst_scenetextslots.moc"
