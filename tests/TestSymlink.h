// Dafin: a real symbolic link for tests that need one.
//
// QFile::link makes a symlink on Linux and macOS, but on Windows it writes a ".lnk" shortcut
// (a small file with another name), which is not what these tests are about. So on Windows a real
// link is made with CreateSymbolicLinkW; that needs Developer Mode or an elevated process, and when
// the system refuses, the caller skips the test instead of failing it.
#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX // windows.h must not turn std::min / std::max into macros
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

namespace testlinks {

// True only when `linkPath` now is a real symbolic link to `target` (a file or a folder).
inline bool makeSymlink(const QString &target, const QString &linkPath)
{
#ifdef Q_OS_WIN
    const QString from = QDir::toNativeSeparators(linkPath);
    const QString to = QDir::toNativeSeparators(target);
    DWORD flags = 0x2; // SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE (Developer Mode)
    if (QFileInfo(target).isDir())
        flags |= 0x1; // SYMBOLIC_LINK_FLAG_DIRECTORY
    if (!CreateSymbolicLinkW(reinterpret_cast<LPCWSTR>(from.utf16()),
                             reinterpret_cast<LPCWSTR>(to.utf16()), flags))
        return false;
#else
    if (!QFile::link(target, linkPath))
        return false;
#endif
    return QFileInfo(linkPath).isSymLink();
}

} // namespace testlinks

// Skips the running test (with the reason) when a real symlink cannot be made here.
#define MAKE_SYMLINK_OR_SKIP(target, linkPath)                                                    \
    do {                                                                                          \
        if (!testlinks::makeSymlink((target), (linkPath)))                                        \
            QSKIP("Cannot create a real symbolic link here (Windows needs Developer Mode or "     \
                  "an elevated process).");                                                       \
    } while (false)
