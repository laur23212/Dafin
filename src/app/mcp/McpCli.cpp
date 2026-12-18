#include "app/mcp/McpCli.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

namespace drift::mcp {

namespace {

QJsonObject errorPayload(const QString &code, const QString &detail)
{
    return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), code}, {QStringLiteral("detail"), detail}};
}

// A key=value value: JSON when it parses as one (2, true, "x", [1,2], {"a":1}), else the text.
QJsonValue valueOf(const QString &text)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray("[") + text.toUtf8() + QByteArray("]"), &parseError);
    if (parseError.error == QJsonParseError::NoError && doc.array().size() == 1)
        return doc.array().first();
    return text;
}

QJsonObject parseObject(const QByteArray &bytes, const QString &where, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        *error = QStringLiteral("%1 is not valid JSON: %2 (at character %3)")
                     .arg(where, parseError.errorString())
                     .arg(parseError.offset);
        return {};
    }
    if (!doc.isObject()) {
        *error = QStringLiteral("%1 must be a JSON object of arguments").arg(where);
        return {};
    }
    return doc.object();
}

// The "dirty" flag anywhere in an inspect payload; true when it is not there.
bool isDirty(const QJsonObject &payload)
{
    if (payload.contains(QStringLiteral("dirty")))
        return payload.value(QStringLiteral("dirty")).toBool(true);
    for (auto it = payload.constBegin(); it != payload.constEnd(); ++it) {
        if (it.value().isObject() && it.value().toObject().contains(QStringLiteral("dirty")))
            return it.value().toObject().value(QStringLiteral("dirty")).toBool(true);
    }
    return true;
}

// An MCP result to what the command prints: the op's own JSON when it answered with one text
// block, else every block. Images go to outPath when given.
QJsonObject decodeResult(const QJsonObject &result, const QString &outPath, QString *writeError)
{
    if (!result.value(QStringLiteral("content")).isArray())
        return result; // not an MCP result: print it as it is
    QJsonArray blocks;
    QJsonObject single;
    int texts = 0;
    bool wroteImage = false;
    for (const QJsonValue &v : result.value(QStringLiteral("content")).toArray()) {
        const QJsonObject block = v.toObject();
        const QString type = block.value(QStringLiteral("type")).toString();
        if (type == QLatin1String("text")) {
            const QString text = block.value(QStringLiteral("text")).toString();
            const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8());
            ++texts;
            if (doc.isObject()) {
                single = doc.object();
                blocks.append(single);
            } else {
                blocks.append(doc.isArray() ? QJsonValue(doc.array()) : QJsonValue(text));
            }
        } else if (type == QLatin1String("image")) {
            const QByteArray bytes = QByteArray::fromBase64(block.value(QStringLiteral("data")).toString().toLatin1());
            QJsonObject image{{QStringLiteral("type"), QStringLiteral("image")},
                              {QStringLiteral("mimeType"), block.value(QStringLiteral("mimeType")).toString()},
                              {QStringLiteral("bytes"), int(bytes.size())}};
            if (!outPath.isEmpty() && !wroteImage) {
                QFile file(outPath);
                if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size()) {
                    image.insert(QStringLiteral("written"), outPath);
                    wroteImage = true;
                } else {
                    *writeError = QStringLiteral("Could not write %1: %2").arg(outPath, file.errorString());
                }
            } else if (outPath.isEmpty()) {
                image.insert(QStringLiteral("hint"), QStringLiteral("pass --out <file.png> to save the image"));
            }
            blocks.append(image);
        } else {
            blocks.append(block);
        }
    }
    if (texts == 1 && blocks.size() == 1 && !single.isEmpty())
        return single;
    QJsonObject out{{QStringLiteral("content"), blocks}};
    if (!single.isEmpty() && single.contains(QStringLiteral("ok")))
        out.insert(QStringLiteral("ok"), single.value(QStringLiteral("ok")));
    return out;
}

bool failedResult(const QJsonObject &result, const QJsonObject &payload)
{
    return result.value(QStringLiteral("isError")).toBool() || payload.value(QStringLiteral("ok")).toBool(true) == false;
}

QByteArray toJson(const QJsonObject &payload, bool compact)
{
    QByteArray bytes = QJsonDocument(payload).toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented);
    if (!bytes.endsWith('\n'))
        bytes.append('\n');
    return bytes;
}

} // namespace

bool isCliCall(const QStringList &arguments)
{
    return arguments.contains(QStringLiteral("--call")) || arguments.contains(QStringLiteral("--run"));
}

CliRequest parseCliArguments(const QStringList &arguments, const CliReader &read)
{
    CliRequest request;
    bool sawCall = false;
    bool sawRun = false;
    bool atomic = false;
    const auto fail = [&](const QString &message) {
        request.error = message;
        return request;
    };
    const auto readArg = [&](const QString &path, QByteArray *bytes) {
        bool ok = false;
        *bytes = read ? read(path, &ok) : QByteArray();
        if (!ok)
            request.error = path == QLatin1String("-") ? QStringLiteral("Could not read stdin")
                                                       : QStringLiteral("Could not read %1").arg(path);
        return ok;
    };

    for (int i = 1; i < arguments.size(); ++i) {
        const QString arg = arguments.at(i);
        const bool hasNext = i + 1 < arguments.size();
        if (arg == QLatin1String("--call")) {
            if (!hasNext || arguments.at(i + 1).startsWith(QLatin1Char('-')))
                return fail(QStringLiteral("--call needs an op or tool name, e.g. --call inspect"));
            sawCall = true;
            request.tool = arguments.at(++i);
            // The arguments that follow: one JSON object, @file, - (stdin), or key=value pairs.
            // An option (-h, --save, ...) ends them; a lone "-" is stdin.
            const auto isOption = [](const QString &token) {
                return token.startsWith(QLatin1Char('-')) && token != QLatin1String("-");
            };
            while (i + 1 < arguments.size() && !isOption(arguments.at(i + 1))) {
                const QString next = arguments.at(++i);
                QString parseError;
                if (next.startsWith(QLatin1Char('{'))) {
                    request.args = parseObject(next.toUtf8(), QStringLiteral("The arguments"), &parseError);
                } else if (next == QLatin1String("-") || next.startsWith(QLatin1Char('@'))) {
                    QByteArray bytes;
                    const QString path = next == QLatin1String("-") ? next : next.mid(1);
                    if (!readArg(path, &bytes))
                        return request;
                    request.args = parseObject(bytes, path == QLatin1String("-") ? QStringLiteral("stdin") : path, &parseError);
                } else if (next.contains(QLatin1Char('='))) {
                    const int eq = next.indexOf(QLatin1Char('='));
                    if (eq == 0)
                        return fail(QStringLiteral("\"%1\" has no key before =").arg(next));
                    request.args.insert(next.left(eq), valueOf(next.mid(eq + 1)));
                } else if (next.endsWith(QLatin1String(".drift"), Qt::CaseInsensitive)) {
                    request.projectPath = next;
                    continue;
                } else {
                    return fail(QStringLiteral("Did not understand \"%1\": give the arguments as one JSON object, "
                                               "@file.json, - for stdin, or key=value pairs").arg(next));
                }
                if (!parseError.isEmpty())
                    return fail(parseError);
            }
        } else if (arg == QLatin1String("--run")) {
            if (!hasNext)
                return fail(QStringLiteral("--run needs a file of ops (or - for stdin)"));
            sawRun = true;
            const QString path = arguments.at(++i);
            QByteArray bytes;
            if (!readArg(path, &bytes))
                return request;
            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
            if (parseError.error != QJsonParseError::NoError)
                return fail(QStringLiteral("%1 is not valid JSON: %2 (at character %3)")
                                .arg(path, parseError.errorString())
                                .arg(parseError.offset));
            request.tool = QStringLiteral("apply");
            if (doc.isArray()) {
                request.args = {{QStringLiteral("ops"), doc.array()}};
            } else if (doc.object().contains(QStringLiteral("ops"))) {
                request.args = doc.object();
            } else if (doc.object().contains(QStringLiteral("tool"))) {
                request.args = {{QStringLiteral("ops"), QJsonArray{doc.object()}}};
            } else {
                return fail(QStringLiteral("%1 must hold [{\"tool\":..., \"args\":{...}}, ...] or {\"ops\":[...]}").arg(path));
            }
            if (request.args.value(QStringLiteral("ops")).toArray().isEmpty())
                return fail(QStringLiteral("%1 has no ops").arg(path));
        } else if (arg == QLatin1String("--project")) {
            if (!hasNext)
                return fail(QStringLiteral("--project needs a .drift file"));
            request.projectPath = arguments.at(++i);
        } else if (arg == QLatin1String("--out")) {
            if (!hasNext)
                return fail(QStringLiteral("--out needs a file name"));
            request.outPath = arguments.at(++i);
        } else if (arg == QLatin1String("--attach")) {
            request.attach = true;
            bool isNumber = false;
            const qint64 pid = hasNext ? arguments.at(i + 1).toLongLong(&isNumber) : 0;
            if (isNumber) {
                request.pid = pid;
                ++i;
            }
        } else if (arg == QLatin1String("--save")) {
            request.save = true;
        } else if (arg == QLatin1String("--atomic")) {
            atomic = true;
        } else if (arg == QLatin1String("--compact")) {
            request.compact = true;
        } else if (arg == QLatin1String("--help") || arg == QLatin1String("-h")) {
            request.help = true;
        } else if (arg == QLatin1String("--headless")) {
            // Accepted and ignored: a one-shot call without --attach is always headless.
        } else if (arg.endsWith(QLatin1String(".drift"), Qt::CaseInsensitive) && !arg.startsWith(QLatin1Char('-'))) {
            request.projectPath = arg;
        } else {
            return fail(QStringLiteral("Unknown option \"%1\"").arg(arg));
        }
    }

    if (request.help)
        return request;
    if (sawCall && sawRun)
        return fail(QStringLiteral("Use --call or --run, not both"));
    if (!sawCall && !sawRun)
        return fail(QStringLiteral("Nothing to do: give --call <op> or --run <ops.json>"));
    if (request.attach && !request.projectPath.isEmpty())
        return fail(QStringLiteral("--project opens a file in a new headless editor; with --attach the running "
                                   "editor's project is used"));
    if (atomic) {
        if (request.tool != QLatin1String("apply"))
            return fail(QStringLiteral("--atomic applies to --run (or --call apply)"));
        request.args.insert(QStringLiteral("atomic"), true);
    }
    return request;
}

CliOutcome runCliRequest(const CliRequest &request, const CliRunner &runner, const CliPump &pump)
{
    CliOutcome outcome;
    if (request.help) {
        outcome.out = cliUsage().toUtf8();
        return outcome;
    }
    if (!request.error.isEmpty()) {
        outcome.exitCode = CliUsage;
        outcome.err = (request.error + QStringLiteral("\n\n") + cliUsage()).toUtf8();
        return outcome;
    }

    const QJsonObject result = runner(request.tool, request.args);
    QString writeError;
    QJsonObject payload = decodeResult(result, request.outPath, &writeError);
    const QString code = payload.value(QStringLiteral("error")).toString();
    if (failedResult(result, payload)) {
        outcome.exitCode = code == QLatin1String("no_instance") || code == QLatin1String("unreachable") ? CliUnreachable
                                                                                                         : CliFailed;
        outcome.out = toJson(payload, request.compact);
        return outcome;
    }
    if (!writeError.isEmpty()) {
        outcome.exitCode = CliFailed;
        outcome.err = writeError.toUtf8() + '\n';
    }

    if (request.save) {
        const QJsonObject saveResult = runner(QStringLiteral("save_project"), {});
        const QJsonObject saved = decodeResult(saveResult, QString(), &writeError);
        if (failedResult(saveResult, saved)) {
            payload.insert(QStringLiteral("save"), saved);
            outcome.exitCode = CliFailed;
            outcome.out = toJson(payload, request.compact);
            return outcome;
        }
        // save_project only dispatches the write: wait until inspect says the project is clean.
        bool clean = false;
        for (int tries = 0; tries < (pump ? 100 : 1) && !clean; ++tries) {
            if (pump && tries > 0)
                pump(100);
            clean = !isDirty(decodeResult(runner(QStringLiteral("inspect"), {}), QString(), &writeError));
        }
        payload.insert(QStringLiteral("saved"), clean);
        if (!clean) {
            outcome.exitCode = CliFailed;
            outcome.err += QByteArray("The project still has unsaved changes after save_project "
                                      "(was it ever saved? give save_project a path).\n");
        }
    }
    outcome.out = toJson(payload, request.compact);
    return outcome;
}

QString cliUsage()
{
    return QStringLiteral(
        "One MCP call from the command line (docs/MCP.md, \"One-shot calls\").\n"
        "\n"
        "  dafin --call <op or tool> [<json> | @file.json | - | key=value ...] [options]\n"
        "  dafin --run <ops.json | -> [--atomic] [options]\n"
        "\n"
        "  --call     one op (add_text, export_video, ...) or tool (catalog, search, inspect,\n"
        "             toolbox, apply, capture, frames, activity)\n"
        "  --run      a batch: [{\"tool\":\"add_text\",\"args\":{...}}, ...] or apply's {\"ops\":[...]}\n"
        "  --project  open this .drift first (headless only)\n"
        "  --save     save the project afterwards and wait for the write\n"
        "  --attach [pid]  call the running Dafin (Agent access on) instead of a new headless one\n"
        "  --atomic   roll the whole batch back if one op fails\n"
        "  --out F    write the reply's first image (capture, frames) to F\n"
        "  --compact  one-line JSON\n"
        "\n"
        "Prints the reply's JSON. Exit code: 0 ok, 1 the op failed, 2 bad command line,\n"
        "3 no editor reachable.\n"
        "\n"
        "Examples:\n"
        "  dafin --call catalog brief=true\n"
        "  dafin --call add_text text=\"Hello\" at=0 --project film.drift --save\n"
        "  dafin --run edit.json --project film.drift --save\n"
        "  dafin --call capture --attach --out frame.png\n");
}

} // namespace drift::mcp
