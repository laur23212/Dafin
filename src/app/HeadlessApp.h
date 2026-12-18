#pragma once

#include <QStringList>

class EditorState;

namespace drift {

// Runs the editor with no window, serving MCP over stdio and/or HTTP so automation can
// drive it on a server. Returns a process exit code; never falls through to the GUI.
int runHeadless(int argc, char *argv[]);

// The editor a windowless process works on: fonts, caches, the asset library, add-ons, the
// marketplace, and the startup project named in positional (program name first). Call once,
// after the QApplication exists. Shared with the one-shot --call / --run (CliCall.cpp).
EditorState *startHeadlessEditor(const QStringList &positional, bool isolated);
// Deletes this session's proxies; call after the event loop is done.
void stopHeadlessEditor();

} // namespace drift
