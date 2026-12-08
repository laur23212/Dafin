# AUDIT-A: structure (duplication, dead code, half-finished features, test gaps, build/CI hygiene)

Date: 2026-12-08. Read-only audit: no code was changed, nothing was pushed.
Branch audited: `claude/push-next-4.8` at `c5b4643` ("Local AI split-model regex, auto-rig smoothing stays on its own side, rod-chain test expectation", 2026-12-08 16:59). It is the branch with the most recent commit of the 40 on `origin`. `dafin-edition` is at `a196184` (= `push-next-4.6`), so 4.8 is ahead of it. There is no `push-next-4.7` on the remote. If another branch holds newer unpushed work, this audit does not see it.

## How to read this

- **Nothing was compiled or run.** Every finding is from reading code and from text searches (`git grep`, small Python scripts that count identifiers). Treat all of it as **unverified** until a build confirms it. Where a finding rests on a heuristic, the heuristic is named and so is its false-positive risk.
- "confirmed unused" = the name appears only in its declaration and definition. No QML, C++, test, JSON, script or doc reference exists, and no string-built `invokeMethod` was found for it. "probably unused" = only tests reference it, or a dynamic call cannot be ruled out.
- Scope: Dafin-owned code in `src/`, `tests/`, `scripts/`, `.github/`, `CMakeLists.txt`, `cmake/`. Skipped: `src/**/i18n`, `third_party/`, `resources/themes/bundled` (1,213 generated skin files), generated and build output. Drift names (`drift::`, `.drift`, `DRIFT_*`) were left alone and are not findings.
- Tags: **SAFE-TO-FIX** = a local change with no behaviour or API decision. **NEEDS-DECISION** = the owner has to choose a policy first. **RELEASE-BLOCKER** = could cause a crash or data loss.
- Confidence is about whether the finding is true as described (high / medium / low), not about how bad it is.

## Check first: what already exists

| Area | Status | What exists |
|---|---|---|
| 1. Duplicated logic | **MISSING** | No document. `docs/audits/` and `docs/asset-audit/` cover other topics. |
| 2. Dead / unreachable code | **MISSING** | `tools/asset-audit/*.py` and `docs/asset-audit/reconciliation.csv` audit assets only, not code. |
| 3. Half-finished features | **PARTIAL** | The repo has **zero** `TODO/FIXME/XXX/HACK` markers (`git grep`, whole `src tests scripts .github cmake`). Unfinished work is recorded as prose: 24 lines with `IMPLEMENTED_UNTESTED` in `DAFIN.md`, 11 in `HANDOFF.md`, plus `docs/audits/2026-11-19-preview-lag-and-safety-audit.md` Part B (autosave/recovery, relink, export default). That earlier audit is reconciled with the code in finding 1. |
| 4. Test gaps | **MISSING** | Only per-feature "NOT run" notes in `HANDOFF.md`. |
| 5. Build / CI hygiene | **PARTIAL** | `docs/BUILDING.md`, `CLAUDE.md` (parallel-chat rules) and a skip report in `tests.yml:317`. No hygiene review. |
| Architecture doc | **PARTIAL** | `DAFIN.md` is a 293-line feature ledger (one table row per feature, many rows several KB long), not an architecture map. |

Note: the earlier audit lives in `docs/audits/` (plural). This one is in `docs/audit/` (singular) as requested. You may want one folder.

## Numbers behind the ranking

| Measure | Value | Method |
|---|---|---|
| QML files / C++ source files (src) | 1,062 / 992 | `git ls-files` |
| QML components with no reference outside CMake | 2 | name search over all src, tests, CMake |
| QML calls into a C++ singleton member that does not exist | **0** | 31 singleton names, 2,372 `Q_INVOKABLE` / `Q_PROPERTY` members. "Exists" means the identifier occurs in any C++ file, so this is coarse. |
| `Q_INVOKABLE` / `Q_PROPERTY` never used from QML or data files | 235 of 2,372 | of those, 42 are mentioned only in their declaration and definition |
| Source `.cpp` not mentioned by name in any test | 135 of 478 (69,600 of 262,216 LOC) | name heuristic; **overstates** for `AppController*.cpp`, which are tested through `EditorState` (see finding 3) |
| MCP tools not named in `tst_mcp.cpp` | 136 of 362 | tool-name search; a tool may be covered by a generic loop |
| `QSKIP` branches | 257 in `tst_engine.cpp`, 40 in `tst_editorstate.cpp` | `git grep` |
| Compiler warning flags | none | `-Wall`, `-Wextra`, `-Werror`, `/W3`, `/W4`, `/WX` all absent |

## Top 25 findings, ranked by risk and benefit

### 1. RELEASE-BLOCKER (data loss) — Autosave can overwrite an unanswered crash snapshot, and "New session" deletes it with no copy
- **Where:** `src/app/editor/ProjectFileController.cpp:160-172` (autosave tick), `:189-190` (quit write), `:2761` (`writeRecoveryFile`), `:2892-2897` (`discardAutosave` → `newProject` → `deleteRecoveryFile`, `:2822`); `src/qml/Main.qml:1448-1462` (retry timer gives up after 20 tries at 150 ms).
- **Evidence:** the tick checks `m_dirty`, playing/exporting and `m_recoveryCurrent`, but never `m_recoveryAvailable`. `writeRecoveryFile` starts with only the `m_isolatedSession` check. The quit path is guarded for *deleting* the file (`:195`) but not for the synchronous *write* at `:190`. So if the "Unsaved work from last session" dialog did not appear (it stops after about 3 s, for example behind another dialog), the user edits, and the next autosave replaces the crashed session's snapshot. `discardAutosave` removes the snapshot at once with no confirmation and no copy. This is items 1A, 1B and 1C of the 2026-11-19 audit; none is fixed in this branch.
- **Confidence:** high that the guard is missing (read directly). Medium that the dialog-not-shown case occurs in practice (not reproduced; nothing was run).
- **Minimal safe fix:** in the tick, in `writeRecoveryFile` (both paths) and at `:190`, return early when `m_recoveryAvailable`. Separately, make `discardAutosave` move the file to `recovery/discarded/autosave-<time>.json` and keep the last 3.
- **Tag:** RELEASE-BLOCKER. The guard is SAFE-TO-FIX. Keeping discarded copies is NEEDS-DECISION (disk use, retention).

### 2. NEEDS-DECISION — Four different "is this path safe?" rules for untrusted archives
- **Where:** `src/engine/addons/AddonPackage.cpp:68`, `src/core/base/ZipArchive.cpp:27` (used at `:173`), `src/engine/project/ProjectBundle.cpp:63` (built on `safeFileName` at `:53`), `src/app/online/library/UserLibrary.cpp:123`. Related `safeFileName`: `AssetProvider.cpp:500`, `MarketInstall.cpp:98`, `ProjectBundle.cpp:53`.
- **Evidence:** the bodies differ. `ZipArchive` (the extractor everything shares) rejects a leading `/` or `\`, any `..` substring (so a file named `my..clip.mp4` is refused) and `:`; it accepts empty segments (`a//b`) and `.` segments (`a/./b`), has no length cap and no embedded-NUL check. `AddonPackage` caps length at 512, rejects `\`, `:`, absolute paths and empty, `.` and `..` segments. `UserLibrary` has no length cap. `ProjectBundle` caps at 4096 and delegates to a per-segment check. I could not construct an escape from the `ZipArchive` rule by reading, so this is divergence, not a demonstrated hole.
- **Confidence:** high that the rules differ; low that it is exploitable.
- **Minimal safe fix:** one `drift::paths::isSafeRelativePath` in `core/base`, with a table-driven test (`a//b`, `./a`, `a/../b`, `a\b`, `C:x`, NUL, 5000 chars, `my..clip`). Switch the four call sites one at a time.
- **Tag:** NEEDS-DECISION (the `..`-substring rule rejects legal names; choose strict or segment-based).

### 3. NEEDS-DECISION — Project save/load/export orchestration is barely tested
- **Where:** `src/app/editor/appcontroller/AppControllerProject.cpp` (1,686 LOC): 9 of its 61 methods are referenced by any test. Also `ProjectFileController.cpp` (project save, load, recovery) is large and its recovery/discard path has no test (finding 1).
- **Evidence:** per-file method coverage by name (`test_gap2.py`). Caveat: the name search counts a method as covered if any test mentions it, so real coverage is lower, not higher. `AppController*.cpp` files are exercised through `EditorState` in `tst_editorstate.cpp` (428 tests), which the file-level name check cannot see.
- **Confidence:** medium.
- **Minimal safe fix:** add tests first for: autosave does not overwrite a pending snapshot; discard keeps a copy; save then reopen round trip with missing media; `exportWithSettings` rejects a bad target without touching the project.
- **Tag:** NEEDS-DECISION (which behaviour to pin).

### 4. NEEDS-DECISION — The updater and the add-on installer, both of which run downloaded content, have the lowest test coverage of the network code
- **Where:** `src/app/online/updates/UpdateChecker.cpp` (1,832 LOC, 11 of 90 methods referenced by tests); `src/app/online/addons/AddonManager.cpp` (2,277 LOC, 10 of 70); `OnlineAssets.cpp` (11 of 51); `MarketInstall`/`StockInstaller` (40%).
- **Evidence:** same method-name measure as finding 3. `tst_updateasset.cpp` and `tst_addonpackage.cpp` exist and cover the asset and package formats, not the manager state machines.
- **Confidence:** medium.
- **Minimal safe fix:** a state-machine test with a fake network reply for the update path: hash mismatch leaves no partial file; cancel mid-download; second check while one is running.
- **Tag:** NEEDS-DECISION.

### 5. NEEDS-DECISION — The tag-triggered release workflow can never pass for Dafin's version numbers, and source builds report 0.9.1
- **Where:** `.github/workflows/release.yml:3-6` (runs on any `v*.*.*` tag), `:28-30` (tag must equal the `project(Drift VERSION …)` version), `:39-41` (also `packaging/arch/PKGBUILD` `pkgver`), `:157` (pushes to `CutWire-Studios/homebrew-tap`); `CMakeLists.txt:9` (`project(Drift VERSION 0.9.1`), `:153-161` (`DAFIN_VERSION` override); `packaging/arch/PKGBUILD:3` (0.9.1); `flatpak/org.cutwire.Drift.metainfo.xml:92` (latest release 0.9.1); `.github/workflows/package.yml:61`.
- **Evidence:** tags `v4.0.0 … v4.4.0` exist, but `CMakeLists.txt` says 0.9.1, so `release.yml`'s verify step fails for any of them. Real releases go through `dafin-release.yml` (manual dispatch) which passes `-DDAFIN_VERSION`. Any build without that flag (a local build, `build.yml`, possibly nightly) reports `0.9.1` (`DAFIN.md:63` says the splash shows "Version 0.9.1"). Whether the update check then offers 4.x to such builds was not checked.
- **Confidence:** high on the mismatch; low on user impact.
- **Minimal safe fix:** decide which release path is real. Either delete the tag trigger from `release.yml` (keep `workflow_dispatch`), or bump `CMakeLists.txt`/`PKGBUILD`/metainfo to the real version in the same commit as each release.
- **Tag:** NEEDS-DECISION.

### 6. NEEDS-DECISION — Every CI and release job depends on someone else's repositories
- **Where:** `CutWire-Studios/FFmpeg-Builds` (`package.yml:87-88`, `msstore.yml:36-37`, `tests.yml:33`); `CutWire-Studios/Drift-Addons` release `packages` (`package.yml:250,267,609,627,1125,1151,1423,1474`, `tests.yml:132,418,563`); `CutWire-Studios/CI-Builder` (comment `package.yml:1109`); `CutWire-Studios/homebrew-tap` (`release.yml:157`).
- **Evidence:** the workflows download binaries from the upstream organisation's releases. If upstream deletes, renames or re-tags, Tests, Build and Release all fail at once. Nothing pins them by checksum in the files read.
- **Confidence:** high that the dependency exists; medium that no checksum is checked (not read in every job).
- **Minimal safe fix:** mirror the three artefacts into a repo you control, and add a `sha256sum -c` after each download.
- **Tag:** NEEDS-DECISION.

### 7. NEEDS-DECISION — Third-party actions pinned by moving tag in jobs that hold signing secrets
- **Where:** `Minionguyjpro/Inno-Setup-Action@v1.2.6` (`package.yml:999`); `ilammy/msvc-dev-cmd@v1` (3 uses); `jurplel/install-qt-action@v4` (6 uses). Secrets in the same workflow: macOS certificate and notary keys (`package.yml:1285-1293`), Android keystore (`:1746-1748`). `dafin-release.yml` passes `secrets: inherit`.
- **Evidence:** `uses:` list (`actions/*@v4` are first-party; the three above are not). A tag can be moved by its owner.
- **Confidence:** high on the facts; whether the Windows installer job can see the macOS/Android secrets was not traced.
- **Minimal safe fix:** pin the three third-party actions to full commit SHAs; replace `secrets: inherit` with the specific secrets each reusable call needs.
- **Tag:** NEEDS-DECISION (cost: periodic bump of SHAs).

### 8. NEEDS-DECISION — Tests can skip silently, and CI has no floor
- **Where:** `tests/tst_engine.cpp` (257 `QSKIP`), `tests/tst_editorstate.cpp` (40); `.github/workflows/tests.yml:317` (prints skips).
- **Evidence:** reasons in `tst_engine.cpp`: 38 "ffmpeg not available to generate a test clip", 33 "No GPU compositor available", 30 "OpenGL offscreen context unavailable", 20 "GPU effect executor unavailable", 26 about missing H.264/AAC/other encoders, 10 "ffmpeg not on PATH". If a runner image loses ffmpeg or GL, a large share of the engine suite turns green by skipping. The workflow reports the count but does not compare it with anything.
- **Confidence:** high on the counts; the share that skips on the real runners was not measured.
- **Minimal safe fix:** after `ctest`, fail when the skip count exceeds a stored baseline (a number in the workflow file), and bump it deliberately.
- **Tag:** NEEDS-DECISION.

### 9. SAFE-TO-FIX — No compiler warnings are enabled anywhere
- **Where:** `CMakeLists.txt`, `cmake/*.cmake`, `tests/CMakeLists.txt`, `CMakePresets.json`. The only compile options are `cmake/DriftBuildSpeed.cmake:50` (split DWARF) and `CMakeLists.txt:191` (WASM exceptions).
- **Evidence:** no `-Wall`, `-Wextra`, `-Werror`, `/W3`, `/W4`, `/WX` in any CMake file. Recent breakages were found only by a full CI run on another platform: the Windows `malloc_trim` failure fixed in `a196184`, and the Android build failure from a variable named `slots` (`push-next-4.4` tip).
- **Confidence:** high.
- **Minimal safe fix:** add `-Wall -Wextra` (GCC/Clang) and `/W3` (MSVC) as a CMake option, on by default in CI only, without `-Werror`. Count the warnings first, then decide on `-Werror` per directory.
- **Tag:** SAFE-TO-FIX (the option); `-Werror` would be NEEDS-DECISION.

### 10. NEEDS-DECISION — 136 of 362 MCP tools are not named in `tst_mcp.cpp`, including destructive ones
- **Where:** `tests/tst_mcp.cpp:153` (`catalogDispatcherParity` checks that tools exist, not what they do). Not named: `delete_clip`, `duplicate_clip`, `cut_selection`, `remove_track`, `move_to_track`, `move_track`, `remove_asset`, `replace_asset`, `set_clip_speed`, `remove_effect`, `remove_keyframe`, `cancel_export`, `package_project`, `import_media_bytes`, `install_addons`, plus 120 more.
- **Evidence:** `test_gap2.py` tool-name search over `src/app/mcp/tools/*`. The tools may be exercised by a loop or through `tst_editorstate.cpp` calling the same controller methods.
- **Confidence:** medium.
- **Minimal safe fix:** a table-driven MCP test that, for each destructive tool, builds a small project, calls it, and checks one undo restores the project.
- **Tag:** NEEDS-DECISION (it is a large list; start with the 15 that delete or overwrite).

### 11. NEEDS-DECISION — Half-finished: "Render timeline N" for queued exports is documented as shipped, but nothing in the code triggers it
- **Where:** `src/app/editor/sessions/WorkspaceController.h:26` (comment: "Queuing an export keeps the queued timeline as Render timeline N"), `:69` and `.cpp:262` (`addRenderTimeline`), `.h:71`/`.cpp:283-285` (`addRenderTimelineFromOpen`); `src/qml/components/shell/OpenRenderTimelineLink.qml:3-8` (the "Open its timeline" link, which reads `job.workspaceId`); `CMakeLists.txt:3287`; `DAFIN.md:147` (the Workspaces row says the link is "the queue row's Open its timeline link").
- **Evidence:** `git grep addRenderTimeline` finds only the definitions and the tests (`tst_editorstate.cpp:18415,18443`). Nothing in `ExportQueue` or `main.cpp` calls it, `ExportQueue` has no `workspaceId` field (`git grep -i workspaceId src/app/editor/export` is empty), `ExportQueuePanel.qml` never mentions it, and nothing instantiates `OpenRenderTimelineLink`. So the feature described in `DAFIN.md` exists in code and tests but cannot happen in the app on this branch. A lost hunk in a merge or a rebase is a likely cause; `push-final` has a "Revert Merge day79…" commit, but I did not trace which commit dropped it.
- **Confidence:** medium-high. A call through a path my search did not cover (a signal wired by a name string) is the one thing that would disprove it.
- **Minimal safe fix:** none without a decision. Either finish it (call `addRenderTimeline` when a job is queued, store the id on the job, show the link in `ExportQueuePanel.qml`) or remove the link and the unused method, and fix the `DAFIN.md` row either way.
- **Tag:** NEEDS-DECISION.

### 12. SAFE-TO-FIX — Five "text-only" layer methods are confirmed unused, and the comment that justifies them is wrong
- **Where:** `src/app/editor/AppController.h:1069` (comment "kept for the MCP tools and scripts that use them"), `:1071-1075` (`removeTextLayer`, `duplicateTextLayer`, `moveTextLayer`, `setTextLayer`, `previewSetTextLayer`); `src/app/editor/appcontroller/AppControllerTextLayers.cpp:257-282`.
- **Evidence:** referenced only in those two files. The MCP tools `remove_text_layer` etc. are dispatched to the `*StyleLayer` functions (`McpDispatcherExtended.cpp:1713` calls `removeStyleLayer`). `addTextLayer` is used (`TextInspector.qml:242`) and stays.
- **Confidence:** high (confirmed unused in the repo). External scripts calling them by name through some other route cannot be ruled out.
- **Minimal safe fix:** delete the five wrappers (about 25 lines) and the comment, or keep them and correct the comment.
- **Tag:** SAFE-TO-FIX.

### 13. SAFE-TO-FIX — Four confirmed-unused entry points in the 2,042-line composite file
- **Where:** `AppControllerComposite.cpp:1034` `addTransformClip` (header `AppController.h:1281`), `:1346` `transformParentAt` (`:1323`), `:1389` `compositeSequences` (`:1330`), `:1679` `separateAllAudioTracksFromSelection` (`:1341`).
- **Evidence:** each appears only in its declaration and definition; no QML, test, MCP or doc reference. Their siblings (`addTransformLayerAbove`, `sequenceTabs`, `separateAllAudioTracks`) are used.
- **Confidence:** high.
- **Minimal safe fix:** remove them. `AppControllerComposite.cpp` also has the lowest test coverage in the group that touches clip structure, so deleting dead branches there helps the next test pass.
- **Tag:** SAFE-TO-FIX.

### 14. NEEDS-DECISION — Backend features with no UI caller (probably features lost or never wired)
- **Where / what:** `ProjectFileController.h:185` `clearRecentProjects` (no "Clear recent" button); `UpdateChecker.h:160` `installNow` (defined `.cpp:654`; the update dialog uses other calls); `DiagnosticsController.h:30` `showReportFolder`; `AudioAlignController.h:48` `canSyncSimilar`; `TrackingController.h:112` `confidenceStrip`; `AppController.h:1913` `removeBookmarkNearPlayhead`; `ExportQueue.h:100` `requestShowPanel`; `MogrtRenderer.h:54` `urlFor`; `KeyframeController.h:49` `collidesWith` and `MaskingController.h:185` `hasSelectedCutoutMask` (used only by tests).
- **Evidence:** zero QML references and two or fewer C++ mentions. `installNow` is named in `DAFIN.md:59` as part of the updater, so it was meant to be used.
- **Confidence:** high that nothing calls them; each one needs a person to say whether the UI was intended.
- **Minimal safe fix:** for each, either add the missing control or delete the method; do not leave both states.
- **Tag:** NEEDS-DECISION.

### 15. SAFE-TO-FIX — Other confirmed-unused or test-only helpers (cleanup list)
- **Where:** `AppController.h` lines `628` `copyDebugInfo`, `838` `relinkAdjustment`, `888` `previewSetClipSize` (1 test), `908` `previewSetClipMask`, `927` `timelineHasVisualClips`, `944` `sourceTimeAtPlayhead`, `1009` `trimGestureChangedProject` (tests only), `1783` `addFaceProp`, `1792` `previewSetAudioEffectParam`, `1834/1837/1840` `trackSolo/trackVolume/trackPan` (tests only), `1853` `trackClipDisplay`, `1855` `trackShowChannelWaveforms` (tests only), `1881` `adjustmentLaneCount`, `2093` `exportProject` (a 3-line wrapper, `AppControllerProject.cpp:837`); `LayoutStore.h:31-32` `panelFraction`/`setPanelFraction` (tests only); `ProjectFileController.h:232` `isZipArchive`; `src/qml/components/assets/AiToolCard.qml:29,85` "Coming soon" branch is unreachable because all 12 tools in `AiToolsTab.qml:17-52` have `available: true`.
- **Evidence:** the same name search as finding 12. `addFaceProp` is named in `DAFIN.md:21` and `HANDOFF.md` as a feature, so check with its owner before removing. Methods used only by tests are "probably unused".
- **Confidence:** high for the zero-reference ones, medium for the test-only ones.
- **Minimal safe fix:** remove the zero-reference ones in one commit, leave the test-only ones for a decision.
- **Tag:** SAFE-TO-FIX (zero-reference); the rest NEEDS-DECISION.

### 16. SAFE-TO-FIX — Dead QML component: `AndroidDownloadJobRow.qml`
- **Where:** `src/qml/components/android/AndroidDownloadJobRow.qml` (registered at `CMakeLists.txt:3092`). The second candidate, `OpenRenderTimelineLink.qml`, belongs to finding 11.
- **Evidence:** the name occurs only in the CMake list. Checked across all of `src`, `tests`, `resources`, docs. A `Loader { source: "…" }` built from a string would not show, but no string containing the name exists.
- **Confidence:** high.
- **Minimal safe fix:** remove the file and its CMake line.
- **Tag:** SAFE-TO-FIX.

### 17. NEEDS-DECISION — `resolveModelDir` is copied six times, with different "is the model there?" checks and inconsistent override variables
- **Where:** `src/engine/ml/audio/AstClassifier.cpp:36`, `ClapTagger.cpp:35`, `DemucsSeparator.cpp:27`, `src/engine/ml/speech/DeepFilterDenoiser.cpp:56`, `diarization/SpeakerDiarizer.cpp:31`, `transcription/SileroVad.cpp:24`.
- **Evidence:** all call `PackageSearchPaths::defaultSearchPaths(env, relative, package)` and loop over the roots. `DemucsSeparator` accepts a root when the model file is a non-empty file; `SpeakerDiarizer` when two named files merely exist. The override variables are `DAFIN_VOCALS_MODEL_DIR` for one and `DRIFT_DIARIZE_MODEL_DIR` for another.
- **Confidence:** high.
- **Minimal safe fix:** `PackageSearchPaths::findModelDir(env, relative, package, requiredFiles)` that requires every file to exist and be non-empty. Keep each caller's variable names.
- **Tag:** NEEDS-DECISION (the empty-file check would turn a half-downloaded model from "present" into "missing", which is probably what you want).

### 18. SAFE-TO-FIX — `carriesAudio(Clip)` is copied three times with identical bodies
- **Where:** `src/app/jobs/ai/VocalRemoverController.cpp:28`, `src/app/jobs/audio/AudioAlignController.cpp:24`, `src/app/jobs/audio/AudioToolsController.cpp:34`; a `Track` variant at `src/engine/audio/analysis/AudioFrameAnalysis.cpp:79`.
- **Evidence:** the three bodies are character-for-character the same; the comment above each says "the same rule as" the other tools, which is the maintenance trap (a rule change must be made three times).
- **Confidence:** high.
- **Minimal safe fix:** one `drift::clipCarriesAudio()` in `core/model/Clip.h`; replace the three.
- **Tag:** SAFE-TO-FIX.

### 19. NEEDS-DECISION — `percentile` / `median` implemented about ten times, with different input rules
- **Where:** `src/app/style/StyleProfile.cpp:25` (expects sorted), `src/engine/audio/analysis/AudioEvents.cpp:31,42`, `AudioSync.cpp:18`, `LoudnessMeter.cpp:239`, `src/engine/diagnostics/BenchStats.cpp:28,37` (already public in `BenchStats.h:33-35`), `sheets/AudioSheet.cpp:91`, `src/playback/stats/PerfLog.cpp:31` (sorted), `PlaybackStats.h:124-125`, `src/engine/ml/vision/detection/SceneDetect.cpp:266` (public in `SceneDetect.h:188`), `ModelAutoRig.cpp:22`.
- **Evidence:** some take sorted data, some sort a copy; interpolation was not compared line by line. Merging could move numbers a little, which matters for `tst_benchstats` and any golden values.
- **Confidence:** high that it is duplicated; low on whether they differ numerically.
- **Minimal safe fix:** reuse the already-public `BenchStats::percentile` where the inputs are unsorted vectors of double; leave the rest.
- **Tag:** NEEDS-DECISION.

### 20. SAFE-TO-FIX — Two QML names for the same object
- **Where:** `src/app/main.cpp:1107-1108` registers both `EditorState` and `AppController` as singletons of the same `editorState`. QML uses `AppController.` in only 4 files, 6 times (`ColorEyedropper.qml`, `MarketTimelineAdd.qml` ×3, `MarketplaceView.qml`, `VoiceoverDialog.qml`), against about 5,475 uses of `EditorState.`.
- **Evidence:** the `git grep` count above.
- **Confidence:** high.
- **Minimal safe fix:** change those 4 files to `EditorState.`, then drop the second registration.
- **Tag:** SAFE-TO-FIX.

### 21. NEEDS-DECISION — Desktop and Android UIs are parallel copies that must be edited together
- **Where:** `src/qml/AndroidTimeline.qml` (1,617 lines) beside `TimelinePanel.qml` (2,951); `AndroidEditor.qml`, `AndroidPreview.qml` beside `PreviewPanel.qml`; 123 files with "Android" in the path.
- **Evidence:** `DAFIN.md` rows list both files for the same feature (for example the group-trim row names `TimelinePanel.qml` / `AndroidTimeline.qml`). A change made to one is easy to miss in the other. The Android CI job is a compile smoke test only (`android.yml:3`), so QML behaviour on Android is never run.
- **Confidence:** medium (no divergence bug was shown, only the risk).
- **Minimal safe fix:** none now. Add one line to `CLAUDE.md`: a change to a desktop timeline/preview behaviour says whether Android was updated.
- **Tag:** NEEDS-DECISION.

### 22. NEEDS-DECISION — Qt version drift between desktop and Android, and stale minimums
- **Where:** desktop CI uses 6.10.3 (`tests.yml:24`, `package.yml:62`, `msstore.yml:31`); Android uses 6.11.1 (`android.yml:21`, `playstore-aab.yml:30`, `package.yml:1599`); `CMakeLists.txt:195` needs `Qt6 6.10` but `:738` says `qt_standard_project_setup(REQUIRES 6.5)`; `docs/BUILDING.md:16` says "6.10+"; `DAFIN.md` quotes measurements on "Qt 6.12".
- **Evidence:** the shipped Android build runs a Qt minor that no test job ever runs. The comment at `CMakeLists.txt:199` already records a 6.10-vs-6.11 plugin mismatch problem.
- **Confidence:** high on the numbers.
- **Minimal safe fix:** fix `:738` to 6.10 (SAFE). Moving CI to 6.11 is NEEDS-DECISION.
- **Tag:** NEEDS-DECISION.

### 23. NEEDS-DECISION — Four test files hold 61,000 lines, run serially, and share state
- **Where:** `tests/tst_engine.cpp` (19,936 lines, 413 slots), `tst_editorstate.cpp` (19,902, 428), `tst_mcp.cpp` (11,518, 252), `tst_core.cpp` (9,292, 222); `tests.yml:285` ("Serial, not ctest -j: the suites share QStandardPaths::AppDataLocation test-mode state").
- **Evidence:** a crash in one slot ends that whole executable's results; the suites cannot run in parallel because they share on-disk state; a compile error in any of them blocks the rest of that file. Adding tests to a 20k-line file is slow to build.
- **Confidence:** high on the sizes; the effect on CI time was not measured.
- **Minimal safe fix:** none needed now. For new tests, give each executable its own `AppDataLocation` via a per-test temp dir so they can run with `ctest -j`.
- **Tag:** NEEDS-DECISION.

### 24. NEEDS-DECISION — 24 `DAFIN.md` lines record work as "IMPLEMENTED_UNTESTED"; nothing says which are now green
- **Where:** `DAFIN.md:18` (GIF looping), `:39-40` (online providers), `:69,73,76,78` (Scene Titles, Keycaps), `:100`, `:166-167` (weather effects), `:169`, `:246` (transitions) and 12 more; `HANDOFF.md` has 11 "NOT run" sections; `docs/scene-keycaps.md`, `docs/scene-titles.md`, `docs/filmora-wfp-*.md`.
- **Evidence:** the markers were written when the work had no Qt to build with. Later CI runs may have made many true "tested", but the rows were not updated. A reader cannot tell what is verified. There is no `TODO` convention (zero hits), so this prose is the only record.
- **Confidence:** high on the count; low on how many are stale.
- **Minimal safe fix:** one pass after the next green CI: replace the marker with `NATIVE_TESTED (<test name>)` or keep it.
- **Tag:** NEEDS-DECISION.

### 25. SAFE-TO-FIX — Docs that no longer match the repo
- **Where:** `HANDOFF.md` (682 lines, the top section is branch `claude/edit-scaling`, a stack of per-branch notes with no index); `DAFIN.md:63` (splash "Version 0.9.1", see finding 5); `docs/BUILDING.md:16` vs `CMakeLists.txt:738`; `docs/audits/` vs `docs/audit/` (two folders); `CLAUDE.md` still says branch from `dafin-edition` while the working branches are `push-next-4.x`.
- **Evidence:** the line counts and references above.
- **Confidence:** medium.
- **Minimal safe fix:** move finished `HANDOFF.md` sections to `docs/handoffs/` with a one-line index; pick one audit folder.
- **Tag:** SAFE-TO-FIX.

## Checked, no action needed

- **QML wired to a backend that does not exist:** none found. All `EditorState.*` and 30 other singleton member names used in QML exist in C++ (coarse test: the identifier occurs in some C++ file).
- **C++ files missing from the build:** none. Every `.cpp` is in CMake or a glob; the 33 not named literally are headers that are included.
- **Orphan or unregistered tests:** none (all 79 `tst_*.cpp` appear in `tests/CMakeLists.txt`; no registered test lacks a file).
- **Unregistered QML:** none (1,062 on disk; 1,009 listed in CMake, the remaining 53 are `*_Preview.qml` fixtures registered by glob).
- **Settings keys:** of 85 read and 83 written keys, only a few are one-sided and they are migration reads or removals (`preview/guideType` `AppController.cpp:1036`, `preview/hardwareDecode` `PlaybackEngine.cpp:188`, `ui/barLayouts` removal `PreferencesController.cpp:567`). Not findings. One to look at later: `mcp/token` and `mcp/webSecret` are written to `QSettings` (`McpServer.cpp:168-169`) and no read of those keys was found; if they are read by a key-prefix route they sit in plain text.
- **Network code:** the asset providers share one request builder (`AssetProvider::makeRequest`, `AssetProvider.cpp:239-245`: redirect policy and a 20 s timeout), so the apparent inconsistency across 17 files was a false alarm. Dropped.
- **Zip extraction:** has size caps and a bomb guard (`ZipArchive.cpp:186,231-237`).

## Not covered

- Anything that needs a build: warnings, ODR problems, unused includes, link-time dead code.
- Runtime behaviour of every finding (all static).
- `resources/themes/bundled` (1,213 generated QML skin files, checked by CI per `DAFIN.md`), `third_party/`, i18n.
- Branches other than `claude/push-next-4.8`.

## Method (reproducible)

Scripts are not in the repo. They were small Python files over `git ls-files` that did: QML registration vs disk and component-name references (`qml_dead.py`); C++ files vs CMake (`cpp_unbuilt.py`); QML singleton members vs C++ identifiers (`qml_backend.py`); `Q_INVOKABLE`/`Q_PROPERTY` reference counts (`invokable_dead.py`); per-file method and MCP-tool name coverage in tests (`test_gap.py`, `test_gap2.py`); settings-key reads vs writes (`settings_keys.py`). Every count above can be re-derived with `git grep -w <name>`.
