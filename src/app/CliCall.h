#pragma once

namespace drift {

// `dafin --call <op> ...` / `dafin --run <ops.json>`: one MCP call in a headless editor started
// for it, or in a running Dafin with --attach. Prints the reply's JSON and returns the exit code
// (src/app/mcp/McpCli.h). Never falls through to the GUI.
int runCliCall(int argc, char *argv[]);

} // namespace drift
