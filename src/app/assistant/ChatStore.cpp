#include "app/assistant/ChatStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUuid>

#include <algorithm>

namespace dafin::assistant {

namespace {

constexpr auto kFormat = "dafin.assistant-chat";
constexpr int kVersion = 1;

QString roleName(ChatMessage::Role role)
{
    switch (role) {
    case ChatMessage::Role::User: return QStringLiteral("user");
    case ChatMessage::Role::Assistant: return QStringLiteral("assistant");
    case ChatMessage::Role::Tool: return QStringLiteral("tool");
    }
    return QStringLiteral("user");
}

std::optional<ChatMessage::Role> roleFromName(const QString &name)
{
    if (name == QLatin1String("user"))
        return ChatMessage::Role::User;
    if (name == QLatin1String("assistant"))
        return ChatMessage::Role::Assistant;
    if (name == QLatin1String("tool"))
        return ChatMessage::Role::Tool;
    return std::nullopt;
}

QJsonObject messageToJson(const ChatMessage &m)
{
    QJsonObject o{{QStringLiteral("role"), roleName(m.role)}, {QStringLiteral("text"), m.text}};
    if (!m.toolCalls.isEmpty()) {
        QJsonArray calls;
        for (const ToolCall &call : m.toolCalls)
            calls.append(QJsonObject{{QStringLiteral("id"), call.id},
                                     {QStringLiteral("name"), call.name},
                                     {QStringLiteral("args"), call.args}});
        o.insert(QStringLiteral("toolCalls"), calls);
    }
    if (m.role == ChatMessage::Role::Tool) {
        o.insert(QStringLiteral("toolCallId"), m.toolCallId);
        o.insert(QStringLiteral("toolName"), m.toolName);
        o.insert(QStringLiteral("isError"), m.isError);
        // Pictures are not kept: only how many there were.
        if (!m.images.isEmpty())
            o.insert(QStringLiteral("imagesDropped"), int(m.images.size()));
    }
    return o;
}

std::optional<ChatMessage> messageFromJson(const QJsonObject &o)
{
    const auto role = roleFromName(o.value(QStringLiteral("role")).toString());
    if (!role)
        return std::nullopt;
    ChatMessage m;
    m.role = *role;
    m.text = o.value(QStringLiteral("text")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("toolCalls")).toArray()) {
        const QJsonObject c = v.toObject();
        ToolCall call;
        call.id = c.value(QStringLiteral("id")).toString();
        call.name = c.value(QStringLiteral("name")).toString();
        call.args = c.value(QStringLiteral("args")).toObject();
        if (call.id.isEmpty() || call.name.isEmpty())
            return std::nullopt;
        m.toolCalls.append(call);
    }
    if (m.role == ChatMessage::Role::Tool) {
        m.toolCallId = o.value(QStringLiteral("toolCallId")).toString();
        m.toolName = o.value(QStringLiteral("toolName")).toString();
        m.isError = o.value(QStringLiteral("isError")).toBool();
        if (m.toolCallId.isEmpty())
            return std::nullopt;
        const int dropped = o.value(QStringLiteral("imagesDropped")).toInt();
        if (dropped > 0) {
            m.text += QStringLiteral("\n(This tool also returned %1 picture(s); they were not kept when the "
                                     "chat was saved. Take a new capture if you need to see the project.)")
                          .arg(dropped);
        }
    }
    return m;
}

} // namespace

ChatStore::ChatStore(const QString &dir)
    : m_dir(dir)
{
}

bool ChatStore::validId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9-]{1,64}$"));
    return re.match(id).hasMatch();
}

QString ChatStore::newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString ChatStore::titleFor(const QVariantList &messages)
{
    for (const QVariant &v : messages) {
        const QVariantMap row = v.toMap();
        if (row.value(QStringLiteral("kind")).toString() != QLatin1String("user"))
            continue;
        QString text = row.value(QStringLiteral("text")).toString().simplified();
        if (text.isEmpty())
            continue;
        if (text.size() > kTitleChars)
            text = text.left(kTitleChars - 1).trimmed() + QChar(0x2026);
        return text;
    }
    return QStringLiteral("New chat");
}

QList<ChatMessage> ChatStore::closeDanglingCalls(const QList<ChatMessage> &history)
{
    QList<ChatMessage> out;
    out.reserve(history.size());
    for (int i = 0; i < history.size(); ++i) {
        const ChatMessage &m = history.at(i);
        out.append(m);
        if (m.role != ChatMessage::Role::Assistant || m.toolCalls.isEmpty())
            continue;
        // The results that follow this message, up to the next non-tool message.
        QSet<QString> answered;
        int j = i + 1;
        for (; j < history.size() && history.at(j).role == ChatMessage::Role::Tool; ++j)
            answered.insert(history.at(j).toolCallId);
        for (; i + 1 < j; ++i)
            out.append(history.at(i + 1));
        for (const ToolCall &call : m.toolCalls) {
            if (answered.contains(call.id))
                continue;
            ChatMessage result;
            result.role = ChatMessage::Role::Tool;
            result.toolCallId = call.id;
            result.toolName = call.name;
            result.isError = true;
            result.text = QStringLiteral("Not run: the chat was closed before this call finished.");
            out.append(result);
        }
    }
    return out;
}

QJsonObject ChatStore::toJson(const SavedChat &chat)
{
    QJsonArray history;
    for (const ChatMessage &m : chat.history)
        history.append(messageToJson(m));
    return QJsonObject{{QStringLiteral("format"), QLatin1String(kFormat)},
                       {QStringLiteral("version"), kVersion},
                       {QStringLiteral("id"), chat.id},
                       {QStringLiteral("title"), chat.title},
                       {QStringLiteral("created"), chat.created.toUTC().toString(Qt::ISODateWithMs)},
                       {QStringLiteral("updated"), chat.updated.toUTC().toString(Qt::ISODateWithMs)},
                       {QStringLiteral("project"), chat.project},
                       {QStringLiteral("messages"), QJsonArray::fromVariantList(chat.messages)},
                       {QStringLiteral("history"), history}};
}

std::optional<SavedChat> ChatStore::fromJson(const QJsonObject &object)
{
    if (object.value(QStringLiteral("format")).toString() != QLatin1String(kFormat))
        return std::nullopt;
    if (object.value(QStringLiteral("version")).toInt() != kVersion)
        return std::nullopt;
    SavedChat chat;
    chat.id = object.value(QStringLiteral("id")).toString();
    if (!validId(chat.id))
        return std::nullopt;
    chat.title = object.value(QStringLiteral("title")).toString();
    chat.created = QDateTime::fromString(object.value(QStringLiteral("created")).toString(), Qt::ISODateWithMs);
    chat.updated = QDateTime::fromString(object.value(QStringLiteral("updated")).toString(), Qt::ISODateWithMs);
    chat.project = object.value(QStringLiteral("project")).toString();
    chat.messages = object.value(QStringLiteral("messages")).toArray().toVariantList();
    for (const QJsonValue &v : object.value(QStringLiteral("history")).toArray()) {
        const auto m = messageFromJson(v.toObject());
        if (!m)
            return std::nullopt;
        chat.history.append(*m);
    }
    if (chat.title.isEmpty())
        chat.title = titleFor(chat.messages);
    return chat;
}

QString ChatStore::filePath(const QString &id) const
{
    return QDir(m_dir).filePath(id + QStringLiteral(".json"));
}

QString ChatStore::indexPath() const
{
    return QDir(m_dir).filePath(QStringLiteral("index.json"));
}

QVariantMap ChatStore::indexRow(const SavedChat &chat)
{
    return {{QStringLiteral("id"), chat.id},
            {QStringLiteral("title"), chat.title},
            {QStringLiteral("updated"), chat.updated.toUTC().toString(Qt::ISODateWithMs)},
            {QStringLiteral("project"), chat.project},
            {QStringLiteral("count"), int(chat.messages.size())}};
}

bool ChatStore::save(const SavedChat &input, QString *error)
{
    if (!enabled()) {
        if (error)
            *error = QStringLiteral("no folder for saved chats");
        return false;
    }
    if (!validId(input.id)) {
        if (error)
            *error = QStringLiteral("bad chat id");
        return false;
    }
    SavedChat chat = input;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (!chat.created.isValid())
        chat.created = now;
    if (!chat.updated.isValid())
        chat.updated = now;
    if (chat.title.trimmed().isEmpty())
        chat.title = titleFor(chat.messages);

    if (!QDir().mkpath(m_dir)) {
        if (error)
            *error = QStringLiteral("could not create %1").arg(m_dir);
        return false;
    }
    QSaveFile file(filePath(chat.id));
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(toJson(chat)).toJson(QJsonDocument::Compact));
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }

    bool ok = false;
    QVariantList rows = readIndex(&ok);
    if (!ok)
        rows = rebuildIndex();
    rows.erase(std::remove_if(rows.begin(), rows.end(),
                              [&](const QVariant &v) {
                                  return v.toMap().value(QStringLiteral("id")).toString() == chat.id;
                              }),
               rows.end());
    rows.prepend(indexRow(chat));
    std::stable_sort(rows.begin(), rows.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("updated")).toString()
               > b.toMap().value(QStringLiteral("updated")).toString();
    });
    while (rows.size() > kMaxChats) {
        const QString oldest = rows.takeLast().toMap().value(QStringLiteral("id")).toString();
        if (validId(oldest))
            QFile::remove(filePath(oldest));
    }
    return writeIndex(rows);
}

std::optional<SavedChat> ChatStore::load(const QString &id) const
{
    if (!enabled() || !validId(id))
        return std::nullopt;
    QFile file(filePath(id));
    if (file.size() > kMaxFileBytes || !file.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return std::nullopt;
    auto chat = fromJson(doc.object());
    if (!chat || chat->id != id)
        return std::nullopt;
    return chat;
}

bool ChatStore::remove(const QString &id)
{
    if (!enabled() || !validId(id))
        return false;
    const bool removed = QFile::remove(filePath(id));
    bool ok = false;
    QVariantList rows = readIndex(&ok);
    if (!ok)
        return removed;
    const int before = int(rows.size());
    rows.erase(std::remove_if(rows.begin(), rows.end(),
                              [&](const QVariant &v) {
                                  return v.toMap().value(QStringLiteral("id")).toString() == id;
                              }),
               rows.end());
    if (rows.size() != before)
        writeIndex(rows);
    return removed || rows.size() != before;
}

bool ChatStore::rename(const QString &id, const QString &title)
{
    const QString clean = title.simplified().left(120);
    if (clean.isEmpty())
        return false;
    auto chat = load(id);
    if (!chat)
        return false;
    chat->title = clean;
    // Renaming is not a new message: the chat keeps its place in the list.
    return save(*chat);
}

QVariantList ChatStore::list() const
{
    if (!enabled())
        return {};
    bool ok = false;
    const QVariantList rows = readIndex(&ok);
    if (ok)
        return rows;
    const QVariantList rebuilt = rebuildIndex();
    if (!rebuilt.isEmpty())
        writeIndex(rebuilt);
    return rebuilt;
}

QVariantList ChatStore::readIndex(bool *ok) const
{
    *ok = false;
    QFile file(indexPath());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject() || doc.object().value(QStringLiteral("format")).toString() != QLatin1String(kFormat))
        return {};
    QVariantList rows;
    for (const QJsonValue &v : doc.object().value(QStringLiteral("chats")).toArray()) {
        const QVariantMap row = v.toObject().toVariantMap();
        if (validId(row.value(QStringLiteral("id")).toString()))
            rows.append(row);
    }
    *ok = true;
    return rows;
}

QVariantList ChatStore::rebuildIndex() const
{
    QVariantList rows;
    const QFileInfoList files = QDir(m_dir).entryInfoList({QStringLiteral("*.json")}, QDir::Files);
    for (const QFileInfo &info : files) {
        const QString id = info.completeBaseName();
        if (id == QLatin1String("index"))
            continue;
        if (const auto chat = load(id))
            rows.append(indexRow(*chat));
    }
    std::stable_sort(rows.begin(), rows.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("updated")).toString()
               > b.toMap().value(QStringLiteral("updated")).toString();
    });
    return rows;
}

bool ChatStore::writeIndex(const QVariantList &rows) const
{
    if (!QDir().mkpath(m_dir))
        return false;
    QSaveFile file(indexPath());
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QJsonObject root{{QStringLiteral("format"), QLatin1String(kFormat)},
                           {QStringLiteral("version"), kVersion},
                           {QStringLiteral("chats"), QJsonArray::fromVariantList(rows)}};
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    return file.commit();
}

} // namespace dafin::assistant
