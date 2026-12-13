#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace drift {
class Project;
}

// Dafin learning mode: what is kept about how the user edits. Only numbers and short action labels:
// no media, no file names, no paths. A profile is one per category (tutorial, wedding, AMV, ...)
// and never mixes categories.
namespace dafin::style {

constexpr int kFormatVersion = 1;

// Lower-case slug that keeps letters and digits of any language ("Nuntă" -> "nuntă"); "general" if
// nothing is left. At most 40 characters. Used for file names, so it never holds a separator.
QString sanitizeCategory(const QString &raw);

// `styles` put in the order the user arranged them (`order`); those it does not name keep their own
// order and follow.
QStringList orderStyles(const QStringList &styles, const QStringList &order);

// An undo-history text with names, paths and numbers removed: "Move clip 'beach.mp4'" -> "move clip …".
QString normalizeActionLabel(const QString &undoText);

// Numbers read from the timeline as it is now (shot lengths, cut rate, transitions, text, effects,
// speed, fades, layers). Rates are per minute or per shot so sessions of different length compare.
QJsonObject analyzeProject(const drift::Project &project);

QJsonObject newProfile(const QString &category);
// Fold one session summary into a profile (running means weighted by the number of sessions).
QJsonObject mergeSession(const QJsonObject &profile, const QJsonObject &session);
// Combine two profiles of the same category (import in merge mode).
QJsonObject mergeProfiles(const QJsonObject &a, const QJsonObject &b);

// The profile as text an AI can read: paste it into any chat, or let MCP serve it.
QString toMarkdown(const QJsonObject &profile);

} // namespace dafin::style
