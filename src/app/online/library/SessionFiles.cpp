#include "app/online/library/SessionFiles.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QLoggingCategory>
#include <QStandardPaths>
#include <QUuid>

#include <memory>

Q_LOGGING_CATEGORY(lcSessionFiles, "dafin.session")

namespace dafin::assets::session {

namespace {
constexpr qint64 kStaleSecs = 24 * 3600;
const char kPrefix[] = "session-";
const char kLockName[] = ".lock";
// Dafin: written by a normal quit that had to keep files, so the next start looks at the folder
// again at once. A folder without it was left by a crash and waits a day.
const char kClosedName[] = ".closed";

bool &closingFlag()
{
    static bool closing = false;
    return closing;
}

QString baseDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/dafin-assets");
}

struct Session
{
    QString dir;
    std::unique_ptr<QLockFile> lock;
};
Session &current()
{
    static Session s;
    return s;
}

KeepCheck &installedCheck()
{
    static KeepCheck check;
    return check;
}

// Every regular file under `dir`, the folder's own lock and closed marks aside. Symlinks are listed as
// themselves (removing one removes the link, never what it points at) and never followed.
QStringList filesUnder(const QString &dir)
{
    QStringList files;
    const QString lock = QDir(dir).filePath(QLatin1String(kLockName));
    const QString closed = QDir(dir).filePath(QLatin1String(kClosedName));
    QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        if (QDir::cleanPath(path) != QDir::cleanPath(lock) && QDir::cleanPath(path) != QDir::cleanPath(closed))
            files.append(path);
    }
    return files;
}
} // namespace

void setKeepCheck(KeepCheck check)
{
    installedCheck() = std::move(check);
}

bool hasKeepCheck()
{
    return bool(installedCheck());
}

CleanupReport cleanFolder(const QString &dir, const KeepCheck &check)
{
    CleanupReport report;
    if (dir.isEmpty() || !QFileInfo(dir).isDir())
        return report;
    const QStringList candidates = filesUnder(dir);

    KeepDecision decision;
    if (candidates.isEmpty()) {
        decision.complete = true;
    } else if (!check) {
        decision.reason = QStringLiteral("no project reference check is available");
    } else {
        decision = check(candidates);
    }

    for (const QString &file : candidates) {
        QString why;
        if (!decision.complete)
            why = decision.reason.isEmpty() ? QStringLiteral("references could not all be read") : decision.reason;
        else if (decision.keep.contains(file))
            why = decision.why.value(file, QStringLiteral("used by a project"));
        if (why.isEmpty() && !QFile::remove(file))
            why = QStringLiteral("could not be deleted");
        if (why.isEmpty()) {
            ++report.deleted;
            continue;
        }
        report.kept.append(file);
        report.why.insert(file, why);
    }

    if (!report.kept.isEmpty()) {
        qCInfo(lcSessionFiles).noquote() << "Kept" << report.kept.size() << "downloaded file(s) in" << dir
                                         << "deleted" << report.deleted;
        for (const QString &file : std::as_const(report.kept))
            qCInfo(lcSessionFiles).noquote() << "  kept" << file << "-" << report.why.value(file);
    }
    return report;
}

QString root()
{
    Session &s = current();
    if (!s.dir.isEmpty())
        return s.dir;
    const QString dir = baseDir() + QLatin1Char('/') + QLatin1String(kPrefix)
                      + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    QDir().mkpath(dir);
    s.lock = std::make_unique<QLockFile>(dir + QLatin1Char('/') + QLatin1String(kLockName));
    s.lock->setStaleLockTime(0); // held all session; only a dead process makes it stale
    s.lock->tryLock(0);
    s.dir = dir;
    return s.dir;
}

bool isClosing()
{
    return closingFlag();
}

bool isSessionFile(const QString &path)
{
    if (path.isEmpty())
        return false;
    const QString base = QDir::cleanPath(baseDir()) + QLatin1Char('/');
    const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#ifdef Q_OS_WIN
    return clean.startsWith(base, Qt::CaseInsensitive);
#else
    return clean.startsWith(base);
#endif
}

CleanupReport remove()
{
    Session &s = current();
    if (s.dir.isEmpty())
        return {};
    closingFlag() = true;
    CleanupReport report = cleanFolder(s.dir, installedCheck());
    closingFlag() = false;
    if (!report.kept.isEmpty())
        QFile(s.dir + QLatin1Char('/') + QLatin1String(kClosedName)).open(QIODevice::WriteOnly);
    if (s.lock)
        s.lock->unlock();
    s.lock.reset();
    // A folder with kept files stays, unlocked: the startup sweep of a later run checks it again.
    if (report.kept.isEmpty())
        report.folderRemoved = QDir(s.dir).removeRecursively();
    s.dir.clear();
    return report;
}

void sweepStale()
{
    const QDir base(baseDir());
    if (!base.exists())
        return;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (const QFileInfo &info : base.entryInfoList({QLatin1String(kPrefix) + QLatin1Char('*')},
                                                    QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (info.absoluteFilePath() == current().dir)
            continue;
        QLockFile lock(info.absoluteFilePath() + QLatin1Char('/') + QLatin1String(kLockName));
        lock.setStaleLockTime(0);
        if (!lock.tryLock(0))
            continue; // a running Dafin owns it
        const bool closedNormally = QFile::exists(info.absoluteFilePath() + QLatin1Char('/') + QLatin1String(kClosedName));
        if (!closedNormally && info.lastModified().toUTC().secsTo(now) < kStaleSecs) {
            lock.unlock();
            continue; // likely a crash: keep it a day for crash recovery
        }
        // Held while cleaning, so a second Dafin starting meanwhile skips this folder.
        const CleanupReport report = cleanFolder(info.absoluteFilePath(), installedCheck());
        lock.unlock();
        if (report.kept.isEmpty())
            QDir(info.absoluteFilePath()).removeRecursively();
    }
}

} // namespace dafin::assets::session
