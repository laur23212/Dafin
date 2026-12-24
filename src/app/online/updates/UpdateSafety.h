#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

namespace drift {

// True when the file at path hashes (SHA-256) to expectedHex (hex, either case). False for an
// empty expected hash, a missing or unreadable file. Used right before an installer runs, so a
// package changed in the cache after its download was checked is never installed.
bool fileMatchesSha256(const QString &path, const QString &expectedHex);

// An update is never installed (or the app restarted into it) while an export or render is
// running: the install would end the process and lose the output. The caller waits instead.
bool installAllowed(bool exportRunning);

// How long the install helper waits for the new copy to say it started (the marker file the
// running app writes a few seconds after launch) before it decides the start failed.
constexpr int kStartedOkTimeoutSeconds = 60;

// What an install helper script needs. Every path/value is already quoted for its shell
// (shellSingleQuote for sh, powerShellQuote for PowerShell); pid is the process to wait for.
struct InstallScriptArgs
{
    QString pid;
    QString staged;       // the verified installer / AppImage
    QString target;       // Linux: the AppImage being replaced. Windows: unused
    QString temp;         // Linux: scratch file next to target
    QString previous;     // Linux: file keeping the old AppImage. Windows: folder keeping the old install
    QString installDir;   // Windows: the install folder
    QString exe;          // Windows: the program, for the "is it running" check
    QString marker;       // written by the new copy once it has started
    // Dafin: the helper writes how the install went here ("ok", "cancelled", "failed:<why>",
    // "rolledback"), so the next start can say so instead of silently showing "downloaded".
    QString result;
    // Holds the helper's own pid while it works. A Dafin started meanwhile sees it and waits.
    QString running;
    // Created by a Dafin started while the helper works: the helper opens Dafin once it is done,
    // even for an install on close.
    QString relaunchRequest;
    // Windows: the version being installed, as plain text (not quoted), for the progress window.
    QString version;
    bool relaunch = false;
    // Linux: run by the progress window (InstallWindow_linux.h), which reads the current step
    // from `step` and answers the script's question (open Dafin or not) on its standard input.
    bool window = false;
    QString step;
};

// sh script: waits for pid to exit, keeps the old AppImage as `previous`, swaps in the new one
// with one rename. When relaunch is set it starts the new copy and, if that copy dies before
// writing `marker`, puts the old one back and starts it.
QString linuxInstallScript(const InstallScriptArgs &args);

// sh script that shows the Linux progress window: starts the installed AppImage as that window
// and, when the window never got as far as `started`, runs the plain install script instead, so
// a window that cannot open never costs the update. All arguments are quoted for sh.
QString linuxInstallLauncher(const QString &target, const QString &job, const QString &started,
                             const QString &running, const QString &plainScript);

// What the AppImage runtime and AppRun set for their own mount, which is gone once that copy
// exits: removed from the environment of anything that outlives it.
QStringList appImageEnvironment();

// The progress window's words, translated, by name: the same on Windows and Linux.
QList<QPair<QString, QString>> installWindowTexts(const QString &version);

// PowerShell script: waits for pid, copies the install folder to `previous`, runs the Inno
// installer (UAC). Dafin: it shows a window meanwhile (a progress bar through those steps, then
// fireworks and Open Dafin); Open Dafin starts the new copy and waits for `marker`; if the copy
// is gone without writing it, the old folder is copied back (UAC) and started. With no window
// (WPF missing) it behaves as before: when relaunch is set the installer starts the new copy
// itself and that copy is watched the same way.
QString windowsInstallScript(const InstallScriptArgs &args);

// The progress window's words as a PowerShell hashtable literal (translated, quoted).
QString windowsInstallTexts(const QString &version);

// The helper's result file in words for the user, or empty when it says the install went fine.
// An empty or missing result after an attempt means the helper never got to the end.
QString installResultMessage(const QString &result);

} // namespace drift
