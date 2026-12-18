// Dafin: the AI chat window's saved conversations (ChatStore). Plain QtCore on a temporary folder:
// save and reopen, the list order, renaming, deleting, the cap, pictures not kept, bad ids and
// files refused, and calls left without a result closed before a chat is sent again.
#include "app/assistant/ChatStore.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>

using namespace dafin::assistant;

namespace {

SavedChat sampleChat(const QString &id, const QString &firstQuestion, const QDateTime &updated)
{
    SavedChat chat;
    chat.id = id;
    chat.updated = updated;
    chat.created = updated.addSecs(-60);
    chat.project = QStringLiteral("Bakery ad");
    chat.messages = {QVariantMap{{QStringLiteral("kind"), QStringLiteral("user")}, {QStringLiteral("text"), firstQuestion}},
                     QVariantMap{{QStringLiteral("kind"), QStringLiteral("step")},
                                 {QStringLiteral("text"), QStringLiteral("inspect")},
                                 {QStringLiteral("ok"), true}},
                     QVariantMap{{QStringLiteral("kind"), QStringLiteral("assistant")}, {QStringLiteral("text"), QStringLiteral("Done.")}}};
    ChatMessage user;
    user.role = ChatMessage::Role::User;
    user.text = firstQuestion;
    ChatMessage asks;
    asks.role = ChatMessage::Role::Assistant;
    asks.text = QStringLiteral("Let me look.");
    asks.toolCalls = {ToolCall{QStringLiteral("call-1"), QStringLiteral("capture"), QJsonObject{{QStringLiteral("at"), 1.5}}}};
    ChatMessage result;
    result.role = ChatMessage::Role::Tool;
    result.toolCallId = QStringLiteral("call-1");
    result.toolName = QStringLiteral("capture");
    result.text = QStringLiteral("{\"ok\":true}");
    result.images = {ImagePart{QStringLiteral("image/jpeg"), QStringLiteral("AAAA")}};
    ChatMessage answer;
    answer.role = ChatMessage::Role::Assistant;
    answer.text = QStringLiteral("Done.");
    chat.history = {user, asks, result, answer};
    return chat;
}

} // namespace

class TestChatStore : public QObject
{
    Q_OBJECT

private slots:
    void roundTripKeepsTheConversation()
    {
        QTemporaryDir dir;
        ChatStore store(dir.path());
        const QDateTime t = QDateTime(QDate(2026, 12, 18), QTime(10, 0), QTimeZone::UTC);
        QVERIFY(store.save(sampleChat(QStringLiteral("a1"), QStringLiteral("Cut the silences"), t)));

        const auto loaded = store.load(QStringLiteral("a1"));
        QVERIFY(loaded.has_value());
        QCOMPARE(loaded->title, QStringLiteral("Cut the silences"));
        QCOMPARE(loaded->project, QStringLiteral("Bakery ad"));
        QCOMPARE(loaded->updated, t);
        QCOMPARE(loaded->messages.size(), 3);
        QCOMPARE(loaded->messages.at(1).toMap().value(QStringLiteral("ok")).toBool(), true);
        QCOMPARE(loaded->history.size(), 4);
        QCOMPARE(loaded->history.at(1).toolCalls.size(), 1);
        QCOMPARE(loaded->history.at(1).toolCalls.first().args.value(QStringLiteral("at")).toDouble(), 1.5);
        QCOMPARE(loaded->history.at(2).toolCallId, QStringLiteral("call-1"));
    }

    void picturesAreNotKept()
    {
        QTemporaryDir dir;
        ChatStore store(dir.path());
        QVERIFY(store.save(sampleChat(QStringLiteral("p1"), QStringLiteral("Look"), QDateTime::currentDateTimeUtc())));
        QFile file(QDir(dir.path()).filePath(QStringLiteral("p1.json")));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray bytes = file.readAll();
        QVERIFY(!bytes.contains("AAAA"));
        QVERIFY(bytes.contains("imagesDropped"));

        const auto loaded = store.load(QStringLiteral("p1"));
        QVERIFY(loaded.has_value());
        QVERIFY(loaded->history.at(2).images.isEmpty());
        QVERIFY(loaded->history.at(2).text.contains(QStringLiteral("not kept")));
    }

    void listIsNewestFirstAndRenameKeepsThePlace()
    {
        QTemporaryDir dir;
        ChatStore store(dir.path());
        const QDateTime t = QDateTime::currentDateTimeUtc();
        QVERIFY(store.save(sampleChat(QStringLiteral("old"), QStringLiteral("First"), t.addSecs(-100))));
        QVERIFY(store.save(sampleChat(QStringLiteral("new"), QStringLiteral("Second"), t)));
        QVariantList rows = store.list();
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows.at(0).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("new"));
        QCOMPARE(rows.at(0).toMap().value(QStringLiteral("count")).toInt(), 3);

        QVERIFY(store.rename(QStringLiteral("old"), QStringLiteral("  Bakery   ideas ")));
        rows = store.list();
        QCOMPARE(rows.at(1).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("old"));
        QCOMPARE(rows.at(1).toMap().value(QStringLiteral("title")).toString(), QStringLiteral("Bakery ideas"));
        QVERIFY(!store.rename(QStringLiteral("old"), QStringLiteral("   ")));
    }

    void removeDeletesFileAndRow()
    {
        QTemporaryDir dir;
        ChatStore store(dir.path());
        QVERIFY(store.save(sampleChat(QStringLiteral("x1"), QStringLiteral("Hi"), QDateTime::currentDateTimeUtc())));
        QVERIFY(store.remove(QStringLiteral("x1")));
        QVERIFY(store.list().isEmpty());
        QVERIFY(!QFile::exists(QDir(dir.path()).filePath(QStringLiteral("x1.json"))));
        QVERIFY(!store.remove(QStringLiteral("x1")));
    }

    void indexIsRebuiltWhenMissing()
    {
        QTemporaryDir dir;
        ChatStore store(dir.path());
        QVERIFY(store.save(sampleChat(QStringLiteral("r1"), QStringLiteral("One"), QDateTime::currentDateTimeUtc())));
        QVERIFY(QFile::remove(QDir(dir.path()).filePath(QStringLiteral("index.json"))));
        const QVariantList rows = store.list();
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().toMap().value(QStringLiteral("title")).toString(), QStringLiteral("One"));
    }

    void oldestChatsBeyondTheCapAreDeleted()
    {
        QTemporaryDir dir;
        ChatStore store(dir.path());
        const QDateTime t = QDateTime::currentDateTimeUtc();
        for (int i = 0; i <= ChatStore::kMaxChats; ++i)
            QVERIFY(store.save(sampleChat(QStringLiteral("c%1").arg(i), QStringLiteral("Q"), t.addSecs(i))));
        QCOMPARE(store.list().size(), ChatStore::kMaxChats);
        QVERIFY(!QFile::exists(QDir(dir.path()).filePath(QStringLiteral("c0.json"))));
        QVERIFY(QFile::exists(QDir(dir.path()).filePath(QStringLiteral("c1.json"))));
    }

    void badIdsAndFilesAreRefused()
    {
        QTemporaryDir dir;
        ChatStore store(dir.path());
        QVERIFY(!ChatStore::validId(QStringLiteral("../evil")));
        QVERIFY(!ChatStore::validId(QString()));
        QVERIFY(ChatStore::validId(ChatStore::newId()));
        QVERIFY(!store.save(sampleChat(QStringLiteral("a/b"), QStringLiteral("Q"), QDateTime::currentDateTimeUtc())));
        QVERIFY(!store.load(QStringLiteral("..")).has_value());

        // A file whose id does not match its name, and one that is not a chat.
        QFile wrong(QDir(dir.path()).filePath(QStringLiteral("w1.json")));
        QVERIFY(wrong.open(QIODevice::WriteOnly));
        wrong.write(QJsonDocument(ChatStore::toJson(sampleChat(QStringLiteral("other"), QStringLiteral("Q"),
                                                               QDateTime::currentDateTimeUtc())))
                        .toJson());
        wrong.close();
        QVERIFY(!store.load(QStringLiteral("w1")).has_value());
        QFile junk(QDir(dir.path()).filePath(QStringLiteral("j1.json")));
        QVERIFY(junk.open(QIODevice::WriteOnly));
        junk.write("{\"format\":\"something else\"}");
        junk.close();
        QVERIFY(!store.load(QStringLiteral("j1")).has_value());
    }

    void disabledStoreKeepsNothing()
    {
        ChatStore store{QString()};
        QVERIFY(!store.enabled());
        QVERIFY(!store.save(sampleChat(QStringLiteral("a1"), QStringLiteral("Q"), QDateTime::currentDateTimeUtc())));
        QVERIFY(store.list().isEmpty());
    }

    void titleIsTheFirstQuestionShortened()
    {
        const QString long1 = QString(100, QLatin1Char('a'));
        const QVariantList rows{QVariantMap{{QStringLiteral("kind"), QStringLiteral("info")}, {QStringLiteral("text"), QStringLiteral("x")}},
                                QVariantMap{{QStringLiteral("kind"), QStringLiteral("user")}, {QStringLiteral("text"), long1}}};
        const QString title = ChatStore::titleFor(rows);
        QCOMPARE(title.size(), ChatStore::kTitleChars);
        QVERIFY(title.endsWith(QChar(0x2026)));
        QCOMPARE(ChatStore::titleFor({}), QStringLiteral("New chat"));
    }

    void danglingCallsGetAResult()
    {
        ChatMessage asks;
        asks.role = ChatMessage::Role::Assistant;
        asks.toolCalls = {ToolCall{QStringLiteral("q1"), QStringLiteral("ask_user"), {}},
                          ToolCall{QStringLiteral("q2"), QStringLiteral("inspect"), {}}};
        ChatMessage answered;
        answered.role = ChatMessage::Role::Tool;
        answered.toolCallId = QStringLiteral("q2");
        answered.toolName = QStringLiteral("inspect");
        const QList<ChatMessage> closed = ChatStore::closeDanglingCalls({asks, answered});
        QCOMPARE(closed.size(), 3);
        QCOMPARE(closed.at(1).toolCallId, QStringLiteral("q2"));
        QCOMPARE(closed.at(2).toolCallId, QStringLiteral("q1"));
        QVERIFY(closed.at(2).isError);

        // A complete history is left as it is.
        const QList<ChatMessage> complete = ChatStore::closeDanglingCalls(closed);
        QCOMPARE(complete.size(), 3);
    }
};

QTEST_GUILESS_MAIN(TestChatStore)
#include "tst_chatstore.moc"
