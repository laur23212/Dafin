#pragma once

#include "core/base/VersionCompare.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>

#include <atomic>

// Dafin: temporary files do not pile up. A cache file is "used" by touching its modification
// time; whatever neither of the last two projects used is deleted when Dafin quits. A project
// counts once it has media, and the same project opened again does not push the other one out.
namespace drift::retention {

// When the open project became the open one.
inline std::atomic<qint64> &stintStartMs()
{
    static std::atomic<qint64> start{QDateTime::currentMSecsSinceEpoch()};
    return start;
}

inline void startStint()
{
    stintStartMs().store(QDateTime::currentMSecsSinceEpoch());
}

// Marks `path` as used by the open project. Writes only the first time in a project.
inline void markUsed(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile() || info.lastModified().toMSecsSinceEpoch() >= stintStartMs().load())
        return;
    QFile file(path);
    if (file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly))
        file.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
}

// The history is at most two "startMs|projectId" entries, oldest first.
inline QStringList addToHistory(QStringList history, const QString &projectId, qint64 startMs)
{
    if (!history.isEmpty() && history.constLast().section(QLatin1Char('|'), 1) == projectId)
        return history;
    history.append(QString::number(startMs) + QLatin1Char('|') + projectId);
    while (history.size() > 2)
        history.removeFirst();
    return history;
}

// Files older than this were used by neither of the last two projects. 0 (delete nothing) until
// two are known. The margin covers file systems whose clock runs a little behind.
inline qint64 cutoffMs(const QStringList &history)
{
    if (history.size() < 2)
        return 0;
    const qint64 start = history.constFirst().section(QLatin1Char('|'), 0, 0).toLongLong();
    return start > 2000 ? start - 2000 : 0;
}

inline void sweepFolder(const QString &dir, const QStringList &nameFilters, qint64 cutoff,
                        const QSet<QString> &keep)
{
    if (cutoff <= 0 || dir.isEmpty())
        return;
    const QFileInfoList files = QDir(dir).entryInfoList(nameFilters, QDir::Files | QDir::NoSymLinks);
    for (const QFileInfo &file : files) {
        if (file.lastModified().toMSecsSinceEpoch() < cutoff && !keep.contains(file.absoluteFilePath()))
            QFile::remove(file.absoluteFilePath());
    }
}

// Only what Dafin can make again: timeline filmstrip tiles and depth maps (a saved project
// carries its own copy of the depth maps it uses).
inline void sweepCache(const QString &cacheRoot, const QStringList &history, const QSet<QString> &keep)
{
    if (cacheRoot.isEmpty())
        return;
    const qint64 cutoff = cutoffMs(history);
    sweepFolder(cacheRoot + QStringLiteral("/thumbnails"), {QStringLiteral("*_v*_t*.jpg")}, cutoff, keep);
    sweepFolder(cacheRoot + QStringLiteral("/depth"), {QStringLiteral("*.driftdepth")}, cutoff, keep);
}

// Update installers (and their half-downloads) of this version or an older one have no more use.
inline void removeOldInstallers(const QString &updatesDir, const QString &currentVersion)
{
    static const QRegularExpression installer(QStringLiteral(
        "^(?:Dafin|Drift)-(?:Setup-)?(\\d+\\.\\d+\\.\\d+)-[^/]*\\.(?:exe|AppImage|dmg)(?:\\.part|\\.part\\.for)?$"));
    const QFileInfoList files = QDir(updatesDir).entryInfoList(QDir::Files | QDir::NoSymLinks);
    for (const QFileInfo &file : files) {
        const QRegularExpressionMatch match = installer.match(file.fileName());
        if (match.hasMatch() && compareVersions(currentVersion, match.captured(1)) >= 0)
            QFile::remove(file.absoluteFilePath());
    }
}

} // namespace drift::retention
