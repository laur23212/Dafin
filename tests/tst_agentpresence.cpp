// Dafin: which outside assistants count as connected (AgentPresence), with the clock passed in:
// introduced assistants, traffic keeping them listed, the quiet spell, access off, an assistant
// that never introduced itself, and the names shown for the common ones.
#include "app/mcp/AgentPresence.h"

#include <QVariantMap>
#include <QtTest>

using drift::mcp::AgentPresence;

class TestAgentPresence : public QObject
{
    Q_OBJECT

private slots:
    void introducedAssistantIsListed()
    {
        AgentPresence p;
        QVERIFY(p.agents(1000, true).isEmpty());
        p.clientSeen(QStringLiteral("claude-code"), QStringLiteral("2.1"), 1000);
        const QVariantList list = p.agents(2000, true);
        QCOMPARE(list.size(), 1);
        const QVariantMap a = list.first().toMap();
        QCOMPARE(a.value(QStringLiteral("label")).toString(), QStringLiteral("Claude Code"));
        QCOMPARE(a.value(QStringLiteral("id")).toString(), QStringLiteral("mcp:claude-code"));
        QCOMPARE(a.value(QStringLiteral("version")).toString(), QStringLiteral("2.1"));
        QVERIFY(p.anyConnected(2000, true));
    }

    void nothingWhileAccessIsOff()
    {
        AgentPresence p;
        p.clientSeen(QStringLiteral("codex-mcp-client"), {}, 1000);
        QVERIFY(p.agents(1000, false).isEmpty());
        QVERIFY(!p.anyConnected(1000, false));
    }

    void quietSpellDropsAndTrafficKeeps()
    {
        AgentPresence p;
        p.clientSeen(QStringLiteral("cursor-vscode"), {}, 0);
        const qint64 quiet = AgentPresence::kQuietMs;
        QVERIFY(p.anyConnected(quiet - 1, true));
        QVERIFY(!p.anyConnected(quiet, true));

        AgentPresence q;
        q.clientSeen(QStringLiteral("cursor-vscode"), {}, 0);
        q.activity(quiet - 10);
        QVERIFY(q.anyConnected(quiet + 1000, true));
        QVERIFY(!q.anyConnected(2 * quiet, true));
    }

    void newestFirstAndReintroductionMovesUp()
    {
        AgentPresence p;
        p.clientSeen(QStringLiteral("claude-code"), {}, 100);
        p.clientSeen(QStringLiteral("openai-mcp"), {}, 200);
        QVariantList list = p.agents(300, true);
        QCOMPARE(list.size(), 2);
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("label")).toString(), QStringLiteral("ChatGPT"));
        p.clientSeen(QStringLiteral("claude-code"), {}, 400);
        list = p.agents(500, true);
        QCOMPARE(list.size(), 2);
        QCOMPARE(list.at(0).toMap().value(QStringLiteral("label")).toString(), QStringLiteral("Claude Code"));
    }

    void clearForgetsEveryone()
    {
        AgentPresence p;
        p.clientSeen(QStringLiteral("claude-code"), {}, 100);
        p.activity(150);
        p.clear();
        QVERIFY(p.agents(200, true).isEmpty());
    }

    void unintroducedTrafficIsOneUnnamedAgent()
    {
        AgentPresence p;
        p.activity(1000);
        const QVariantList list = p.agents(2000, true);
        QCOMPARE(list.size(), 1);
        QCOMPARE(list.first().toMap().value(QStringLiteral("label")).toString(), QStringLiteral("AI agent"));
        QVERIFY(p.agents(1000 + AgentPresence::kQuietMs, true).isEmpty());
    }

    void labels()
    {
        QCOMPARE(AgentPresence::labelFor(QStringLiteral("claude-code")), QStringLiteral("Claude Code"));
        QCOMPARE(AgentPresence::labelFor(QStringLiteral("claude-ai")), QStringLiteral("Claude"));
        QCOMPARE(AgentPresence::labelFor(QStringLiteral("codex-mcp-client")), QStringLiteral("Codex"));
        QCOMPARE(AgentPresence::labelFor(QStringLiteral("Cursor")), QStringLiteral("Cursor"));
        QCOMPARE(AgentPresence::labelFor(QStringLiteral("openai-mcp")), QStringLiteral("ChatGPT"));
        QCOMPARE(AgentPresence::labelFor(QString()), QStringLiteral("AI agent"));
        QCOMPARE(AgentPresence::labelFor(QStringLiteral("my-tool")), QStringLiteral("my-tool"));
    }
};

QTEST_GUILESS_MAIN(TestAgentPresence)
#include "tst_agentpresence.moc"
