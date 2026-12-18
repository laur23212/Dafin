#include "app/CliCall.h"

#include "app/HeadlessApp.h"
#include "app/editor/EditorState.h"
#include "app/editor/ProjectFileController.h"
#include "app/mcp/McpCli.h"
#include "app/mcp/McpController.h"
#include "app/mcp/protocol/McpJson.h"
#include "app/mcp/transport/McpBridge.h"
#include "app/mcp/transport/McpServer.h"
#include "app/online/addons/AddonManager.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>

#include <cstdio>

#ifdef Q_OS_WIN
#include <io.h>
#include <windows.h>
#endif

namespace drift {
namespace {

// dafin.exe is a GUI program: from a console its output goes nowhere unless it attaches to the
// console it was started from. Redirected output (> file, a pipe) needs nothing.
void attachConsole()
{
#ifdef Q_OS_WIN
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE *ignored = nullptr;
        if (_fileno(stdout) < 0)
            freopen_s(&ignored, "CONOUT$", "w", stdout);
        if (_fileno(stderr) < 0)
            freopen_s(&ignored, "CONOUT$", "w", stderr);
    }
#endif
}

QByteArray readArgument(const QString &path, bool *ok)
{
    QFile file;
    if (path == QLatin1String("-")) {
        *ok = file.open(stdin, QIODevice::ReadOnly);
    } else {
        file.setFileName(path);
        *ok = file.open(QIODevice::ReadOnly);
    }
    return *ok ? file.readAll() : QByteArray();
}

void write(std::FILE *stream, const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return;
    std::fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stream);
    std::fflush(stream);
}

int finish(const mcp::CliOutcome &outcome)
{
    write(stdout, outcome.out);
    write(stderr, outcome.err);
    return outcome.exitCode;
}

// Lets queued work (a save, a project load) run for ms milliseconds.
void pump(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

QJsonObject toolCall(const QString &name, const QJsonObject &args)
{
    return {{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), 1},
            {QStringLiteral("method"), QStringLiteral("tools/call")},
            {QStringLiteral("params"), QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("arguments"), args}}}};
}

// A JSON-RPC reply to the tool result inside it; a protocol error becomes a failed result.
QJsonObject resultOf(const QJsonValue &reply)
{
    const QJsonObject object = reply.toObject();
    if (object.contains(QStringLiteral("result")))
        return object.value(QStringLiteral("result")).toObject();
    const QString message = object.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString();
    return mcp::textResult(mcp::err("unreachable", message.isEmpty() ? QStringLiteral("No reply from Dafin") : message));
}

} // namespace

int runCliCall(int argc, char *argv[])
{
    attachConsole();
    QStringList arguments;
    for (int i = 0; i < argc; ++i)
        arguments.append(QString::fromLocal8Bit(argv[i]));
    const mcp::CliRequest request = mcp::parseCliArguments(arguments, readArgument);
    if (request.help || !request.error.isEmpty())
        return finish(mcp::runCliRequest(request, {}));

    QCoreApplication::setApplicationName("Dafin");
    QCoreApplication::setOrganizationName("Dafin");

    if (request.attach) {
        // The same bridge as `dafin --mcp-stdio`: it finds the running instance (or the one
        // --attach names) from the session files and forwards over HTTP with its token.
        QCoreApplication app(argc, argv);
        mcp::StdioBridge bridge(request.pid);
        const mcp::CliRunner runner = [&](const QString &name, const QJsonObject &args) {
            const QByteArray reply = bridge.handle(QJsonDocument(toolCall(name, args)).toJson(QJsonDocument::Compact));
            return resultOf(QJsonDocument::fromJson(reply).object());
        };
        return finish(mcp::runCliRequest(request, runner, pump));
    }

    // Headless, as `dafin --headless`, but isolated: a one-shot call must not touch the user's
    // crash-recovery file, last session or recent projects.
    QApplication app(argc, argv);
    QStringList positional{arguments.value(0)};
    if (!request.projectPath.isEmpty()) {
        if (!QFileInfo::exists(request.projectPath)) {
            mcp::CliOutcome missing;
            missing.exitCode = mcp::CliFailed;
            missing.out = QJsonDocument(mcp::err("not_found", QStringLiteral("No project at %1").arg(request.projectPath)))
                              .toJson(QJsonDocument::Indented);
            return finish(missing);
        }
        positional.append(QFileInfo(request.projectPath).absoluteFilePath());
    }
    EditorState *editor = startHeadlessEditor(positional, true);
    mcp::McpServer *server = editor->mcp()->server();
    server->setHeadless(true);

    if (!request.projectPath.isEmpty()) {
        // A project can finish loading on the event loop; give it up to 30 s.
        const QString wanted = QFileInfo(request.projectPath).absoluteFilePath();
        QElapsedTimer timer;
        timer.start();
        while (QFileInfo(editor->projectFile()->currentProjectPath()).absoluteFilePath() != wanted && timer.elapsed() < 30000)
            pump(50);
        if (QFileInfo(editor->projectFile()->currentProjectPath()).absoluteFilePath() != wanted) {
            mcp::CliOutcome failed;
            failed.exitCode = mcp::CliFailed;
            failed.out = QJsonDocument(mcp::err("failed", QStringLiteral("Could not open %1").arg(request.projectPath)))
                             .toJson(QJsonDocument::Indented);
            stopHeadlessEditor();
            return finish(failed);
        }
    }

    // This editor started a moment ago, so it is still fetching the add-on list from the store, and
    // it ends before the fetch would. An add-on call waits for the list (up to 20 s), or it would
    // only ever see the saved list, and an unknown id would answer busy on every try.
    bool touchesAddons = request.tool.contains(QLatin1String("addon"));
    for (const QJsonValue &op : request.args.value(QStringLiteral("ops")).toArray())
        touchesAddons = touchesAddons || op.toObject().value(QStringLiteral("tool")).toString().contains(QLatin1String("addon"));
    if (AddonManager *addons = editor->addonManager(); touchesAddons && addons) {
        QElapsedTimer timer;
        timer.start();
        while (addons->refreshing() && timer.elapsed() < 20000)
            pump(50);
    }

    const mcp::CliRunner runner = [&](const QString &name, const QJsonObject &args) {
        return resultOf(server->handleRpc(QString(), toolCall(name, args)));
    };
    const int code = finish(mcp::runCliRequest(request, runner, pump));
    stopHeadlessEditor();
    return code;
}

} // namespace drift
