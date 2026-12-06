#pragma once

#include <QJsonObject>
#include <QString>

namespace drift::mcp {

// Dafin: an opt-in, local record of the tool calls that failed (Settings › AI › Agent access,
// "Keep a log of failed agent calls", off by default). One JSON line per failure in
// <AppLocalData>/mcp/failed-calls.jsonl: time, tool, error code, the message and the NAMES of the
// arguments, never their values (they hold paths, text and prompts). Rotated at 1 MB, one older
// file kept. Nothing leaves the computer; it shows which ops agents trip over, so their
// descriptions can be rewritten.
class McpFailureLog
{
public:
    static bool enabled();
    static void setEnabled(bool enabled); // persisted in QSettings mcp/logFailures
    static QString path();
    // Writes a line when the log is on and `result` (a tools/call result) is an error.
    static void noteResult(const QString &tool, const QJsonObject &args, const QJsonObject &result);
    // The line noteResult would write, or empty when the result is not an error. For tests.
    static QJsonObject entryFor(const QString &tool, const QJsonObject &args, const QJsonObject &result);
    static void setPathForTesting(const QString &path);
};

} // namespace drift::mcp
