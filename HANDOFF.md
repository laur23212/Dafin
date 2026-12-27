# HANDOFF: Linux interface size fits small screens, branch `claude/linux-interface-size`
Base: `origin/dafin-edition` (444e8379). One commit. NOT pushed: the user asked for files for a push chat, which
merges it (CLAUDE.md rules 2-3).
Done (row "Linux: interface size on small screens" in `DAFIN.md`).
Run: `tst_uiscalefit` compiled with g++ and passed. On the user's laptop (1920x1200, 160% text), the released AppImage
started with the factor this code picks (`QT_SCALE_FACTOR=0.6875`) shows the whole editor; at the default it was cut off.
**No Qt here: the changed Qt files and QML were not compiled or run. CI is the first build.**
i18n not regenerated (one new string; CI runs `update_translations`).
Check after the build (Linux, X11, text scaling 160%, no `QT_SCALE_FACTOR` set): first start shows Export and the video
track; the log says "interface size 110%"; Settings > Appearance > Interface size changes it at once and survives a
restart; with text scaling 100% nothing changes. The user's `~/.local/share/applications/dafin.desktop` carries
`QT_SCALE_FACTOR=0.6875` as a stopgap: remove it once this is installed, or it overrides the setting.

# HANDOFF: Improve accent, branch `claude/improve-accent`
Base: `origin/dafin-edition` (444e837). Two commits (the second adds Intonation); replaces the first bundle. NOT pushed: the user asked for files for a push chat, which
merges it (CLAUDE.md rules 2-3).
Done (row "Improve accent" in `DAFIN.md`): the engine (`AccentEngine.*`), the editor side (`AccentController.*`), the
panel (AI tab, Speech tab), the clip menu, two add-ons, the assistant's `list_accents` / `improve_accent`, tests, docs.
Run: the app, `tst_accent` (19 passed) and `tst_mcp` (283 passed, 21 skipped) built and run on Linux with Qt
6.10.2 (Skia off in that build). The running app was clicked through with a stand-in engine: menu, download
prompt, track choice, words, run, undo, original after a restart.
audio.cpp v0.9.8's real program accepts the command lines; option and field names were checked against its source.
**No model was downloaded or run here (Hugging Face is out of reach), so nobody has heard a result yet.**
i18n not regenerated (CI runs `update_translations`).
Check after the build (Windows), on a clip of your own voice:
1. Right-click › Improve accent, download, American English. Is it your voice, is the accent right, is it in sync?
   Then the same clip with Intonation on Mine, the native speaker's and Mine, by AI.
2. Neutral on the 8 GB card. Vulkan with AuK is the least proven part: its makers only mention CUDA.
3. A whole track, Check the words first with one word changed, Use the original recording, Undo.
Risks: AuK on Vulkan and on 8 GB (it reloads between stages there, so it is slow); Chatterbox on Vulkan (falls back to
the processor by itself); Vevo2 with an accent sample is a use its makers do not describe, so whether the accent comes through is open;
Kokoro reads names and mixed languages the native way.
Left out: Romanian and other accents Kokoro has no voice for; keeping background music (denoise or split it first).

# HANDOFF: Linux update window like Windows, branch `claude/linux-update-window`
Base: `claude/linux-hybrid-gpu` (ad62a00), whose commit this branch carries too. The user approved merge and release 5.6.2.
Done (row "Linux: the update window" in `DAFIN.md`).
Run: `tst_updateasset` 27 passed on Qt 6.10.2 (9 of them run the Linux script and launcher for real); the window compiled
and run offscreen through open, close, a new copy that dies, a read-only folder and no display; `UpdateChecker.cpp`
compiled. **`main.cpp` and the whole app were not built here: CI is the first full build.**
Check on the release after 5.6.2 (the first update a Linux copy can do): Update, Open new version, the window appears
after Dafin closes, Open Dafin starts the new version, What's new shows.

# HANDOFF: Linux runs on the NVIDIA card, AppImage update check, branch `claude/linux-hybrid-gpu`
Base: `origin/dafin-edition` (bfef3b6). One commit. NOT pushed: the user asked for files for a push chat, which
merges it (CLAUDE.md rules 2-3).
Done (row "Linux: fast graphics card, AppImage updates" in `DAFIN.md`):
- `GpuOffload.h` (rule), `GpuPreference.*` (facts, variables), `main.cpp` (editor, export worker, bench), `LowSpecStartup.cpp`
  (restart on the other GPU when the NVIDIA card gives no OpenGL), `DebugReport.cpp` (Preferred GPU row on Linux).
- `CMakeLists.txt`: the update feed is on for `DRIFT_DISTRIBUTION=appimage`; it was Windows only.
Run: `tst_gpuoffload` compiled and passed; the feed block configured with CMake for appimage / nightly / flatpak / none;
the variables set inside a running process before its first GLX context do select the NVIDIA card.
**No Qt here: the changed Qt files were not compiled. CI is the first build.**
Check after the build (Linux hybrid laptop), started without prime-run: the log's `Resources:` line names the NVIDIA card;
Settings > Preview > Graphics card is there; Power saving + restart goes back to the integrated GPU; an export uses the
NVIDIA card; Settings > Updates checks. The AppImage's in-place update has never run: try it on the release after this one.
Known: scrubbing 4K is slower per step on the NVIDIA card (p50 19 -> 82 ms), a possible next fix.

# HANDOFF: every TTS option, Kitten TTS, Audio8-TTS, save speech as a file, branch `claude/tts-options`
Base: `origin/dafin-edition` (e83fe70). One commit. NOT pushed: the user asked for files for a push chat, which
merges it (CLAUDE.md rules 2-3).
Done (row "Speech: every engine's own settings; Kitten TTS and Audio8-TTS" in `DAFIN.md`): engine settings panel
(`EngineOptions.qml`), Audio8 and three Kitten engines on audio.cpp (`AudioCppTts.cpp`), their add-ons and eSpeak NG,
Add to media / Save file in the takes, `engine` + `engine_options` for the assistant, `docs/MCP.md`, `CHANGELOG.md`.
Run: changed C++ compiled file by file against Qt 6.4.2 headers (not the 6.10 the project needs), `tst_romanianspeech`
syntax-checked, `EngineOptions.qml` loaded offscreen with stand-in controls, qmllint found no syntax errors.
**Not built, not linked, no test run, no model downloaded or run. CI is the first build.**
i18n not regenerated (CI runs `update_translations`).
Check after the build (Windows): Speech tab, each installed engine: open options, move a slider, Preview; reopen the
app, the value is kept. Install Audio8 and each Kitten model and Preview once (this proves the audio.cpp release has
these families and that the command lines are right). Add to media, drag onto the timeline; Save file as FLAC and WAV.
Chatterbox with CFG weight 0 sounds as before; 0.5 is slower but clean.
Risks: audio.cpp v0.9.8 release builds are assumed to include `audio8_tts`, `kitten_tts`, `kitten_tts2`; the GGUF
file patterns were read from the Hugging Face listings and not downloaded.
Left out: Chatterbox Turbo and voice conversion, MOSS instruction and quality fields, an import button for
Supertonic custom voices, Japanese in Kitten TTS2 Mini.

# HANDOFF: drag-select autoscroll follows the pointer like Filmora, branch `claude/marquee-proportional-scroll`
Base: `origin/dafin-edition` (e9e66fb). One commit. NOT pushed: the user asked for files for a push chat (CLAUDE.md rules 2-3).
Replaces the hold/ramp of `claude/marquee-ease-in`, which is already in this base: on any conflict in
`TimelineMarqueeScroll.qml` or `tst_marqueescroll.qml` this branch wins.
From two new recordings (Filmora and Dafin, same drag-select, 60 fps, frame-by-frame measurement of scroll and pointer):
- Filmora: no hold, no ramp over time. Speed = about 20 to 23 px/s per pixel of pointer depth: 125 px/s 5 px into the band,
  425 px/s at the edge of the tracks, 750 to 1150 px/s once outside. Held still, the speed stays constant.
- Dafin: nothing, then a flat 100 px/s whatever the pointer did.
Done (row "Drag-select scrolls the timeline" in `DAFIN.md`, rewritten):
- `TimelineMarqueeScroll.qml`: `holdDelay`, `rampTime`, `rampStart`, `step()`, `ease()`, `heldSince` removed. New
  `gain` 22, `maxSpeed` 2400, `edge` 20, `speed(depth)`, `axisSpeed()` (px/s); `tick()` moves `speed * dt`, dt = real time
  since the last tick (first tick 16 ms, capped 50 ms). Edge rules (start inside a band, panel API) unchanged.
- `tst_marqueescroll.qml`: hold/ramp tests replaced by: starts at once, speed proportional to depth, further out is faster,
  a brush only creeps, far outside runs fast, back to the middle stops at once, swing reverses at once, a stalled frame
  does not leap. Original six behaviour tests kept.
- `CHANGELOG.md`, `DAFIN.md`.
Run: nothing compiled or run here (no Qt in the cloud session). The numbers were checked in a Python mirror of the scroller
against the Filmora pointer trace (within about 12 %). CI decides.
Check after the build (Windows): drag a box and hold the pointer just inside the bottom edge: slow creep; at the edge of the
tracks: brisk; outside the timeline: fast. Pointer back to the middle: stops. Wheel during a drag still works.
Tuning: `gain` (feel), `edge` (band width), `maxSpeed` in the scroller. If a short delay is wanted again, add it in `tick()`.

# HANDOFF: GIF title effects (22 templates, 9 Title FX effects, 11 fonts), branch `claude/gif-title-effects`
Base: `origin/dafin-edition` (065ae87). One commit. NOT pushed: the user asked for files for a push chat, which
merges it (CLAUDE.md rules 2-3). No Qt in the cloud session: **not compiled or run in Dafin; CI is the first build.**
Done (row "GIF title effects" in `DAFIN.md`):
- 22 title templates `presets/text-styles/gif-*.json` (Titles › Text styles; panel categories from `presets/title-index.json`),
  4 animation presets `presets/text-animations/gif-*.json`, 9 GPU effects `effects/title_fx_*` (new CMake list
  `DAFIN_TITLE_FX_EFFECTS`, appended to `DRIFT_CORE_EFFECTS`), 11 font folders in `title-fonts/`.
- `tst_editorstate::assetHandoffPackagesLoadAndApply` now expects 273 `dafin.*`/`chatgpt.*` effects (264 + 9).
- Checked here: every shader compiled and rendered on Mesa llvmpipe (GL 4.5 core, `#version 330 core`); templates pass a
  Python mirror of `validateTitleTemplate` (0 errors, 0 warnings); previews at one word, "Hi" and a long wrapped phrase.
- `dafin --check-template presets/text-styles/gif-<name>.json --out check` for a few (fly-high-script, cartoon-sunset,
  blink-outline, neon-speed, light-rays): validator clean, quick controls round-trip.
- Titles › Text styles: add each, type one word, then a long phrase: the box re-wraps, nothing is cut (rays/glow/stars need the
  padding they have), Romanian letters show (Shrikhand has no ț).
- Effects panel: the nine Title FX effects list with thumbnails and apply to a text clip.
- Possible catches: `Blinking Letters` relies on fill opacity per letter (the outline and its stroke stay lit); `3D Swing` leans
  each glyph (block skew is per fragment); Coiny's descender was fixed in the file (README).
# HANDOFF: drag-select autoscroll eases in, branch `claude/marquee-ease-in`
which follows CLAUDE.md rules 2-3 (idle check, Tests, merge).
From the user's recording of Filmora: with the pointer held past the bottom edge during a drag-select, nothing
moved for about 1.5 s, then the view crept and sped up to about 200 px/s. Dafin started at once and faster.
Done (row "Drag-select scrolls the timeline" in `DAFIN.md`, extended):
- `TimelineMarqueeScroll.qml`: `holdDelay` 1500 ms, `rampTime` 1000 ms (eased in, starts at 20 % of full speed),
  slower speeds (`step()`: 2 px/tick at the band up to 5 px/tick far out, was 4 to 20). The hold restarts when the
  pointer leaves the band or swings to another edge. Edge rules (`axisStep`) are unchanged.
- `tst_marqueescroll.qml`: delays shortened to 150 ms in `init()`; new tests for the curve, the hold, leaving
  the edge, swinging to the other edge, and a brush of the edge. `step` test updated to the new cap.
- Files: `src/qml/components/timeline/TimelineMarqueeScroll.qml`, `tests/qml/marqueescroll/tst_marqueescroll.qml`,
  `DAFIN.md`, `HANDOFF.md`.
Run: the 14 QML tests pass offscreen on Qt 6.12.1 (QtQuickTest). The whole app was NOT built; CI is the first compile.
Check after the build (Windows): drag a box past the bottom edge and hold: about 1.5 s of nothing, then a slow
start that speeds up. Brush the edge and come back: no scroll. Swing from bottom to top: the hold starts over.
Wheel during a drag still works at once. Tuning: `holdDelay`, `rampTime`, `rampStart`, `step()` in the scroller.

# HANDOFF: text box hugs its text, font follows the box size, branch `claude/text-box-hug`
Done (row "Text box hugs its text, font follows the box size" in `DAFIN.md`):
- New `AppController::textBoxHuggingText(track, clip, wrapWidth, pixelSize)`: {width, height} of the wrapped text.
- Both resize grips: while resizing a text box the box is that size (no empty margins); corners scale the font by
  the mean of the width and height ratios, top/bottom dots by the height ratio; side dots re-wrap and the box
  narrows to the longest line. The old `fitTextPixelSize` is no longer called from QML (left in place).
  `AndroidTransformResizeGrip.qml`, `tests/tst_editorstate.cpp`, `DAFIN.md`, `HANDOFF.md`.
Check after the build (Windows): drag each corner and dot on a one-line title ("Hearing devices"), a wrapped
paragraph and a rotated box: box stays tight around the text, font grows/shrinks smoothly with the box, opposite
side stays put, one undo step; setting *text follows the box* off behaves as before. Known: space above/below
the glyphs from the font's ascent/descent remains (box follows line boxes, not ink).

# HANDOFF: screenshot button feedback and bigger, adjustable time, branch `claude/preview-screenshot-feedback-time-size`

Base: `origin/dafin-edition` (038fa16). One commit. NOT pushed: the user asked for files for a push chat,
which merges it (CLAUDE.md rules 2-3). No Qt in the cloud session: **not compiled or run; CI is the first compile.**

Done (row "Screenshot feedback and time size" in `DAFIN.md`):
- Camera button: white flash over the preview at the click, button breathes while saving, then a green check
  (red cross on failure) with a ring pulse for 2.2 s; tooltip shows the saved path. Toast at the end unchanged.
- Time under the preview: 1.7x larger by default, 1x to 3x in Settings > Preview > Time size, or Ctrl + wheel on it.
- Files: `AppController.h`, `AppControllerProject.cpp`, `PreferencesController.h/.cpp`, `PreviewPanel.qml`,
  `PreviewTransportScreenshotButton.qml`, `PreviewTransportTimecode.qml`, `SettingsPreviewPage.qml`,
  `resources/search-index.json`, `DAFIN.md`.

Check after the build (Windows): click the camera (flash, breathing, check, toast), with "Remember" on and off, with
the folder unwritable (red cross); the time is bigger on a fresh settings file; slider and Ctrl + wheel change it and
it is kept after a restart; a narrow preview still stacks the time (`stacked`) and the bar grows taller.
Possible catch: `Theme.constructive` / `Theme.destructive` and the icons `success` / `error` were taken from Theme.qml by name only.

---

# HANDOFF: side dots of a text box re-wrap the text, branch `claude/text-side-handles`

Base: `origin/dafin-edition` (395ba34). One commit. NOT pushed: the user asked for files for a push chat,
which merges it (CLAUDE.md rules 2-3). No Qt in the cloud session: **not compiled or run; CI is the first compile.**

Done (row "Text box side dots re-wrap" in `DAFIN.md`):
- Left and right dots of a text box change the wrap width only, as in Filmora: glyph size stays, the box
  takes the height of the re-wrapped text, top edge fixed. Before they shrank the glyphs.
- Those two dots are always shown on a text box (they were hidden under 72 px of box height).
- New `AppController::textHeightForWidth` (wrapped height via `contentHeightFor`).
- Files: `AppController.h`, `AppControllerClipProps.cpp`, `TransformOverlayResizeGrip.qml`,
  `AndroidTransformResizeGrip.qml`, `tests/tst_editorstate.cpp`, `DAFIN.md`.

Check after the build (Windows): drag a side dot on a one-line title (re-wraps, size unchanged), on a
wrapped paragraph, on a rotated box; corner dots still scale; undo is one step; with *text follows the box* off,
side dots are plain edge drags.

---

# HANDOFF: scissors chip pinned to the visible timeline, branch `day14-playhead-pinned`

One commit on `origin/dafin-edition` 395ba34. NOT pushed: the user asked for files for a push chat.
Only file changed in code: `src/qml/components/timeline/TimelinePlayhead.qml` (+ the "Playhead scissors" row in `DAFIN.md`).
Made without the real app: **not built in Dafin; CI is the first compile.** The logic was run offscreen on Qt 6.12
with stand-in Theme/EditorState (chip stays put at every scroll position, click cuts, vertical drag, sideways drag).

Why: in the user's video the chip sat inside the scrolling tracks and scrolled away; Filmora's big tip is always visible.

Check after the build (Windows):
- Add several tracks, scroll the tracks up and down with the wheel: the chip stays in the same place and the green line runs under it.
- Click the chip: it cuts at the bar. Drag it up/down: it moves and keeps its place while scrolling.
- Drag it sideways: the playhead follows (also near the left/right edge, the timeline scrolls); no cut on release.
# HANDOFF: downloads in the bell (pause, speed, success), branch `claude/download-notifications`

One commit on `dafin-edition` 957fb4b7. NOT pushed: the user asked for files for a push chat.
Made without Qt: **not compiled or run; CI is the first compile**. No new tests.
Details and limits: the "Downloads in the bell" row in `DAFIN.md`.

Check after the build (Windows):
- Start a large add-on (AI model) and a marketplace item, close the window, open the bell: bar, %, speed.
- Pause, wait a minute, Resume: it continues from the same percentage and installs (marketplace files
  are checked by sha256, so a bad resume fails instead of installing). Cancel while paused.
- The same for the app update download (Pause, Resume, Cancel).
- A finished download: success message, entry in the bell with Show (works more than once).
- Click a row for each kind: Marketplace item, Extras add-on, update dialog.
- Bell popup with no downloads, one, and more than three.
# HANDOFF: install progress no longer cut off, branch `claude/extras-corner-progress`

One commit on `dafin-edition` 957fb4b. NOT pushed: the user asked for files for a push chat.
No Qt in the cloud session: **not compiled or run; CI is the first run.**

- Cause: `WindowTitleBar` minimized tool windows with `showMinimized()`. They are owned by the
  editor, so Windows drew a cut-off stub above the taskbar (Extras and Marketplace side by side).
- Fix: see the `DAFIN.md` row "Extras: install progress in the corner".
- Look on Windows, Dafin Premium and one system-frame theme: minimize Extras during an install
  (card appears, full text), click the card, minimize Marketplace, reopen both, Win+D and back.
# HANDOFF: pictures on video layers, branch `claude/pictures-on-video-tracks`

Base: `origin/dafin-edition` (957fb4b7, as last fetched on the user's PC). One commit. Not pushed: the
push chat merges it (CLAUDE.md rules 2-3).

## Done
- Cause: `trackTypeForClipType` sent `ClipType::Image` to graphic (Shape) tracks and `allowsClipType`
  kept pictures off video tracks, so a picture and a video could never share a layer or take a transition.
- Pictures now go to video tracks. Graphic tracks still accept them (old projects, stickers, emoji).
- Stickers and emoji are placed as before, on graphic tracks.
- Freeze frame: the top video layer if it has room at the playhead, else a new one above everything.
- `activeVideoClipAtPlayhead` skips pictures, so it still returns footage.
- Imported timelines no longer split a track's stills onto a separate graphic track.
- Tests updated: `trackAllowsClipTypes`, `trackFitAnswersForAKindMatchTheAssetForms`.

## NOT run (IMPLEMENTED_UNTESTED)
- No compiler on the user's PC: nothing was built or run. First compile and test run = CI.
- A picture-to-video transition was not seen in the app.

## Things to know
- A sticker dragged or pasted onto a new track can now get a video track (same drawing order).
- Saved projects are not migrated.
# HANDOFF: text box wraps its text, branch `claude/text-box-wraps-text`

One commit on `origin/dafin-edition` 957fb4b7. NOT pushed: the user asked for files for a push chat.

## Asked for
1. Pasting or writing over a title's text: the box wraps the new text (the recording showed an empty
   row under the last line, and pasted text running off the frame until the box was dragged by hand).
2. Stop the tip that keeps flashing by the preview ("Click to move the bar. Hold and drag...").

## Done
- `core/text/TextBoxFit.h`: the fitting rules (see the DAFIN.md row "Text box wraps its text").
- Used by inline typing on the preview, the Properties text field, Advanced Text Edit and the MCP
  text setter. An inline edit is fitted from the box as it was when the edit began.
- The ruler's tooltip is removed altogether.

## Checked
- `tst_textboxfit` built and passed here (Qt 6.4).
- `AppControllerClipProps.cpp` and `TextLayout.cpp` pass `-fsyntax-only` (Skia headers from npm,
  not the pinned m148).

## NOT done
- The app was not built or run; `pastingOverTextRefitsTheBox` and the rest of the suite have not
  run. CI is their first run. Existing tests that assume a box keeps its size after a text change
  would show up there.
- Changing font or size does not refit the box.

## For the push chat
- The user's local clone holds unpushed `claude/perf-lab-baseline` commits and uncommitted timeline
  edits (`TimelinePanel.qml`, `TimelinePlayhead.qml`, `DAFIN.md`). This patch does not include them;
  expect to merge `DAFIN.md` / `HANDOFF.md` rows, keeping both sides.
- Then follow CLAUDE.md (idle check, Tests, merge, one Windows build).

---
# HANDOFF: drag-select scrolls the timeline, branch `claude/marquee-autoscroll`

One commit on `dafin-edition` 957fb4b. NOT pushed: the user asked for files for a push chat.
No Qt in the cloud session: **not compiled or run; CI is the first run** (new `MarqueeScroll` test).
Only the edge arithmetic was run, with Node.

- The selection box never scrolled the timeline, so tracks out of sight could not be swept.
  It now scrolls at the edges like Filmora (compared with the user's two recordings). See the
  `DAFIN.md` row "Drag-select scrolls the timeline".
- Look on Windows: with more tracks than fit, drag a box down past the bottom, up into the ruler,
  and to both sides; turn the wheel during a drag; Shift/Ctrl drag-select; start a box on the
  bottom row and drag sideways (the view should stay).
- Tuning, if it feels too fast or slow: `edge` and `step()` in `TimelineMarqueeScroll.qml`.
# HANDOFF: Cut out subject on image clips, branch `claude/cutout-stills`

Base: `origin/dafin-edition` 957fb4b. NOT pushed: the user asked for files for a push chat.

## Done
- Cause: the buttons and `SegmentationController` (beginSession, startCutout) accepted only
  `ClipType::Video`, so a photo on a Graphic track was refused ("Select a video clip first").
- Image clips are accepted: session frame from `decodeStillImage`, no scrubbing, points kept when
  the playhead moves; the cutout is one model pass saved as BMP (a PNG in the matte cache means a
  painted brush mask). `MasksTab`, `AiCutoutPanel` follow. Test `cutoutAcceptsAnImageClip`.

## NOT run (IMPLEMENTED_UNTESTED)
- Nothing compiled or run (no Qt). First compile and test run = CI.
- By hand on Windows: photo on a Graphic track > Masks > Cut out subject, click the person, "Cut
  out through whole clip"; then AI > Remove background (people model); check preview and export.

## Left
- "Up to here" / "From here" in the masking panel still show for a still (all three do the same).
- Effect-template cutouts and Properties > AI selection stay video-only.
- The two changed messages are not in `i18n/*.ts` yet (they show in English).

---

# HANDOFF: buttons under the preview wrap, branch `claude/transport-wrap`

One commit on `dafin-edition` a3e163f. NOT pushed: the user asked for files for a push chat.
No Qt in the cloud session: **not compiled or run; CI is the first run** (`BarReorder` test, which
now also runs `tst_barwrap.qml`). Only the line-breaking arithmetic in `BarWrapLayout.js` was run,
with Node.

- The bar under the preview was one fixed `RowLayout`, so a narrow panel cut buttons off. See the
  `DAFIN.md` row "Buttons under the preview wrap".
- `BarReorder.qml` is shared with the top bar and timeline toolbar: it now also looks at the
  pointer's height. Single-line bars should behave as before; check dragging on all three.
- Look on Windows: drag the preview from very wide to its narrowest (docked and floating), with
  Video Scopes on, in fullscreen, and in a right-to-left language.
- Not changed: the quality menu row above the picture.
# HANDOFF: stickers CP75–CP96, branch `claude/stickers-cp74-part7`

Base `origin/dafin-edition` a3e163f. NOT pushed: the user asked for files for a push chat.
Details: the "Stickers CP75–CP96" row in `DAFIN.md` (nothing was dropped as a duplicate).

- Patch 0001: 40 stickers, catalog, CMake, docs and the test `newLibraryStickersRender` (Vector).
- Patch 0002: the three Part 7 school stickers (counting abacus, paint set, flower), held back on purpose. Apply it only after the creator or a
  chat with a build has compared them in Dafin with their review videos.
- NOT run: nothing compiled or rendered with Skottie here.
# HANDOFF: Scene Titles, Stages 91–103 (30 titles), branch `claude/titles-91-103`

Base: `origin/dafin-edition` (a3e163f0). Three commits: the format and engine (timing.hold, variable
font keys, the native titles), the titles (scenes, verbatim scripts, fonts, index, tests), the docs.
NOT pushed: the user asked for files for a push chat. Made in a cloud session without Qt or Skia:
**the app was not built here. CI is the first compile of the app parts.** Details in
`docs/scene-titles.md` ("Stages 91–103").

## Done
- All 30 titles of `Dafin_Claude_91-103_Implementation_Lean.zip` (handoff verified with its own
  `verify_handoff.py`: 721 checksums PASS). None was already in the repo (ids, kinds, script and MP4
  hashes checked against the 77–88 batch).
- Native: `SceneDraftStage91.h` (95, 97–103, 91B/92A, 96A/96B), `SceneDraftStage91Ops.h` (text masks,
  Pillow/numpy compositing, OpenCV 4 fixed-point warps, blurs, distance fields, morphology),
  `SceneDraftStage91Paper.h` (92B, 93C, 94C cut paper). Registered in `SceneDraftEffects.h` and the
  loader's draft1x kinds. Static holds drawn once (`HoldCached`).
- Scene format: `timing.hold: [start, end]` (loader and reference): entrances at the clip start,
  exits at the end, the hold stretches. Colour params `color`/`accent` for 95–103.
- Variable fonts: font key `main@wght=650` (`ScenePainter.cpp`: `SkiaGoldText::face` clones the
  typeface, `PilFreeType::face` sets the FreeType design coordinates; lab: `ft_text.h`). Used by 102C.
- Reference: scripts verbatim in `tools/scene-ref/drafts/<ID>/render/render.py`, `drafts.py`
  `Stage91_103`, `build_stage91_scenes.py`, `test_drafts91.py` (in CI's scene-ref job).
- Fonts in `scene-fonts/`: 8 exact Noto cuts (byte-identical to the proofs, found in the
  googlefonts/noto-fonts history), `lato-google/` (Lato 2.015, Google build), `source-sans-3/`.
- Titles panel: 30 index entries (hand-tagged, `keep`); categories Cinematic, Editorial, Elegant,
  Holidays, Sacred & Heritage. No QML change needed.
- `tst_scenetitle`: 33 rows (30 titles + Romanian text, long text and colour, chapter 12) with
  reference frames in `tests/data/scene-titles/<id>/`.

## Font substitutions (creator review)
- **102C Weight Transfer**: Cantarell-VF 0.303 could not be obtained here (no access to Debian/GNOME
  servers); Source Sans 3 (variable, 200–900) stands in, as the user agreed. Same mechanism, a slightly
  different face. Put the exact Cantarell-VF.otf in `scene-fonts/` and change the scene's font entry
  (and `REPLACE` in `build_stage91_scenes.py`) to go back.
- 96A/96B: Lato Regular/Black from Google Fonts' 2.015 build, DejaVu Serif Bold from the repo's 2.37
  build (the proofs used Debian's files): SSIM 0.976–0.980 against the MP4s over the whole frame.

## Checked here (no Qt in this lab)
- `test_drafts91.py`: the reference matches the recorded frame hashes, except where the lab differs
  (OpenCV 5 here vs 4 for 97A, 97B, 98B, 99A, 100A, 101C, 102A; Pillow 13 for 93C; 102C font).
- `gold_check/draft91_check` (FreeType 2.14.3 + HarfBuzz as Pillow's, compiled with g++ 13 against
  the test-only Qt stand-in `gold_check/qtlab/`, `./lab.sh draft91_check`): all 30 SSIM 1.000 / ≤0.09 px
  against the reference on frames 10, 20, 40, 65, 135, also with Romanian text, long texts, new
  colours, other inputs; 188 of 224 sampled frames byte-identical to the packages' recorded hashes;
  the full `SceneDraftEffects.h` compiles with it (`./lab.sh draft_check`).
- Lab timings (one core, per frame while animating): most titles 5–50 ms; 98B ~50 ms; the paper
  titles 110–250 ms (their art builds once in 0.3–1.2 s); holds are cached.

## NOT run (IMPLEMENTED_UNTESTED)
- App build (Windows/Linux), `tst_scenetitle` new rows, `tst_titleindex`, the Skia/FreeType variable
  font path in `ScenePainter.cpp` (written against Skia m148's `SkTypeface::makeClone`).
- Placing, editing, undo/redo, save/reopen, export of the titles in the app; 30/60 fps projects;
  other canvas sizes; moving footage under Counterform's cut-outs.

## Next
- Creator native review of all 30 (and of 102C's font).
- 96A/96B: a stretchable-hold, alpha-only version is a design change; propose it for review.
- Paper titles' per-frame cost: draw the placed pieces into a cached layer per piece if playback
  is slow on low-end PCs.

---

# HANDOFF: perf lab baseline on the user's PC, branch `claude/perf-lab-baseline`

Stacked on the eight local patches (`claude/perf-recorder` and the docs handoff, next sections),
three commits: 0009 the lab and baseline (docs, scripts), 0010 and 0011 app fixes found with it.
NOT pushed: the user asked for files for a push chat. Made by a Claude Code session on the user's
Windows PC (first chat that ran Dafin for real). **No compiler on that PC: 0010/0011 were never
built. CI is their first compile and test run.**

## App fixes (0010, 0011), each measured on the installed 4.8.1 before
- **4.6-5.0 s freeze ~40 s after every start**: `FilmoraLibraryImporter` read its own
  `library.json` (11.9 MB) and sticker `pack.json` (5.4 MB) under the 2 MB settings-file cap, so a
  big linked folder was re-converted on every start and six catalogs reloaded on the GUI thread.
  New cap for own outputs. Test `aLargeIndexIsStillReadOnTheNextScan`.
- **Stickers tab 927 ms to open, 224 ms per category**: 12,284 of 13,582 linked stickers were
  Filmora store previews (`thumbnail.png` / `previewVideo.mp4` in `<digits>_<name>` folders), in
  11,609 categories. Skipped. Test `storePreviewsAreNotStickers`. `addStickerClip` reads the catalog
  directly.
- **Editor at ~0.8 core and ~138 fps during every export**: progress posted per frame restarted two
  Canvas ring animations. Now per 1 %.
- **Exports composited on the integrated Intel GPU** on a hybrid laptop: `--export-worker` and
  `--bench-run` returned from `main()` before the Optimus/PowerXpress request. Now asked for too.
  Compose is 75-88 % of export time (`dafin --bench`). Measured with Windows' per-app High
  performance as a stand-in: 20 s 4K→1080p export 38.5 → 19.9 s (x264), 30.3 → 11.6 s (NVENC).

## Done
- `tools/perf-lab/`: Python (stdlib) MCP client, project builders, `bench.py` (S1-S7 of
  `docs/perf-lab-handoff.md`), `compare.py`, `soak.py` (reliability). README there.
- Baseline of the installed Dafin 4.8.1, two runs × three projects (stress-900, media-real with the
  user's 4K camera clips, media-heavy with a 24-min 4K clip and 6 long WAVs):
  `docs/perf/2026-12-10-baseline.md`. Raw results stay on the PC in `C:\perf\results`.

## Found (details and code references in the baseline doc)
- Save-as with ~196 history states on stress-900: ~100 s, reproducible (round 4's target).
- Exact seeks across 4K clips: private memory 4 → 14 GB, back after 10 s idle. `ClipReaderPool` has
  no cap on open decoders, only the 10 s idle release; not addressed by round 2 on a 32 GB PC.
- 4K exact seeks decode-bound, 600-900 ms p95.
- One 4.1-5.0 s GUI freeze ~42 s after every start: found and fixed (above).
- ~40-60 ms per edit regardless of project size (edit.finish ~42 ms, edit.tracks ~28 ms).
- 4K export 0.3-0.5× real time.
- Stickers: measured and fixed (above). Still: the tab builds a JS array of every sticker and
  re-filters it per keystroke; a C++ list model is the next step if ~1,300 stickers is still slow.
- Soak (300 random ops × 2 projects): no crash, all undo/redo exact, save/reopen keeps clips,
  duration, history. Save/reopen time grows with history: 136 s / 82 s at 340 states on 900 clips.
  The history hash changes once on the first reopen, then is stable (one-time normalisation).
- Audit B-01/B-02/B-03 already fixed on `dafin-edition`.

## NOT done
- "After" build not measured: it needs the push chat + a GitHub Windows build of these patches.
- Titles tab not timed. Decoder cap (14 GB) not implemented: design work for a chat that can build.
- GPU fix on the real build: `dafin --bench --project … --only export` must say NVIDIA as Renderer
  with Windows' per-app setting on "Let Windows decide".

---

# HANDOFF: Dafin Perf Recorder, branch `claude/perf-recorder`

Stacked on `claude/scrub-bindings` (next section), one commit. NOT pushed. The built exe was sent
to the user directly; it is not committed (build it with the command in the README).

## Done
- `tools/perf-recorder/`: `main_windows.go` (find dafin.exe: dragged file, own folder, the
  installer's Uninstall `InstallLocation` for both AppIds, Program Files / LocalAppData\Programs;
  refuses while dafin.exe runs; env `DRIFT_PERF_LOG=1`, `DRIFT_PLAYBACK_STATS=1`,
  `QT_FORCE_STDERR_LOGGING=1`; stdout/stderr stamped into session.log; Ctrl+Alt+M marks via
  RegisterHotKey on a locked thread; per-second samples of the process family through Toolhelp,
  K32GetProcessMemoryInfo, GetProcessTimes, GlobalMemoryStatusEx; zip to the Known Folder desktop),
  `winapi_windows.go`, `summary.go` (+ `summary_test.go`, run with `go test` anywhere),
  `main_other.go` (stub so tests build off Windows), README.
- Cross-compiled here with Go 1.24 (`GOOS=windows`); `go vet` clean for windows and linux.

## NOT run
- No Windows or Wine here: the exe has never been started. First real run = the user's.
- If session.log has no DafinPerf lines (Qt messages not reaching the pipe), the summary falls back
  to `%LOCALAPPDATA%\Dafin\crash\dafin-log.txt`, which Dafin writes itself.

---

# HANDOFF: per-frame bindings while playing or scrubbing, branch `claude/scrub-bindings`

Stacked on `claude/edit-snapshot` (next section), one code commit. NOT pushed: the user asked
for files for a push chat. Base `origin/dafin-edition` 12a00cb.

## Done
- Nov 19 audit item 4: bindings moved from `EditorState.playheadSeconds` to
  `EditorState.inspectorPlayheadSeconds` (100 ms throttle while playing/scrubbing, exact when
  stopped, emitted again at stop and at endScrub): `TimelineToolbar` `freezeFrameAvailable` and
  `keyframeAtPlayhead` (calls `clipHasKeyframeAt`), `TimelineKeyframeMarkers.playheadRel` (per
  keyframed clip), `SpeedFadeInspector` two freeze `enabled`, `AiTranscriptView` line `current`,
  `TransformLayerCard.liveChildren` (calls `transformLayerCoveredClips`). Visual playhead lines
  (graphs, timecode, overlays) stay on the live playhead.
- Auto-select under playhead: skipped while `m_scrubbing`, applied once in `endScrub()`.
- B-23 (safe half): `PlaybackEngine::m_playbackRate` is `std::atomic<double>`; `fillAudio` reads it
  once per buffer; the setPlaybackRate comment corrected (pause() does not stop the sink).
- Test: `autoSelectUnderPlayheadWaitsForTheScrubToEnd` (tst_editorstate; assumes the two text clips
  are found by `selectClipUnderPlayhead`, i.e. on the selected track or a Video track).

## NOT run (IMPLEMENTED_UNTESTED)
- Nothing compiled or run. QML: the toolbar keyframe button and the transcript highlight now trail
  playback by up to 100 ms.

## Left for a decision
- Nov 19 item 3b (long-GOP H.264 as a proxy reason): MediaProbe has no keyframe interval; reading
  packets at import and offering proxies for many more clips is a product choice.
- B-23 second half: stopping the audio sink after some seconds paused (battery vs start latency).
- Nov 19 item 3 (lower preview scale while scrubbing): the code warns that scale changes rebuilt
  the present ring and flashed black; needs a real GPU to check.

---

# HANDOFF: per-edit snapshot and history save, branch `claude/edit-snapshot`

Stacked on `claude/panels-and-audio` (next section), one code commit. NOT pushed: the user asked
for files for a push chat. Base `origin/dafin-edition` 12a00cb.

## Done
- B-14: `Project::detachedCopyReusing(previous)`: as `detachedCopy()`, but for `m_tracks`,
  `m_rootTracks` and each sequence a track whose clips equal (`operator==`) the same-id track of
  `previous` takes `previous`'s clip buffer; changed and new tracks get `detachTrack`. Transitions,
  workspaces and the rest are detached as before. `CompositorService::snapshot()` uses it against
  `m_sharedSnapshot`, or `m_reuseBase` (what `invalidateSnapshot()` let go, released after the next
  build). Not used while bypassed/trial effects are applied, nor right after a snapshot that had
  them (`m_snapshotHasOverrides`): those clips differ from live on purpose.
  Thread safety: `previous` is an immutable snapshot (shared_ptr<const Project>); sharing its
  buffers only bumps atomic refcounts, and nothing is ever shared with the live project.
- History save: `ClipsJsonCache` (Project.h) keyed by clip-list buffer (kept alive by the entry;
  `isSharedWith` + size checked), entries kept only if the previous state used them.
  `Project::toJson(bool, ClipsJsonCache *)`; `writeHistoryJson`, `historyToJson` and the new
  `HistoryState::hash(ClipsJsonCache *)` (unhashed states in writeHistoryJson) use it. Output and
  hashes unchanged byte for byte.
- Tests: `snapshotReusesUnchangedTracksAndSharesNothingLive`, `historyClipsJsonCacheGivesTheSameJson`
  (tst_core).

## NOT run (IMPLEMENTED_UNTESTED)
- Nothing compiled or run, nothing measured. To measure: `DRIFT_PERF_LOG=1` (`snapshot.copy`) on
  the worst-case project (HANDOFF edit-scaling), and the save/autosave time at 200 states.
- The comparison walks unchanged clips (read-only) instead of copying them; expected cheaper than
  the allocation-heavy deep copy, but that is the thing to confirm.
- The text conversion (`QJsonDocument::toJson`) per state is untouched; it is the next cost of a
  save after this.

---

# HANDOFF: typing, upcoming audio, card menus, branch `claude/panels-and-audio`

Stacked on `claude/memory-caps` (next section), one code commit. NOT pushed: the user asked for
files for a push chat. Base `origin/dafin-edition` 12a00cb.

## Done
- Inline title typing (`AppController::updateInlineTextEdit`): a text change inside the edit's
  preview drag goes out through `emitPreviewEdit` (keys `textContent`, plus `height` when the box
  grew) instead of `emitPreviewFrame` (`notifyTracksChanged`: timeline models, selectedClipData,
  inspectors per key). `commitTextEdit` -> `commitPreviewDrag` -> `finishEdit` and
  `cancelPreviewDrag` refresh once at the end. Outside a preview drag it still uses emitPreviewFrame.
- B-15: `FrameCompositor::prepare` also collects the audio paths at +0.5 s and +1 s
  (`kClipLookaheadUs`) when `readAheadUs > 0`, so `retainActivePaths` opens their workers early.
  Video paths of those instants are discarded (video already warms through `collectVideoRequests`).
- `MaskPresetCard`, `SceneTitleCard`, `EffectStackCard`: context menus in a Loader built on first
  use (`cardMenuLoader` / `stackMenuLoader`, `popupMenu()`; EffectStackCard's ellipsis button reads
  `stackMenuLoader.menuVisible`). Outer names qualified with `root.`.
- Tests: `inlineTypingDoesNotRefreshTheTimelinePerKey` (tst_editorstate),
  `playbackOpensUpcomingAudioAhead` (tst_engine).

## NOT run (IMPLEMENTED_UNTESTED)
- Nothing compiled or run here. QML not run: check the three cards' right-click menus and the
  effect stack's ... button once.
- While typing inline, a Properties text field showing the same title and the clip's label on the
  timeline update when the edit ends, not per key (as during other preview drags).

## Left on purpose
- Titles tab JS filters (`TextAssetsTab.qml`) to C++: a few hundred items, likely a few ms; the
  ~350 ms first open is more likely the cards. Profile on a real build (`qmlprofiler`) first.

---

# HANDOFF: memory on small PCs, branch `claude/memory-caps`

Stacked on `claude/scrub-quick-wins` (its two commits, see the next section), then one code commit
and this note. NOT pushed: the user asked for files for a push chat. Base `origin/dafin-edition`
12a00cb (unchanged when this was packaged).

## Done (audit B-04, B-10, B-11, B-19)
- B-04: `ClipReaderPool::releaseInactive()` replaces `releaseAll()` in the editor's pressure trim
  (main.cpp) and is added to the export worker's. Keeps `keepVideoWorkerLocked` /
  `m_activeAudioPaths` and anything used in the last `kPressureKeepMs` (2 s); detached workers go to
  `m_pendingStop` and the sweep thread stops them (its wait now also wakes for that).
  `releaseAll` is unchanged (Android background, project switch, bench).
- B-10: `GlRuntime::trimForMemoryPressure()` (queued on the GL thread; registered as a trim handler
  in the editor and the export worker) runs `destroyAssetTextures` (staticTextures, paramImages,
  maskTextures, faceSwapPhotos) and clears the idle FBO pool. `releaseCaches` and `shutdown` use
  `destroyAssetTextures` too. `paramImages` capped at 32 (LRU by `paramImageUseTick`).
- Found on the way: `maskTexture` (GpuCompositor) cached rasterized masks in `staticTextures` keyed by
  the resolved parameters; an animated/tracked mask (`Mask::resolvedAt`) made a new key, so a new
  canvas-sized texture, every frame, never evicted. Now `GlRuntime::maskTextures`, LRU of 16.
- B-11: CubeLut `cacheSlot` LRU of 64 (`g_useTick`), and `resolvedSlot` (which held each look's
  shared data per id forever) pruned past its trust second. Look stat via `drift::filestamp`;
  `invalidateLutLookups` also forgets the stamps. `drift::cachedLutCount()` for the test.
- B-19: `Budget::stillImageBytes` (scaled 384 MB, floor 128 MB, ceiling 4 GB), applied on desktop
  through `resources::cacheBytes` (pressure). Android keeps its 48 MB.
- Tests: `pressureReleaseKeepsDecodersInUse` (tst_engine, waits 2.3 s), `lutCacheKeepsTheMostRecentLooks`
  (tst_looks), three `stillImageBytes` checks in the existing budget test (tst_editorstate).

## NOT run (IMPLEMENTED_UNTESTED)
- Nothing compiled or run here (no Qt, FFmpeg or GPU). First compile and test run = CI.
- No GL test for the mask and param-image caches (needs a GPU context). To check by hand: play a
  clip with a keyframed mask for 30 s and watch GPU memory stay flat.
- `DAFIN_SIMULATE_FREE_FILE` (HANDOFF round 2 of edit-scaling) can force low memory to watch the
  trim during playback: playback and sound should carry on.

## Next (same audit, not done)
- B-15 (open audio workers ahead of the playhead), B-14 (preview snapshot copy per edit: measure
  `snapshot.copy` first), panels: Titles filters to C++, Stickers first-open stall.

---

# HANDOFF: scrub and decoder quick wins, branch `claude/scrub-quick-wins`

Base: `origin/dafin-edition` (12a00cb). Two commits: the code (8d10dd6) and this note.
The first commit is ALREADY on GitHub as `origin/claude/scrub-quick-wins` (pushed before the user
asked for no pushes; its Tests run 48508604082 started then, result not checked here). This note's
commit is NOT pushed. The user asked for files for a push chat.

## Done (audit `docs/audit/AUDIT-B-perf-stability.md`: B-08, B-12, B-16, B-24)
- B-08 scrubbing: `PlaybackEngine::frameShortcuts(playing, scrubbing, scrubSeeks, pausedUsesOriginal)`
  decides `allowProxies`, `approximateSeek`, `throttleScopes`. Steps passing through a scrub (2nd
  seek on, until the 180 ms settle or endScrub resets the count) read proxies, decode approximately
  and read scopes back at most every 100 ms. Tap and settled frame: exact, original.
  Filmstrip/waveform caches suspended while `AppController::m_scrubbing` (`scrubbingChanged` ->
  `updateFrameCacheSuspension`). Autosave tick skipped while scrubbing. Fullscreen seek bar
  (`PreviewPanel.qml`) calls beginScrub/endScrub (also on hide and destruction mid-drag).
- B-12: `ClipReaderPool::resetVideoDecoders` posts queued resets under the lock (was
  BlockingQueued per worker with `m_mutex` held). Reads are queued on the same worker, so they run
  after the reset.
- B-16: `core/base/FileStamp.h` (header-only, `drift::filestamp::of/forget/forgetAll`), stat kept
  1 s per path. Used by `decodedStillImage`, `maskMediaDurationUs` (FrameCompositor) and
  `paramImageTexture` (GlRuntime). `AppController::forgetChangedMediaSource` forgets the path.
- B-24: `frameToRgba` scales upright frames (width % 4 == 0) into an av_malloc buffer (+256 bytes
  slack for SIMD overrun) owned by the returned QImage (cleanup av_free). Stride stays width*4, as
  copy() gave. Rotated or other widths: old path.
- `PlaybackEngine` befriends `EditorStateTest` (test reads `playbackRenderOptions`).
- Tests: `scrubStepsTakeThePlaybackShortcuts`, `scrubbingSuspendsFilmstripAndWaveformDecoding`
  (tst_editorstate), `fileStampIsKeptForASecondAndForgetRereads` (tst_core).
- DAFIN.md row "Scrubbing and the decoder quick wins"; status line in the audit.

## NOT run (IMPLEMENTED_UNTESTED)
- No Qt or FFmpeg here: nothing compiled or run. First compile and test run = CI.
- Not profiled. To measure: `DRIFT_PERF_LOG=1`, scrub a 4K/HEVC clip that has a proxy
  (`decode.wait`, `seek.engine`, `composite.work`).
- Things to look at: flicker when a scrub switches between proxy and original frames; filmstrips
  stay placeholders while a playhead drag auto-scrolls the timeline (they fill on release); a file
  rewritten by another program shows in the preview up to 1 s late.

## Next (same audit, not done)
- B-04 (pressure trim closes playing decoders on the GUI thread), B-10, B-11, B-19 (caches),
  B-15 (open audio ahead), B-14 (preview snapshot copy per edit, measure first).
# HANDOFF: Pilot keyframe camera + 360° / 180° / VR (K9), branch `claude/pilot-keyframe-camera`

Stacked on K8 (`day14-mg-workspace` 4ca0ad2c, which carries K1–K7). NOT pushed from here; a push chat pushes.
The whole design, controls, limits and file list are in `docs/pilot-keyframe-camera.md`.

**What it is:** the helicopter button beside Video Scopes (Alt+P) turns the preview into a 3D flight.
- W/S/A/D/E/Q fly; drag looks around (360°-player grab); wheel zooms.
- K keys at the playhead and moves the playhead on.
- Tab or a double-click flies a title or clip instead (right-drag bends, [ ] thickness, F pins it facing the view).
- Esc keeps the view where it was flown.

Also new:
- Keyframable clip **bend / twist / thickness**.
- **360° sky formats**: 180°, top-bottom / side-by-side VR, merged / both eyes / red-cyan, read from the file's tags.
- **Video › Output 360° / 180° / VR stereo**: a world-aligned equirectangular export stitched from six 90° views, so titles are undistorted in 360° players. Each eye is rendered from its own position, and the file is tagged sv3d / st3d.
- **Looking around 360° video while editing normally** (second commit): drag empty picture to look (dragging a title still moves it; the 360° clip no longer has a canvas box), middle-drag looks at fit, the wheel zooms the view. A **navigator** in the picture's corner has a map with the view box and the titles as dots, a look pad, arrows, a zoom slider and Front, and folds to a "360°" button. In a 360° project the view is preview-only (never saved, no undo, export unchanged) and the handles follow it. In a flat project with a 360° clip, a look turns the camera (one undo step, turn and lens only). MCP `set_view_360` / `get_view_360`.
- **Alt + drag / Alt + scroll and making the controls findable** (third commit): Alt + drag looks even over a title, Alt + scroll zooms, an open-hand cursor over the 360° picture, a hint across the top of the picture that names each way to look and dims it once used (retires for good when all are used; Settings › Preview brings it back), and a "?" sheet on the navigator with every control as key caps.

**Status, honestly:**
- The maths is plain C++ and tested here: `tst_pilotflight`, 8,671 checks, including the shaders' GLSL compiled as C++ and compared. It passes with g++ and clang at `-Werror`, and under ASan/UBSan.
- Everything that needs Qt is NOT compiled: no Qt on this machine, and installs were blocked. That covers the compositor, PlaybackEngine, PreviewControllerPilot, QML (`PilotOverlay`, `View360Navigator`, the `TransformOverlay` / `Preview2DMode` gestures), MCP, Exporter and MediaProbe changes, plus `McpTest::pilotAndPanoramaTools` and `McpTest::view360Tools`. It was written against the real signatures and reviewed line by line.
- **First thing in CI:** build, then `ctest -R "PilotFlight|Mcp"`, then try Alt+P on a project with a title and a 360° clip, and drag the picture of a 360° project.

Watch for:
- Inline QML components (`HudBox`, `SkyChoice`, `NavText`, `NavButton`, `KeyCap`, `KeyRow`, `HintItem`, `Turn`).
- `scripts/gen-search-index.py` stops on `AudioToolsSection.qml` (older, not K9: no search target). The 360° hint's search entry was added to `resources/search-index.json` by hand; rerun the script once that file has a target.
- Outside 360° content nothing changes: every new gesture is gated on `view360.available`, so empty-canvas drags still box-select, middle-drag still pans and the plain wheel still passes through. The only change to existing behaviour is that a 360° sky clip no longer gets a canvas box in the preview (it drew at infinity; its heading stays in the inspector).
- `av_packet_side_data_add` / `av_spherical_alloc` / `av_stereo3d_alloc` on the CI FFmpeg (6.1+ assumed, as `coded_side_data` already requires).
- The new GL programs `__layer_bend__`, `__layer_depth_bend__`, `__layer_blend_bend__`, `__sky_v2__`, `__panorama__`, `__eye_copy__`.

---

# HANDOFF: Motion Graphics workspace (K8), branch `day14-mg-workspace`

## Update: the first pass's limits
See `docs/motion-graphics-workspace.md`, "The limits of the first pass". What changed:
- Picture layers: a v2 `image` actor and "+ Add › Picture".
- The Pro graph editor, with Bézier handles on every animated property.
- Speed now also scales fades, delays, wiggles and time offsets.
- "Update all uses" is one undo step per timeline.
- The session timeline is never listed or saved.
- MG clips show Transform/Blending in Pro.

Video inside a graphic is not done (it needs a decoder in the scene renderer).

Tests: `tst_motiongraphics` 26/26 here. New and unrun here:
- `tst_workspaces::transientSessionIsNeverSaved`
- the painter's `drawImageActor` (needs Skia)

Check in CI first.


Base: `origin/dafin-edition` 12a00cb plus the K1–K7 bundles from Google Drive, merged here:
- `day14-mg-expressions` (carries spec, engine, camera UI, masks and expressions)
- `day14-mg-shapes`
- `day14-mg-graph`

NOT pushed from here. The deliverable is the git bundle; a push chat pushes. Details, the Step 0 table and honest
statuses are in `docs/motion-graphics-workspace.md`.

## Done
- **Core:** `core/scene/MotionGraphics.*` and `MotionGraphicsTools.*`.
  - Presets, pins, compile/open, Media library, updating uses, layers, one `run()` for UI and MCP.
  - `tst_motiongraphics`: 23/23 here, on Qt 6.4.
- **App:**
  - `MotionGraphicsController` (`EditorState.motionGraphics`): a graphic is edited on its own timeline workspace,
    so it has its own undo.
  - `AppController::addSceneDocumentClip`.
  - The `motionGraphic` drag kind.
  - The `motionGraphic` capability (reduced inspector).
  - `setScenePreviewBlur` in FrameCompositor (paused-preview blur off by default).
- **MCP:** toolbox `motiongraphics`, 8 tools. `tst_mcp` mgParity* has 8 tests, written but not run.
- **QML:** `components/motiongraphics/*` (11 files) and the `motion-graphics` layout preset (`tst_workspacestore`
  18/18). Smaller edits:
  - AssetsPanel (Media categories)
  - PropertiesPanel (Motion Graphic tab)
  - PreviewPanel ("Half · blur off" pill)
  - TimelineClipItem (MG badge, double-click)
  - PanelPool (panels, layout switch)
  - K panels (Simple mode, hide the floating tool bar in the workspace)
- **Screenshots:** made with `tools/mg-ui-harness/shoot.sh`.
- **Fixed in the K work:**
  - a missing `)` in `McpCatalogCameraOps.inl`
  - K6 shape `Q_INVOKABLE`s that were `protected`
  - test targets missing `SceneShapes`/`SceneFx`/`SceneMaskKernel`

## Next (CI first, bring the first errors; do not guess)
1. The full app build and `tst_mcp` (mgParity*, mgUndoInWorkspaceNeverReachesTheMainTimeline). The Skia branch of
   `MotionGraphicsController::renderThumbnails` has never been compiled.
2. Run it in the real app:
   - new → pin → Save to Media → drag in → double-click → Done → Save → "Update all N uses?"
   - on a compatibility-mode (GL < 3.3) machine
3. The creator approves the screenshots in `docs/screenshots/motion-graphics/`.

---

# HANDOFF: Scene Title motion expressions (K5), branch `day14-mg-expressions` -> for K6

Base: the K4 bundle tip (`day14-mg-masks`, e0e14538), which sits on K3, K2 and K1. The task said "origin/dafin-edition with K2
pushed"; K2 was not in the repo, so (as for K4) this branch carries K1..K4 as they came out of Google Drive. NOT pushed from here:
the deliverable is the git bundle (a push chat pushes). Details and honest statuses: `docs/scene-fx-ui.md`; format:
`docs/scene-titles.md` M10.

## Done
- Reference: `tools/scene-ref/scene_fx.py` (wiggle, loop cycle / pingpong / offset, link scale + offset + replace / add, time offset,
  whitelist expressions as string or JSON tree, dependency graph, non-finite rejection), overshoot and bounce eases in `scene_core.py`,
  `compare.py fx write|check`, 6 golden scenes in `tools/scene-ref/fx/` (values, matrices, frames, 64 refusals),
  `test_scene_fx.py` (26 tests).
- Native core (NATIVE_TESTED, Qt 6.4.2 / GCC 13 built from source here, `-ffp-contract=off`): `SceneFx.*` (equal to the reference to 1e-9
  on every value and matrix of the 6 scenes, 64 refusal sentences identical), hooks in `SceneMotion.*` / `SceneTitle.*`, `SceneFxEdit.*`,
  `SceneFxUi.*`, 10 edit tools + `list_scene_motion` in `SceneMotionTools.*`, `tst_scenefx` (35 tests, one parity test per tool).
  K3 / K4 suites still pass (`tst_scenemotion` 30, `tst_scenemask` 31, `tst_scenemotionui` 46; its tool count test was updated to 35).
- Written but NEVER COMPILED OR RUN (no Skia, no Qt Quick here): `AppControllerScene.cpp` (queries, undo texts), MCP catalog / dispatcher
  (`McpCatalogCameraOps.inl`, `McpDispatcher.cpp`), QML `src/qml/components/scenefx/*`, the `SceneField` right-click hook, the Motion
  section in `SceneCameraInspector.qml`, the CMake source lists. The painter needed no change (modifiers act through `Track::at`),
  but tier B native frames were NOT run.
- Screenshots are DRAWN (PIL) from the core's real answers (`tests/tools/fxui_cli.cpp` + `tools/scene-ref/fx/ui_shots.py`), not captured from QML.

## Decisions to confirm
1. K1 (authority) wants v1-grammar strings, the task wants a JSON AST: both accepted, same expression (see M10).
2. Modifiers use design time (a wiggle pauses in a stretched hold). 3. sin / cos in radians. 4. `timeOffset.seconds` negative = delay.
5. Runtime non-finite between frame and key times falls back to the keyframe value and is counted (`FxChain::hits`).
6. No code field in the UI; formulas through MCP only (`add_scene_expression`).

## Next
CI first, bring the first errors, do not guess: full app build (QML load errors in `scenefx/*`, icon names, `ThemedToolTip` inside a
`MenuItem`), `compare.py fx check --test-frames` on native frames, `tst_mcp` cases for the 11 tools through the real dispatcher, real
screenshots, creator approval. Then: a stretched-hold decision (clip time vs design time), masks and shake as targets, repeater.

---

# HANDOFF: Scene Title masks and track mattes, branch `day14-mg-masks`

Base: the K3 bundle tip (`day14-mg-camera-ui`, d93f485), which sits on K2 (`day14-mg-engine`) and K1 (`day14-mg-spec`).
The task said "origin/dafin-edition with K2 pushed", then "K2 and K3 is in the Google Drive", so this branch
carries K1+K2+K3 as they came out of Drive; pushing it delivers all three. NOT pushed from here: the deliverable
is the git bundle (a push chat pushes). Details and honest statuses: `docs/scene-mask-ui.md`; format:
`docs/scene-titles.md` M7 / M8b.

## Done
- Reference: `tools/scene-ref/scene_masks.py` + `render.py` (isolated units, matte at the same sub-frame time),
  `compare.py masks check|write`, 5 golden scenes + frames + `contract.json` / `params.json` / `refusals.json`,
  `test_scene_masks.py` (32 tests), `test_mask_kernel.py` (7).
- Native core (NATIVE_TESTED, Qt 6.4 / GCC 13 built from source here): `SceneMaskKernel.*` (Qt-free, equal to the reference
  to 1e-9), loader in `SceneMotion.*`, `SceneMaskEdit.*`, `SceneMaskUi.*`, 10 tools in `SceneMotionTools.cpp`,
  `tst_scenemask` (31 tests, one parity test per tool), K3 suites still pass (46 + 30).
- Written but NEVER COMPILED OR RUN (no Skia, no Qt Quick here): `ScenePainter.cpp` (`paintMotionCut`),
  `AppControllerScene.cpp`, `AppController.h`, MCP catalog / dispatcher, `PreviewController`, QML
  `src/qml/components/scenemask/` and its mounts, `tst_scenetitle maskFramesMatchReference`.
- Screenshots are DRAWN (PIL) from the core's real answers, not captured from QML (see the doc).

## Next
CI first, bring the first errors, do not guess: Skia compile of `paintMotionCut`, QML load errors (icon names, property
names), then `compare.py masks check --test-frames` on native output and `tst_scenetitle`. Then `tst_mcp` parity tests for the
10 tools through the real dispatcher, real QML screenshots, creator approval.

---

# HANDOFF: Scene Title camera UI and MCP tools (K3), branch `day14-mg-camera-ui`

Base: K2 bundle (`day14-mg-engine`). Never pushed from here; push chat takes the bundle.

## Done
- Core: `core/scene/SceneMotionUi.*`, `SceneMotionTools.*` (14 tools), 46 headless tests passing.
- App glue: `AppController::sceneTool/sceneQuery`, MCP toolbox "camera" (catalog + dispatcher), `PreviewController` tool/hover props.
- QML: `src/qml/components/scenecamera/` (toolbar, presets with hover ghost, Reframe/Camera overlays, Camera panel, layers/parent, depth, blur, timeline lane), mounted in PreviewPanel, PreviewViewport, PropertiesPanel, TimelineClipItem.
- Offscreen harness run: all components load; screenshots in `docs/screenshots/scene-camera-ui/` (stand-in picture, see `docs/scene-camera-ui.md`).

## Status
Core + tool layer NATIVE_TESTED. AppController, MCP dispatcher/catalog, PreviewController, QML: IMPLEMENTED_UNTESTED (full app needs Qt 6.10 + Skia). `render_frame` needs DRIFT_WITH_SKIA. CI first, bring the first errors, do not guess.

## Next
Add `tst_mcp.cpp` parity tests for the 14 tools; run in the real app; creator approval of the screenshots.
# HANDOFF: Scene Title v2 shapes and operators, branch `day14-mg-shapes`

Base: K2's tip ef34498d (`day14-mg-engine`), which carries K1's f60ebef; upstream c5b4643. K1 and K2 must be
pushed first (their bundles are in Drive). Not pushed: the deliverable is the bundle `day14-mg-shapes.bundle`
(prerequisite ef34498d).

## What is real, what is not (honest status)
- TESTED here: the Python reference (`tools/scene-ref/scene_shapes.py`, `test_shapes.py`, 24 tests, goldens
  in `tools/scene-ref/shapes/golden`), and the native geometry core `core/scene/SceneShapes.cpp` compiled with
  g++ against a test-only Qt stand-in (`shapes/standin/build.sh`): 35 actor-times equal the golden geometry to
  1e-9, a planted rotation error fails it.
- COMPILE-CHECKED only: `engine/render2d/scene/ScenePathDraw.cpp` (`-fsyntax-only` against Skia m148 headers).
- WRITTEN, NEVER BUILT (no Qt, no Skia build, no GUI here): the loader branch and `Channels.t` (SceneTitle.*),
  `drawPath` in ScenePainter.cpp, `SceneShapesEdit.*`, the AppController `scene*` calls and pen properties,
  the 14 MCP tools (`scenetitle` toolbox), `ScenePathOverlay.qml`, `ScenePathsPanel.qml`, `tst_sceneshapes`,
  the 14 `parity*` tests in `tst_mcp.cpp`. Expect compile errors and fix them first; run `tst_sceneshapes`,
  `tst_mcp`, then `tst_scenetitle`.
- NOT DONE: tier B frame comparison of the native painter against `shapes/golden/*.png` (needs a tst_scenetitle
  row: render each golden scene natively, SSIM >= 0.97 per actor, shift <= 1 px); text on path (not cheap);
  Lottie shape import; hover live-preview of presets (presets apply on click and the preview redraws, each is
  one undo step); `render_frame` over MCP (the server never had `describe_scene` / `render_frame`; I added
  `describe_scene` only); native screenshots of the UI (the images are reference-renderer frames:
  `shapes/screenshots/reference_contact_sheet.png`).
- Merge Paths is tier B only (reference traces a raster mask; native uses SkPathOps).
- Spec findings: the shape library has 28 kinds / 33 catalogue ids, not 30; K1 and K2 were not on GitHub.
- Where to look: docs/scene-titles.md "Shapes and operators (v2)" (spec, Step 0 audit table, test plan).
# HANDOFF: Graph editor maths + MCP tools, branch `day14-mg-graph`

Base: K2 (`day14-mg-engine`, ef34498d) on `origin/dafin-edition` c5b4643 (K1's f60ebefe is inside K2). K3, K4 and K5 are
NOT in this branch: it was made before they landed, so the files it touches (`McpCatalog.cpp`, `McpDispatcher.*`,
`tst_mcp.cpp`, `CMakeLists.txt`, `tests/CMakeLists.txt`, `DAFIN.md`, `docs/MCP.md`) can conflict with K5 (expressions)
on rebase. Resolve by keeping both sides. NOT pushed: the deliverable is the git bundle.

## Step 0 (found by reading; line numbers are on K2)
| Item | Status | Where |
|---|---|---|
| Curve / graph editor for keyframes | EXISTS | `src/qml/components/panels/KeyframesPanel.qml:16` (`mode: "lanes"|"curves"`, `:392` curvesMode), `components/keyframes/KeyframesCurvesView.qml`, `ui/keyframes/KeyframeCurvesItem.*`, `sessions/KeyframeCurvesModel.h`, `sessions/KeyframeCurves.*` |
| Bezier handle editing for keyframes | EXISTS | `KeyframeCurves.h` (`tangentHandles`, `withHandle`, `deformSegment`), `KeyframeGraphTangentHandle.qml`, `AppController::setKeyframeTangents` (`AppControllerKeyframes.cpp:951`), MCP `set_keyframe_tangents` |
| Easing presets | EXISTS | `core/animation/Easing.cpp:~330-362` (about 40: quad..circ, back, elastic, bounce), `EasingPresetStore`, `AppController::easingPresets()` returns `samples` for thumbnails, `EasingPicker.qml`, `EasingTile.qml`, MCP `list_easing_presets`, `set_keyframe_easing` |
| Speed-curve view | PARTIAL | For clips: yes, `SpeedCurveWindow.qml` + `SpeedCurveController` (bezier points, 0.1x..8x). For keyframe values: MISSING (no speed graph = derivative of the value graph) |
| Time remap, clips | EXISTS as a speed ramp | `core/animation/SpeedCurve.*`, `Clip::speedCurve` (`Clip.h:153`), MCP `set_speed_curve`; frame blend and optical flow EXIST (`core/animation/FrameInterpolation.h`: Sampling/Blending/Flow, `AppController::setClipFrameInterpolation`) |
| Time remap, scenes | MISSING | Scene titles (`core/scene/SceneMotion*`) have no time map; adding a field would change the frozen v2 scene format, so it was not done |
| Snapping inside the curves view | PARTIAL | key time snaps to the timeline (`KeyframesCurvesInteraction.qml:228`, `panel.snapKeyTime`); no value snapping |
| Multi-select in the curves view | EXISTS | `KeyframeSelection`, used by `KeyframeCurvesModel.h:23`; move of a selection not checked |
| Exact smoothstep / easeOutCubic | EXISTS, untouched | `SceneTitle.cpp:~1560` (`Ease::operator()`), `Keyframe.h:~153` (`setEasing`: handles a third of the span = smoothstep), `TextAnimator.cpp:103` (QEasingCurve::OutCubic) |
| MCP tools wanted | `set_easing` MISSING, `set_bezier_handles` MISSING, `set_time_remap` MISSING, `describe_curve` MISSING; `render_frame` / `describe_scene`: not found in `src/app/mcp` on this branch, not touched |

## Built
- `core/animation/CurveGraph.{h,cpp}`: no Qt. `smoothstep`/`easeOutCubic` (same operation order as `SceneTitle.cpp`), the five presets
  (Smooth = cubic 1/3,0,2/3,1 and Ease Out = 1/3,1,2/3,1 are those two curves exactly; Overshoot = 0.34,1.56,0.64,1; Bounce = the
  engine's `bounceOut`; Linear), segment value + slope (the speed graph), sampling, step/neighbour snapping, `dragHandle`,
  `moveKeys` (multi-select that stops at an unselected neighbour), time remap points <-> speed ramp.
- MCP: `set_easing`, `set_bezier_handles`, `set_time_remap`, `describe_curve` (catalog, dispatcher, `docs/MCP.md` undo-exempt list).
  Each forwards to the existing op (`set_keyframe_easing`, `set_keyframe_tangents`, `set_speed_curve`), so validation and undo are the old ones.

## Status
- `tst_curvegraph` (Qt-free, `tests/tst_curvegraph.cpp`): NATIVE_TESTED here with g++ at -O0 and -O2 -ffp-contract=off: smoothstep and
  easeOutCubic bit-equal to the closed form on 1001 points; the two presets equal them to 1e-13; speed graph = numeric derivative;
  folded handles held; snapping; handle drag; multi-select; remap incl. clamping and rejects.
- MCP tools + `tst_mcp` slots (`setEasingThroughMcp`, `setBezierHandlesThroughMcp`, `setTimeRemapThroughMcp`, `describeCurveThroughMcp`):
  IMPLEMENTED_UNTESTED. The authoring sandbox has no Qt, so none of it was compiled. First real run = CI. `setTimeRemapThroughMcp`
  only covers the error paths: applying a ramp needs a media-backed clip and no fixture exists. Likely first CI errors: a typo in
  the new `Op` entries or `std::vector` use in `McpDispatcher.cpp`.
- `set_time_remap` maps each point to a speed knot (the average rate across its neighbours) and lets `SpeedCurve` smooth between;
  the retimed length can therefore differ a little from the points' last `timeline` value. The tool returns the real
  `retimedDuration`. Rates outside 0.1x..8x are clamped (`clamped: true`).

## NOT built (do not read as done)
- The Graph Editor panel: speed-graph toggle in the Keyframes curves view, value snapping, the five-name easing dropdown with
  thumbnails (the data is ready: `easingPresets()` samples, `CurveGraph presets()`), Reset, "Time Remap" on the clip inspector.
  No Qt/QML here, so no QML could be run and there are NO screenshots.
- Time remap for scenes (needs a decision on the frozen scene format).
- `render_frame` / `describe_scene` were not found in `src/app/mcp`; nothing was changed there.

---

# HANDOFF: Scene Title v2 engine (camera, nulls, parenting, motion blur), branch `day14-mg-engine`

Base: `origin/dafin-edition` c5b4643 + K1's `day14-mg-spec` (f60ebef: spec v2, reference, goldens), which
was not pushed yet: this branch carries f60ebef, so pushing it delivers K1 too. Three commits on top.
NOT pushed: the deliverable is the git bundle (a push chat pushes).

## Done (docs/scene-titles.md v2, M9 has the file map)
- Loader: version 1 and 2; camera/null types; transform/parent/parentTimeOffsetFrames/depthPx/motionBlur
  on top-level actors; scene motionBlur. Refuses what `scene_motion.check_scene` refuses (same messages).
  The scene document embedded in the clip is the model, so saving, reopening and undo need nothing new;
  v1 documents are never rewritten. Project format unchanged (an older Dafin would say "unsupported version 2").
- `core/scene/SceneMotion`: binary64 evaluator (tracks, Mlocal, Mworld with offsets, camera basis, seeded
  shake, H, near plane + fade, blur sample times, the per-sample plan, matrices.json dump). No FMA/fast-math.
- ScenePainter: identity H = exact v1 path; other H under `SkCanvas::concat(H)`, linear sampling. Blur:
  32-bit premultiplied accumulator, averaged once; static actors below/above every moving one drawn once.
- FrameCompositor: export = scene's samples, paused preview = 4 samples at half size, playback/scrub = off.
- CLI `--motion-blur`, `--motion-matrices`. API `core/scene/SceneMotionEdit.h` + `AppController::scene*`.

## Checked here (cloud sandbox: no Skia build possible; googlesource and gn are blocked)
- `tst_scenemotion` built and run against Qt 6.4.2 / GCC 13: 30 passed, 0 failed. Tier A on all 350 frames
  of the 7 golden scenes to 1e-9; pinned noise values; loader refusals; edit API; presets.
- Regression proof: a planted shake error (wrong seed on one knot) fails `noiseIsPinned` and tier A
  (04_handheld), as the spec's calibration says tier B alone would not catch.
- `-fsyntax-only` against Skia's own headers at the pinned commit e7c90ec (sparse fetch from GitHub):
  ScenePainter.cpp, FrameCompositor.cpp, SceneTool.cpp, AppControllerScene.cpp, tst_scenetitle.cpp (with
  moc). A planted error in ScenePainter.cpp was reported, so the check is real.

## NOT run (honest statuses)
- Anything that draws: tier B frames, flat-frame identity, preview blur, the CLI, the app. IMPLEMENTED_UNTESTED
  until the Linux/macOS Tests run (tst_scenetitle's four new motion tests). Windows not compiled (MSVC pragmas
  written blind).
- Linking of the whole app: not done here. tst_linkedlibraries now also compiles SceneMotion.cpp (SceneTitle.cpp
  calls `motion::buildRig`); every other target gets it through driftcore.
- No UI, no MCP tools (as asked). Masks, mattes, expressions-lite, repeater: spec only.

## Things to know
- If tier B fails in CI, first suspects: the half-pixel convention (H is applied as-is: Skia pixel i spans
  [i, i+1)), and float precision of H (it is normalised by H33 before becoming an SkMatrix).
- MCP: the existing `add_camera` tool is the timeline's 3D camera. Name scene-title tools apart.
- Preview blur costs 4 full composites of the moving actors per paused frame (half size); final 8/16.

---

# HANDOFF: long-session memory and per-edit cost on huge timelines, branch `claude/edit-scaling`

## Round 3 (same branch): a game started while Dafin exports
- Same-encoder retry: `hwencode::afterEncoderFailure` decides. A GPU encoder that fails is
  tried once more after 5 s (a software one only after ENOMEM); a long export resumes from the
  failed segment (`Options::startOverIfUnresumable` for automatic retries). The second failure
  moves down the chain, and marks the encoder broken only if not transient
  (`isTransientEncoderError`: ENOMEM in Linux/Windows CRT wording, out of memory, busy, EAGAIN,
  DXGI device removed/hung/reset). `encodeWriteFrame` errors now carry `avErrorText`.
- EncoderProbe strikes (`export/encoderProbe/exportStrikes`): one failed export -> retest at the
  next start (`retestCandidates`, `runProbe(testFn)`); two, or a failed/crashed retest -> off
  until the signature changes; `noteExportWorked` clears.
- Segmented exports moved into the export worker (job key "segmented"); on a watchdog restart
  the editor rewrites the job with resume. A cancelled, killed worker's job folder is discarded.
- Worker: `resources::lowerProcessPriority()` (Windows BELOW_NORMAL class, Linux nice 10 on
  every /proc/self/task thread, macOS nice 10), `resources::configure`, `MemoryWatch` thread
  (`resources::checkPressure`, now also used by main.cpp; trims still-image cache and decoder
  caches), `mallopt(M_ARENA_MAX, 4)` on glibc.
- Test hook: `DAFIN_TEST_ENCODER_FAILURE_FILE=<file>`; line 1 a frame, optional line 2 the error;
  the export reaching that frame deletes the file and fails once (also across the worker).
- Measured with a local fixture (ExportRetry, not committed) through the real editor + worker,
  Linux 2-core VM, 160 s timeline at 240p FFV1: forced ENOMEM at frame 1900 -> retried at 77 s
  from segment 3, done at 117 s (uninterrupted 92-103 s), frame md5 identical; worker kill -9 at
  60 s -> resumed, done at 110 s, identical; 2 CPU hogs: 57% -> 89% of their solo throughput,
  export 139 -> 174 s; worker RSS over a 280 s, six-file export 311 -> 829 MB before the arena
  cap (flat 375 MB with one file, so it was glibc arenas per decoder thread set, not a leak;
  malloc_trim gave back only 25 MB), 356-540 MB after, same speed (171 s).
- Tests: full tst_editorstate 414 passed, 0 failed, 12 skipped (no GL/GPU/H.264/models here; the
  6 encoder tests left out as before), tst_hwencodefallback 27/27, tst_zipproject 16/16,
  tst_engine 274 passed, 9 failed, 136 skipped: the 9 (exportTimingMatchesRangeAndFrameRate,
  six mediaEditor*, stillImageDecodesHeicAndAvifViaFfmpeg, clipReaderPreservesVideoAlpha) fail
  the same way at 756b6a54, before this round: encoders/containers missing from this FFmpeg
  build and its AAC priming (+21 ms). CI is the judge for those.
- Not done / not verified: Windows and macOS priority and the Windows memory parts are unbuilt
  here; no GPU here, so the GPU paths of the retry are covered by the policy tests and by the
  same loop on FFV1; GPU scheduling priority on Windows left out (a starved queue could trip the
  15 s heartbeat); a memory-pressure test of the worker showed no drop on this VM because its
  caches were already below a quarter of the budget.

## Round 2 (same branch): when other programs take memory in the middle of a session
- The 4 s memory watch (main.cpp) now records a pressure level: tight below twice the low line
  (max(400 MB, RAM/16)), low below it. On Windows, Windows' low-memory signal and the commit
  space left count too (written blind: CreateMemoryResourceNotification, ullAvailPageFile).
- `resources::cacheBytes()` scales every sized cache by it (1, 1/2, 1/4): decoder preview frames
  (was an eighth of RAM regardless), timeline textures, clip thumbnails, title/card/Lottie/online
  thumbnails. At low, trimAll also cuts the caches of decoders in use
  (`ClipReaderPool::trimCaches`) and drops the older half of the undo history, never below 20
  steps (`AppController::setUndoDepth`, rebuilt from the newest steps with the shared states);
  a minute of normal memory gives the full undo limit back (`relieveAll`).
- Measured: free memory forced to 300 MB (`DAFIN_SIMULATE_FREE_FILE`) after a scripted session
  on the worst-case project: three trims took the history 191 -> 95 -> 47 -> 23 steps, RSS
  1895 -> 1479 MB within seconds, and the squeezed cycles stayed 200-250 MB under the same run
  without pressure; edits kept working (16-18 ms vs 11-15). Back to normal when it was lifted.
- The 60 QML TypeErrors per run when a track is removed are gone (null guards).
- Tests: cachesShrinkWithMemoryPressure, undoHistoryShrinksUnderMemoryPressure. Full
  tst_editorstate: 415 passed, 0 failed (6 skipped; the 6 H.264-encoder tests left out).
- Not done: a drop is only answered at the next check (every 4 s), so if memory runs out
  completely in between, an allocation can still fail. The Windows parts are not built here.
  Edit timings on this 2-core VM vary by about 30% between runs.


Base: `origin/dafin-edition` (98c74261). Holds the 8 unpushed commits of `claude/working-memory`
(rebased onto 98c74261; the only conflict was both sides appending tests to the end of
tst_editorstate.cpp, both kept), then 7 code commits and this note. NOT pushed: the user asked
for files for a push chat.

## How it was measured (all local, nothing of it committed)
- Worst-case project built through EditorState (927 clips, 20 tracks, 880 keyframes, speed
  changes, freezes, 480 stacked titles, 6 audio layers), Linux x64, Xvfb + Mesa llvmpipe (xcb,
  GL scene graph), 2 cores, `DAFIN_SIMULATE_RAM_GB=16` (the RTX laptop's budget, scale 1).
  Fixtures: WorstTimeline (timeline panel only) and WorstApp (the whole Main.qml window), both
  extended with edit-to-next-frame timing, a long repeated session (scrub, edits, undo, play) and
  an item census. They are in the lab zip's style: local only.
- `qmlprofiler` on the edit phases; a sampling heap tracer (LD_PRELOAD, live bytes by stack +
  mallinfo2) for memory; `worstCaseProjectBenchmark` (DAFIN_WORST_BENCH=1) for the core costs.

## Measured: whole editor (WorstApp), before -> after
| | before (branch base) | after |
|---|---|---|
| RSS built / after 15 s idle | 2535 / 3045 MB | 2008 / 2087 MB |
| RSS after 8 s play | 3619 MB | 2148 MB |
| RSS after the long session / 20 s later | 4915 / 4915 MB | 1949 / 1807 MB |
| keyframe edit (building) | 30.5 ms | 14.6-16.2 ms |
| stacked title add (building) | 69-83 ms | 42-56 ms |
| full project: add title / undo | 69-110 / 35-36 ms | 40 / 20-22 ms |
| full project: new track / its undo | 522-557 / 461-569 ms | 235-295 / 93-117 ms |
| edit (keyframe/trim/select/undo), sync part | 52-63 ms | 21-27 ms |
| edit to next frame (software GL) | 93-97 ms | 53-62 ms |
| UI frames during 8 s play | 105 | 176 |
Core (worstCaseProjectBenchmark, 928 clips): save peak +4655 -> +65 MB; recovery snapshot
+2519 -> +62 MB; clip models for an edit 3.8 -> 0.5 ms when one track changed.

## Task 1: what held the memory (heap tracer), and the fixes
- Autosave: the recovery snapshot (project + 100 undo states, each a whole project) was one
  QJsonObject, one 350 MB text and one compressed copy, every minute while dirty and not
  playing: >1 GB peak on a worker whose glibc arena kept it. That was the growth while idle.
  Now streamed one state at a time (TextCompressStream, writeHistoryJson). Same JSON.
- Ctrl+S: the same with 200 states: +4.6 GB. Now streamed into the .drift manifest
  (WriteRequest::writeHistory; the header is written last). ZIP saves still build it whole.
- ~250 TimelineClipItem overlays (every decorated clip, anywhere) rebuilt on every track model
  reset: ~0.5 GB of short-lived QML objects. Now only near the view (see Task 2).
- Decoders kept for the clips under a paused playhead held their read-ahead (~300 MB). Dropped
  after the idle time (ClipReader::releaseIdleFrames); the decoder stays open.
- glibc kept 0.84 GB of freed blocks. `drift::resources::releaseFreedMemory()` after autosaves,
  decoder sweeps and pressure trims.
- Still live after a long session (~1.2 GB malloc in use): undo history ~260 MB, decode buffers
  of the ~10 decoders on screen ~130 MB, Mesa's software GPU 134 MB (VRAM on a real card), the UI.

## Task 2: per-edit cost
- The per-track revisions never matched (notifyTracksChanged cleared the list tracks() compares
  against), so every edit converted every track: `tracks` binding ~35 ms/edit at 927 clips.
- Rows and headers re-ran for every track: now a `rev` role per row and `trackLayoutRevision`
  for heights/stacking/numbering (moves only on layout changes).
- Overlays: decorated clips get one only within a view's width of the screen and >= 12 px wide.
- syncClipModels rebuilt every row of every track; now only tracks (or lanes) that changed,
  with asset facts / id sets / trackers / language hashed globally. Tracked props in one pass
  (was quadratic).
- Profile of the same edits after: QML ~12 ms per edit on the 2-core lab, 8 overlays created in
  36 edits (was 864 in 34).

## NOT verified / leads
- Windows: `releaseFreedMemory` (HeapCompact, _heapmin) and the earlier ResourceBudget/Optimus
  parts were written without a Windows compiler. Build on Windows once.
- Saving is still slow at 200 states (40 s CPU here, 2 cores; on a worker) and the autosave
  10-12 s per minute of editing at 900 clips: every state is serialised whole. Next: store
  states as diffs or with shared tracks (needs a reader change).
- The `tracks` binding still converts a changed track whole (a 120-clip title track: 3-6 ms).
- Decoder idle release has no unit test (needs a decodable file; the lab has no H.264 encoder).
- UX: keyframe diamonds and speed strips are not drawn on clips narrower than 12 px (they were
  unreadable there); zooming in shows them.
- QML TypeErrors when a track is removed: fixed in round 2.
- Under qmlprofiler only, the app aborted in ~QJSEngine at exit (normal runs exit cleanly).
- Also found and fixed: a crash in Qt's software scene graph (TimelineTrackItem added an image
  node before its texture), only reachable when no GPU API starts.

---

# HANDOFF: working memory, hardware budget, big timelines, branch `claude/working-memory`

## Second round (this checkpoint)
- Undo history shares unchanged clips (`Project::shareUnchangedClipsWith`, defaulted `operator==` on
  Clip and ~40 nested types). Core benchmark: 1349 -> 532 MB at 928 clips / 200 steps.
- Timeline: track rows ListModel (no full rebuild on add/remove: 6-13 s -> 1-2 s), gaps by count,
  lazy keyframe menu. Header rows guarded (`trackInfo`).
- `drift::resources`: hardware-sized budget, memory-pressure trims, battery read-ahead, Windows
  Auto GPU -> discrete on mains. Settings › Performance › Memory use. Simulate with
  DAFIN_SIMULATE_RAM_GB / DAFIN_SIMULATE_FREE_MB / DAFIN_SIMULATE_BATTERY.
- NOT verified on Windows (no compiler here): `ResourceBudget.cpp` (GlobalMemoryStatusEx,
  GetSystemPowerStatus, NOMINMAX) and the Optimus change in `main.cpp`. Build on Windows first.
- Recovery sidecar (`<recovery>.meta`): start-up no longer parses the whole snapshot (1387 -> 308
  MB at start with a big one). Timeline converts only changed tracks (`trackRevisions`, `trackAt`):
  edits ~3x faster.
- Leads: a second GPU. Decoding follows the GL adapter on purpose (zero-copy upload; HwAccel warns
  when they differ), so a second card only pays for export, or for preview with a copy per frame.
  Remaining per-edit UI cost on 900 clips: the per-row bindings and C++ renderers still run for
  every track on each change (`trackData` re-evaluates even when its object is reused).
- Older note: an edit on a 900-clip timeline costs 200-400 ms in the timeline UI (the edit itself
  1-10 ms): `EditorState.tracks` is rebuilt and converted to JS for every change and every track
  row re-reads it. Memory in the app still grows over a long heavy session (2.4 -> 3.3 GB) beyond
  the undo history; not yet attributed.


Base: `origin/dafin-edition` (c8d5520, unchanged when this was packaged). Stacked on the three
`claude/emoji-and-smoothness` commits (not merged yet), then four code commits and this note. NOT
pushed: the user asked for files for a push chat.

The user: Dafin "tries to load too much, even what is not needed or not going to be used anymore";
browsing panels (Titles, Stickers, 3D) hiccups; moving fast anywhere freezes or crashes.

## Done (measured, not guessed: `qmlprofiler` + a frame-gap fixture on the real app)
- `AssetsPanel`: working set of tabs. Open tab + last 3 left stay built and hidden (`recentTabs`,
  `tabKept()`); older ones unload. Each return used to rebuild the tab whole.
- Titles: `textTemplates()`/`sceneTitles()` kept in AppController until the catalog's
  `generation()` changes (bumped by every `reload()`; install/uninstall/linked-folder scans all
  reload) or the language changes. Hidden grids in `TextAssetsTab` get no model.
- Tooltips: 115 `ThemedToolTip` sites (all shared controls) made on first hover/focus (`tipLoader`).
  Gotcha: a ToolTip created with `visible: true` skips its `delay`, so `visible` is bound in
  `Component.onCompleted`. Left alone: 3 tooltips with an id (TextInspectorAccentSection,
  GeneralInspector, TextInspectorAnimControls) and the timeline handles (already lazy).
- Card right-click menus made on first right-click (8 card files, `cardMenuLoader`).
- Title preview caches in bytes: cards 24 MB, frames 32 MB (were 96/160 entries of any size).

## Measured (Xvfb, Mesa llvmpipe, 2 cores; noisy, compare ratios)
| | before | after |
|---|---|---|
| Titles first open | 645 ms | 349-495 ms |
| back to a kept tab (Titles/Effects/Stickers/Transitions) | full rebuild, 160-670 ms | 26-74 ms |
| stall after Stickers / Transitions / Shapes | 520 / 363 / 349 ms | 203-340 / 100-125 / 68 ms |
| Effects open | ~400 ms | ~210 ms |
Rapid switching through all 15 tabs every 120 ms for 10 rounds: no crash, no QML warnings.
`tst_editorstate`: 385 passed; encoder-dependent tests left out or failing for lack of an encoder
here (`proxyGeneration…`, `sourceLab…`, `reverseRender…`, encode/export).

## Open leads
- Titles first open still ~350 ms: the JS filters in `TextAssetsTab` over a few hundred maps and
  the cards themselves. Moving the filters to C++ (one call per section) is the next step.
- Stickers still stalls ~200-340 ms after opening (first grid fill, image decodes).
- Memory over a long editing session not yet measured with a scripted session (MCP).
- Dec 4 "pure virtual function call" crash: still needs the build's symbols.

---

# Earlier in this series: Emoji tab and preview copies, branch `claude/emoji-and-smoothness`

Base: `origin/dafin-edition` (c8d5520). Three commits, NOT pushed (the user asked for files for a
push chat). `claude/edit-smoothness-2` is already merged there (b42b053).

The user reported: pressing **Emoji** in Stickers crashes Dafin; once it opened, everything lagged
to a slideshow and no emoji could be dragged to the timeline. **Not reproduced**, on a real build
(below). Their crash reports (Windows, `%LOCALAPPDATA%\Dafin\crash`) hold no Emoji-tab crash: Nov 10
(0.9.1, networking), Dec 4 11:50 (inside onnxruntime), Dec 4 22:31 ("pure virtual function call"
during Qt Quick event delivery: an object receiving an event while being destroyed; NOT traced,
needs the build's symbols). The last session log ends in the Stickers panel with no report, so the
Emoji "crash" was most likely a freeze ("Not responding") that the user closed. Their log shows a
linked Filmora folder: every loose picture/SVG/video in it becomes a sticker in this same list, one
category per folder (FilmoraLibraryImporter `convertLooseFile`).

## Done
- `builtinStickers`: a video sticker with no thumbnail has an empty `thumbnail` (it was the video
  path, handed to `image://drift/` for every card). `StickerPresetCard` asks for no picture then and
  shows the film icon.
- `DriftImageProvider`: returns nothing at once for video/audio/Lottie suffixes (QImageReader sniffed
  them against every plugin; TGA has no signature).
- `StickerPresetCard`: right-click menu made on first use (`cardMenuLoader`).
- `AssetDragGhost`: `sourceSize` on its synchronous thumbnail.
- `StickerCatalog`: file checks from one directory listing per folder (`ExistsCache`, case-folded on
  Windows/macOS) instead of two `QFileInfo::exists` per sticker on the GUI thread.
- `PlaybackEngine::redrawFrame()`: view-only changes (resize, pan/zoom, mask view, caret, stream
  enable) no longer invalidate the snapshot (each did a `detachedCopy` of the project).
- Tests in `tst_editorstate`: `videoStickerWithoutThumbnailAsksForNoPicture`,
  `previewViewChangesKeepTheProjectSnapshot`.

## Verified (Linux x64, the user's Qt 6.10.3 / FFmpeg 7.1 / Skia m148 SDK, clang 18)
- Builds with Skia on (and the changed files with Skia off). `tst_editorstate`: 398 passed, 0 failed,
  13 skipped; the 3 encoder tests were left out (no H.264 encoder in this environment). The six tests
  of this branch and of edit-smoothness-2 pass.
- Real app under Xvfb (Mesa llvmpipe), `--preview=StickersTab`: the Emoji tab opens with the
  HarmonyOS pack and with a fake linked pack of 3,000 stickers in 150 folders (PNGs, 2048 px
  textures, SVGs, GIFs, videos without thumbnail; tools/make_linked_pack.py in the chat, not
  committed): ~16 s including app start, ~370 MB, no freeze or crash, old and new code alike. Old
  code shows error marks on video stickers, new code the film icon.
- Local stress fixture (not committed): Stickers as AssetsPanel builds it, 150 cycles of Dafin
  section (Lotties drawn by Skia) → mouse on a card until its CardFramePlayer draws → Emoji → mouse on
  an emoji → back. No crash; RSS flat at ~630 MB for the whole run (no leak per switch).
- Not covered here: Windows (file system and Defender cost per file, the Intel UHD OpenGL driver),
  the user's real Filmora folder, dragging onto the timeline.

## Leads not taken
- The "pure virtual function call" crash (Dec 4 22:31): needs dafin.pdb for build 13 (9763fb9) to
  read the addresses (DAFIN.md: Build → Run workflow, platforms = crash-report).
- `DRIFT_WITH_SKIA=OFF` does not link: `src/app/SceneTool.cpp` calls `drift::skia::*` unguarded.
- Other asset cards (effects, shapes, transitions…) still build their menus up front.
- Inline text typing on the preview: each keystroke runs `notifyTracksChanged()` (full timeline and
  inspector refresh) through `emitPreviewFrame`.

---

# HANDOFF: Smoother editing over a long session, branch `claude/edit-smoothness-2`

Base: `origin/dafin-edition` (1ac8c51). One commit, NOT pushed (the user asked for files for a push
chat). Follows `claude/timeline-smoothness` (502b3f7). The user reported Dafin freezing and
hiccuping more the more they add and edit. Causes found by reading the edit path; nothing was
profiled on a real project.

## Done
- **Undo limit** (`AppController.h/.cpp`): `kUndoLimit` = 200, set in the constructor (Qt only
  takes it on an empty stack). Each step holds two deep copies of every clip (`TrackList` detaches
  on copy), so the unlimited history grew memory and save size with every edit.
- **undoPosition** = `m_undoTrimmed + index`. `trackUndoTrim()` is the first `indexChanged` slot:
  Qt drops the oldest step only on a push at the limit with nothing to redo, the one change that
  leaves the index unchanged at the limit, so that is what it counts. Blocked rebuilds (load,
  workspace switch) call `resetUndoTrim()`. Users moved to positions: `clipsDeleted` /
  `undoIfAtIndex` (delete toast), `AdvancedTextEditDialog` Cancel, `StyleLearner`, `addFaceProp`.
  `undoIndex` keeps its meaning (History panel, MCP, `setUndoIndex`).
- **Loading** (`ProjectCommands`): `historyFromJson(object, maxSteps)` parses only the states the
  kept window uses; `historyWindowStart` is shared with `recentHistory`. Load passes `kUndoLimit`;
  `WorkspaceController::switchTo` runs `recentHistory` before rebuilding.
- **No restore on push**: `pushProjectEdit` and `commitPreviewDrag` call `adoptApplied()` before
  `push`, so `redo()` no longer copies the whole project back over itself (two deep copies/edit).
- **endEditMacro()**: `moveClip`, `moveClipToTrack`, `resetVideoBasics`, `addFaceProp` close their
  macro under `m_quietUndoPush`; before, `endMacro` ran `settleUndoRefresh` (full tracks +
  selection refresh) and `finishEdit` repeated it. A refresh still owed runs next turn.
- **Signals**: `undoHistoryChanged` from `indexChanged` only (the undo/redo text connections made
  three per edit), `undoHistory()` cached. `selectionChanged` relays `selectedClipDataChanged`
  through a lambda that skips once when `finishEdit` has just relayed it with `tracksChanged`
  (`m_clipDataRelayed`); in a tracks batch the selection relay carries it, and the explicit emit
  is only for a quiet selection.
- **Inspectors** (13 QML files): the `onSelectionChanged`/`onTracksChanged` revision bumps were
  removed where `onSelectedClipDataChanged` bumps too (it comes with both).
- Tests in `tst_editorstate`: `undoHistoryIsCappedAndPositionsKeepCounting`,
  `openingAProjectReadsOnlyTheKeptHistory`, `anEditAnnouncesTheSelectedClipAndHistoryOnce`.

## NOT run (IMPLEMENTED_UNTESTED)
- Nothing compiled or run: no Qt in this sandbox. First compile and test run = CI.
- QML not run. Not profiled before or after.

## Things to know / next
- To measure: `DRIFT_PERF_LOG=1` (`edit.push`, `edit.finish`, `edit.tracks`, `snapshot.copy`).
- Still one deep copy per edit for the preview (`CompositorService::snapshot`, `detachedCopy`) and
  two stored per step. Consecutive steps could share a state (step N's after = step N+1's before)
  if a cheap equality existed; `HistoryState::hash()` could do it at idle on a worker.
- Inspector `clipData` bindings still evaluate twice per announcement (the notify, then the
  revision bump). Dropping the bump needs each `void clipDataRevision` dependant checked.

---
# HANDOFF: Face effects on several people, branch `claude/multi-face-effects`

Base: `origin/dafin-edition` (1ac8c51). One commit. Not pushed: the push chat merges it (CLAUDE.md rules 2–3).

## Done
- Preview face picker (`FaceSelectOverlay.qml`, in the desktop transform companion beside DepthEffectOverlay).
  - Shown when the selected clip's face track holds 2+ people, the playhead is on the clip and playback is stopped.
  - Each face at the playhead: outline in its colour (`Theme.categoryColor(slot)`), tag "N · effects on it".
  - Clicking a tag picks that face. Only tags take the pointer; outlines only hover.
  - Placed through the clip's crop (`sourceFrame`), flipH/flipV, rotation, 3D pose and transform layer.
- Picked face → next face effect. `addEffect` sets `faceIndex` to the clip's picked face (clamped to the param's max).
  - Covers every caller of `addEffect`: browser, timeline drop, context menu, face props, MCP, colour panel.
  - Templates, presets and paste keep their own `faceIndex` (not changed).
- `FaceTrackingController`: `activeFace`, `setActiveFace`, `activeFaceForClipId`, `facesAtPlayhead`, `activeFaceRevision` / `activeFaceChanged`.
  - The pick is per media clip id, session only: not in the project, not an undo step. A split half starts back at face 1.
- Effects tab › Face tracking: one row per person (colour, number, their effects); a row picks too.
- Per-effect Face buttons tinted with the face colour (`primary` variant + `accentColor`).
- Theme tokens: new group `faceSelectOverlay`; `effectsFaceSection` gains foreground, row and swatch tokens (dark + light).
  - `docs/theming-tokens.md` regenerated with `scripts/gen-theme-tokens.py`. That also adds the `startScreenProjectCard` / `startScreenTabs` rows another chat left out.
- Test (`tst_editorstate`): `pickedFaceGetsTheNextFaceEffect`.
- DAFIN.md row "Face effects on several people", `docs/gpu-effects.md` (faceIndex paragraph).

## NOT run (IMPLEMENTED_UNTESTED)
- No Qt here: nothing was compiled or run. First compile and first test run = CI.
  - C++: `FaceTrackingController.cpp/.h`, `AppControllerEffects.cpp`, `tst_editorstate.cpp`.
  - QML: `FaceSelectOverlay.qml`, `EffectsFaceSection.qml`, `EffectsFaceIndexParam.qml`, `PreviewPanel.qml`.
- Checked here only: theme tokens used exist in dark/light, JSON valid, brackets balanced.
- Not seen in the app on a real clip with two people. Things to look at:
  - Box size and tilt on real faces (oval half-axes × 2.3).
  - Tag readability on each face colour (`tagForegroundActive` = `primaryForeground`).
  - That a tag click does not also start a clip drag in the transform gizmo below.
- `i18n/*.ts`: not regenerated (CI's Tests job runs `update_translations`).

## Things to know
- Android preview has no face picker (desktop companion only); the Face tracking rows work everywhere the Effects tab does.
- A rotated crop (`sourceFrameAngle`) places boxes by the crop's axis-aligned rect.
# HANDOFF: Split screen editing like Filmora, branch `claude/split-screen-editing`

Base: `origin/dafin-edition` (1ac8c51). One commit. Not pushed: the push chat merges it (CLAUDE.md rules 2–3).

## Done (from the creator's two Filmora screen recordings)
- Preview: click a cell → split screen selected, cell outlined, cell bar under it (zoom − slider +, mute for video, Fit, empty, close).
- Preview: drag inside a filled cell slides the picture (one undo step per drag). Clicks on a title/sticker over the split screen still reach it.
- Picture always covers its cell; zoom 1–5; mask recomputed so the cut stays on the cell.
- Split Screen tab: cell rows pick a cell; Zoom / Horizontal / Vertical sliders + Fit; mute button on video cells.
- One clip: double-click selects (no longer opens the cells); right edge drags longer (group trims too), cells that reached the end follow. Never shortens cells.
- Advanced edit moved to the bottom of the tab; "Back to main timeline" bar over the tracks whenever a composite is open (the creator got stuck: the tab strip hides when the toolbar is crowded).
- Test `tst_editorstate::splitScreenCellsArePlacedAndStretch`.

## Checked outside CI
- The placement maths (`readPlacement` / `placedRect`) round-trips and always covers the cell, in a standalone C++ harness.

## NOT run (IMPLEMENTED_UNTESTED)
- No Qt here: nothing compiled or run. First compile and test run = CI.
- The preview cell bar, the drag and the sliders were never seen on screen.
- Live drag relies on `emitPreviewEdit` → `PlaybackEngine::notifyProjectEdited` re-rendering a nested sequence change; if the preview only updates on release, switch the preview path to `emitPreviewFrame()`.
- Muting a cell sets the cell track's `muted`; not checked that the composite's audio mix honours a nested track's mute.

## Things to know
- `sourceDurationForClip` now treats a split screen like a picture (no source limit); `syncSplitScreenLengths` (in `pushProjectEdit`, `commitPreviewDrag`, `applyTrim`) carries the cells on.
- The split screen's whole-clip move by dragging in the preview is gone while it is selected (Filmora too); Transform sliders still move it.

# HANDOFF: Weather effects, branch `claude/weather-effects`

Base: `origin/dafin-edition` (9763fb9). One commit. Not pushed: the push chat merges it (CLAUDE.md rules 2–3).

## Done
- 19 GPU packages `effects/weather_*`, category `weather` ("Weather"), several styles per kind. `docs/weather-effects.md` lists them.
  - Rain: smart, realistic, pixel, cartoon, neon, on lens.
  - Thunderstorm.
  - Snow: smart, realistic, pixel, cartoon, bokeh.
  - Fog: volumetric, fog, pixel, smog.
  - Hail, heat haze, frost.
- Smart Rain / Smart Snow / Volumetric Fog share a GPU scene analysis (`cols.frag`, `analysis.frag`, `lights.frag`; Volumetric Fog adds `march.frag`).
  - Analysis: sky, nearness, lights, surfaces facing up.
  - **Show what it sees** displays it.
- Engine: `"optional": "depth"` → `EffectPresetEntry::depthOptional`, feature `optional:depth`.
  - The package binds depth when the clip has it, otherwise runs on the picture alone.
  - Not blocked on adjustment layers or in low-spec mode; hover-previewable.
  - The Depth section text changes; the section hides where depth cannot be made.
- 6 templates `effect-templates/weather_*` (category `weather`), thumbnails for all 25.
- `CMakeLists.txt`: `DAFIN_WEATHER_EFFECTS` appended to the core effects; templates added to `DRIFT_CORE_EFFECT_TEMPLATES`.
- Tests (`tst_engine`): `effectPackageLoaderParsesOptionalDepth`, `weatherEffectsLoadAndRender`, `smartWeatherUsesDepthWhenThereAndRunsWithout`.

## Checked outside CI
- All 25 shaders compile and link as GLSL ES 3.00 in headless Chromium (WebGL2 / ANGLE SwiftShader).
  - The harness follows the engine: `#version 300 es` plus the depth prelude taken from `GlRuntime.cpp`, buffers at their scale, inputs on `u_currentTexture` / `u_textureN`, `u_resolution` = input 0.
  - This is the Android path. Desktop 330 core is less strict.
- Rendered on synthetic street (day, night), landscape and portrait scenes, with and without a depth map. Checked visually.
- The three new tests were reproduced in the harness on the same frame:
  - Every effect changes the frame by ≥ 1.9 mean.
  - Depth changes the smart output by ≥ 12.
  - With Use estimated depth off: 0.0.

## NOT run (IMPLEMENTED_UNTESTED)
- No Qt here: the C++ and QML changes were not compiled.
  - C++: loader, controller, catalog, tests.
  - QML: `EffectsDepthSection.qml` (`allDepthOptional`).
  - First compile = CI.
- Desktop GL 3.3 compile, a real export, a real depth sidecar.
- Timing on a real GPU. Heaviest: the final pass of Smart Rain and the 18-step march at half size.
- `i18n/*.ts`: not regenerated (CI's Tests job runs `update_translations` itself).

## Things to know
- Without depth the analysis is a heuristic. Weak spots: close-ups with no sky; flat walls below the horizon can read as ground.
- Lightning is off by default in Smart Rain (Lightning group); on in Heavy Rain & Thunderstorm.
# HANDOFF: Scene Titles Stages 77–88, branch `claude/titles-77-88`

Base: `origin/dafin-edition` (9763fb9f). Not pushed (the user pushes). Details in `docs/scene-titles.md`
("Stages 77–88").

## Done
- 28 titles from the 2026-12-05 handoff: scripts verbatim in `tools/scene-ref/drafts/`, scenes,
  `drafts.py` adapter, `test_drafts77.py` against the packages' per-frame hashes.
- Native (`SceneDraftStage77.h`) for 26: all but 86A Vecernie and 86B Pascha. Scenes bundled; rows
  in `tst_scenetitle` with reference frames in `tests/data/scene-titles/<id>/` (77A at 30 fps).
- Categories Holidays / Sacred & Heritage / Romanian & Folk; 28 index entries hand-tagged (`keep`).
- `GoldText::descender()` (Pillow's `mm` anchor), implemented in ScenePainter (FreeType and Skia
  paths) and `gold_check/ft_text.h`.
- Fonts in `scene-fonts/`; Kogaion deliberately not added (licence forbids redistribution).

## Checked here (no Qt in this lab)
- `test_drafts77.py`: 26/28 scenes identical to the proofs frame for frame (78B/80B OpenCV 5 here vs 4;
  87B/87C newer Noto Sans; 86A/B need cairosvg).
- `gold_check/draft77_check` (FreeType + HarfBuzz, compiled against a test-only Qt stand-in):
  26 native titles SSIM ≥ 0.98, shift ≤ 0.43 px, default and edited texts (83C 0.968 here only:
  the lab's FreeType 2.13 hints "i"/"d" a row off Pillow's 2.14.3; the app uses 2.14.3).

## NOT run (IMPLEMENTED_UNTESTED)
- The app build, `tst_scenetitle` (the 26 new rows), `tst_titleindex`, `tst_scenetextslots` — first
  run is CI. Windows compile of `SceneDraftStage77.h` (non-ASCII literals are `\x` escaped).
- The Titles panel with the three new chips, and placing/editing the 13 titles in the app.

## Next
- Native for 86A and 86B (`tools/scene-ref/scenes-pending/`): needs cairosvg installed for the
  reference (SVG ornaments, then a distance-transform bevel). Then move the scenes into `scenes/`.
- 86A: ScenePainter must treat a font marked `optional` as absent-but-fine and use its `fallback`
  (today a missing scene font is an error); show the scene's `notice` in the Template panel.
- The creator asked for an original Dafin font in the archaic Romanian style (not traced from
  Kogaion) to become 86A's default; not started.
- 82B Frost: the creator suggested the ice float into place; a design change for review, not done.
# HANDOFF: Smoother timeline commands, branch `claude/timeline-smoothness`

Base: `origin/dafin-edition` (9763fb9). One commit. The user reported choppiness and micro delays on
timeline commands that grew after importing more media and with longer editing. Causes were found
by reading the edit path; nothing was profiled on a real project.

## Done
- **Media bin reset on every edit** (`AssetLibrary.cpp`, `BinFolderListModel.cpp`): the reset branch
  of `syncToProject` now calls `snapshotAssets()` / `snapshotFolders()`. Also snapshot after
  `setProject`, import (once per batch), `addGeneratedAsset`, `removeAssetAt`, a failed import's
  removal, `sortByName`, `sortByKind`, `clear`, `loadFromJsonArray`, and the folder model's
  `setProject`, `createFolder`, `deleteFolder`. Before: after any import or load, every edit reset
  the bin, ran `QFileInfo::exists` on every asset and queued `refreshSidecars()` over every video.
- **Project fields** (`AppController.h/.cpp`, `Project.h`): the undo stack hook emits
  `bookmarksChanged` / `workAreaChanged` / `projectNameChanged` / `backgroundChanged` only when the
  value differs from `m_announced`, which four constructor connections refresh on every emission.
  `Bookmark` and `Background` got a defaulted `operator==`.
- **Autosave** (`ProjectFileController.h/.cpp`, `ProjectCommands.h/.cpp`): the timer skips when
  `m_recoveryCurrent && m_recoveryDirtyRevision == m_dirtyRevision`; `deleteRecoveryFile` clears it, a
  failed write leaves it false. Recovery files keep `kRecoveryHistorySteps` = 100 steps
  (`drift::recentHistory`). Saved `.drift` files still keep the whole history.
- **TimelineToolbar.qml**: `selectedData` and `bookmarkList` read once; all states use them.
- **syncLinkedAdjustments**: index-based, const reads, writes only changed clips.
- Tests in `tst_editorstate`: `editsAnnounceProjectFieldsOnlyWhenTheyChange`,
  `editsDoNotResetTheMediaBin` (fails on the old code: three or more resets),
  `recoveryHistoryKeepsTheStepsAroundThePosition`.

## NOT run (IMPLEMENTED_UNTESTED)
- Nothing was compiled or run: this sandbox has no Qt. First compile and test run = CI.
- QML not run. The app was not profiled before or after.

## Things to know
- To measure, run with `DRIFT_PERF_LOG=1` (`edit.push`, `edit.finish`, `edit.tracks`, `snapshot.copy`).
- Not changed, worth a look next: the Properties panel re-runs its open inspector on every edit
  even when the selected clip did not change (`PropertiesPanel.qml` `onTracksChanged`); every edit
  makes a deep copy of the project for the preview (`CompositorService::snapshot`); the undo stack
  has no limit, and a save writes every state of it into the `.drift`.

---

# HANDOFF: Move and align on the preview, branch `claude/preview-drag-align`

Base: `origin/dafin-edition` (9763fb9). One commit. What it does: DAFIN.md row "Move and align on the preview (Filmora)".

## Done
- Press-and-hold moves any clip on the preview (one `pressDrag` on the overlay stage replaces each box's own
  `bodyDrag`, which only worked on the selected clip). Grabbed point = the press point; 4 px threshold.
- Snap lines from other clips' edges/centres and equal spacing; every line the clip sits on is drawn, spacing as
  dimension marks (`TransformOverlaySpacingMark.qml`). Resize sticks to other clips too.
- Engine: `Targets::xPart[3]` / `yPart[3]` (lines for one part of the moved rect only); `snapMove` / `snapResize`
  take an optional `extra` map from QML. Android overlay calls are unchanged (the argument is optional).
- Double-click a title selects all its words; the next single click places the caret.

## Checked outside CI (no Qt in the authoring sandbox)
- `PreviewSnap.cpp` compiled with g++ -std=c++20 -Wall -Wextra against a stand-in for QList/QPointF/QVector4D/
  QMatrix4x4 and run on flat clips: the old canvas snap is unchanged; centre-only, left-only and right-only lines
  behave; `snapEdge` still reads only `x` / `y`. Same cases as the new lines in `tst_engine`.
- The new overlay JS (`moveTargetAt`, `otherClipBounds`, spacing, `showMoveGuides`) was pulled out of the QML
  and run in Node on a mock scene: 14/14 cases.

## NOT run (IMPLEMENTED_UNTESTED)
- The app build, `tst_engine` under Qt, and every QML change (no Qt Quick here). Manual test on Windows needed:
  drag an unselected title; drag with a full-frame background selected; resize and rotate grips still resize and
  rotate (threshold race); group frame drag; marquee on empty canvas; guides and spacing marks; Ctrl to move
  freely; double-click a title (all selected), then click (caret); click a selected title, then click again fast.

---

# HANDOFF: Smooth slow motion, branch `claude/smooth-slow-motion`

Base: `origin/dafin-edition` (9763fb9). One commit. Not pushed: the user asked for the files to hand
to the push chat instead.

## What it does
- The engine for Blending and Optical Flow already existed (`engine/decode/interp`, `Clip::interpolation`, saved as
  `interpolation` in the project), but nothing set it, and the GPU path skipped it. This branch connects it:
  - **UI:** Properties › Speed › **Frame interpolation** (Frame Sampling / Frame Blending / Optical Flow), under
    both Uniform Speed and Speed Ramping, video clips only. The speed strip's ▾ has the same three under *Slow motion*.
  - **Controller:** `setClipFrameInterpolation(track, clip, "sampling"|"blending"|"flow")`: one undo step, refuses
    non-video clips and unknown names. `clipToMap` gains `interpolation`. Paste attributes › Speed carries it.
  - **GPU path:** `fillGpuLayerPixels` used `readPreviewVideoFrame` (one frame, often a HW surface) for every
    video clip, so Blend/Flow never ran outside low-spec mode. Blend/Flow clips now go through
    `decodeClipMediaFrame` → `decodeVideoFrameForRead`. Sampling clips are unchanged.
  - **Flow cost:** `FlowAnalysisCache` (new, `interp/FlowCache.*`): the flow is solved once per frame pair, not
    once per output frame (thread_local, two pairs). `FlowSynth.cpp` now synthesises in row bands, one per core,
    like `HdrExport`.

## Checked outside CI (no Qt here: a minimal QImage/QString/QtTest stand-in, g++ 13)
- `tst_frameinterp.cpp`, built from the real interp sources: 26/26 pass (22 old + 4 new cache tests). Also clean
  under ASan+UBSan and under TSan, with the threaded synthesis exercised.
- Banded synthesis is byte-identical to the old loop (SHA-256 of 48 frames at 1280×720 matches).
- Generated 48 fps footage (a textured pan plus a moving testsrc2 box), with every other frame dropped and rebuilt:
  sampling 16.92 dB, blending 18.73 dB, flow 23.64 dB PSNR against the real frames. No pair declined,
  ~7% of pixels fell back to the blend. On a flat (mostly black) background, flow declined on every pair, as designed.
- Timing at 1280×720: solve ~77 ms per pair; synthesis 183 ms → 106 ms per frame on 2 cores.

## NOT run (IMPLEMENTED_UNTESTED)
- The app build: `FrameCompositor.cpp`, the controller, `tst_editorstate`
  (`frameInterpolationIsSetPerVideoClipAndUndoes`). The QML was never loaded (no Qt Quick here).
- Real footage watched at native speed. The flow solver comment says an earlier classical reference lost to
  blending on 3 of 4 scenes with heavy occlusion. The per-pixel and per-pair blend fallbacks are the guard.

## Things to know
- Optical Flow is CPU work: playback of a slowed 1080p clip may drop preview frames on slow machines. Export is
  exact either way. Next step if needed: run `estimateFlow` in bands too, or solve the next pair ahead.
- A Blend/Flow clip takes the CPU decode path on every frame, at normal speed too (cheap `Exact` route, but no HW
  surface). Default stays Sampling, so existing projects are unchanged.
- Not added: an MCP/agent tool for the setting.

---

# HANDOFF: Taste Engine knowledge 0.9.3, branch `claude/taste-engine-0.9.3`

Base: `origin/dafin-edition` (9763fb9). One commit. Record: `docs/taste-engine/INTEGRATION_v0.9.3_R1_2026-12-04.md`.

## Done
- `assistant-skill/` = the 0.9.3 package's `assistant-skill/` (superset of 0.9.2; nothing removed; Creator Style v6
  and styles byte-identical). The existing CMake glob compiles it into `:/assistant-skill`; no CMake change.
- `docs/taste-engine/v0.9.3/`: package entry files, `MANIFEST.sha256`, docs, research logs (text only).
- `AssistantController::readSkillFile(rel, offset, err)`: goes through `drift::mcp::skillRead`; `read_skill_file`
  schema gains `offset`; partial pages end with the next offset. Fixes the 12,000-character cut that lost the tail
  of 0.9.3's graph and reference index, and adds the symlink guard AI Assist lacked.
- `tst_mcp`: `builtInSkillIsTasteEngine093`, `assistantReadsLongSkillFilesInPages`.
- `tools/taste-engine/acceptance_v093.py`: 44/44 structural checks. Rerun:
  `git archive 9763fb9 assistant-skill | tar -x -C /tmp/base && python3 -I tools/taste-engine/acceptance_v093.py . docs/taste-engine/v0.9.3 /tmp/base/assistant-skill`

## Checked natively (Linux lab from the user's Drive "Dafin Qt" folder, Ubuntu 24.04, 2 cores)
- Qt 6.10.3 + ICU 73, clang 18 Debug -O0, FFmpeg n7.1 GPL, JUCE 8.0.15, Debian 13 dev packages in a private
  sysroot, `DRIFT_WITH_SKIA=OFF` (the Skia archive is source only; gn and its deps need network). `tst_mcp` built
  in 6.5 min.
- `tst_mcp`: 226 passed, 0 failed, 12 skipped (11 Skia, 1 audio model data) under Xvfb + Mesa llvmpipe
  (`QT_QPA_PLATFORM=offscreen` with DISPLAY set). Lab FFmpeg must come before Qt's bundled LGPL FFmpeg on
  LD_LIBRARY_PATH, or export says "Selected encoder is not available".
- Regression proof: with the 9763fb9 reader restored, `assistantReadsLongSkillFilesInPages` fails.
- Native reel (lab-only test, not committed): build → save → reopen → edit text + keyframe → save → reopen →
  export 8.0 s H.264/AAC. Wipe visible in frames; timeline and file loudness both −30.0 LUFS.

## NOT run
- Text pixels (need Skia), Windows build, live-model routing (K02–K04), K06, K07 acquisition, listening, creator review.

## Things to know
- Public repository: pushing publishes the 0.9.3 notes (the package marks redistribution licence unresolved).
- Rollback: `git revert <commit>` restores 0.9.2 and the old reader; users' knowledge and style folders are never
  touched by either direction.

---

# HANDOFF: Projects in ZIP archives, branch `claude/zip-projects`

Base: `origin/dafin-edition` (228443a). Four commits: ZipStore, ZipProject, editor integration, docs.
Format, save paths and the recovery proof are in `docs/zip-projects.md`.

## Done
- `src/core/base/zip/ZipStore.*`: plain C++20 + zlib (no Qt). Covers:
  - zip64 read and write; streaming CRC-checked reads; `storedRange` for read-in-place.
  - `writeArchiveAtomically`: kept entries are copied as raw bytes.
  - `appendEntries`: never writes below the old end, behind a flushed journal.
  - `recoverInterruptedAppend`; hard-linked files are refused (`NeedsRewrite`).
- `src/engine/project/ZipProject.*`: same API as ProjectBundle (`readManifest` / `extract` / `write`), plus
  `listArchive`, `extractEntries`, `readEntry` and `addFiles` for any ZIP.
- `ProjectBundle`: layout planning moved into `bundle::planLayout` (shared). The `.drift` output was checked to be
  byte-identical before and after on a mixed request (embedded, referenced, duplicates, missing file, two Lotties
  with resources, image sequence) with `QT_HASH_SEED=0`.
  - Note: without a fixed seed, `.drift` document-folder names already depend on QHash order (pre-existing).
- `ProjectFileController`:
  - Opening: `.zip` projects open; plain ZIPs go to `zipBrowseRequested`; manifest reads accept ZIP projects.
  - Saving: `.zip` saves (in place keeps the user's entries, Save As replaces); Save with media to a `.zip`.
  - Fast append: `zipFastAppend`, off by default.
  - ZIP browser calls: `openZip`, `zipEntries`, `extractFromZip`, `keepImportedZipFiles`, `addFilesToZip`.
- QML:
  - `ZipBrowserDialog.qml` (list, search, preview, Import, Add to timeline, Add files…).
  - Dropped ZIPs routed in `MediaImport.takeZipFiles`.
  - **Save as ZIP…** in the projects menu; ZIP added to the open and save filters.

## Checked outside CI (Qt 6.10.3 gcc_64 + ICU 73 from the user's Drive "Dafin Qt" folder, Ubuntu 24.04)
- `tst_zipstore` (also under ASan/UBSan): 426 checks, 0 failed.
  - Append crash matrix: 16 points / 68 outcomes, with and without zip64 records.
  - Rewrite matrix: 15 points / 30 outcomes.
  - 4000 corrupted archives rejected without a crash.
  - `ZIPSTORE_BIG=1`: a real 4.1 GiB zip64 archive appended past 4 GiB.
- `tst_zipproject`: 16/16 pass.
- Interop: Python `zipfile.testzip` and Info-ZIP `unzip -t` read appended, forced-zip64 and 4.1 GiB archives
  and a saved project ZIP.
- `ProjectFileController.cpp` compiles (`-fsyntax-only -Wall -Wextra`). QtMultimedia and FFmpeg headers were
  stubbed, because the lab has only qtbase.

## NOT run (IMPLEMENTED_UNTESTED)
- The Windows file layer in ZipStore (`WinFile`, `MoveFileExW`, `FlushFileBuffers`): first compile and run is CI.
- QML: there was no Qt Quick here, so `ZipBrowserDialog.qml`, the menu entry and the drop routing were never run.
- The full app build and `tst_editorstate`; a real open → edit → save → reopen of a ZIP project in the app.

## Things to know
- Fast append stays off until CI's Windows test run passes and it has been used on real projects.
  - Turn it on with `QSettings Projects/zipFastAppend=true` or `DAFIN_ZIP_FAST_APPEND=1`. No settings UI yet.
- With fast append on, a save of a ZIP project does not make the hard-link backup (it would be changed by the
  append). The archive keeps its last five manifests instead. The backup is made whenever it is rewritten.
- Opening still unpacks media into `<AppData>/projects/<id>/media`, like `.drift`. Read-in-place (AVIO over
  `storedRange`) is the next step.
- Saving a project as `.zip` embeds every source (it is the portable form). The first save copies all media.

---

# HANDOFF: Smart Keycaps, native (C9n), branch `day11-fx-keycaps-native`

Base: `origin/dafin-edition` (65561313) with `day10-fx-keycaps` (C9, Python reference, 3032d357) merged in
(`--no-ff`, no conflicts). The C9 handoff it replaces said "native: nothing written"; that is now done, below.

## Done
- `src/core/scene/SceneKeycaps.{h,cpp}`: the 1:1 port of `tools/scene-ref/keycaps.py` (grammar, dictionary from
  `:/keycaps/key-dictionary.json`, `resolveKey`, phase A `expandKeycaps`, `keyWidth` with `ink` / `inkMac` /
  `semantic`, phase B `layoutKeycaps` with wrap + hidden "+", THEN / OR, label, `lock`). Same error messages.
- `SceneTitle.{h,cpp}`: actor type `keycaps`; `Actor::hidden` (`_hidden`), `ss`, `snapTrunc` (`snap: "trunc"`),
  `keycapsBlock`; `Scene::keycaps` (the plan phase B reads).
- `ScenePainter.cpp`: phase B in `SceneRenderer::build`, before the text sprites, measuring with `pilBBox` (PIL's
  `getbbox(anchor='ls')` on Skia's FreeType glyph boxes, not the drawn ink); per-group `ss` for the sprites and
  box shapes (ss = 2 is the old code, unchanged); `snap: "trunc"`; hidden actors skipped; `sceneRestBoxes` gives a
  flattened group one box (as `render.py rest_boxes`).
- `CMakeLists.txt`: the sources, and the dictionary as resource `dafin_keycaps` next to the scene GLOB.
- `TextAssetsTab.qml`: Titles › **Keyboard Shortcuts** (22, the approved four next to their template);
  Titles › Scenes keeps the other scenes.
- `tools/scene-ref/core_values.py`: `--geometry` (phase B values) and `--ink-table`; the old output is unchanged
  (the three existing `core_*.txt` regenerate byte for byte).
- `tests/tst_scenetitle.cpp` + `tests/data/scene-titles/`: 9 keycaps rows for `coreMatchesReference` (exact) and
  `keycapsGeometryMatchesReference` (≤ 0.5 px), 13A + 13C U1/U2/U3 in `nativeMatchesReference` (frames 25, 40, 75,
  110; SSIM ≥ 0.97, ≤ 0.5 px), `keycapsRelayoutFollowsTheShortcut`, `keycapsCommandOnWindowsIsAnError`,
  `keycapsDictionaryAndGrammar`, `keycapsScenesLoadNatively`.
- Docs: `docs/scene-keycaps.md` ("Native"), `docs/scene-titles.md` (actor table), new DAFIN.md row.

## Checked outside CI (authoring sandbox: Qt 6.4.2 QtCore, no Skia)
- SceneTitle.cpp + SceneKeycaps.cpp compile and run: phase A dump and phase B geometry equal the reference line
  for line on all 22 scenes and on edited shortcuts (all four Mac label policies, wrapping, THEN / OR, custom, F-keys),
  with the reference's own measurements replayed; 12 error cases word for word.
- The loader-only test slots (all `coreMatchesReference` rows, dictionary, grammar, errors, catalog = 22) pass.
- ScenePainter.cpp and tst_scenetitle.cpp pass `-fsyntax-only` against the pinned Skia headers (e7c90ecc).
- The `pilBBox` model (HarfBuzz advances, `PIXEL()` pens, grid-fitted FT_LOAD_DEFAULT control boxes, union with
  origin/advance/baseline) equals PIL's `getbbox` on all 638 measurements of the 22 scenes (freetype-py + uharfbuzz).

## NOT run (IMPLEMENTED_UNTESTED)
- Anything Skia: `keycapsGeometryMatchesReference`, `nativeMatchesReference` (keycaps rows), `keycapsRelayout…`,
  `keycapsScenesLoadNatively`, the renderer half of `keycapsCommandOnWindowsIsAnError`. First real run = CI.
- Risk to watch in CI: if Skia's FreeType (the build's own copy) hints a glyph's control box 1 px differently from
  Pillow's, a key width moves by 2 px and the geometry gate names the actor. That is an engine difference to fix,
  not a reason to widen the gate.
- QML not run (no Qt Quick here). Creator approval of a native export.

## Things to know
- Not bugs: T13's comma sits mid-plate (the 13F proof centres the ink); T06 prints "Esc" like the approved U3.
- Regenerating test data: commands at the end of `docs/scene-keycaps.md`, "Native tests".

---

# HANDOFF: C10n (native mirror of the C10 scenes), branch day10-fx-smart-utilities-native

Base: origin/dafin-edition (65561313, contains C5 6dfbf71) + merge of the C10 bundle
(day10-fx-smart-utilities, a0d10d0). Push C10 first (its own branch/PR), then this one; if C10
lands with another hash, rebase this branch's own commit onto the new dafin-edition.

## Done
- Loader: ss, circle, fillGroup, fitBox, after, preview solid; refusals removed. `scene::resolveLayout`
  mirrors Sprite2x.layout(). Dump identical to scene_core.py for all 9 scenes and param variants.
- Painter: sprite1x text, group ss 3, centring on PIL textbbox, circle (calibrated vs cv2), solid matte,
  linear glyph coverage (contrast 0, gamma 1).
- Tests (tst_scenetitle): core / layout / native frames for the 7 scenes + 12B_C blank, semantic tests.
- Local headless run (minimal CPU Skia at the pinned commit, Ubuntu 24.04, Qt 6.4): 39/39 functions
  (sceneClipSurvivesSave not linked locally). Worst SSIM 0.976, worst shift 0.47 px.

## Status
IMPLEMENTED_UNTESTED until CI "Tests on Linux" (SceneTitle) passes. If CI fails: bring the first errors,
do not guess. Not creator-approved until a native export is reviewed.

## Open creator decisions
15_A for totalSteps != 5; 15_B 178 px track; 14_A gaps 94/+24; 14_B gaps 71/73; no text wrapping;
12B_C two fixed items; motion-tracking binding not included.
# HANDOFF: Clean Arrow stickers (12), branch `claude/clean-arrow-stickers`
Base `origin/dafin-edition` 065ae87. NOT pushed: the user asked for files for a push chat.
Details: the "Clean Arrow stickers (12)" row in `DAFIN.md`.
- One commit: 12 stickers (`ARROW_*.json`, bytes identical to the handoff), `index.json` entries, the `ARROW_*` glob in
  `CMakeLists.txt`, the test `cleanArrowStickersRender` (Vector), docs.
- Handoff `Dafin_Master_Sticker_Handoff_2026-12-18_R1`: all 20 SHA-256 PASS; licence HOLD, native gates NOT RUN.
- NOT run: nothing compiled; no Qt, no Skottie. Six of the twelve are one still image (no motion) - the creator approved them as they are.
- Before this reaches users: native check in Dafin (preview, tip anchors, transparency, export, Windows/Linux performance) and rights clearance.
