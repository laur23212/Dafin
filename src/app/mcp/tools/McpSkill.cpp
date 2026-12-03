#include "app/mcp/tools/McpSkill.h"

#include "app/mcp/protocol/McpJson.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QStringList>

#include <algorithm>

namespace drift::mcp {
namespace {

const QString kBuiltInRoot = QStringLiteral(":/assistant-skill");
constexpr int kChunkChars = 12000; // same page size as AI Assist's read_skill_file
constexpr int kMaxFiles = 400;

QString sourceName(const QString &root)
{
    return root == kBuiltInRoot ? QStringLiteral("built-in") : QStringLiteral("user-folder");
}

// A relative .md or .json path that stays inside the skill. Same rule as AI Assist.
bool validRelPath(const QString &rel)
{
    const bool okType = rel.endsWith(QLatin1String(".md")) || rel.endsWith(QLatin1String(".json"));
    return !rel.isEmpty() && !rel.startsWith(QLatin1Char('/')) && !rel.startsWith(QLatin1String(".."))
           && !rel.contains(QLatin1Char(':')) && !rel.contains(QLatin1Char('\\')) && okType;
}

} // namespace

QString skillRootFor(const QString &knowledgeFolder)
{
    const QString folder = knowledgeFolder.trimmed();
    if (!folder.isEmpty() && QFileInfo::exists(QDir(folder).filePath(QStringLiteral("SKILL.md"))))
        return folder;
    return kBuiltInRoot;
}

QJsonObject skillList(const QString &knowledgeFolder)
{
    const QString root = skillRootFor(knowledgeFolder);
    const QDir rootDir(root);
    QStringList rels;
    QDirIterator it(root, {QStringLiteral("*.md"), QStringLiteral("*.json")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext() && rels.size() < kMaxFiles) {
        it.next();
        rels.append(rootDir.relativeFilePath(it.filePath()));
    }
    std::sort(rels.begin(), rels.end());

    QJsonArray files;
    for (const QString &rel : rels)
        files.append(QJsonObject{{QStringLiteral("path"), rel},
                                 {QStringLiteral("bytes"), static_cast<double>(QFileInfo(rootDir.filePath(rel)).size())}});
    return ok({{QStringLiteral("source"), sourceName(root)},
               {QStringLiteral("entry"), QStringLiteral("SKILL.md")},
               {QStringLiteral("files"), files}});
}

QJsonObject skillRead(const QString &knowledgeFolder, const QJsonObject &args)
{
    const QString root = skillRootFor(knowledgeFolder);
    QString rel = args.value(QStringLiteral("path")).toString().trimmed();
    if (rel.isEmpty())
        rel = QStringLiteral("SKILL.md");
    rel = QDir::cleanPath(rel);
    if (!validRelPath(rel))
        return err("bad_args",
                   QStringLiteral("path must be a relative .md or .json file inside the skill, for example "
                                  "skills/sound-director/SKILL.md. skill_list shows the files."));

    const QFileInfo info(QDir(root).filePath(rel));
    // A symlink inside a user folder must not lead outside it.
    if (root != kBuiltInRoot && info.exists()
        && !info.canonicalFilePath().startsWith(QFileInfo(root).canonicalFilePath() + QLatin1Char('/')))
        return err("bad_args", QStringLiteral("path leaves the skill folder"));

    QFile f(info.filePath());
    if (!f.open(QIODevice::ReadOnly))
        return err("not_found", QStringLiteral("No such skill file: %1 (skill_list shows the files)").arg(rel));
    const QString text = QString::fromUtf8(f.readAll());

    const int offset = std::clamp(args.value(QStringLiteral("offset")).toInt(0), 0, static_cast<int>(text.size()));
    const QString chunk = text.mid(offset, kChunkChars);
    const bool truncated = offset + chunk.size() < text.size();

    QJsonObject out{{QStringLiteral("source"), sourceName(root)},
                    {QStringLiteral("path"), rel},
                    {QStringLiteral("offset"), offset},
                    {QStringLiteral("total"), static_cast<int>(text.size())},
                    {QStringLiteral("text"), chunk},
                    {QStringLiteral("truncated"), truncated}};
    if (truncated)
        out.insert(QStringLiteral("next_offset"), offset + static_cast<int>(chunk.size()));
    return ok(out);
}

} // namespace drift::mcp
