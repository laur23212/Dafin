# Audit B: performance and stability (read-only)

Date: 2026-12-08. Branch: `claude/push-next-4.8` at `c5b4643b` (the newest branch, holding the unpushed
updates; `dafin-edition` = `push-next-4.6`). Static reading only: nothing was compiled, run or
profiled, and no code was changed. **Every finding is UNVERIFIED at run time**; "confidence" says how
sure the code reading is.

Scope: `src/` (C++ and QML). Prompt A's exact exclusions were not in this chat, so this audit left out
`third_party/`, `tests/`, `tools/`, `wasm/`, Android Java, the asset and data folders (`effects/`,
`transitions/`, `looks/`, `presets/`, fonts, `asset-library/`) and generated code. The Drift names
(`drift::`, `DRIFT_*`, `.drift`, `Drift` QML module) are left alone everywhere, including in the fixes.

Status 2026-12-10: B-08, B-12, B-16 and B-24 are fixed on `claude/scrub-quick-wins` (see the DAFIN.md row
"Scrubbing and the decoder quick wins"); B-04, B-10, B-11 and B-19 on `claude/memory-caps` (row "Memory on small
PCs: what low memory frees"), which also found animated masks filling the GPU cache one texture per frame; B-15 on `claude/panels-and-audio`; B-14 on `claude/edit-snapshot` (unchanged tracks reused, not yet measured). B-02 and B-25 are largely covered since segmented exports moved into the
export worker (HANDOFF.md, round 3 of `claude/edit-scaling`).

## Check first: what already exists

| Area | Status | What exists |
|---|---|---|
| 1. Playback and render hot paths | PARTIAL | `docs/audits/2026-11-19-preview-lag-and-safety-audit.md` (scrub lag, 7 causes); `HANDOFF.md` (edit scaling on a 927-clip project, measured); DAFIN.md rows "Drops without the stall", "Long sessions and huge timelines", "Hardware-sized budget"; `DRIFT_PERF_LOG` (`PerfLog`), `dafin --bench`, `BenchPhases`. Missing: per-frame allocation and file-stat review. Four of the Nov-19 one-line gates are still not applied (B-08). |
| 2. Threading | PARTIAL | No threading audit. Designed-in safety: `ClipReaderPool` `inFlight`/retire, `PresentClaims`, `GpuFenceGate` (+ `tst_gpufencegate`), audio snapshot handover in `AudioMixer`. |
| 3. Crash risks | PARTIAL | Crash dialog and reports exist (`CrashReport_win.cpp`, `CrashReport_posix.cpp`, `StartupGuard`, `SafeMode.h`, `tst_safemode`, `DAFIN_FORCE_CRASH`); exports under 2 minutes run in a worker process. The Nov-19 recovery gaps (Part B 1A, 1B, 1C) are **still open** (B-01, B-03). |
| 4. Resource leaks | PARTIAL | `ResourceBudget` (caches sized to RAM, pressure trims every 4 s, `releaseFreedMemory`), undo sharing. Missing: GPU texture caches and the LUT cache (B-10, B-11). |
| 5. Weak PC (4 GB, OpenGL 3.2) | EXISTS | `core/base/LowSpec.h`, `app/LowSpecStartup.cpp` (decision, llvmpipe relaunch, notice), `tst_lowspec`, Settings › Performance. Gaps: B-04, B-09, B-18. |
| 6. GPU paths | EXISTS | `HwEncodeFallback` + `EncoderProbe` chain (NVENC → AMF → QSV → VAAPI → CPU), `Nv12ExportQueue` (CUDA → PBO), `CudaGlInterop` return codes (C17), hardware-decode fallback counter, `docs/cuda-benchmark.md`. Gaps: B-05, B-17. |

GLSL is `#version 330` / `300 es` only, so nothing needs more than OpenGL 3.3.

## Top 25 findings, ranked by user impact

Tags: **SAFE-TO-FIX** (minimal, keeps every feature) or **NEEDS-DECISION**. **RELEASE-BLOCKER** = can
cause a crash or data loss.

### B-01 Autosave overwrites an unanswered crash snapshot. RELEASE-BLOCKER, SAFE-TO-FIX
- Where: `src/app/editor/ProjectFileController.cpp:160-171` (autosave tick), `:2761` (`writeRecoveryFile`, no `m_recoveryAvailable` guard), `:186-190` (quit with unsaved work writes it too).
- Scenario: Dafin crashed; on restart the "Unsaved work from last session" dialog does not appear (the Main.qml retry gives up behind the language prompt) or the user closes it. They edit something; 60 s later autosave replaces `recovery/autosave.json`. The crashed session's work is gone. Quitting with unsaved changes does the same.
- Confidence: high (carried over from the Nov-19 audit, Part B 1A; still not fixed).
- Fix: `if (m_recoveryAvailable) return;` at the top of `writeRecoveryFile` (or write to `autosave-<time>.json` while one is pending).

### B-02 Long exports run inside the editor while autosave is paused. RELEASE-BLOCKER, SAFE-TO-FIX
- Where: `src/app/editor/appcontroller/AppControllerProject.cpp:1053-1054, 1076-1083` (exports ≥ 120 s, `SegmentedExport.h:44`, run in the editor process; only shorter ones use the worker process), `ProjectFileController.cpp:166` (autosave skipped for the whole export).
- Scenario: the user edits for 50 s, starts a 10-minute export. A driver or decoder crash during the export takes the editor down; the recovery file is from before those edits (and any made during the export). The finished segments survive, the edits do not.
- Confidence: high on the code; unverified whether the UI allows editing during an export.
- Fix: write a recovery snapshot (the async path) when an export starts, and let the tick run during exports (it already works on a worker).

### B-03 The crash snapshot is deleted without a copy. RELEASE-BLOCKER, SAFE-TO-FIX
- Where: `ProjectFileController.cpp:2892-2897` (New session → `newProject` → `deleteRecoveryFile` `:2822-2828`); imports of other editors' projects call `deleteRecoveryFile` at `:1248, 1363, 1444, 1534, 1569, 1603, 1637`; startup deletes a snapshot judged older by file time only (`:2853-2854`).
- Scenario: one wrong click on "New session", or opening a Filmora project from the start screen while the question is still pending, and the last session is gone. A restored or synced project file with a newer mtime silently deletes a real snapshot.
- Confidence: high (Nov-19 Part B 1B/1C, still open).
- Fix: move instead of delete, to `recovery/discarded/autosave-<time>.json`, keep the newest 3.

### B-04 Memory-pressure trim closes the decoders that are playing, on the GUI thread. SAFE-TO-FIX
- Where: `src/app/main.cpp:944-949` → `ClipReaderPool::releaseAll` (`src/engine/decode/readers/ClipReaderPool.cpp:224-238`, `keepNone`), `stopWorkerEntry` (`:109-123`, blocking `closePath` + `thread->wait()`).
- Scenario: a 4 GB PC under memory pressure (every ≤ 30 s while it lasts). Every worker not inside a read at that instant is closed, including the clips under the playing playhead and the audio decoders. Playback stalls while the files reopen (`avformat_find_stream_info`), the audio thread blocks on the reopen (dropout), and the GUI freezes while each worker is joined. The comment at `main.cpp:946` says playing decoders keep running; they only do if they are mid-read.
- Confidence: high on the code, impact unmeasured.
- Fix: keep the same workers the idle sweep keeps (`keepVideoWorkerLocked`, `m_activeAudioPaths`) and hand the detached workers to the sweep thread to stop, instead of stopping them on the GUI thread.

### B-05 The GPU encoder test runs inside the editor. RELEASE-BLOCKER, NEEDS-DECISION
- Where: `src/engine/encode/export/EncoderProbe.cpp:150-219` (`runProbe` calls `Exporter::testEncode` in-process), `:221-230` (detached thread), started 5 s after launch (`main.cpp:1388`); runs again after every GPU/driver/FFmpeg change.
- Scenario: a broken NVENC/AMF/QSV driver crashes during the test encode while the user is already editing (often right after a driver update, when they reopened a project). `kInProgress` only stops it happening twice. Quitting during the probe also leaves the thread encoding while static objects are destroyed (possible crash report on close).
- Confidence: medium.
- Fix: run each test encode in the export worker process (the same path short exports use); keep the results format.

### B-06 A stack overflow still closes Dafin silently. SAFE-TO-FIX
- Where: `src/app/platform/CrashReport_win.cpp:106-188` (the filter runs on the overflowed stack: `swprintf_s`, a 2.5 KB `message` buffer, `MessageBoxW`), `:284` (no `SetThreadStackGuarantee`); `CrashReport_posix.cpp:58, 366-371` (`sigaltstack` is per thread and only set on the main thread).
- Scenario: deep recursion on any thread (Windows) or on a worker thread (Linux): the handler faults again and the process vanishes without a report or dialog, the exact case the crash dialog was built to end.
- Confidence: medium; unverified.
- Fix: Windows: `SetThreadStackGuarantee(64 KB)` in install, and when the code is `EXCEPTION_STACK_OVERFLOW` write the report and show the box from a new thread (`CreateThread` + `WaitForSingleObject`). Linux: install an alternate stack in each long-lived thread (compositor, GL, decoder workers) at thread start.

### B-07 A crash on a worker thread leaves the editor usable behind the crash box. RELEASE-BLOCKER, NEEDS-DECISION
- Where: `CrashReport_posix.cpp:210-291` (`onSignal` waits for the dialog process), `CrashReport_win.cpp:106-188` (`MessageBoxW` on the crashing thread).
- Scenario: a decoder or compositor thread crashes. The GUI thread keeps running: the user can keep editing and autosave can still fire from a damaged heap. Pressing OK ends the process and those edits are lost.
- Confidence: medium.
- Decision: block input (for example, a flag the GUI checks to disable the window) or say in the box that changes made now will be lost.

### B-08 Four Nov-19 scrub quick wins are still not applied. SAFE-TO-FIX
- Where: `src/playback/PlaybackEngine.cpp:1133` (scrubbing reads the full-size original, never the proxy), `src/app/editor/AppController.cpp:569-574` (filmstrip and waveform decoding are not suspended while scrubbing), `PlaybackEngine.cpp:1136-1138` (scope readback every paused composite, scrubs included), `ProjectFileController.cpp:166` (autosave snapshot taken while scrubbing).
- Scenario: scrubbing 4K/HEVC on the weak PC: the slowest decode path while background decoders compete for the same cores.
- Confidence: high (verified against the current code).
- Fix: the one-line gates from the Nov-19 audit (Part A 1, 2, 5, 7).

### B-09 Drivers that refuse the 3.3 core profile, or builds without Mesa, get no software-OpenGL fallback. NEEDS-DECISION
- Where: `src/app/LowSpecStartup.cpp:228-231` (`coreProfileFailed` cancels the relaunch), `:55-65` (`softwareGlAvailable` false on Windows arm64 and macOS), `main.cpp:483`.
- Scenario: an old Intel or AMD driver offers 3.3+ in a compatibility context but not core. Dafin shows "OpenGL context unavailable" and starts with a dead preview, although the bundled llvmpipe would work.
- Confidence: medium.
- Fix: allow the relaunch when `coreProfileFailed && softwareGlAvailable()`; keep the message for the rest.

### B-10 GPU textures are never released under memory pressure, and several caches never shrink. SAFE-TO-FIX
- Where: `src/engine/gpu/GlRuntime.h:142-158, 225` (`staticTextures`, `faceSwapPhotos`, `paramImages`, `programs`: kept until shutdown); `GlRuntime.cpp:3218-3236, 3891-3911`; `releaseCaches` (`:1279-1295`) clears neither; the trim handlers in `main.cpp:943-949` never call `releaseCaches`.
- Scenario: a long session trying many effects and Filmora-linked overlays: every image asset and image parameter stays in video memory. On integrated GPUs that is system RAM, so the 4 GB PC swaps while the budget code thinks it trimmed everything.
- Confidence: medium.
- Fix: clear `paramImages`, `staticTextures`, `faceSwapPhotos` in `releaseCaches`, register `drift::gl::runtime().releaseCaches()` as a trim handler, and cap `paramImages` with an LRU.

### B-11 The LUT cache keeps every look ever opened. SAFE-TO-FIX
- Where: `src/engine/color/CubeLut.cpp:161-164, 438-470` (`cacheSlot` has no bound; cleared only by `invalidateLutLookups`); filled by look thumbnails (`src/ui/imageproviders/color/ColorImageProvider.cpp:49`) and warm-ups (`src/app/color/ColorController.cpp:591`).
- Scenario: about 0.57 MB per look (33³ floats + the baked RGBA8 tile). Scrolling a 500-look pack keeps about 290 MB for the session.
- Confidence: high on the code.
- Fix: LRU of 64 entries (the thumbnail cache next to it is already bounded at 256).

### B-12 Changing the decode mode blocks the GUI and audio threads. SAFE-TO-FIX
- Where: `ClipReaderPool.cpp:306-314` (`resetVideoDecoders`: a `BlockingQueuedConnection` per worker while holding `m_mutex`), reached from `PlaybackEngine::setDecodeMode` (`PlaybackEngine.cpp:641`).
- Scenario: the user changes Settings › decode mode during playback with a slow software 4K decode in progress. The GUI waits for each worker in turn, and the audio thread blocks on `m_mutex` in `readAudioInterleaved`: frozen window and an audio gap.
- Confidence: high on the code.
- Fix: copy the worker pointers under the lock, release it, then invoke (queued is enough, since readers re-check the mode).

### B-13 No exception barrier on the compositor and export threads. RELEASE-BLOCKER, NEEDS-DECISION
- Where: `src/playback/preview/CompositorService.cpp:28-57` (`CompositorWorker::composite`); no `try`/`catch` anywhere in `engine/compositor`, `playback`, `engine/encode`, `engine/decode`.
- Scenario: a 4K composite on a 4 GB PC: `std::vector` or Skia throws `std::bad_alloc` → `std::terminate` → crash. `QImage` allocation failures return null and are handled; container allocations are not.
- Confidence: medium.
- Fix: catch `std::bad_alloc` in `composite` (emit an invalid frame and trim caches) and in the export frame loop (end with "Not enough memory").

### B-14 Every edit copies the whole project on the GUI thread. NEEDS-DECISION
- Where: `CompositorService.cpp:204-239` (`snapshot()` = `detachedCopy()` after each `invalidateSnapshot`), `PlaybackEngine.cpp:360-368` (audio keeps the previous one too).
- Scenario: on the 927-clip project the copy is part of every edit (HANDOFF: 21-27 ms per edit); live, compositor, audio and retired copies can coexist, which matters on 4 GB.
- Confidence: medium (copy-on-write sharing may make it cheaper than it reads; measure `snapshot.copy` with `DRIFT_PERF_LOG=1`).
- Decision: only after measuring. If it shows: share unchanged tracks between snapshots, as undo already does (`shareUnchangedClipsWith`).

### B-15 The first audio read of a newly opened file blocks the audio thread. NEEDS-DECISION
- Where: `ClipReaderPool.cpp:125-140` (open is queued on the worker), `:539-570` (`readAudioInterleaved` waits behind it), `:579-586` (only paths already active are pre-opened).
- Scenario: playback reaches an audio clip from a file not opened yet (or reopened after B-04): the audio thread waits for `avformat_find_stream_info` on that file, an audible gap on slow disks.
- Confidence: medium.
- Fix: open audio workers for clips starting within the read-ahead, as `warmVideoFrames` does for video.

### B-16 File stats on every frame. SAFE-TO-FIX
- Where: `src/engine/compositor/FrameCompositor.cpp:838-840` (`decodedStillImage`: `QFileInfo` per still per frame), `:202-209` (`maskMediaDurationUs`), `GlRuntime.cpp:3893-3896` (`paramImageTexture`).
- Scenario: photos, stickers, looping masks and image parameters on an HDD, a USB stick or a network folder (or with an antivirus scanning): each frame waits on the file system, several times.
- Confidence: high on the code; the cost is unmeasured.
- Fix: cache the stat result per path for 1 s.

### B-17 No recovery after a GPU reset. NEEDS-DECISION
- Where: `src/engine/gpu/GlRuntime.cpp:1247-1272` (`exec`: a failed `makeCurrent` returns false every time after); no `glGetGraphicsResetStatus` or `isValid()` check after start.
- Scenario: a Windows driver timeout (TDR) on an iGPU. The context is lost, the preview stays black until restart, and in-editor exports write placeholder frames (each with a warning).
- Confidence: medium.
- Fix: on `makeCurrent` failure or a non-zero reset status, `shutdown()` and let `ensureReady()` rebuild once; show the existing "preview unavailable" state if that fails too.

### B-18 The software-OpenGL relaunch has no CPU limits. NEEDS-DECISION
- Where: `LowSpecStartup.cpp:104-117` (sets `LIBGL_ALWAYS_SOFTWARE`, `GALLIUM_DRIVER`; nothing else).
- Scenario: on a 2-core 4 GB PC both the Qt Quick render thread and the `DafinGL` thread draw on llvmpipe, each with its own worker threads, alongside decoding. The interface can become too slow to use.
- Confidence: low; unverified.
- Decision: test with `DAFIN_FORCE_WEAK=gl`, then consider `LP_NUM_THREADS` (for example, half the cores) and a lower preview cap.

### B-19 The still-image cache has no byte limit on desktop. SAFE-TO-FIX
- Where: `FrameCompositor.cpp:832` (the byte cap is Android-only), `:862-879`; `ResourceBudget.cpp:156`.
- Scenario: a 4K export with stickers and photos: about 33 MB per entry, 8 entries (265 MB) on a 4 GB PC, 32 (1 GB) on 16 GB.
- Confidence: high on the code.
- Fix: also cap bytes at a share of `Budget::poolBytes`.

### B-20 Decoder threads are torn down after QGuiApplication is gone. RELEASE-BLOCKER, SAFE-TO-FIX
- Where: `ClipReaderPool.cpp:11-13, 31-51` (function-local static; the destructor does blocking invokes and `QThread::wait` during static destruction); `main.cpp:1432` (nothing releases the pool at quit; `GlRuntime` uses `qAddPostRoutine`, the pool does not).
- Scenario: closing Dafin can hang or crash in teardown, and a crash then shows the crash dialog on a normal close.
- Confidence: low; unverified.
- Fix: `QObject::connect(&app, &QCoreApplication::aboutToQuit, [] { ClipReaderPool::instance().releaseAll(); });`.

### B-21 The audio mixer can read the live project. RELEASE-BLOCKER, SAFE-TO-FIX
- Where: `src/engine/audio/AudioMixer.cpp:594` (falls back to `m_project` when there is no snapshot), `:474-485` (`setProject` clears the snapshot); `PlaybackEngine.cpp:341-351`.
- Scenario: switching projects while playing: between the clear and the next push, the audio thread reads the live project the GUI thread is changing. The window is short, but it is a data race on project data.
- Confidence: medium.
- Fix: return silence when there is no snapshot (the audio path always pushes one when play starts).

### B-22 Changing "Memory use" races the threads that read the budget. SAFE-TO-FIX
- Where: `src/core/base/ResourceBudget.cpp:228-231` (`current()` returns a plain global), `:263-274` (`configure` rewrites `g_budget` and `g_hardware`, which holds a `QString`); called at run time from `PreferencesController.cpp:1393-1401`.
- Scenario: decoder, compositor and sweep threads read `current()` while the GUI rewrites it. The numbers are plain integers (a torn read is harmless); the `QString` in `g_hardware` would crash only if read off the GUI thread (not checked).
- Confidence: medium.
- Fix: publish the budget as an atomically swapped `std::shared_ptr<const Budget>`, or copy under `g_mutex`.

### B-23 Playback rate is read unsafely on the audio thread, and the paused sink never sleeps. SAFE-TO-FIX
- Where: `PlaybackEngine.cpp:541-551` (the comment says `pause()` stops the sink; `pause()` at `:906-925` does not), `PlaybackEngine.h:331` (plain `double`), `fillAudio` `:1213, 1225`; `AudioOutputChannel.cpp:224-226` (paused = sink keeps pulling silence).
- Scenario: a rate change lands mid-buffer (harmless today, misleading for future edits). After the first play the audio thread wakes every buffer forever, which costs battery on laptops.
- Confidence: high on the code; the impact is low.
- Fix: make the rate `std::atomic<double>` and correct the comment; NEEDS-DECISION for suspending the sink after some seconds paused (start latency trade-off).

### B-24 Two full-frame allocations per decoded frame on the CPU path. SAFE-TO-FIX
- Where: `src/engine/decode/readers/ClipReader.cpp:150-187` (`frameToRgba`: `av_frame_get_buffer`, then `QImage::copy()`).
- Scenario: CPU export, thumbnails and tools: an extra 8 MB allocation and copy per 1080p frame (33 MB at 4K).
- Confidence: high.
- Fix: allocate the `QImage` first and `sws_scale` straight into its bits (rotation 0); keep `transformed()` for rotated sources.

### B-25 Preview and in-editor exports share one GL thread. NEEDS-DECISION
- Where: `GlRuntime.cpp:1169-1228` (one `DafinGL` thread), `:1247-1272` (every composite is a blocking call onto it); long exports run in-editor (B-02).
- Scenario: during a long export the preview and thumbnails wait behind export frames, so the editor looks frozen while exporting.
- Confidence: high on the code; unmeasured.
- Decision: accept it and dim the preview during exports, or give segmented exports their own worker process (which also fixes B-02).

## Suggested order
1. B-01, B-03, B-02 (data loss; small, local changes in `ProjectFileController`).
2. B-04, B-12, B-08 (weak-PC stutter; one-line to small changes).
3. B-06, B-20, B-21, B-13 (crashes and silent exits).
4. B-10, B-11, B-19, B-16 (memory and file-system cost).
5. Decisions: B-05, B-07, B-09, B-14, B-17, B-18, B-25.

Each worker prompt should start with the check-first step (EXISTS / PARTIAL / MISSING) and add tests in
`tst_editorstate` / `tst_lowspec` where the change has logic.
