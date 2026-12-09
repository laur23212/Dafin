# Scene Title camera: UI and MCP tools (K3)

Branch `day14-mg-camera-ui`, on top of the K2 engine (`day14-mg-engine`). Spec: `Dafin_Scene_Title_Camera_Motion_Spec.md` section 6.

## Status (honest)
| Part | Status |
|---|---|
| Core logic `core/scene/SceneMotionUi.*` (presets, Reframe maths, layer rows, parenting, bake, depth, blur, describe) | NATIVE_TESTED (standalone Qt 6.4 core build, 46 tests in `tst_scenemotionui`) |
| MCP tool layer `core/scene/SceneMotionTools.*` (14 tools) | NATIVE_TESTED (one parity test per tool, same file) |
| `AppController::sceneTool/sceneQuery`, MCP catalog + dispatcher, `PreviewController` additions | IMPLEMENTED_UNTESTED (needs the full app build; `tst_mcp` parity tests not written) |
| QML in `src/qml/components/scenecamera/` and the mounts | LOADED_IN_HARNESS: every component loaded in an offscreen QML engine against the real core with stub Theme/controls; mouse-driven run produced the screenshots below. Not run in the real app |
| `render_frame` | needs `DRIFT_WITH_SKIA`; IMPLEMENTED_UNTESTED |
| Windows / full app build | not built here |

Screenshots (`docs/screenshots/scene-camera-ui/`) use a stand-in picture: boxes drawn at their real projected positions (real homographies), not the Skia title. Layout and behaviour are real; pixels of the title are not.

## Step 0: what K2 and Dafin already had
| Item | Verdict | Where |
|---|---|---|
| K2 C++ edit API (addCamera, addNull, setKeyframe, setParent, setShutter, setActorMotionBlur, setDepth, convertToNull) | EXISTS | `src/core/scene/SceneMotionEdit.h:34-75` |
| `AppController` scene wrappers, one undo step each | EXISTS | `src/app/editor/AppController.h:1179-1182` (+ `AppControllerScene.cpp`) |
| Transform handles on the preview | EXISTS (clips only) | `src/qml/components/preview/TransformOverlay.qml`, mounted `PreviewPanel.qml:304` |
| Camera/Reframe preview tools | MISSING, added | `SceneReframeOverlay.qml`, tool host entries in `PreviewPanel.qml` |
| Inspector patterns | EXISTS | `PropertiesPanel.qml` tabs; added a Camera tab (`SceneCameraInspector.qml`) |
| Timeline keyframe lane for a camera | MISSING, added | `SceneCameraLane.qml` mounted in `TimelineClipItem.qml` (existing markers: `TimelineKeyframeMarkers.qml`) |
| MCP server + tool registry | EXISTS | `src/app/mcp/tools/McpCatalog*.inl`, `McpDispatcher.cpp` |
| `describe_scene` / `render_frame` | MISSING, added | `McpCatalogCameraOps.inl:129,136` |
| Preset browser UI | PARTIAL (effects/text packs only) | new `SceneCameraPresets.qml` for the 5 camera moves |
| Parent/null/depth/blur UI | MISSING, added | `SceneLayersPanel`, `SceneDepthPanel`, `SceneBlurPanel` |

## MCP tools (toolbox "camera", extends the existing server)
add_scene_camera, apply_camera_preset, set_camera_keyframe, reframe_camera, set_camera_shake, retime_camera_keys, remove_scene_camera, set_parent (link/unparent/bake), add_null, delete_scene_actor, set_motion_blur, set_depth, describe_scene, render_frame. Spec names `add_camera` collided with an existing op, hence `add_scene_camera`.

## The five beginner errors, and what stops each
Each is refused or warned in plain words by the core, so the UI and MCP behave the same (tests in `tst_scenemotionui`): parent loops (refused, names the actors); deleting a parent (defaults to "Convert to null"; "Unparent and bake" is a separate action); motion at the wrong time (Recording line shows when a change will make a keyframe); camera with no depth (preset label says "parallax changes" / "no parallax", Depth panel stages foreground/subject/background in one click); too-short moves (Duration tooltip, retime refuses zero length).

## Known limits / decisions for the creator
- Blur quality: Preview = 4 samples (never 2), Normal/High = final render samples; K1's note about "final Normal/High" is followed as written.
- Master blur switch plus Crisp 90 / Natural 180 / Long 270 (switch = "Off").
- `holdMotion` is not in `describe_scene`.
- Reframe moves the camera position (orientation untouched) so the dragged subject follows the pointer at its depth.
