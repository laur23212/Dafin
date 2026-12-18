#pragma once

#include <QList>
#include <QString>
#include <QVariantList>

namespace drift::mcp {

// Dafin: which outside assistants (Claude Code, Codex, Cursor, ChatGPT…) count as connected to
// Agent access right now, for the chat button and the chat window's assistant list.
//
// MCP over HTTP keeps no open connection, so "connected" is worked out from what arrives: an
// assistant introduces itself in `initialize` (clientInfo.name), and every tool call is traffic.
// An assistant counts as connected while the server runs and less than kQuietMs has passed since
// its own initialize or since the last tool call of any assistant. Tool calls do not say which
// assistant sent them, so with two connected at once, traffic from one keeps both listed; after
// kQuietMs without any traffic, both drop. Plain QtCore, clock passed in: tst_agentpresence.
class AgentPresence
{
public:
    static constexpr qint64 kQuietMs = 15 * 60 * 1000;
    static constexpr int kMaxClients = 16;

    void clientSeen(const QString &name, const QString &version, qint64 nowMs);
    void activity(qint64 nowMs);
    void clear();

    // Connected assistants, the most recently introduced first:
    // [{id, name, label, version, seenAt, lastActivity}]. Empty while the server is stopped.
    // Recent tool calls with no introduced assistant give one unnamed row ("AI agent").
    QVariantList agents(qint64 nowMs, bool serverRunning) const;
    bool anyConnected(qint64 nowMs, bool serverRunning) const;

    // "claude-code" -> "Claude Code", "codex-mcp-client" -> "Codex", "" -> "AI agent".
    static QString labelFor(const QString &clientName);

private:
    struct Entry
    {
        QString name;
        QString version;
        qint64 seenAt = 0;
    };
    bool connected(const Entry &entry, qint64 nowMs) const;

    QList<Entry> m_entries; // most recent first
    qint64 m_lastActivity = 0;
};

} // namespace drift::mcp
