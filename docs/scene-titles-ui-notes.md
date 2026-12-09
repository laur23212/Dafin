# Scene Title v2: UI requirements for the camera, parenting and motion blur

This note is for the UI chats. The maths and the file format are in `docs/scene-titles.md`, part
"Camera and motion (v2)" (M1–M9). The UI writes only what that format can hold. Every control has
an MCP equivalent so Claude can drive it and check the result (see the parity list at the end).
Status: **MISSING**. Nothing below is built, and no C++ exists for v2 yet.

## 1. Preview toolbar: Select, Reframe, Camera

- **Select** (default): picks actors, as today.
- **Reframe**: dragging a selected subject by `(dx, dy)` screen px moves the camera so that the
  subject's depth plane follows the pointer, without turning the camera.
  - Both `position` and `anchorWorld` move by `−dx·Z/(f·zoom)` along the camera's right axis and
    `−dy·Z/(f·zoom)` along its down axis. Z is the subject's camera-space depth (`q.z` of its rest
    box centre), and `f·zoom` is the effective focal length.
  - The mouse wheel changes `zoom`.
  - A circular handle changes roll (`rotationDeg[2]`).
  - A camera-position handle drags along the view axis, which is a dolly.
- **Camera**: inserts the default camera if there is none (`{"type": "camera", "active": true}`,
  identity on screen), then offers the five presets.
- **Overlays while Reframe or Camera is active:**
  - the title-safe frame;
  - a centre crosshair at the look-at point (`anchorWorld` projected);
  - the camera path over the clip;
  - faint ghosts of the first and last camera frames;
  - an arrow showing which way the camera travels.

## 2. Camera panel

- **Simple controls first:** Preset, Duration, Start/End keyframe, Zoom, Pan and Dolly.
  - Each move shows its parallax beside it: "no parallax" for Zoom and Pan, "parallax changes" for
    Dolly and Truck.
  - The Zoom control is labelled **Zoom in (no parallax)**, never "push-in".
- **Presets** (2 s, smoothstep; values in M4):

  | Preset | Writes |
  |---|---|
  | Static | the camera defaults |
  | Zoom in (no parallax) | `zoom` 1.00 → 1.12 |
  | Dolly in | `position.z` −1920 → −1745.45 |
  | Pan right | `anchorWorld.x` 960 → 1060 |
  | Handheld | `shake` seed 1, 7 Hz, `positionAmp` [2, 1.5, 0], `rotationAmpDeg` [0, 0, 0.12] |

  A preset writes keys starting at the playhead and lasting the Duration control. Applying one
  shows the start and end frames first (error 4 below).
- **Advanced** (collapsed): focal length (px), pitch/yaw/roll, `anchorWorld`, `principalPointPx`,
  `nearPlanePx`, `nearFadePx`, and the shake seed, rate and amplitudes. The seed is an integer
  field with a "new seed" button, never derived from text.
- **Depth staging:** one click puts actors on foreground / subject / background depths (−300 / 0 /
  +900 px, editable). A depth ruler beside the layer list shows each actor's `depthPx`.

## 3. Layer list: nulls and parenting

- **Add Null** inserts `{"type": "null", "transform": {}}` above the selection.
- **Parent:** a dropdown and a drag-to-parent **pickwhip** on every top-level actor and null.
  - Children are indented and show a link icon.
  - The pickwhip refuses what the loader refuses and says why: a cycle, the camera, or an actor
    inside a group (it offers the group instead).
- Selecting a child shows its parent's name, its **local** transform (anchor, position, rotation,
  scale, opacity) and its `parentTimeOffsetFrames` ("follows N frames late/early").
- Inherited-transform badges appear on children whose parent has non-identity scale or opacity
  < 1. A warning shows when a null has opacity 0 or a scale below 0.05 or above 20.
- **Deleting a parent** that has children converts it to a null by default (keeps animation and
  links). **Unparent and bake** is a separate action: it bakes each child's world pose into its own
  keys over the **whole scene duration**, not just the playhead, then removes the link.
- Rotation is one number (Z). Do not show X/Y rotation for actors (M1 decision 6).

## 4. Motion Blur panel

- One composition switch with the presets **Off**, **Crisp 90°**, **Natural 180°** and
  **Long 270°**. The phase field (−180…180°, default 0) is under Advanced.
- **Quality:**
  - Preview: either Off, or **≥ 4 samples at half resolution**. Never 2 samples.
  - Final render: Normal 8 or High 16, always at full resolution.
  - A warning appears when 8 or 16 samples would be slow on this PC (compatibility mode). Final
    renders still use the chosen count.
- **Per-layer override** (secondary): a "Sharp (no blur)" toggle per top-level actor, which writes
  `"motionBlur": false`.

## 5. Five beginner errors and how the UI prevents them

1. **Zoom when they wanted parallax:** Zoom and Dolly are labelled as such, and hovering a preset
   previews the difference.
2. **Moving the camera the wrong way:** the on-canvas travel arrow and a live preview of the
   subject's frame.
3. **Every layer at the same depth:** the one-click depth staging and the depth ruler.
4. **Too far or too fast:** the start/end ghosts, duration, easing and safe margins are shown before
   applying a preset.
5. **Forgetting a parent changes the child's scale and opacity:** the hierarchy, the inherited
   badges, and warnings on extreme null values.

Two more warnings come from the format itself:
- an actor hidden by the near plane is greyed in the layer list, with "too close to the camera";
- shortening a clip below its minimum length shows "camera move will jump" when
  `validate.holdMotion` is true (M1 decision 12).

## 6. MCP parity (Claude must be able to do everything above)

- **Write:** add/remove the camera; set any camera field or key; apply a preset with a start and
  duration; add a null; set or clear a parent and its frame offset; set transform fields and keys;
  set `depthPx`; set the motion-blur settings and per-actor overrides; convert to null; unparent
  and bake.
- **Read back:** the resolved world matrix and H of any actor at any time (the `matrices.json`
  layout); `validate` (including `holdMotion`, near-plane hiding and refusals); and a rendered
  frame at a given time, so Claude can see the result.
