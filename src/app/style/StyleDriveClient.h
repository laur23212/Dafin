#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <atomic>

namespace dafin::style {

// One run of the Google Drive style sync, written to be called from a worker thread: it blocks on
// the network (with its own event loop) and touches no UI object. StyleDriveSync starts it on a
// thread and applies the result on the main thread.

struct DriveSyncJob
{
    QString folder;       // the style folder on this computer
    QString clientId;
    QString clientSecret;
    QString refreshToken;
};

struct DriveDownload
{
    QString category;
    QString name;
    QByteArray bytes; // a session file's JSON, not yet read
};

struct DriveSyncResult
{
    bool ok = false;        // everything that was planned was done
    bool authLost = false;  // Google refused the saved sign-in: the user has to connect again
    bool cancelled = false;
    QString error;          // readable, already translated
    QString folder;         // the style folder the job ran against
    int uploaded = 0;       // session files and profile copies written to Drive
    QList<DriveDownload> downloads; // new sessions found in Drive (also filled when ok is false)
};

// Signs in with the saved refresh token, creates Dafin_my_style/{profiles,sessions} when missing,
// uploads the sessions Drive does not have, collects the sessions this computer does not have, and
// refreshes the readable profile copies. Nothing is ever deleted, in Drive or on disk.
// `cancel` is polled about five times a second; set it to stop quickly.
DriveSyncResult runDriveSync(const DriveSyncJob &job, const std::atomic_bool &cancel);

} // namespace dafin::style
