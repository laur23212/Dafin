#pragma once

// Dafin: one MCP call from the command line, for scripts (agent coverage audit, Batch F).
//
//   dafin --call <op or tool> [<json> | @file.json | - | key=value ...] [options]
//   dafin --run <ops.json | -> [--atomic] [options]
//
// The call runs through the same entry point as every MCP transport (runTool), either in a
// headless editor started for it or in a running Dafin (--attach). The reply's JSON goes to
// stdout; the exit code is 0 when it succeeded, 1 when the op failed, 2 for a bad command line
// and 3 when no editor could be reached. This header holds the parts that need no application,
// so tst_mcp can check them; src/app/CliCall.cpp starts the editor or the bridge.

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <functional>

namespace drift::mcp {

struct CliRequest {
    QString tool;          // a homepage tool (catalog, inspect, apply, ...) or any op
    QJsonObject args;      // its arguments
    QString projectPath;   // --project (or a .drift positional): opened before the call
    QString outPath;       // --out: where the first image of the reply is written
    bool save = false;     // --save: save the project after a successful call
    bool attach = false;   // --attach [pid]: call a running Dafin instead
    qint64 pid = 0;        // the instance --attach names; 0 picks one
    bool compact = false;  // --compact: one-line JSON
    bool help = false;     // --help next to --call / --run
    QString error;         // non-empty: the command line was not understood
};

// What a one-shot call prints and how it exits.
struct CliOutcome {
    int exitCode = 0;
    QByteArray out;  // for stdout
    QByteArray err;  // for stderr
};

enum CliExit { CliOk = 0, CliFailed = 1, CliUsage = 2, CliUnreachable = 3 };

// Answers a tool call the way runTool does: an MCP result {content:[...], isError}.
using CliRunner = std::function<QJsonObject(const QString &name, const QJsonObject &args)>;
// Reads a file argument ("-" is stdin); sets *ok to false when it cannot.
using CliReader = std::function<QByteArray(const QString &path, bool *ok)>;
// Lets the editor work for `ms` milliseconds (a save finishes on the event loop).
using CliPump = std::function<void(int ms)>;

// Whether argv asks for a one-shot call (holds --call or --run).
bool isCliCall(const QStringList &arguments);

// arguments: the whole argv, program name first.
CliRequest parseCliArguments(const QStringList &arguments, const CliReader &read);

// Makes the call (and the save, when asked) through runner and formats the result.
CliOutcome runCliRequest(const CliRequest &request, const CliRunner &runner, const CliPump &pump = {});

QString cliUsage();

} // namespace drift::mcp
