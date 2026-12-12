#pragma once

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

#include <functional>

// The temporary folder online downloads go to. Cleaned when Dafin quits (files it had to keep are
// checked again at the next start); a folder left by a
// crash is swept a day later (kept that long so crash recovery can still find its media).
// Separate from DownloadManager so the project save path can ask isSessionFile() without linking
// the whole online asset system.
//
// Dafin: cleaning never deletes a file a project may still use. Before anything goes, the
// installed keep check (ProjectFileController: the projects saved on this computer, the recovery
// file and paused exports; at start-up also the open project) decides which files stay. Without a check, or
// when it cannot read everything, nothing is deleted (fail closed). Only files physically inside
// the session folders are ever considered, so media the user imported from elsewhere is never
// touched.
namespace dafin::assets::session {

struct KeepDecision
{
    bool complete = false;           // false: keep everything
    QString reason;                  // why not complete
    QSet<QString> keep;              // candidate paths that must stay
    QHash<QString, QString> why;     // per kept candidate
};
using KeepCheck = std::function<KeepDecision(const QStringList &candidates)>;

// Installs (or, with an empty function, removes) the check. GUI thread.
void setKeepCheck(KeepCheck check);
bool hasKeepCheck();

struct CleanupReport
{
    int deleted = 0;
    QStringList kept;                // files left on disk
    QHash<QString, QString> why;     // per kept file
    bool folderRemoved = false;
};

// Deletes the files under `dir` that `check` does not keep (none when check is empty or its
// decision incomplete). The folder itself is left for the caller (remove, sweepStale), which
// deletes it when nothing was kept. Logs what was kept and why.
CleanupReport cleanFolder(const QString &dir, const KeepCheck &check);

QString root();                       // created and locked on first use
bool isSessionFile(const QString &path);
CleanupReport remove();               // this process's folder, through the keep check
// True while remove() runs: Dafin is quitting, so what is open but not saved no longer counts.
bool isClosing();
void sweepStale();                    // folders of processes that are gone, older than a day

} // namespace dafin::assets::session
