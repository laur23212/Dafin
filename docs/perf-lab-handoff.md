# Handoff: Dafin performance lab on the user's Windows PC (Claude Code + Dafin MCP)

You are a Claude Code session on the user's own Windows PC. Your job: **measure Dafin's
performance on this real hardware, with repeatable scripted sessions driven through Dafin's MCP
server**, so changes can be compared before and after, and the next fixes go after measured costs
instead of guesses.

Context: a cloud chat (no Windows, no GPU, no Qt) made five rounds of speed changes and a recorder
tool, all by reading code. **None of it has been compiled, run or measured.** The notes are in
`HANDOFF.md` (newest section first) and the `DAFIN.md` rows "Scrubbing and the decoder quick wins",
"Memory on small PCs", "Smoother typing…", "Lighter edits and saves…", "Less work per frame…",
"Dafin Perf Recorder". The audits behind them: `docs/audit/AUDIT-B-perf-stability.md`,
`docs/audits/2026-11-19-preview-lag-and-safety-audit.md`.

## Rules from the user (keep them)

- **Do not push to GitHub** and do not start workflows unless the user asks in this chat. When code
  changes are ready, give the user the files for the "push chat" (patches from `git format-patch`
  plus the changed files), as the previous chats did.
- If you work in the repository, follow `CLAUDE.md` (own branch `claude/<task>` from the latest
  `origin/dafin-edition`, say which files you will change, judge model/effort first).
- **Never edit the user's own projects or their open editor.** Work on copies, in instances that
  MCP launches (`launch_instance`, isolated sessions), and save only into a scratch folder.
- Ask the user to close their own Dafin before a benchmark run: two instances share log files and
  disturb each other's timings.

## 1. What you have

### Timing switches (environment variables, per process, nothing saved)

| Variable | Effect |
|---|---|
| `DRIFT_PERF_LOG=1` | Once a second, for every timed step: `DafinPerf <step> n= p50= p95= max= sum= over16= over33=` (ms; `src/playback/stats/PerfLog.cpp`). `gui.stall` = how late a 16 ms GUI timer fired (the GUI thread was busy). "DafinPerf enabled" at start confirms it is on |
| `DRIFT_PLAYBACK_STATS=1` | A playback summary line at each pause |
| `QT_FORCE_STDERR_LOGGING=1` | Qt messages also go to stderr (otherwise only to the debugger on Windows) |

Timed steps worth knowing (grep `perf::Scope` / `perf::record` for all of them): `seek.gui`,
`seek.engine`, `seek.emit`, `composite.work`, `composite.work.approx`, `decode.wait`,
`frame.latency.seek`, `frame.readback`, `frame.arrive`, `snapshot.copy` (the per-edit project copy),
`edit.push`, `edit.finish`, `edit.tracks`, `gui.stall`.

### Logs

- `%LOCALAPPDATA%\Dafin\Dafin\logs\dafin.log` (+ `.1` `.2` `.3`): every message **with a
  timestamp**, rotating at 2 MB. Read this one for timings.
- `%LOCALAPPDATA%\Dafin\crash\dafin-log.txt`: the whole current session, no timestamps, recreated at
  each start. `crash-*.txt` beside it after a crash.
- The startup line `Resources: …` gives RAM, threads, GPU and the memory budget scale.

### Dafin MCP (docs/MCP.md is the reference; read its Workflow and Conventions sections)

Connect Claude Code through the stdio bridge, with the timing switches in its environment so the
instances it launches inherit them:

```
claude mcp add dafin --env DRIFT_PERF_LOG=1 --env DRIFT_PLAYBACK_STATS=1 --env QT_FORCE_STDERR_LOGGING=1 -- "C:\Program Files\Dafin\dafin.exe" --mcp-stdio
```

(Use the real install folder: the installer's registry key
`HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{873FEB4F-1F9C-446C-B88B-F39A64823BAA}_is1`
value `InstallLocation`, or `%LOCALAPPDATA%\Programs\Dafin`.) **Check that the switch reached the
instance**: after `launch_instance`, `dafin.log` must contain "DafinPerf enabled". If it does not
(the bridge may not pass its environment on), start the instance yourself instead and let the bridge
attach to it:

```powershell
$env:DRIFT_PERF_LOG = "1"; $env:DRIFT_PLAYBACK_STATS = "1"
Start-Process "C:\Program Files\Dafin\dafin.exe" -ArgumentList '--agent-access','--isolated-session','"C:\perf\work\project.drift"'
```

Bridge tools: `instances()`, `use_instance({id})`, `launch_instance({project, headless, wait})`,
`close_instance({id, discard})`. Homepage tools: `catalog`, `search({q})`, `toolbox({name})`,
`apply({ops})` (one undo step per batch), `inspect()`, `activity()`, `frames()`, `capture()`.
Ops used below (check exact arguments with `search`/`toolbox` first): `load_project`, `new_project`,
`save_project`, `seek`, `play`, `pause`, `place_clip`, `add_text`, `move_clip`, `split_clip`,
`set_keyframe`, `undo`, `redo`, `export_video` + `export_status`, `list_export_presets`.
Times are in seconds. Clips are referred to by the `clip` UUID from `inspect({clips:true})`.

Use a **window** instance (default), not headless, for UI costs: edits, scrubs and playback then go
through the real timeline and Properties panels, which is where most of the per-edit cost was.

### What MCP cannot do (needs the user, or the recorder)

Clicking through the asset tabs (Titles, Stickers, Effects…), scrolling their grids, dragging clips
with the mouse, typing into a title on the preview, and **scrubbing**: MCP `seek` is an exact jump,
not a scrub gesture (`beginScrub`/`endScrub`), so the scrub path (approximate frames, proxies while
scrubbing, paused thumbnail decoding) only runs when a person drags the playhead. For those, the user runs
**Dafin Perf Recorder** (`tools/perf-recorder`, built exe from the cloud chat): it starts Dafin with
the same switches, samples memory/CPU every second, marks slow moments with Ctrl+Alt+M, and zips
everything onto the desktop. You read the zip.

## 2. Set up the lab (once)

1. Make `C:\perf\` with `projects\` (read-only originals), `work\` (copies used by runs) and
   `results\`.
2. **Real project**: ask the user which heavy project to use; copy it (and know where its media
   is) into `projects\`. Never open the original.
3. **Synthetic stress project**, reproducible and media-free, built over MCP in a launched
   instance and saved to `projects\stress-900.drift`: about 900 clips on 20 tracks — mostly text
   and shape clips (no media needed), 480 stacked titles on a few tracks, ~880 keyframes spread
   over transform properties, a few speed changes and freezes if media exists. This mirrors the
   worst-case project the earlier chats measured (927 clips, 20 tracks, 880 keyframes, 480 stacked
   titles; numbers in `HANDOFF.md`, section edit-scaling). Build it in `apply` batches of ~50 ops.
   Also save a variant with one **keyframed mask** on a clip (for the GPU memory check below).
4. Write the benchmark as a script you can rerun (a markdown checklist of MCP calls plus a
   PowerShell sampler is enough): same order, same times, same waits, every run.

### Resource sampler (PowerShell, run alongside each scenario)

```powershell
# Every second: working set and committed memory (MB) and CPU seconds of every dafin.exe.
$out = "C:\perf\results\$(Get-Date -Format yyyyMMdd-HHmm)-resources.csv"
"time,pid,working_mb,private_mb,cpu_s" | Out-File $out
while ($true) {
  Get-Process dafin -ErrorAction SilentlyContinue | ForEach-Object {
    "{0},{1},{2:N0},{3:N0},{4:N1}" -f (Get-Date -Format HH:mm:ss), $_.Id, ($_.WorkingSet64/1MB), ($_.PrivateMemorySize64/1MB), $_.CPU
  } | Add-Content $out
  Start-Sleep 1
}
```

## 3. The benchmark (same every run)

Before each scenario note the time; afterwards cut that time range out of `dafin.log`. Wait ~3 s
between scenarios so the once-a-second summaries do not mix. Record MCP round-trip times too.

| # | Scenario | Steps (MCP) | Read |
|---|---|---|---|
| S1 | Open | `launch_instance({project})`; time until it returns | wall time, `Resources:` line, memory after 15 s idle |
| S2 | Seeks | 60 `seek` calls 0.25 s apart across the timeline, then 2 s wait | `seek.*`, `composite.work`, `decode.wait`, `frame.latency.seek`, `gui.stall` |
| S3 | Play | `seek(0)`, `play`, wait 20 s, `pause` | playback stats line, `composite.work`, `gui.stall`, `over33` counts, CPU |
| S4 | Edits | 30 single edits, one per `apply`, ~0.5 s apart: move a clip, set a keyframe, split, add a title; then 30 `undo` | `edit.*`, `snapshot.copy`, `gui.stall`, MCP time per op |
| S5 | Long session | S2+S3+S4 three times in a row | memory growth (sampler), whether it falls back while idle |
| S6 | Export | 60 s of the timeline at 1080p with a preset; poll `export_status` | wall time, CPU, editor `gui.stall` during the export |
| S7 | Save | `save_project` after S5 (≈100–200 undo steps) | wall time of the call |

Run each scenario on both projects. Write a results table per run in `C:\perf\results\` (median of
p95 per step, worst max, over33 totals, peak memory, wall times) and keep the raw log slices.

## 4. What to compare

1. **Baseline**: the Dafin the user has installed now. Run the full benchmark twice (to see the
   noise) before anything else.
2. **After**: a build that includes the seven local patches the cloud chat produced (rounds 1–5 and
   the recorder; the user has them as `dafin-perf-patches.zip` for the push chat; base
   `dafin-edition` 12a00cb, first patch already on GitHub as `claude/scrub-quick-wins`). The user
   decides how that build is made (push chat + GitHub Windows build, or a local build per
   `docs/BUILDING.md` if this PC has the toolchain).
3. Same benchmark, same projects. Report per scenario: before → after, and whether the difference
   is bigger than the noise between the two baseline runs.

## 5. Checks the earlier chats could not do (do these once the "after" build exists)

- **Proxy while scrubbing** (round 1, user + recorder: MCP cannot scrub): with a 4K/HEVC clip that
  has a proxy, the user drags the playhead back and forth for 20 s: fewer `decode.wait` ms than
  baseline, and no flicker when the preview switches between proxy and original frames. Afterwards
  `capture` at the settled frame must be the full-quality original.
- **Decode-mode change** (round 1): change Settings › decode mode while playing: no freeze, no
  audio gap.
- **Keyframed mask** (round 2): play the masked variant for 30 s with GPU memory visible
  (Task Manager › Performance › GPU, "Dedicated/Shared GPU memory"): flat after round 2, rising
  before.
- **Low memory** (round 2): run with `DAFIN_SIMULATE_FREE_FILE=C:\perf\free.txt` (a file holding a
  number of MB, read live); write `300` into it during playback: playback and sound continue, the
  log shows trims, memory drops.
- **Typing a title** (round 3) and **asset tabs** (Titles/Stickers first open): user + recorder.
- **Per-edit snapshot** (round 4): `snapshot.copy` in S4 on the stress project, before vs after.
- **Save** (round 4): S7 wall time, before vs after; the saved file must open and its undo history
  must work (`list_history`, `undo_to`).
- **Toolbar/keyframe bindings** (round 5): `gui.stall` during S3 with a keyframed clip selected.

## 6. Leads not taken yet (pick by what the numbers show)

- Titles tab first open (~350 ms on the Linux VM) and Stickers first-open stall (200–340 ms):
  profile first (QML profiler needs a build with it; otherwise time tab opens with the recorder).
- A changed timeline track is still converted to JavaScript whole (3–6 ms for 120 clips).
- Saving: after round 4 the next cost is the per-state JSON text conversion; the real fix is undo
  states stored as differences (file format change: needs the user's decision).
- Export speed: never profiled. A 1080p export breakdown (decode, effects, encode) could matter
  more to users than editor latency.
- Decisions for the user (listed in `HANDOFF.md`): long-GOP footage as a proxy reason, stopping the
  audio sink after a pause, lower preview scale while scrubbing.
- Not speed but more urgent: audit B-01…B-03 (autosave can overwrite or delete the crash snapshot).

## 7. First steps for you

1. Read this file, `HANDOFF.md` (top sections), and `docs/MCP.md` (Connect, Several instances,
   Workflow, Conventions).
2. Ask the user: which heavy project to copy, where Dafin is installed, whether this PC can build
   Dafin, and to close their own Dafin during runs.
3. Connect MCP, launch an instance, confirm "DafinPerf enabled" in `dafin.log`.
4. Build the stress project, write the benchmark script, run the baseline twice, and show the user
   the table before changing anything.
