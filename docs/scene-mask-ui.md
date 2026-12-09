# Scene Title masks and mattes: engine, UI and MCP tools (K-series)

Branch `day14-mg-masks`, on top of the K3 camera UI (`day14-mg-camera-ui`, itself on K2 `day14-mg-engine` and K1 `day14-mg-spec`). Spec: `Dafin_Scene_Title_Camera_Motion_Spec.md` section 5, with K1's `docs/scene-titles.md` M7 as the authority (it is now the implemented format: see M7 and M8b there).

## Status (honest)
| Part | Status |
|---|---|
| Python reference `tools/scene-ref/scene_masks.py` + `render.py` (isolated units, same sub-frame matte) | IMPLEMENTED, self-tested (`test_scene_masks.py`, 32 tests) |
| Golden scenes (5), frames, `contract.json`, `params.json`, `refusals.json` | IMPLEMENTED (`compare.py masks check` passes on the reference, SSIM 1.0000) |
| Native kernel `core/scene/SceneMaskKernel.*` (flatten, project, expand, rasterise, feather, combine, matte plane) | NATIVE_TESTED: built with g++ `-ffp-contract=off`, outlines, sums and planes equal the reference to 1e-9 (`test_mask_kernel.py`, 7 tests) |
| Native loader `SceneMotion.*` (masks, matte, every refusal sentence, evaluated numbers) | NATIVE_TESTED: `tst_scenemask` (21 refusal sentences equal to the reference's, evaluated numbers of every golden sample, projected outlines 1e-9, plane sums 1e-7) on Qt 6.4 / GCC 13 |
| Edit API `SceneMaskEdit.*`, panel logic `SceneMaskUi.*`, 10 MCP tools in `SceneMotionTools.*` | NATIVE_TESTED: `tst_scenemask` (31 tests incl. one parity test per tool), `tst_scenemotionui` (46) and `tst_scenemotion` (30) still pass |
| Painter `ScenePainter.cpp` (`paintMotionCut`: isolated units, planes, matte at the sample time) | IMPLEMENTED_UNTESTED: not compiled here (no Skia). Tier B test `tst_scenetitle maskFramesMatchReference` written, runs in CI |
| `AppController` queries and undo texts, MCP catalog, dispatcher error classes, `PreviewController` | IMPLEMENTED_UNTESTED: needs the full app build; `tst_mcp` parity tests for the app layer not written |
| QML `src/qml/components/scenemask/*`, toolbar buttons, inspector section, tool mount | IMPLEMENTED_UNTESTED: **never loaded**. No Qt Quick in the sandbox, so not even an offscreen engine run (K3 had one). Expect first-run errors in CI |
| Screenshots `docs/screenshots/scene-mask-ui/` | **Drawn, not captured.** `tools/scene-ref/masks/ui_shots.py` draws the panel and overlay to the layout of the QML with PIL, from what `tests/tools/maskui_cli.cpp` (the real core) answers for scripted edits, over the reference's render of the edited title. They show the core's real rows, sentences, outlines and handles; they are not pictures of the QML engine |
| Windows / full app build / compatibility mode | not built here. The new native code is CPU-only (no GL), so it works in compatibility mode (OpenGL < 3.3) like K2's blur |
| Creator approval | none |

## Step 0: what existed before
| Item | Verdict | Where |
|---|---|---|
| Parametric masks (rectangle, ellipse, star, heart, bars, freeform, media), add / subtract / intersect, feather, invert, keyframes | EXISTS for **clips** only; nothing for the actors inside a Scene Title | `src/core/effects/Mask.h:19,48,60`, applied in `src/engine/compositor/layers/MaskApplier.cpp:191` |
| Alpha / luma matte | PARTIAL: a media mask can read luma or alpha of an image or video as its coverage map (`Mask.h`, `MaskShape::Media`); no track matte from another layer | `Mask.h:15-30` |
| Blend modes | EXISTS for clips (Normal, Multiply, Screen, Overlay, Add, Darken, Lighten); none between Scene Title actors; **not added here** (gap 2 of M7) | `src/core/effects/BlendMode.h:7` |
| clipTo / wipe in the Scene painter | EXISTS but is not a mask: `wipe` clips a rectangle (`ScenePainter.cpp:2134`), `clipTo` another actor's wiped box (`SceneTitle.cpp:1165,1907`); no arbitrary shapes, feather or combine | `ScenePainter.cpp:2134,2747`, `SceneTitle.h:60,141` |
| Shape-edit handles on the preview | EXISTS for clip masks (`MaskOverlay.qml`, `masking/MaskDrawOverlay.qml`); none for scene actors | `src/qml/components/preview/MaskOverlay.qml`, `masking/` |
| Isolated painting of one actor to a layer, cut and recomposed | MISSING (v2 drew each actor straight onto the accumulator) | added: `paintMotionCut` |
| Scene format keys `masks`, `matte`; loader and reference | MISSING (M7 was SPEC ONLY) | added |
| Edit API, MCP tools, UI for scene masks | MISSING | added |

## MCP tools (toolbox "camera", the existing server; no second one)
Every UI operation is one of these and one undo step; the UI calls `EditorState.sceneTool(...)`, which runs the same `core/scene/SceneMotionTools` code as the dispatcher, so the two cannot disagree.

| UI operation | Tool |
|---|---|
| Drag a rectangle / ellipse (Alt from centre, Shift square) | `add_scene_mask` `{actor, shape, drag:[x0,y0,x1,y1], from_center, square}` |
| Draw a freehand shape | `add_scene_mask` `{actor, shape:"path", stroke:[[x,y]...], tolerance_px}` (simplified to ≤ 512 points) |
| "Add" / Box / Oval / Free shape buttons | `add_scene_mask` `{actor, shape}` (default shape inset in the layer's box) |
| Eye, Invert, mode dropdown | `set_scene_mask` `{property: enabled \| invert \| mode, value}` |
| Soft-edge presets and field, drag the feather handle, grow / shrink, strength, rotation, move or reshape the whole shape | `set_scene_mask` `{property, value, t, key}` (`key:true` makes a keyframe at `t`; the first key keeps the old value at 0 s) |
| Remove a keyframe | `remove_scene_mask_key` |
| Move / add / delete a point | `edit_scene_mask_point` `{op: move \| insert \| delete, index, x, y, t, key}` |
| Delete, duplicate, reorder | `remove_scene_mask`, `duplicate_scene_mask`, `reorder_scene_mask` |
| Reset edge / blend / shape | `reset_scene_mask` `{group}` |
| "Use layer above as matte", the matte dropdown, mode, invert, hide | `set_scene_matte` `{actor, source: id \| "above", mode, invert, hide_source, enabled}` |
| Remove the matte | `clear_scene_matte` |
| Read it back | `describe_scene` (every drawn layer now has `masks` and `matte`; layer rows have `maskCount`, `matteSource`, `isMatteSource` and badges), `render_frame` |

Errors are plain sentences naming the argument: `not_found` (actor, mask), `bad_args` (numbers, a drag that is too small, a stroke with fewer than 3 different points), `refused` (the first mask must be "add", no layer above, a matte loop naming the layers, 32 masks). The panel's read-only queries (`maskRows`, `mattePanel`, `maskGizmo`, `featherFromDrag`, `shapeFromDrag`, `simplifyStroke`) go through `AppController::sceneQuery`.

## UI
- **Preview tools** (toolbar: Rectangle, Ellipse, Pen, Edit; also in the panel): `SceneMaskOverlay.qml`. Draw shows a dashed ghost and commits on release as one undo step, then switches to Edit with the new mask selected. Edit draws the shape (solid), the edge it really cuts at when grown or shrunk (thin white), and **the feather as a dotted outline that many pixels outside the edge** with a round handle on its right; drag the handle to soften (rounded to half a pixel), drag a point to move it, double-click an edge to add a point, Delete removes the selected point, drag inside to move the whole shape, Esc cancels a drag. The overlay maps through the layer's own homography, so masks follow a layer a camera or parent moves.
- **Masks and mattes section** of the inspector's Camera tab (`SceneMaskPanel.qml`): layer picker and the four tool buttons; empty state with Box / Oval / Free shape; the mask list (eye, name, mode dropdown that is locked to Add on the first mask, invert, duplicate, delete); a plain sentence for the selected mask ("Cuts this shape out of the masks above. Soft edge of 20 px."); Soft edge presets Hard / Soft / Very soft before the number; **More** holds grow or shrink, rotation, strength, and a Reset button per group (edge, blend, shape). The matte section has "Use layer above as matte", a dropdown of every other layer (a choice that would loop is listed with its reason), the mode (Where it is drawn / Where it is bright), Invert, and under More "Hide the matte layer", plus a small picture of where the matte layer sits.
- Standard: beginner first, presets first, advanced under More, plain-sentence tooltips, sensible defaults, no modal dialogs, full undo and redo (each edit is one project edit), "Recording" shows exactly when a change will make a keyframe (the camera's rule: another time than the start, or keys already there).

## The mistakes it stops (tests in `tst_scenemask`)
The first mask must be Add (moving or adding another mode first is refused with that sentence; removing the first makes the next one Add). A constant cannot be written onto a keyed property (it says to remove the keys or key it). A path keeps 3 to 512 points and the same count in every key (insert and delete edit every key). A matte cannot be itself, a camera, a null, a layer inside a group, or part of a loop (the refusal names the layers). A layer used as a matte shows the badge "used as a matte" and a warning that it is not drawn itself.

## Known limits / decisions for the creator
- Matte stacking beyond "a layer or group cuts one layer", blend modes between actors and precomps are not here (M7, gap 2).
- Preview blur with masks or mattes renders at full size (no half-size shortcut), so it costs more than a plain blurred preview.
- The gizmo and the drag maths use the layer's H at the playhead; a drag on a layer that is hidden by the near plane does nothing sensible.
- The feather's dotted outline shows the committed value while the handle is dragged (the handle follows the pointer live; the outline redraws on release).
- A top-level group takes masks and a matte like any layer and is cut as one unit; the actors inside a group cannot carry their own (they follow the group).
