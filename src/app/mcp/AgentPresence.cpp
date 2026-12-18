#include "app/mcp/AgentPresence.h"

#include <QVariantMap>

#include <algorithm>

namespace drift::mcp {

void AgentPresence::clientSeen(const QString &name, const QString &version, qint64 nowMs)
{
    const QString clean = name.trimmed().left(80);
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).name == clean) {
            m_entries.removeAt(i);
            break;
        }
    }
    m_entries.prepend({clean, version.trimmed().left(40), nowMs});
    while (m_entries.size() > kMaxClients)
        m_entries.removeLast();
    m_lastActivity = std::max(m_lastActivity, nowMs);
}

void AgentPresence::activity(qint64 nowMs)
{
    m_lastActivity = std::max(m_lastActivity, nowMs);
}

void AgentPresence::clear()
{
    m_entries.clear();
    m_lastActivity = 0;
}

bool AgentPresence::connected(const Entry &entry, qint64 nowMs) const
{
    const qint64 last = std::max(entry.seenAt, m_lastActivity);
    return nowMs - last < kQuietMs;
}

QVariantList AgentPresence::agents(qint64 nowMs, bool serverRunning) const
{
    QVariantList out;
    if (!serverRunning)
        return out;
    for (const Entry &entry : m_entries) {
        if (!connected(entry, nowMs))
            continue;
        out.append(QVariantMap{{QStringLiteral("id"), QStringLiteral("mcp:") + entry.name},
                               {QStringLiteral("name"), entry.name},
                               {QStringLiteral("label"), labelFor(entry.name)},
                               {QStringLiteral("version"), entry.version},
                               {QStringLiteral("seenAt"), entry.seenAt},
                               {QStringLiteral("lastActivity"), std::max(entry.seenAt, m_lastActivity)}});
    }
    // Tool calls from an assistant that never introduced itself (it initialized before Dafin
    // started listening, say): still someone connected.
    if (out.isEmpty() && m_lastActivity > 0 && nowMs - m_lastActivity < kQuietMs) {
        out.append(QVariantMap{{QStringLiteral("id"), QStringLiteral("mcp:")},
                               {QStringLiteral("name"), QString()},
                               {QStringLiteral("label"), labelFor(QString())},
                               {QStringLiteral("version"), QString()},
                               {QStringLiteral("seenAt"), qint64(0)},
                               {QStringLiteral("lastActivity"), m_lastActivity}});
    }
    return out;
}

bool AgentPresence::anyConnected(qint64 nowMs, bool serverRunning) const
{
    return !agents(nowMs, serverRunning).isEmpty();
}

QString AgentPresence::labelFor(const QString &clientName)
{
    const QString n = clientName.trimmed().toLower();
    if (n.isEmpty())
        return QStringLiteral("AI agent");
    if (n.contains(QLatin1String("claude-code")) || n == QLatin1String("claude code"))
        return QStringLiteral("Claude Code");
    if (n.contains(QLatin1String("claude")))
        return QStringLiteral("Claude");
    if (n.contains(QLatin1String("codex")))
        return QStringLiteral("Codex");
    if (n.contains(QLatin1String("cursor")))
        return QStringLiteral("Cursor");
    if (n.contains(QLatin1String("chatgpt")) || n.contains(QLatin1String("openai")))
        return QStringLiteral("ChatGPT");
    if (n.contains(QLatin1String("gemini")))
        return QStringLiteral("Gemini");
    if (n.contains(QLatin1String("copilot")) || n.contains(QLatin1String("vscode")))
        return QStringLiteral("VS Code");
    if (n.contains(QLatin1String("dafin")))
        return QStringLiteral("Dafin");
    return clientName.trimmed().left(40);
}

} // namespace drift::mcp
