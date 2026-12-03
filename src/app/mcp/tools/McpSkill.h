#pragma once

#include <QJsonObject>
#include <QString>

namespace drift::mcp {

// The `skill` ops: read-only access to the editing knowledge (Taste Engine + Creator Style) that
// AI Assist already reads, so an agent connected over MCP sees the same files. The root is the
// user's knowledge folder when it holds a SKILL.md, else the skill built into Dafin
// (:/assistant-skill). Only .md and .json files inside that root can be read.
//
// `knowledgeFolder` is the folder the user chose for AI Assist (empty = built-in skill).
QString skillRootFor(const QString &knowledgeFolder);

// {ok, source: "built-in"|"user-folder", entry: "SKILL.md", files: [{path, bytes}]}
QJsonObject skillList(const QString &knowledgeFolder);

// args: path (default SKILL.md), offset (characters, default 0).
// {ok, source, path, offset, total, text, truncated, next_offset?}
QJsonObject skillRead(const QString &knowledgeFolder, const QJsonObject &args);

// Learned editing style (Dafin learning mode), read from the user's style folder. Read-only: only the
// user starts and stops learning, in the editor.
// {ok, folder, categories:[{category, sessions, minutes, updatedAt}]}
QJsonObject styleList();
// args: category (needed when more than one exists), format "markdown" (default) | "json".
// {ok, category, sessions, text} for markdown, {ok, category, sessions, profile} for json.
QJsonObject styleRead(const QJsonObject &args);

} // namespace drift::mcp
