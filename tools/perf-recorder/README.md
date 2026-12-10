# Dafin Perf Recorder

A small Windows program that records what Dafin's performance work needs, so a user can do the
slow thing in Dafin and send one file back.

## Using it

1. Double-click **Dafin Perf Recorder.exe**. It finds Dafin by itself (the installer's registry
   entry, Program Files, or `dafin.exe` next to it). If it cannot, drag `dafin.exe` onto it.
2. Close Dafin first if it is open; the recorder asks.
3. Dafin opens. Do what feels slow. When something is slow right now, press **Ctrl+Alt+M**: you
   hear a beep and the moment is marked in the log.
4. Close Dafin. A zip named `Dafin performance log <date> <time>.zip` appears on the desktop and
   File Explorer shows it.

Windows SmartScreen may say the file is unrecognised (it is not signed): **More info → Run anyway**.

## What the zip holds

| File | What |
|---|---|
| `summary.txt` | Marks, peak memory and CPU, and the slowest timing steps |
| `session.log` | Everything Dafin printed, each line with the time, and the marks |
| `resources.csv` | Memory (working set, committed) and CPU of Dafin and its workers, every second |
| `dafin-log.txt` | Dafin's own log of the session (`%LOCALAPPDATA%\Dafin\crash`) |
| `dafin.log*` | Dafin's rotating log, the files changed during the session |
| `crash-*.txt` | Crash reports written during the session, if any |

No project, media or settings files are included. Paths in the logs can contain the Windows
user name.

## What it switches on

Only for the Dafin it starts, through environment variables (nothing is saved):

- `DRIFT_PERF_LOG=1`: Dafin prints `DafinPerf <step> n= p50= p95= max= sum= over16= over33=` once a
  second for every timed step (`src/playback/stats/PerfLog.cpp`), and `gui.stall` when the GUI
  thread was busy.
- `DRIFT_PLAYBACK_STATS=1`: a playback summary at each pause.
- `QT_FORCE_STDERR_LOGGING=1`: Qt messages reach the recorder's pipe on Windows.

Processes Dafin starts (the export worker, the software-OpenGL relaunch on weak PCs) are followed
too; the recording ends when the last `dafin.exe` of the family has closed.

## Building

Plain Go, standard library only (no cgo, no modules to download):

```
cd tools/perf-recorder
go test ./...
GOOS=windows GOARCH=amd64 go build -trimpath -ldflags "-H windowsgui -s -w" -o "Dafin Perf Recorder.exe" .
```

`summary.go` (the summary and CSV) is platform independent and tested by `summary_test.go`;
`main_windows.go` and `winapi_windows.go` hold the Windows side.
