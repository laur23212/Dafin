#include "app/mcp/McpFailureLog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QStandardPaths>

#include <atomic>

namespace drift::mcp {
namespace {

constexpr qint64 kMaxBytes = 1024 * 1024;

std::atomic<int> g_enabled{-1}; // -1: not read from settings yet
QString &testPath()
{
    static QString p;
    return p;
}

QJsonObject parsedText(const QJsonObject &result)
{
    const QJsonArray content = result.value(QStringLiteral("content")).toArray();
    for (const QJsonValue &v : content) {
        const QJsonObject c = v.toObject();
        if (c.value(QStringLiteral("type")).toString() != QLatin1String("text"))
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(c.value(QStringLiteral("text")).toString().toUtf8());
        if (doc.isObject())
            return doc.object();
        return QJsonObject{{QStringLiteral("detail"), c.value(QStringLiteral("text")).toString().left(300)}};
    }
    return {};
}

QJsonArray argNames(const QJsonObject &args)
{
    QJsonArray names;
    for (auto it = args.begin(); it != args.end(); ++it)
        names.append(it.key());
    return names;
}

} // namespace

bool McpFailureLog::enabled()
{
    int v = g_enabled.load();
    if (v < 0) {
        v = QSettings().value(QStringLiteral("mcp/logFailures"), false).toBool() ? 1 : 0;
        g_enabled.store(v);
    }
    return v == 1;
}

void McpFailureLog::setEnabled(bool enabled)
{
    g_enabled.store(enabled ? 1 : 0);
    QSettings().setValue(QStringLiteral("mcp/logFailures"), enabled);
}

QString McpFailureLog::path()
{
    if (!testPath().isEmpty())
        return testPath();
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
           + QStringLiteral("/mcp/failed-calls.jsonl");
}

void McpFailureLog::setPathForTesting(const QString &path)
{
    testPath() = path;
}

QJsonObject McpFailureLog::entryFor(const QString &tool, const QJsonObject &args, const QJsonObject &result)
{
    if (!result.value(QStringLiteral("isError")).toBool())
        return {};
    const QJsonObject payload = parsedText(result);
    QJsonObject entry{{QStringLiteral("t"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                      {QStringLiteral("tool"), tool},
                      {QStringLiteral("error"), payload.value(QStringLiteral("error")).toString(QStringLiteral("unknown"))},
                      {QStringLiteral("message"), payload.value(QStringLiteral("detail"))
                                                      .toString(payload.value(QStringLiteral("message")).toString())
                                                      .left(300)},
                      {QStringLiteral("args"), argNames(args)}};
    // A batch names the op that stopped it; that op is the one worth knowing.
    if (tool == QLatin1String("apply")) {
        const QJsonObject failed = payload.value(QStringLiteral("failed")).toObject();
        entry.insert(QStringLiteral("op"), payload.value(QStringLiteral("tool")).toString());
        entry.insert(QStringLiteral("op_error"), failed.value(QStringLiteral("error")).toString());
        entry.insert(QStringLiteral("message"), failed.value(QStringLiteral("detail")).toString().left(300));
        const QJsonArray ops = args.value(QStringLiteral("ops")).toArray();
        const int stopped = payload.value(QStringLiteral("stopped")).toInt(-1);
        if (stopped >= 0 && stopped < ops.size())
            entry.insert(QStringLiteral("op_args"),
                         argNames(ops.at(stopped).toObject().value(QStringLiteral("args")).toObject()));
    }
    return entry;
}

void McpFailureLog::noteResult(const QString &tool, const QJsonObject &args, const QJsonObject &result)
{
    if (!result.value(QStringLiteral("isError")).toBool() || !enabled())
        return;
    const QJsonObject entry = entryFor(tool, args, result);
    if (entry.isEmpty())
        return;
    const QString file = path();
    QDir().mkpath(QFileInfo(file).absolutePath());
    if (QFileInfo(file).size() > kMaxBytes) {
        const QString old = file + QStringLiteral(".1");
        QFile::remove(old);
        QFile::rename(file, old);
    }
    QFile f(file);
    if (!f.open(QIODevice::Append | QIODevice::Text))
        return;
    f.write(QJsonDocument(entry).toJson(QJsonDocument::Compact));
    f.write("\n");
}

} // namespace drift::mcp
