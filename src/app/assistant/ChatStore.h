#pragma once

#include "app/assistant/LlmProtocol.h"

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QVariantList>

#include <optional>

namespace dafin::assistant {

// Dafin AI Assist: one saved conversation, as the chat window lists and reopens it.
struct SavedChat
{
    QString id;           // letters, digits and '-' only (validId), so it is safe as a file name
    QString title;        // the first thing the user asked, shortened; the user can rename it
    QDateTime created;
    QDateTime updated;
    QString project;      // the project's name when the chat was last saved ("" = none open)
    QVariantList messages; // what the window shows: {kind, text, ...} rows, as AssistantController keeps them
    QList<ChatMessage> history; // what is sent back to the model when the chat continues
};

// Dafin AI Assist: the conversations kept on this computer, one JSON file each under `dir`
// (<AppLocalData>/assistant-chats), plus index.json with the list the window shows, so listing
// never reads every chat. Pictures that tools returned are not kept (they can be megabytes each);
// a reopened chat says so in the tool's text instead. Nothing here touches the network.
// Plain QtCore, no Qt Quick: tst_chatstore builds it on its own.
class ChatStore
{
public:
    static constexpr int kMaxChats = 300;      // the oldest beyond this are deleted on save
    static constexpr int kTitleChars = 60;
    static constexpr int kMaxFileBytes = 8 * 1024 * 1024; // a bigger file is not read

    // Empty `dir` = a store that keeps nothing (tests, or no writable app folder).
    explicit ChatStore(const QString &dir);

    QString dir() const { return m_dir; }
    bool enabled() const { return !m_dir.isEmpty(); }

    // Writes the chat (created / updated are filled in when invalid) and updates the index.
    bool save(const SavedChat &chat, QString *error = nullptr);
    std::optional<SavedChat> load(const QString &id) const;
    bool remove(const QString &id);
    bool rename(const QString &id, const QString &title);

    // Newest first: [{id, title, updated (ISO 8601), project, count}]. Rebuilt from the chat
    // files when index.json is missing or unreadable.
    QVariantList list() const;

    static bool validId(const QString &id);
    static QString newId();
    // The first user message, on one line, at most kTitleChars characters; "New chat" when none.
    static QString titleFor(const QVariantList &messages);

    // A history that can be sent again: every tool call the model made gets a result (a chat
    // saved while a question was open, or closed mid-turn, has calls without one).
    static QList<ChatMessage> closeDanglingCalls(const QList<ChatMessage> &history);

    static QJsonObject toJson(const SavedChat &chat);
    static std::optional<SavedChat> fromJson(const QJsonObject &object);

private:
    QString filePath(const QString &id) const;
    QString indexPath() const;
    QVariantList readIndex(bool *ok) const;
    QVariantList rebuildIndex() const;
    bool writeIndex(const QVariantList &rows) const;
    static QVariantMap indexRow(const SavedChat &chat);

    QString m_dir;
};

} // namespace dafin::assistant
