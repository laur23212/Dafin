#pragma once

#include <QString>

namespace drift {

// Dafin, Linux: the "Updating Dafin" window, as on Windows (windowsInstallScript in
// UpdateSafety.cpp draws that one). It has to outlive the Dafin being replaced, so it is a
// second copy of the installed AppImage, started as
//     <AppImage> --install-update-window <job.json>
// by linuxInstallLauncher(). It shows a bar while linuxInstallScript() swaps the files, then
// fireworks with Open Dafin and Close. The script does all the work; the window only follows it.
// Returns the process exit code.
int runInstallWindow(int argc, char **argv);

} // namespace drift
