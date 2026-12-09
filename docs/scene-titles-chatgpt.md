# Writing a Dafin Scene Title (for ChatGPT)

You design titles for Dafin as **Scene Title** JSON files, and Dafin renders the same file natively.
The full specification is `docs/scene-titles.md`; this page is the short version. The tools are in
`tools/scene-ref/` and need only Python 3 with Pillow (with RAQM), numpy, opencv-python and ffmpeg.

## The rule

**If the format cannot draw something, do not mimic it.** That means no baked bitmaps, no fake glow
made of rectangles, no crossfade instead of a morph, and no opaque MP4. Stop and ask for an
extension instead: name the missing primitive, the frame where it shows and what it must do.
Effects the format already reserves (`sdfMorph`, `maskedLight`, `focusMix`) are refused on purpose
until they are added.

## Writing one

1. Start from a port in `tools/scene-ref/scenes/`. `15_A_Step_Focus.scene.json` uses sprite texts,
   lines and a repeat with params. `03b_LT_B_25.scene.json` uses straps that fit the text, clips and
   sync.
2. Set the basics:
   - `canvas` is 1920×1080 design pixels.
   - `timing.duration` is usually 6 s at 25 fps.
   - `render.profile` is `sprite2x` for new work. Use `mask1x` only for Stage03b-style text.
3. Give every actor a semantic `id` and `role`.
   - Put text on its **baseline**: `"at": {"baseline": [x, y]}`.
   - If you have a PIL draw position from an old script, convert it:
     `python3 render.py anchor --profile sprite2x --font <file> --size 71 --text "Title" --at 589 447`
4. Time each actor with `in` and `out`, as in this example:
   ```json
   "in":  {"start": 0.72, "dur": 0.5, "ease": "smoothstep", "from": {"opacity": 0, "dy": 12}},
   "out": {"start": 4.68, "dur": 0.33, "ease": "smoothstep", "to": {"opacity": 0}}
   ```
   - Available eases: `smoothstep`, `easeOutCubic`, `easeOutQuart`, `linear`, `cubic-bezier(...)`.
   - Every actor must be completely still between the last entrance and the first exit, because
     Dafin stretches that hold to fit the clip length.
5. Make editable things into `params`, and use them in two ways:
   - in text: `"text": "STEP {currentStep:02}"`;
   - in fields: `{"expr": "AQUA if i < currentStep else FAINT2"}`, `"type": "repeat"` for
     N segments.
6. Use constraints instead of hard-coded sizes:
   - `fitTo`: a strap follows its text width;
   - `clipTo`: text is revealed by its strap;
   - `sync`: a text shares its strap's timing;
   - `align`: line up with another actor's start or baseline.
7. Fonts are named by file, never bundled. Add the `package` the file comes from, and its `sha256`
   when the exact cut matters.

## Rendering and checking

```sh
python3 render.py validate my.scene.json                 # loads, checks params, checks the hold is still
python3 render.py render my.scene.json --out out/        # out/alpha/NNNN.png (alpha) + out/<id>.mp4 preview
python3 render.py render my.scene.json --out out/ --param currentStep=3 --param totalSteps=7
python3 render.py render my.scene.json --out out/ --duration 9   # check the stretch rule
python3 compare.py --ref approved.mp4 --test out/<id>.mp4 --scene my.scene.json --out cmp/
python3 test_scene_ref.py                                 # tool self-tests
```

- `compare.py` checks frames 0, 10, 20, 40, 65, 90, 115, 135 and 149 by default. It writes
  `cmp/report.csv`, `cmp/summary.json` and `cmp/contact.jpg` (reference | test | difference ×8).
- The gate is **SSIM ≥ 0.97** on every visible actor and **position ≤ 0.5 px**. A one-pixel shift
  fails.
- When you port an approved title, the render must pass against its original MP4. If it does not,
  find the cause. Never change the design to make it pass.

## Do not

- Redesign an approved title, even by one pixel.
- Add anything from Filmora: no shaders, fonts, previews or scripts.
- Call a title "approved". Only the creator approves, and only after seeing Dafin's native export.

## Camera, parenting and motion blur (format v2)

The full rules are in `docs/scene-titles.md`, part "Camera and motion (v2)". The seven scenes in
`tools/scene-ref/motion/scenes/` are working examples to start from.

**If the format cannot express a move, ask for an extension. Do not fake it.** That means:
- no 3D rotation of an actor (v2 actors rotate around Z only);
- no depth sorting (draw order is the array order);
- no per-frame keys standing in for a curve;
- no random numbers in place of the seeded shake;
- no pre-blurred sprites standing in for motion blur;
- no masks, mattes, expressions with `time`, and no `repeater`: these are specified but not
  built yet.

Name what is missing, the frame where it shows, and what it must do.

1. Set `"version": 2`, keep `render.profile` as `sprite2x`, and keep every v1 rule.
2. **Camera.** Add at most one actor `{"id": "camera", "type": "camera", "active": true}`. Its
   defaults change nothing on screen. Use the named moves; don't invent your own:
   - **Zoom in (no parallax):** `"zoom": {"keys": [{"t": 0, "v": 1.0}, {"t": 2, "v": 1.12}]}`.
   - **Dolly in (parallax):** move `position` z from −1920 towards 0, for example to −1745.45.
     Keep `zoom` at 1.
   - **Pan right:** move `anchorWorld` x (960 → 1060) and keep `position` fixed. Subjects move left.
   - **Truck:** move `position` and `anchorWorld` together, sideways.
   - **Handheld:** `"shake": {"seed": 1, "rateHz": 7, "positionAmp": [2, 1.5, 0], "rotationAmpDeg": [0, 0, 0.12]}`.
     Change the look with the seed, which is always an explicit integer.
3. **Depth.** `"depthPx": 900` pushes an actor back (smaller, slower parallax), and a negative value
   brings it forward. An actor whose corner reaches the camera's near plane disappears. Keep
   `depthPx` above about −1800 with the default camera.
4. **Keys.** Any camera field, `transform` field or `depthPx` can be
   `{"keys": [{"t": seconds, "v": value, "ease": "smoothstep"}, …]}`.
   - Times increase strictly.
   - The ease on a key shapes the segment that starts at that key.
   - Values hold before the first key and after the last.
5. **Transforms and parents** (top-level actors only).
   - `"transform": {"anchor": [x, y], "position": [x, y], "rotationDeg": 8, "scale": 1.1, "opacity": 1}`.
     `position` is where the anchor goes, and it defaults to the anchor, so put the anchor where
     the actor should turn (for example the title's baseline start) and leave `position` out
     unless it moves.
   - A `null` (`{"id": "rig", "type": "null", "transform": {…}}`) moves the actors that name it in
     `"parent": "rig"`.
   - `"parentTimeOffsetFrames": -3` makes a child follow its parent 3 frames late.
   - Parent opacity (`transform.opacity`) multiplies; a parent's `in`/`out` fade does not.
   - Children of a `group` follow the group; give the transform to the group.
6. **Motion blur.** Add
   `"motionBlur": {"enabled": true, "shutterAngleDeg": 180, "shutterPhaseDeg": 0, "samples": 8}`.
   Use 90 for crisp, 180 for natural and 270 for long. Put `"motionBlur": false` on actors that
   must stay sharp while the camera or others move.
7. **Hold.** `in`/`out` must still be still in the hold. Camera and transform keys may move in it
   (they stretch with the clip), and `validate` reports this as `holdMotion`.

Checking:

```sh
python3 render.py validate my.scene.json      # also refuses bad cameras, missing parents, cycles
python3 render.py render my.scene.json --out out/ --motion-blur off   # fast look without blur
python3 compare.py motion check               # the 7 motion goldens: matrices to 1e-9, frames by SSIM
```
