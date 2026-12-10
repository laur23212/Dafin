# Dafin perf lab (Windows, Python 3, standard library only)

Repeatable scripted sessions against a real Dafin build, driven over Agent access (MCP over HTTP,
straight to the instance), so builds can be compared before/after. Written and first run on the
RTX 3070 laptop on 2026-12-10; results in `docs/perf/2026-12-10-baseline.md`.

Everything lives in `C:\perf` on the test PC: `projects\` (test projects), `work\` (per-run copies,
exports, saves), `results\<label>\`, media copies in `C:\perf\media` and `D:\perf\media`. Copy these
scripts to `C:\perf\bench`. Never point them at the user's own projects: every run works on a copy
in an isolated instance (`--agent-access --isolated-session`), which writes no recovery file, recents
or last-session path.

## Scripts
| File | Does |
|---|---|
| `dmcp.py` | Minimal MCP client: finds the instance in `~\drift\mcp-sessions\<pid>.json` (Qt RuntimeLocation = home on Windows), refuses non-isolated instances, times every call. CLI: `python -I dmcp.py <tool> '<json>'` |
| `build_stress.py` | `stress-900.drift`: 12 shape tracks × 35 + 8 text tracks × 60 titles = 900 clips, 880 keyframes, 300 s 1080p30, no media; plus `stress-900-mask.drift` (one keyframed mask) |
| `build_media.py` | `media-real.drift` from camera clips in `C:\perf\media` (main track, PiP with opacity keys, speeds, effects, crossfades, titles) |
| `build_heavy.py` | `media-heavy.drift` = media-real + a long 4K clip + 6 long WAVs on 6 audio tracks |
| `bench.py` | The benchmark: `python -I bench.py <project> <label> [--exe PATH]` |
| `compare.py` | `python -I compare.py base1 base2 [after1 …]` → `results\compare-*.md` |
| `soak.py` | Reliability soak: `python -I soak.py <project> <label> [--ops 400] [--seed 1]` |
| `fixedpoint.py` | Save → reopen three times with no edits and print the history hash each time: `python -I fixedpoint.py <copy.drift>` |

## bench.py scenarios (same order, times and waits every run; ~10 min)
S1 open (until the registry says loaded and `inspect` reports the path) + 15 s idle · S2 60 exact
seeks 0.25 s apart (golden-ratio spread) · S3 seek 0, play 20 s, pause · S4 30 single-op `apply`s
0.5 s apart (move, keyframe, split, add title on clips with room after them), then the same number
of `undo` · S5 = (S2, S3, S4) × 3 + 30 s idle · S6 60 s work-area export, h264 1080p crf 20 ·
S7 120 more keyframe edits, then save-as and wait until `dirty` is false.

Per scenario it cuts the `DafinPerf` once-a-second lines out of `%LOCALAPPDATA%\Dafin\Dafin\logs\dafin.log*`
(median of p95, worst max, over-33 totals per step), samples working set / private bytes / CPU of the
process every second (ctypes), and records every MCP round trip.

## soak.py checks
Random edits (move, split, keyframe, title, trim, duplicate, delete) with seeks and short plays, a
fixed seed so a failure replays. Every 5th edit: undo must return the exact pre-edit history hash,
redo the post-edit one. Every 60 ops: save-as, load back, HEAD hash / clip count / duration / history
total must match. Every call must answer within 30 s and the process must stay alive. At the end a
10 s export is re-imported and must probe as 10 s. New `crash-*.txt`, `[critical]`/`[fatal]`/assert
log lines and the private-memory trend are reported.

## Caveats
- Close every other Dafin first (shared log files; the runner refuses otherwise). Keep the user's
  Codex/ChatGPT off the Dafin MCP during runs: port 4731 belongs to the benchmark instance.
- MCP `save_project` waits for the write (`waitForSave`), so S7 is the full write time and blocks the
  GUI under MCP only; the UI saves in the background.
- MCP `seek` is an exact jump, not a scrub gesture: the scrub path needs Dafin Perf Recorder.
- Noise between two runs of the same build was 10-30 % on step timings: run each build twice.
