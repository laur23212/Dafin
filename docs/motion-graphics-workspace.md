# Motion Graphics workspace (K8)

Branch `day14-mg-workspace`. It sits on `origin/dafin-edition` (12a00cb) with K1–K7 merged in from their bundles:
spec, engine, camera UI, masks and expressions (`day14-mg-expressions` carries K1–K5), plus shapes (K6) and graph (K7).
Nothing was pushed from here.

## What it is

The workspace makes a motion graphic, saves it to **Media › Motion Graphics** and puts it on the main timeline as one
Scene clip. Pinned controls are the only thing that clip shows. The loop:

1. **New.** "+ New Motion Graphic" lives in Media › Motion Graphics, in the Layers panel's empty state and in the
   Inspector's Presets tab. You pick a starter preset; only the length (6 s) and the shape (16:9) are asked.
2. **Edit.** All the K3–K7 panels are hosted in one layout (approved, 1440×900):
   - top bar
   - Layers 260 px
   - tool bar and preview
   - Inspector 340 px: Style | Motion | Camera | Presets, with "Controls on the timeline"
   - mini-timeline
3. **Pin.** "Pin" in the Controls box. You can pin text, colors, fonts, sizes, the value a move ends on, and Speed.
4. **Save to Media.** This writes the scene, a thumbnail and a 12-frame hover strip. The name can be changed in place,
   and the last-saved card shows "Just saved".
5. **Insert.** Drag or click the card. You get one Scene clip, and the existing stretch rule applies (entrance at the
   start, exit at the end).
6. **Clip.** The clip is marked "MG". Its inspector shows only the pinned controls and "Edit in Motion Graphics", and
   double-clicking the clip does the same.
7. **Round trip.** Done/Close puts the graphic into that clip only, as one undo step of the main timeline. Save to
   Media makes a new revision of the asset and asks once, inline, "Update all N uses?".

## Design decisions

- **The graphic is a Scene clip on its own timeline workspace** (`WorkspaceController`). Reasons:
  - That workspace has its own undo history, so undo in Motion Graphics cannot reach the main timeline (the existing
    `tst_workspaces::undoNeverReachesAnotherWorkspace`, plus `tst_mcp::mgUndoInWorkspaceNeverReachesTheMainTimeline`).
  - Every K3–K7 panel edits "the selected Scene clip", so they all work unchanged.
  - Closing switches back to the original timeline and its playhead.
- **The layout** is the `motion-graphics` preset of `WorkspaceStore`. Its sizes are remembered per user, like Edit,
  Color and Audio. No new window system was added. `PanelPool` switches to it when a graphic opens and back on close.
- **Authoring document vs clip document.**
  - The workspace edits plain values. `dafinMg.controls` lists the pins.
  - `compile()` turns each pin into an ordinary scene param, bound with `{"expr": id}`, a `{id}` text slot or, for
    Speed, `min(T / speed, duration)` on the key times. The existing Template inspector and params mechanism then
    drive the clip.
  - `openForEditing()` goes back, writing the clip's values in as plain values.
  - The loader ignores unknown top-level keys. A project without `dafinMg` is unchanged.
- **Simple | Pro** (Simple is the default, remembered per user). Simple hides the graph editor, the motion panel's
  "More" (delay, key feel) and the advanced camera settings (focal length, rotation, shake, depth).
- **Preview:**
  - Scrubbing and playback already drew scenes without blur, using proxies.
  - The paused preview drew half-size blur. It is now off by default (`setScenePreviewBlur`, `FrameCompositor.h`).
  - A "Half · blur off" pill in the preview's quality bar switches it, shown only in this workspace.
  - Export always uses the scene's blur.
- **No modal dialogs.** "+ Add" and the pin list are inline lists. "Update all N uses?" and "Save before closing?" are
  inline bars in the top bar.

## Step 0 (what existed before this work)

| Item | Verdict | Where |
|---|---|---|
| Panel layouts (Edit/Color/Audio…), switching, saving per user | EXISTS | `src/app/editor/WorkspaceStore.h:20`, `resources/workspaces/*.json`, `WorkspaceStore.cpp:309` (loadPresets), `components/shell/workspaces/PanelPool.qml:73` |
| Separate timelines with their own undo history | EXISTS | `src/app/editor/sessions/WorkspaceController.h:31`, `WorkspaceController.cpp:184` |
| K3 camera, parenting, depth, blur panels | EXISTS (inside the Properties tab "Camera") | `PropertiesPanel.qml:207-209`, `components/scenecamera/SceneCameraInspector.qml:26-77`, `SceneToolbar.qml` |
| K4 masks, K5 expressions, K6 shapes/pen | EXISTS | `components/scenemask/SceneMaskPanel.qml`, `components/scenefx/SceneMotionPanel.qml`, `components/properties/ScenePathsPanel.qml` |
| K7 graph editor for scene keys | PARTIAL: maths and MCP only, no scene UI | `src/core/animation/CurveGraph.cpp`, `SceneFxEdit.h:43` (setKeyEase) |
| Media tab and asset types | EXISTS, no categories inside Media | `AssetsPanel.qml:823-842`, `AssetDrag.qml:14-36`, `TimelineDropRouter.qml:86` |
| Scene Title library, "Install a title template", .mogrt, text slots/params | EXISTS | `core/scene/SceneCatalog.h:12`, `TextAssetsTab.qml:191,203`, `ProjectFileController.cpp:1449`, `SceneTitle.h:210` (ParamSpec), `SceneTextSlots.h` |
| Scene clip creation, stretch rule, inspector | EXISTS | `AppControllerScene.cpp:176` (addSceneTitleClip), `SceneTitle.cpp:2119` (timeMap), `PropertiesPanel.qml:207` |
| "Edit this clip in another view" | PARTIAL: composites only | `AppControllerComposite.cpp:1404-1434`, `TimelineSequenceTabs.qml` |
| Undo scope | One `QUndoStack`; one history per timeline workspace | `AppController.h:2771`, `WorkspaceController.cpp:184` |
| MCP server, describe_scene, render_frame, parity tests | EXISTS | `McpCatalog.cpp:494`, `McpDispatcher.cpp:824`, `McpCatalogCameraOps.inl:129,136`, `tst_mcp.cpp:4365` |
| Compatibility mode | EXISTS | `src/core/base/LowSpec.h:10`, `LowSpecStartup.cpp:205` |

## MCP (toolbox `motiongraphics`)

The tools are:
- `create_motion_graphic`
- `open_in_workspace`
- `pin_property`
- `save_to_media`
- `insert_motion_graphic(asset, time, track)`
- `update_asset_instances`
- `add_motion_graphic_layer` (the Layers panel's "+ Add": text, shape, or a picture file)
- `describe_motion_graphic`

`describe_scene` and `render_frame` are unchanged. They work on the workspace's clip like any Scene clip.

All of them go through `core/scene/MotionGraphicsTools::run`, which the buttons also call. Parity tests:
- `tst_motiongraphics`: one per tool, at core level, run here.
- `tst_mcp::mgParity*`: app level (the MCP dispatcher against the controller's button method), written but not run.

## Status (honest)

| Part | Status |
|---|---|
| `core/scene/MotionGraphics.*`, `MotionGraphicsTools.*` (presets, pins incl. full Speed, compile/open, library, uses, layers incl. pictures, graph-editor curves) | NATIVE_TESTED: `tst_motiongraphics`, 26/26 on Qt 6.4 / GCC 13 here, including the save → insert → edit → update → project-JSON round trip and old projects unchanged |
| `motion-graphics` layout preset and panel types | NATIVE_TESTED: `tst_workspacestore`, 18/18 (counts updated to 14 presets) |
| K1–K7 merged base | NATIVE_TESTED: scene tests 30 + 46 + 31 + 35, plus `tst_curvegraph`. `tst_sceneshapes` was not built here because Qt 6.4's moc cannot parse nested `{}` in that file; CI's Qt 6.10 can |
| Controller, AppController hooks, MCP catalog/dispatcher, drop routing, MG capability, preview blur switch | COMPILED syntax-only against Qt 6.4 + FFmpeg headers without Skia. Never run. The Skia thumbnail branch was not compiled |
| `tst_mcp` mgParity* (8 tests) | written, compiles syntax-only, NOT RUN (needs the full app) |
| QML (`components/motiongraphics/*`, edits to AssetsPanel, PropertiesPanel, PreviewPanel, TimelineClipItem, PanelPool, SceneToolbar, SceneMotionPanel, SceneInspector, SceneBlurPanel) | LOADED_IN_HARNESS (`tools/mg-ui-harness`: real core, stand-in controls and Theme) for the screenshots. All files parse (qmlformat). Not run in the real app |
| Compatibility mode (GL < 3.3) | No GPU-specific code added. QML uses plain Qt Quick, and preview blur off lowers cost. Not tried on a GL 3.2 machine |

Screenshots for approval, in `docs/screenshots/motion-graphics/`:
- `01-workspace-style.png`
- `02-workspace-camera.png`
- `03-media-motion-graphics.png`
- `04-clip-reduced-inspector.png`
- `05-pro-graph-editor-picture-layer.png`

They are drawn in the harness: the stand-in picture shows flat boxes through the real camera zoom, and the controls
are stand-ins. Every row, label, preset, control and key in them comes from the real core.

## Fixes made to the merged K work

- `McpCatalogCameraOps.inl` (K5, `list_scene_motion`): a missing `)`. The catalog did not compile.
- `AppController.h` (K6): the shape `Q_INVOKABLE`s were under `protected:`. `McpDispatcherExtended.cpp` could not call
  them, and QML cannot either. They are now public.
- `tests/CMakeLists.txt`: test targets that compile `SceneTitle.cpp` also need `SceneShapes`, `SceneFx` and
  `SceneMaskKernel` after the merge.

## The limits of the first pass, and what was done about them

| Limit | Now |
|---|---|
| No pictures inside a graphic | **Fixed.** "+ Add › Picture" (and MCP `add_motion_graphic_layer` kind `image`, `path`) embeds a PNG, JPEG or WebP. It is scaled down to at most 1920 px, kept PNG when it has transparency and JPEG q90 when not, at most 8 MB. It becomes a new v2 `image` actor: `box`, `src` (a `data:image/...;base64` address), `fit` cover / contain / fill. The camera, depth, parenting, masks and motion reach it like any layer. The loader is NATIVE_TESTED. The painter (`ScenePainter::drawImageActor`: decoded once by Qt, drawn with `drawImageRect`) is IMPLEMENTED_UNTESTED, because there is no Skia here. The Python reference (`tools/scene-ref`) does not know `image` yet |
| Video inside a graphic | **Not done.** It needs a frame decoder running inside the scene renderer, synchronised with the stretch rule and the blur's sub-frames: a separate piece of work. A video still goes on the main timeline, under or over the graphic |
| Graph editor only set the camera's first segment | **Fixed (Pro).** `MgGraphEditor` lists every animated property (camera, layers' position / scale / rotation / opacity / depth) with its keys. It draws each segment's curve over time, and the picked segment's curve has two Bézier handles; letting go writes `cubic-bezier(...)` through `set_scene_key_feel`. Smooth, Ease out, Linear, Overshoot and Bounce are one click. Core: `keyCurves()`, `bezierEase()` (NATIVE_TESTED); `describe_motion_graphic` returns `keyCurves` |
| Speed only scaled keyframes | **Fixed.** Speed now also scales the entrances (start, length, delay), the exits (kept anchored to the end), wiggle rates and time offsets. Wiggle rates needed motion-expression numbers to accept a param expression (`SceneFx.cpp`, the same `{"expr": ...}` as everywhere else in a scene). Speed's slowest value is set so entrances always end before exits. NATIVE_TESTED |
| "Update all uses" on other timelines was not undoable | **Fixed.** One undo step per timeline: the open one (with its composites) at once; each other timeline workspace is switched to, edited as one step in its own history, and switched back from (`MotionGraphicsController::replaceSceneClips`). App code: IMPLEMENTED_UNTESTED |
| The session's timeline showed in the Workspace menu and was saved | **Fixed.** It is a *transient* workspace (`TimelineWorkspace::transient`, `returnTo`). The menu, the count and Ctrl+Alt+PageUp/Down skip it, and `Project::toJson` writes the project as if the timeline it came from were open (`withoutTransientWorkspaces`). That covers save, recovery snapshots and every other writer. Test `tst_workspaces::transientSessionIsNeverSaved` is written but not run here |
| MG clips had no Transform/Blending | **Fixed (Pro).** Simple shows only the pinned controls, as specified; Pro (the top bar's switch) also shows Transform, Blending and Animation. The reduced inspector says so in a line |

Still for the creator: the picture `fit` has no button yet; a picture is added with "cover".
