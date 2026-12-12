# Scene Title format, v2

A **Scene Title** is a title with several actors: texts, plates, lines, traced routes, circles. Each
actor has its own place, timing and editable fields. One JSON file describes it, and two renderers
read that file:

- `tools/scene-ref/render.py` is the **reference renderer** (Python: PIL + numpy + OpenCV). ChatGPT
  writes and checks titles with it, and it is the source of truth for every pixel of a ported
  design.
- the **native renderer** in Dafin (`src/engine/render2d/scene/ScenePainter.cpp`, loader
  `src/core/scene/SceneTitle.cpp`). It produces the same frames on native alpha layers, in one Skia
  pass per frame.

| Part | Status |
|---|---|
| Format v1 (this document) | written |
| Format v2: camera, nulls, parenting, depth, motion blur, shake (part "Camera and motion (v2)") | written; reference IMPLEMENTED; native core NATIVE_TESTED (tier A), drawing IMPLEMENTED_UNTESTED (tier B in CI) |
| Reference renderer | IMPLEMENTED, checked against the approved scripts: identical bit for bit, every frame of the two ports (see Validation) |
| Native renderer | NATIVE_TESTED headless: both ports pass the gate against their approved MP4s (see Native renderer) |
| Dafin editor integration (clip type, library, drop, CLI) | IMPLEMENTED_UNTESTED (built and run only in CI) |
| Creator approval of any native export | none yet |

The approved design is frozen. When the native output differs from the reference at default
values, that is an engine bug, not a design choice. A title is never shipped as a baked opaque MP4.

## File

```json
{
  "format": "dafin.scene-title", "version": 1,
  "id": "dafin.instructional.step-focus", "label": "Step Focus", "category": "Instructional Titles",
  "source":  { "asset": "15_A_Step_Focus", "sha256": "…", "script": "…", "status": "…" },
  "canvas":  { "width": 1920, "height": 1080 },
  "timing":  { "duration": 6.0, "fps": 25, "cadence": "match" },
  "render":  { "profile": "sprite2x", "mixColor": "DARK" },
  "preview": { "background": { "kind": "base" }, "encode": { "preset": "veryfast", "crf": 18 } },
  "palette": { "AQUA": [123, 209, 192], "STRAP": [20, 38, 48, 239] },
  "fonts":   { "semi": { "family": "Noto Sans Display", "weight": 600, "file": "NotoSansDisplay-SemiBold.ttf",
                         "package": "fonts-noto-extra 20201225-2", "sha256": "…" } },
  "params":  [ { "id": "currentStep", "type": "int", "default": 2, "min": 1, "max": "totalSteps", "clamp": true } ],
  "actors":  [ … ]
}
```

Rules for the top-level keys:
- `version` is 1 or 2. Version 2 is version 1 plus the camera and motion layer at the end of this
  document; a version 1 file that uses any of its keys is refused. Everything else in this
  document applies to both versions unchanged.
- Unknown keys are ignored.
- Missing `format`, `version`, `id`, `canvas`, `timing` or `actors` is an error.
- `source` ties a port to its approved MP4 (the asset id and sha256 from
  `docs/01_CONSOLIDATED_84_ASSETS_PROVENANCE_AND_IMPLEMENTATION.csv`) and to the script it was
  ported from.

### Fonts

A scene names font **files** and never bundles them. Fonts are looked up in this order:
1. `--font-dir`
2. the system font folders
3. the repo's `title-fonts/`

When `sha256` is given, the renderer must find that exact file or stop with an error.

This matters because files with the same name can be different cuts:
- `title-fonts/noto-serif/NotoSerif-Regular.ttf` (cut from the variable font) is not the
  `fonts-noto-core` file the Stage15 proofs used. With it, the "02" of Step Focus comes out
  different.
- `title-fonts/` has no Noto Sans Display at all.

So the native port must ship the proofs' exact files. This is a **native gap**.

| Proof family | Files | Package (Debian/Ubuntu) |
|---|---|---|
| Stage13/14/15 | NotoSansDisplay-Regular/SemiBold/Bold, NotoSerif-Regular | fonts-noto-core / fonts-noto-extra 20201225 |
| Stage03b | InterDisplay-SemiBold.otf, Inter-Regular.otf, Inter-Medium.otf | fonts-inter 4.0 |
| Stage10 | NotoSansDisplay-Light/Black/Medium, NotoSerifDisplay-Medium | fonts-noto-core / -extra |

## Canvas and coordinates

The design canvas is **1920×1080 px**, with the origin at the top left and y pointing down. Every
coordinate in a scene is in design pixels. The native renderer scales the whole scene to the
project size: for 16:9 the scale factor is `projectHeight / 1080`. Other aspect ratios need their
own approved layout. They are not re-flowed automatically in v1.

### Text anchors

A text's position is written as `at`, in one of three forms. Ports use the canonical form
(`baseline`), so that editing the text never moves its line.

| `at` | Meaning | Used by |
|---|---|---|
| `{"baseline": [x, y]}` | **Canonical.** `x` = pen origin of the first glyph; `y` = baseline. Independent of the string. | all ports, native |
| `{"sprite": [x, y]}` | Legacy sprite2x: top-left of the PIL sprite. | conversion only |
| `{"lt": [x, y]}` | Legacy mask1x: PIL anchor `lt` (left, top of the *ink* of this string). | conversion only |

Both legacy anchors depend on the string itself. In the scripts, typing a name without Ș/Ț moved
its baseline, and the canonical anchor fixes that. The formulas below convert between the forms
exactly. `render.py anchor --profile … --font … --size … --text … --at X Y` does the conversion.

- **sprite2x.** The scripts draw the text at 2× size into a sprite that has 7 px of padding on the
  left and 8 px on top (at 1×), then reduce it with Lanczos. Here `box` is
  `font2x.getbbox(text)` and `ascent2x` is `font2x.getmetrics()[0]`, with the font loaded at 2× the
  size.
  `pen_x = sprite_x + (14 − box[0]) / 2`
  `baseline_y = sprite_y + (16 − box[1] + ascent2x) / 2`
  The result is a multiple of ½ px. When an edited text lands on a half pixel, the reference snaps
  the sprite to whole pixels with round-half-even, like the scripts did. Native should place the
  text at the exact sub-pixel.
- **mask1x.** `baseline_y = lt_y + (bboxLT[1] − bboxLS[1])`, where both boxes are
  `font.getbbox(text, anchor=…)` with RAQM layout. x is the same in both forms.

### Shape boxes

`box: [x0, y0, x1, y1]` uses PIL's **inclusive** corners:
- a `rect` covers the whole pixels x0…x1;
- shapes drawn at 2× (`roundRect`, `ellipse`, `ring`) cover x0 … x1+½.

Lines use `from`/`to` points on integer pixels. A route uses `points`.

## Timing

- `timing.duration` is the design length. It defaults to 6 s (150 frames at 25 fps).
- `timing.fps` is the fps the design was proofed at.
- `timing.cadence` is how time is sampled:
  - `"match"` (default): time is continuous and sampled at the project fps;
  - `25`, `30` or `60`: the motion steps at that rate inside a faster project, using
    `t = floor(t·c)/c`.
  A separate 60 fps proof (Stage03b had them) is a separate approved scene, not a cadence setting.

### Per-actor timing

```json
"in":  { "start": 0.18, "dur": 0.35, "ease": "smoothstep", "from": { "opacity": 0, "dy": 9 } },
"out": { "start": 4.68, "dur": 0.33, "ease": "smoothstep", "to":   { "opacity": 0 } }
```

The two blocks are combined like this:
- `pin = ease_in((t − in.start) / in.dur)` and `pout = ease_out((t − out.start) / out.dur)`, both
  clamped to 0…1.
- **Reveal channels** (`opacity`, `wipe`, `progress`, `scale`) multiply:
  `value = (from + (1 − from)·pin) · (1 − (1 − to)·pout)`.
  With `from` = 0 and `to` = 0 this is the scripts' `enter·(1 − exit)`.
- **Offset channels** (`dx`, `dy`) add: `value = from·(1 − pin) + to·pout`. The scripts animate
  offsets on the way in only.
- `in.from` defaults to `{"opacity": 0}` and `out.to` defaults to `{"opacity": 0}`. Leaving out a
  block means the actor is at rest on that side.
- `wipe` reveals a sprite or a rectangle from the left. `progress` draws a line or a route from its
  start point.

Easing names:

| `ease` | Curve | Dafin keyframe (`src/core/animation`) |
|---|---|---|
| `smoothstep` (default) | 3u² − 2u³ | exactly `cubic-bezier(1/3, 0, 2/3, 1)` |
| `easeOutCubic` | 1 − (1−u)³ | exactly `cubic-bezier(1/3, 1, 2/3, 1)` |
| `easeOutQuart` | 1 − (1−u)⁴ | **no exact cubic bezier.** `EasingFn` only has Elastic/Bounce, so native needs a polynomial ease function |
| `smootherstep` | 6u⁵ − 15u⁴ + 10u³ (Stage03b C revision) | no exact cubic bezier; native has the polynomial |
| `linear` | u | linear |
| `cubic-bezier(x1,y1,x2,y2)` | Dafin's own curve | same bisection as `core/base/Bezier.h` |

The first two rows are exact because Dafin's segments evaluate `cubicBezier` with x handles at 1/3
and 2/3, which makes x(s) = s. The tests check this to 1e-6.

### Stretching to the clip length

- **Entrances stay anchored to the clip start and exits to the clip end. The hold in between is
  elastic.**
- The hold runs from `hs` (the latest `in.start + in.dur`) to `he` (the earliest `out.start`). A
  scene with `he < hs` is an error.
- For a clip of length D, with `tail = duration − he`:
  - while `t ≤ hs`, design time equals t;
  - from `t ≥ D − tail` onwards, design time is `he + (t − (D − tail))`;
  - between the two, the actor is at rest.
- If D is shorter than `hs + tail` (no hold left), the hold-less timeline is scaled uniformly to D.
- `timing.hold: [start, end]` names the hold directly (a title drawn by one script, whose actor has
  no in/out blocks: the draft1x Stages 91–103).
- During the hold every actor must be static. `render.py validate` checks this.

## Actors

Draw order is the order of the `actors` array (in v2 too: no depth sorting).

Fields common to every actor:

| Field | Meaning |
|---|---|
| `id` | Unique, semantic (`title`, `strapMain`, `segment{i}`). Saved projects and inspector fields refer to it. |
| `role` | What the actor is for (`title`, `eyebrow`, `carrier`, `accent`, `progressSegment`…), for the inspector and for templates that share an engine |
| `type` | `text` `rect` `roundRect` `line` `route` `ellipse` `ring` `group` `repeat` `keycaps`; v2 adds `camera` and `null` (see "Camera and motion (v2)") |
| `optional` | May be switched off (`enabled: false`, or an expression). Switching off an actor that is not optional is an error. |
| `dependsOn` | Actors this one measures or clips against. They must exist. Native: they are updated together, in one undo step. |
| `sync` | Copy `in`/`out` from another actor (for example, a text that must never outlive its strap) |
| `in`, `out` | Timing, as above |
| `align` | Static constraint, see Constraints |
| `offsetSnap` | `"round"` (default, half to even) or `"trunc"`: how `dx`/`dy` snap to whole pixels. The Stage13 keycaps moved by `int(18·(1−p))`, which is `trunc`. |

Fields of each type:

| `type` | Fields |
|---|---|
| `text` | `text` (may hold `{param}` slots), `font` (key into `fonts`), `size` (px at 1×), `color`, `at`, `letterSpacing` (mask1x), `clipTo`, `clipRect` (mask1x) |
| `rect` | `box`, `color` (RGBA alpha allowed), `fitTo` (`max` caps the fitted width), `widthOf`, `wipeDir` (`"right"` default, `"down"` grows the height: the Stage03b C stem) |
| `roundRect` | `box`, `radius`, `fill`, `strokeColor`, `stroke` |
| `line` | `from`, `to`, `width`, `color`, `opacityMode` (`"mixWith"`: see profiles), `alpha` (0–255, a line inside a flattened group: its ink alpha when `color` has none of its own; like render.py's ImageDraw it replaces the plate under it instead of blending) |
| `route` | `points` (polyline traced by `progress`), `width`, `color` |
| `ellipse` | `box`, `fill`, `strokeColor`, `stroke` |
| `ring` | `box`, `color`, `stroke` (outline only) |
| `group` | `at` (offset), `children`. Plain groups pass their opacity, offset, wipe and progress on to their children. With `flatten: true` and `size: [w, h]`, the children are drawn into **one** 2× sprite, the way a keycap is a plate plus centred text (`align: {"h":"center","v":"center","dy":-2}`). Children of a flattened group cannot animate on their own. `ss` (default 2) is the factor the group is drawn at before the Lanczos reduction (the Stage13C/14 keys and menu tags, and the Mac keycaps, use 3); `supersample` is an older spelling of the same field, read the same way. A child text may also use `align: {"h":"center","v":"top","top":15}` (its ink top at that group y), as the Stage13C Mac keys stack a symbol over its name. `snap: "trunc"` truncates the actor's offsets to whole px instead of rounding them (the Stage13 keycaps' `int()`); `offsetSnap: "trunc"` is an older spelling of the same field (`offsetSnap` also accepts `"round"`, the default). |
| `keycaps` | Generator for keyboard shortcuts, expanded into groups and texts at load (phase A) and laid out once text can be measured (phase B). Reference renderer and native (`core/scene/SceneKeycaps.*`). See `docs/scene-keycaps.md`. |
| `repeat` | `count` (number or expression), `as` (variable name, default `i`), `actor` (a template whose fields may be `{"expr": …}`, with an id like `segment{i}`) |

## Constraints

- **`fitTo`** (rect): `{"actor": "nameText", "pad": 45, "min": 590}`. The rect's width becomes
  `max(min, inkRight(target) − box.x0 + pad)`. In other words, the strap grows to the other
  actor's ink width plus padding, measured from the strap's own left edge. The ink is the text
  mask at rest. A longer name widens the strap, while a short name keeps the approved minimum.
- **`widthOf`** (rect): `["strapMain", "strapRole"]` means the width is the minimum of those
  actors' rest widths (the Stage03b seam).
- **`clipTo`** (text): `{"actor": "strapMain", "inset": [l, t, r, b]}`. The text is visible only
  inside the target's *current* box, shrunk by the inset, so it follows the strap's wipe. An empty
  clip hides the text.
- **`clipRect`** (mask1x text): `{"box": [x0, y0, x1, y1], "rise": 85, "riseSnap": "trunc"}`. A fixed
  window (PIL-inclusive corners) whose top sits `snap((1 − p)·rise)` below `y0`, with p the actor's
  entrance phase, so the text is revealed upwards and the window stays open through the exit
  (Stage03b A and C v1). `riseSnap` is `"trunc"` (int(), default) or `"round"` (half to even).
- **`align`**: `{"x": {"to": "title", "edge": "start", "offset": 3}, "y": {"to": "title", "edge": "baseline", "offset": 78.5}}`.
  The actor moves so that its own edge of the same kind (`ownEdge` overrides which one) lands on
  the target's edge plus the offset.
  - Text edges: `start`, `baseline`.
  - Shape edges: `left`, `right`, `top`, `bottom`.
  - Alignment is static (rest geometry). Cycles are an error.

## Params and bindings

`params` are the creator-intended fields of the inspector. Each one has `id`, `type`, `default`,
`label` and optional `min`, `max` and `clamp`.

| Type | Values |
|---|---|
| `text` | a string |
| `int` | integers only (`2.5` is refused) |
| `number` | any number |
| `bool` | true / false |
| `color` | a colour |
| `enum` | one of `options` |

- `min` and `max` may be expressions that refer to other params (`"max": "totalSteps"`).
- Out of range is an error unless `clamp` is set.
- Overriding an unknown param is an error.

Params reach the actors in two ways:
- **Text slots:** `"STEP {currentStep:02}  /  {totalSteps:02}"` uses Python format specs. `{{` and
  `}}` are literal braces.
- **Expressions:** `{"expr": "AQUA if i < currentStep else FAINT2"}` can stand anywhere a number,
  colour or string is expected. The allowed syntax is a small safe subset of Python: numbers,
  names (params, palette entries, repeat variables), `+ − * / // % **`, comparisons,
  `and/or/not`, `a if c else b`, and `min max abs round int float floor ceil`. Nothing else
  parses.

**Native mapping.** A param is the Scene counterpart of `TemplateControl` in `core/text/TextTemplate.h`.
`bind` paths become actor-id paths (`actor.<id>.text`, `actor.<id>.color`…), so reordering actors
never re-targets a control. One param drives every slot that uses it, which keeps one source of
truth. For example, Step Focus updates the label, the number and the segments together.

## Render profiles

The approved scripts drew in two different ways. The profile selects which maths the reference
renderer copies, so a port matches its proof bit for bit. The native engine reproduces the
*result* of the profile at default values. It does not have to copy the quirks, but any difference
from the reference must be measured and documented with `compare.py`.

### sprite2x (Stage13/14/15)

Source: `frozen_stage13_approved_renderer_reference.py`.
- Text is a sprite drawn at 2× with PIL (no RAQM) and reduced with Lanczos.
- `roundRect`, `ellipse` and `ring` are 2× sprites. `roundRect` has 2/3 px of sprite padding;
  `ellipse` and `ring` have 8 px.
- `rect` is a 1× solid sprite (`slim_bar`).
- Sprites are laid on an **opaque RGB frame**: `uint8(clip(dst·(1−a·o) + src·a·o))`, which
  truncates instead of rounding. Offsets are rounded half to even.
- Lines and routes are `cv2.line(…, LINE_AA)` drawn straight into the frame. `progress` shortens
  them from their start.
- **Line opacity**: an opaque frame has no alpha, so the Stage15 divider fakes opacity by mixing
  its colour with `render.mixColor` (DARK). The alpha PNG output uses real alpha instead. Over BASE,
  the two differ by ≤ 3 levels (this is tested).

### mask1x (Stage03b)

Source: `Stage03b_Alternative_LowerThird_Families_v1/source/render.py`.
- Text is a full-size 8-bit mask drawn at 1× with RAQM and anchor `lt`, then moved with a bicubic
  affine (sub-pixel offsets are allowed).
- The mask is cut by `clipTo` rectangles and scaled by opacity through a `round(p·α)` table.
- The result is `alpha_composite`d on an **RGBA** canvas.
- Rectangles are written straight into the canvas: later shapes *replace* earlier ones, alpha
  included. This is how the coral seam overwrites both straps.

### pil1x (Part5 Stage05–08)

Source: `render_stage05.py` and its siblings.
- Text is a 1× PIL sprite (basic layout) with 8 px of padding, composited at `round(x + dx)`.
  `reveal: "x"` (from the left) or `"y"` (from the bottom) cuts the sprite by the actor's `wipe`
  (`0 … round(w·v) − 1`, inclusive); opacity is a `round(α·p)` table, clamped to 0…255.
- Every shape is drawn on its own transparent full-frame pane, then `alpha_composite`d, in order.
  A `group` with `pane: true` draws its children into one pane (a leader line and its dots).
  Rects take `x1 = x0 + w·wipe` (`wipeSnap: "int1"`: `x0 + max(1, int(w·wipe))`); `vscale` trims a
  rect or a line equally at both ends (`collapse: "ends"` on a line trims its rest length; otherwise
  `progress` grows it from `from` and `vscale` collapses that to its centre). Lines are PIL lines
  (no anti-aliasing). A `route` may give `segmentWeights` (shares of progress per segment). An
  `ellipse`/`ring` may be `center` + `radius`, the radius being `round(radius·scale)`.
- `visibleWhen: [{"actor": id, "channel": "wipe", "gt": 0.01}]` draws an actor only past a
  threshold, as the scripts' `if p > .01:` did (`actor` defaults to itself; groups apply to
  their children).
- Scene `exitWipe: {"start", "dur", "ease", "left", "right"}` closes the whole title: everything
  right of `round(right − (right − left)·p)` is removed; at p = 1 nothing is left. It counts as an
  exit for the hold.
- Stage06 settings (`render`): `minOpacity` 0.002, `minReveal` 0.002, `fullOpacity` 0.999,
  `alphaTable: "trunc"` (`int(a·p)`), `skipEmptyRects` (its `pane()` drew nothing when x1 ≤ x0).
  `wipeSnap: "round"` (`x0 + round(w·p)`); a line with `progressSnap: "round"` ends at
  `base + round((to.x − base)·p)` (`progressBase`, default `from.x`).
- `pin` (Stage06 Location): `center`, `radius`, `stem`, `dotRadius`, `stroke`, `ringColor`,
  `dotColor`, `stemColor`. Ring radius `round(radius·scale)`, a fixed dot, a stem of
  `round(stem·scale)` below the ring: one editable motif.
- A text `counter: {"start", "dur", "ease", "to"}` shows `str(round(to·phase))` (Stage06 Metric),
  with `at: {"right": x, "top": y}` keeping the sprite's right edge fixed.
- Scene `exitSlide: {"start", "dur", "ease", "rect": [x, y, w, h], "distance", "hold"}`: Stage06's
  rigid exit. The title as it stood at `hold`, cropped to `rect`, slides down by
  `round(distance·p)`, cut at the frame's bottom edge; at p = 1 nothing is left.
- Stage07 settings: `skipCompare: "lt"`, `revealMode: "crop"` (the sprite cut to
  `max(1, int(w·v))` px while `v < fullReveal`), `fullReveal` 0.999. `layer: "base"` actors (the
  frame's matte, its fades and hairlines) are drawn first and are never wiped; `draw: "direct"`
  writes straight on the frame as the scripts' `ImageDraw.Draw(im)` did, which the RGB proofs show
  opaque, so the alpha layer keeps them opaque. A rect with `strokeColor` and no `color` is an
  outline. `exitWipe.mode`: `"right"` keeps x ≤ round(W·(1−q)), `"left"` keeps x ≥ round(W·q),
  `"top"` keeps y ≥ round(H·q); the default `"span"` is Stage05's `left`/`right` form.
- Stage08 Cinematic: a text with `tracking` is laid out glyph by glyph at `round(pen)`, `pen +=
  advance + tracking` (the "advance-rounded" layout), on a sprite `ceil(Σadvances + tracking·(n−1)) + 16`
  wide; `at: {"center": [x, y]}` centres that sprite (`int`, `int(round(…+dy))`); `wipe` crops it to
  `int(w·v)` px; `composite: "numpy"` reproduces the script's `trunc(t·(1−a)) + round(c·a)` blend in
  the reference's direct mode. Ease `easeInCubic` (u³).
- `sprite: "chapter"` (Dark Chapter A v2): glyphs at float pens, `+ getlength(ch) + letterSpacing`,
  4 px of padding; `wipe` crops `round(w·v)` px of that sprite. A `roundRect` may have `fill` and
  `strokeColor`/`stroke` (one pane, the hairline over the fill).
- Stage09: `at: {"left": x, "top": y}` places the sprite's top-left corner; `spritePad` (default 8)
  is its padding (text_layer(): 11). `offsetSnap: "trunc"` moves by int(dx). `clipRect: {"box":
  [x0, y0, x1, y1]}` crops the sprite to a canvas rect (x1, y1 exclusive; mask1x's clipRect is
  PIL-inclusive and rises). A group with `row: {"gap": 33, "width": 1920, "baseline": 556}` sets
  its texts' pens getlength + gap apart, the run centred (A_Crisp word relay); each word keeps its
  own colour param. A `rect` with `wipeDir: "down"` and `wipeSnap: "round"` ends at
  `y0 + round(h·wipe)` (the B guide bar). The chapter sprite follows the render opacity rules.
- Stage11: a `repeat` with `"over": "{title}"` makes one copy per character (`as` the index,
  `char` the character), so a per-letter animation follows the edited text; in a `row` with
  `roundLeft: false` and `gap` the tracking, the letters sit pen to pen (Arc Resolve). An in-block
  may add `arc`: `dy += arc·sin(πp)·(1 − p)`; any block may add `delay` (phase ((t − start) − delay)/dur, a per-copy stagger). Expressions may call `sin` and `cos`. `row.enter`
  (`start`, `dur`, `ease`) slides each text in from where it would sit centred alone (Phrase Reflow).
- A block may run on `"clock": {"actor": id, "channel": "wipe"}` instead of time: Stage07's answer
  tag eases on `(blockReveal − 0.55) / 0.45`.
- `in` and `out` may be arrays of blocks: one curve per channel group (a reveal on one curve, a
  slide on another). Reveal channels multiply across blocks; offsets add.

### gold1x (the Golden Run 18 and the later stages)

The Golden Run proofs (`render_stage25.py` … `render_stage30.py`, three scenes each) drew light
onto a pure black frame with numpy and OpenCV. In gold1x every text actor carries an `effect`
naming one of the 18 mechanisms, with the scene's own numbers as fields: `contourMorph` (25A),
`elasticWarp` (25B), `arcToBaseline` (25C), `perspectivePlane` (26A), `widthBloom` (26B),
`weightMorph` (26C), `spectralInk` (27A), `glyphPivot` (27B), `mirrorUnfold` (27C),
`slantMorph` (28A), `counterRelease` (28B), `inverseTransit` (28C), `depthCast` (29A),
`pleatUnfold` (29B), `particleCoalesce` (29C), `contourTrace` (30A), `characterReel` (30B),
`isolineCollapse` (30C). The later stages (B2) add 11 more: `splitRegister` (32A),
`glyphTorsion` (32B), `imprintPress` (33A), `pairKerning` (33B), `solidExtract` (34A),
`printRegister` (34B), `tidalInk` (35A), `hatchEngrave` (35B), `gridReflow` (39A), `rippleWave`
(48A), `signalWave` (49A). Timing pairs are `[start, dur]` (a third number is the per-letter
stagger). The word, the second word of 25A (`to`) and the colours are params; a different word
re-runs the layout, the masks and the fields.

The reference (`tools/scene-ref/golden.py`) repeats each script step for step and is identical to
it on all 150 frames (`test_parity.py --golden`, and `--later` for 32A … 49A). Native (`engine/render2d/scene/SceneGoldOps.h`,
`SceneGoldEffects.h`) runs the same steps in plain C++ on a black frame and keys it on black:
alpha = the brightest channel, colour = frame ÷ alpha, which gives the same light over black and
the same tint over footage. Its cv2 stand-ins were measured against OpenCV here: INTER_AREA and
INTER_CUBIC resizes and the L2 3 × 3 / 5 × 5 / exact distance transforms equal, INTER_LINEAR and
warpAffine within 1 level. 29C's particles come from numpy's `default_rng(1009)` (PCG64 +
SeedSequence) rebuilt bit for bit, so every dot lands where the script put it. Two steps are
modelled rather than copied: 28B finds the counters as the background that does not reach the
mask's edge, plus the ink pixels next to them (the script filled odd-depth cv2 contours, which run
through those pixels), and 30A traces each glyph's borders with Moore tracing, down the left side
first like cv2.findContours. Text follows PIL to the pixel: advances on hb-ft's unhinted 26.6 grid
(`pilAdvance`), and a pen at a half pixel goes right in x but up in y (`ceil(y − 0.5)`), as
ImageDraw.text does. Run against the reference with FreeType + HarfBuzz text standing in for Skia,
all 29 scenes have SSIM ≥ 0.988 on frames 10–135 (26 of them 1.000).

**Text box (Dafin, native only).** The scripts shrank a word wider than `maxWidth` until it fit.
In Dafin, nine of these effects (26A `perspectivePlane`, 27A `spectralInk`, 27C `mirrorUnfold`,
28A `slantMorph`, 28B `counterRelease`, 28C `inverseTransit`, 29A `depthCast`, 29B `pleatUnfold`,
29C `particleCoalesce`, the ones that treat the text as one mask) wrap a text with spaces onto more
lines at its own size instead, like a Filmora text box: greedy breaks at spaces, a word wider than
the box split between letters, each line centred, one line pitch (ascender to descender) apart, a
`\n` in the text a line break (`SceneGoldEffects.h`, `fitText`, `breakLines`, `layoutLines`). The
box is `effect.maxWidth`, or the clip's own `effect.wrapWidth` (design px) when set; the preview's
side handles write `wrapWidth` and its corner handles the actor's `size` into the clip's copy of
the scene (`AppController::updateSceneTextBox`). Two things keep the scripts' path, so every
approved frame stays identical: a text that fits on one line with no line break, and a single word
(MIRROR, APERTURE and COALESCE are a little wider than their box by design and are still fitted).
The other effects move their letters one by one along a line and still draw one line. The Python
reference does not wrap: its frames are compared at the default words only. The editor's caret
follows the lines: `sceneTextCarets` gives each stop its line's top and height (`tops`, `heights`,
from `gold::wrapCarets`) and the box width (`wrapWidth`).

### draft1x (the Stage 54–67 library and the favourite Filmora styles)

The library titles of Stages 54–67 (DESIGN_DRAFT, creator verdict PASS_EXTERNAL_MP4) and the
creator's favourite Filmora styles rebuilt from their thumbnails (RECONSTRUCTED_APPROX: Art 30,
Art 27, …) were drawn by small Pillow scripts that stack straight-alpha RGBA layers. Their frozen
renderers are kept verbatim in `tools/scene-ref/drafts/d<asset>.py`; the reference
(`tools/scene-ref/drafts.py`) runs them, so the default scene is the approved MP4 frame for frame
(`test_parity.py --drafts <unpacked source packages>` checks every frame against each package's
lossless `output/alpha.mkv`). A scene has one text actor whose `effect.type` names the title
(`keyphrase`, `switchword`, … `art30`, `art27`) and whose text, plus `effect.secondary`, are the two
editable strings; a string equal to the script's default is passed as "not given", as the
script's command line does (57A Switchword draws its default with two different words). The
scripts written after Stage 60 froze their hold on its first hold frame, and so does draft1x.

The Stage 69 favourites (Film Frame 03, Clean Title 14, Lower Thirds 22, Basic Font 24, Old Texture)
share one script, `drafts/69/render.py`, which picks its title by its folder name and reads the
measured graphic from `drafts/<ID>_v1/inputs/` (per-frame polygons for 69A/69B, the Lottie path for
69C); the scene carries the same data in `effect.graphic` / `effect.lottie` for the native side.
Old Texture's grain is numpy's `default_rng(6805).normal(0, 7)`, rebuilt bit for bit
(`SceneNumpyNormal.h`: the ziggurat with numpy's tables). Romanian letters a font lacks (Rubik Mono
One, Source Han Sans, Fugaz One, Koulen) are built by `drafts/69/romanian.py` in memory for the
reference only; natively those fonts still miss them, as the handoff's Romanian addendum expects
(a prototype recipe, not a font to ship). PIL's FreeType auto-hints a TrueType font without
bytecode (Fugaz One), so draft1x forces Skia's auto-hinter for such a font too.
(Natively the hold is drawn, not frozen: every script's hold starts where its motion ends, so the
two agree, at every cadence.)

The smart titles read their one input from `secondary` and compute the rest, as their scripts do:
63C Ratio a percentage `72` (0…100, number and bar), 64A Delta `old,new` (the change in %), 64B
Compare `Name,value;Name,value` (one shared maximum), 64C Duration `HH:MM,HH:MM` (wraps past
midnight, `+1d`), 64D Share `A,B,percent` (the complement), 65C Total `Label,value;Label,value`
(the sum counts up), 66C Countdown `1`…`4` seconds (ring and digits on one clock), 67C Convert a
distance in km (miles to 0.1, half up). An input the script would refuse draws nothing.

Native (`engine/render2d/scene/SceneDraftOps.h`, `SceneDraftEffects.h`) runs each script's steps
with its numbers: alpha_composite with Pillow's integer arithmetic, the paste() alpha table,
crops and clips, text tiles (RAQM layout as the scripts asked for: HarfBuzz's default features,
plus `tnum` for 54B's digits, written as the font key `bold+tnum`), GaussianBlur as Pillow's three
box passes, Max/MinFilter, Image.blend, the PERSPECTIVE transform with Pillow's bicubic (65A Turn). Two steps are modelled: rounded rectangles test pixel centres against the
corner circles (within a few edge pixels of Pillow's pieslices) and the 3× supersampled lines
(line_layer) are anti-aliased polylines with round joins. Text strokes (Art 27) use FreeType's
round-joined stroker, as PIL does. The fonts are the exact files: the Inter 4.1 release in
`scene-fonts/inter-4.1/` and the Filmora titles' own fonts in `scene-fonts/filmora/`. Against the
reference, with FreeType + HarfBuzz standing in for Skia (`gold_check/compare_draft.py`), all 63
have SSIM ≥ 0.987 over their ink on black and on grey (54 of them 1.000), and so do the smart
titles with other inputs (0 %, 100 %, a fall, a midnight wrap, a decimal distance) and Romanian text.

#### Stages 70–76 (smart highlights and creative titles)

The same profile carries the Stage 70 v2, 71 and 72 smart highlights (18 titles) and the Stage
73–76 creative titles (16). Each stage has one shared script, kept verbatim: `drafts/70/render.py`
(which is also the `base_renderer.py` the Stage 71 and 72 scripts import), `drafts/71/render_new.py`,
`drafts/72/render_new.py`, and `drafts/73`, `73B` (INITIAL v2; v1 is superseded), `74`, `75`, `76`
`render.py`. Each asset keeps its own config beside them (`drafts/<asset>/config.json` for 70–72,
`drafts/<asset>/inputs/settings.json` for 73–76). The highlights mark the whole text, one marker per
wrapped line (up to four lines); a new text is highlighted in full, as the scripts' `--text` does,
and the hold repeats the first hold frame (n = 85) as their encode loop did. The creative titles
take their text and second line, plus their own settings as scene params (the date of DATECARD, the
previous word of FLIPBOARD, count/total of TALLY, the mark of PUNCTUATE, value/limit of BALANCE,
original/sale of DISCOUNT, the rating of RATING), checked as the scripts check them; a title whose
settings the script would refuse draws nothing.

Native: `SceneDraftHighlights.h` (one layout core, a marker per style; Pillow's resampling for the
2× shapes and the bicubic noise grids, numpy's PCG64 for the seeded textures) and
`SceneDraftCreative.h` (sprites of shaped text laid out per frame, ImageDraw shapes written into the
frame, the affine bicubic transform for STAMP and LENS). The reference matches each package's
archived alpha on the tested frames exactly; the native ports pass tst_scenetitle's SSIM ≥ 0.97 and
0.5 px gates on frames 10, 20, 40, 65 and 135. Not covered: optional range selection (the scripts'
`--range`/`--select`), colour overrides, other durations, mixed scripts and RTL.

#### Stages 77–88 (creative, Christmas, Orthodox and Romanian titles)

The Stage 77–88 handoff (2026-12-05) brought 46 approved titles; Stages 70–72 in it were already in
(their scripts are byte-identical to `drafts/70`, `71`, `72`), so 28 are new: 77A Now Playing,
78A Bookend, 78B Silk, 78C Dial, 80A Beacon, 80B Foldline (v2), 80C Stackmark, 80D Orbit, 81A Gateway,
81B Shear, 81C Segment, 82A Evergreen, 82B Frost, 82C Giftwrap, 82D Nativity Star, 83A Aurum,
83B Rubric, 83C Kandela, 84A Pecete, 84B Chenar, 84C Trilob, 84D Psalm, 86A Vecernie, 86B Pascha,
87A Datina, 87B Tricolor, 87C Unire and 88C Lut.

Reference: each script is kept verbatim in `drafts/77`, `78`, `80`, `80B`, `81`, `82`, `83`, `84`,
`86`, `87A`, `87B`, `87C`, `88C` (`render.py`), with each asset's settings beside it.
`drafts.py` (`Stage77_88`) calls the script the way its own encoder loop did: the same hold frame,
the scene's texts in place of the defaults, and for 81 the frame index `round(t × 25)`. 77A runs
at 30 fps, as approved. `test_drafts77.py` checks the reference against the per-frame hashes each
package recorded when its MP4 was made (`drafts/proof/`: raw RGBA sha256, 83's 1600 × 800 canvas,
82's FFmpeg framemd5 of the decoded alpha). Every frame matches, except where the lab differs:
78B and 80B need OpenCV 4 (their `cv2.remap`; CI pins it), 87B and 87C use a newer Noto Sans build
than the proofs' Debian 2.004 (a few anti-aliased subtitle pixels from frame 30, ≤ 9 levels), and
86A/86B need cairosvg (in CI). 77A's script imports `regex` only to shorten an over-long artist
name; without the package a small grapheme splitter stands in.

The settings a scene may change besides its text and "secondary": 77A `length` and `start` (the
song's length and the position it starts from, in seconds), 78C and 81C `value` (0–100), 80C
`second` (the big middle line) and 83B `caption`. A value the script would refuse draws nothing.

Native (`SceneDraftStage77.h`) for 26 of the 28; all but 86A and 86B. The scripts' ImageDraw calls
are written into RGBA images without blending, as ImageDraw does on RGBA; arcs and ellipses use
Draw.c's own walker (`pil::ellipse`), the arc ends a clip by angle; `draw.text` on RGBA uses Paste.c's
alpha-aware fill (`fillMask`); 78B's and 80B's `cv2.remap` is OpenCV 4's 5-bit fixed-point bilinear,
as the approved MP4s were made, and 80B's crease is computed in float32 as numpy does; the seeded
textures (82A's needles, 82B's Voronoi ice, 83A's tesserae and grain, 87C's wood grain) use numpy's
PCG64 and ziggurat normal (`gold::NumpyRng`, `standardNormal`); the 2× drawings (77A's panel, 83C's
lamp, 87A's stitches, 87C's rosette, 88C's sprig) are reduced with Pillow's premultiplied LANCZOS
(`resizeLanczos`); 83C's swing is Pillow's bicubic rotate about the suspension point. Stage 81's
`anchor='mm'` needs the font's descender, now part of `GoldText`. Against the reference with
FreeType + HarfBuzz standing in for Skia (`gold_check/compare_draft77.py`), all 26 have SSIM ≥ 0.98
over their ink on black and grey and centroid shifts ≤ 0.43 px on frames 10, 20, 40, 65 and 135
(77A: 6, 30, 90, 150, 230 at 30 fps), also with Romanian text and edited values (a long song that
scrolls and ends, a three-line quote, decimal and low percentages, titles long enough to shrink).
Two notes: 81C is the lowest (0.981; Pillow halves the advance of its "72%" in 26.6 units, which
moves one glyph by a pixel), and 83C reads 0.968 in this harness only because the lab's FreeType
2.13 hints "i" and "d" one row higher than Pillow's 2.14.3; the app rasterises scene text with its
own FreeType 2.14.3 (`DAFIN_SCENE_FREETYPE`), the same as Pillow. Stage 81 keeps the recovered
script's defects on purpose (81A's panels stay at the end, 81B never shows its subtitle and bar, 81C's
ring stays at both ends); fixing them is a design change for the creator.

86A and 86B wait in `tools/scene-ref/scenes-pending/`: their ornaments (lamp, flame, Easter arch,
divider sprigs) are SVG rendered by cairosvg, then bevelled with a distance transform and Gaussian
filters (scipy). The reference runs them only where cairosvg is installed (CI); the native port needs
that reference to be checked against, so it was left for a session that has it.

86A Vecernie was approved in Kogaion SC FR, whose licence allows personal use only and forbids
redistribution. Dafin does not ship it: the scene marks the font `optional` with a `fallback` and a
`notice`. The reference uses Kogaion when the file is installed, otherwise the fallback.

#### Stages 91–103 (the 2026-12-12 handoff)

Thirty titles, approved as external MP4s ("They all pass"): 91B Contratimp, 92A Witching Hour,
92B Christmas Evergreen, 93C Paschal Vigil, 94C Lily Annunciation, 95A Quiet Hour, 95B Breaking Point,
95C Field Notes, 96A Fault Line, 96B Monolith, 97A Horizon Fold, 97B Long Exposure, 97C Chapter Reel,
98A Silver Etch, 98B Imprint, 98C Margin of Meaning, 99A Prism Passage, 99B Focal Planes, 99C Ribbon Cut,
100A Undercurrent, 100C Counterform, 101A Raking Light, 101B Echo Convergence, 101C Hinge Sequence,
102A Sidelong, 102B Redacted, 102C Weight Transfer, 103A Iris Gate, 103B Suspension, 103C Tessera.
None was in the repo before (no id, kind, script or MP4 hash in common with the earlier batches).

Reference: each package's `render/render.py` is kept verbatim in `drafts/<ID>/render/render.py`
(three titles of a stage share one script that differs only in its first line, `CFG = {…}`), with
its `settings.json`; `drafts/proof/<asset>.sha256.json` holds the raw RGBA sha256 of each of the 150
frames the package recorded, `drafts/proof/stage91_approvals.json` the approval overlay (MP4, alpha,
renderer and source-archive sha256). `drafts.py` (`Stage91_103`) runs a script as its own loop did, at
the design length 6 s, with the scene's texts (and, for 95–103, colours) in place of the defaults.
`build_stage91_scenes.py` writes the 30 scenes from the scripts' own settings. `test_drafts91.py`
checks the reference against the recorded hashes: in this lab every title matches on the sampled
frames except those whose scripts call OpenCV (97A, 97B, 98B, 99A, 100A, 101C, 102A: OpenCV 5 here,
the proofs used 4; CI pins 4), 93C (Pillow 13 draws a few anther pixels differently) and 102C (font,
below).

`timing.hold: [start, end]` (new): the script's own static hold. These titles are one actor without
in/out blocks, so the hold is named in the scene; the clip stretches there, entrances keep their
time at the start and exits at the end (the scripts' `duration` argument does the same). Shorter
than entrance + exit, the timeline is compacted uniformly (the scripts refuse such a clip). 96A and
96B have no hold on purpose (below).

Editable: the title and the second line (97C: the two-digit chapter number, which the script checks;
102C: the second word); 95–103 also their two colours (`color`, `accent` params, defaults from the
script). 91B takes one text: its first word is the small orange line, the rest the large one.

Native (`SceneDraftStage91.h`, `SceneDraftStage91Ops.h`, `SceneDraftStage91Paper.h`): every step of
the scripts in plain C++, from the kept shaper: their text masks (shaped run, or per-character pens
from prefix advances when tracked; shrunk to the cap; cropped to the ink), numpy's float rounding
before Pillow's integer alpha_composite, OpenCV 4's bilinear warps with their fixed-point tables
(warpAffine 10-bit coordinates, warpPerspective, remap: 5-bit sub-pixel steps, 15-bit weights), so the
perspective planes (97A, 101C), the shutter samples (97B), the extrusion (98B), the prism (99A) and the
wave (100A) are the proofs' own pixels; distance fields (98A exact, 101A chamfer 5 × 5), Sobel normals,
dilate/erode, Pillow's box-blur Gaussian, LANCZOS and bicubic resampling, its bicubic affine and
rotate (premultiplied on RGBA), ImageDraw's polygons, ellipses, arcs and wide lines written without
blending. The paper titles (92B, 93C, 94C) build their pieces once from the same seeds (numpy's PCG64
uniform, integers and ziggurat normals for the grain and the leaf jitter) and place them per frame.
The static hold is drawn once and reused (`HoldCached`). Results (`gold_check/compare_draft91.py`,
FreeType + HarfBuzz as Pillow's own 2.14.3 / HarfBuzz builds, through `gold_check/qtlab/`, a test-only
Qt stand-in): all 30 SSIM 1.000 against the reference on frames 10, 20, 40, 65, 135, also with
Romanian text, long texts, other colours and chapter numbers; 188 of 224 sampled frames are
byte-identical to the packages' recorded hashes (the rest differ only in the colour of pixels whose
alpha is 0–1, and 102A's 8-bit Gaussian, which is a float kernel here: alpha within 1).

Fonts: the exact files, from `scene-fonts/` (eight Noto Display/Condensed cuts added, byte for byte
the `googlefonts/noto-fonts` files Debian packaged). Three were not available:
- **Cantarell-VF 0.303 (102C)**: replaced by **Source Sans 3** (variable, OFL, `scene-fonts/source-sans-3/`),
  a humanist sans whose weight axis (200–900) covers the 280–800 the title animates. The scene names
  it (`"replaces": "Cantarell-VF.otf"`) and the reference swaps it into the script's CFG. The look
  differs a little from the approved MP4: creator review needed.
- Lato Regular/Black 2.015 (96A, 96B): Google Fonts' build of the same release
  (`scene-fonts/lato-google/`); DejaVu Serif Bold 2.37: the repo's build (`scene-fonts/dejavu/`).
  96A/96B against their MP4s: SSIM 0.976–0.980 over the whole frame (their full-frame translucent
  actors are in the measure), visually the same.

Variable fonts (new): a font key `main@wght=650` is the scene font at those design coordinates. In
the app `SkiaGoldText` makes the instance with `SkTypeface::makeClone` (the shaper follows it) and
`PilFreeType` sets the coordinates on its FreeType face, as Pillow's `set_variation_by_axes` does;
`gold_check/ft_text.h` does the same in the lab.

96A Fault Line and 96B Monolith (adaptation gate): the recovered historical scripts, ported exactly.
Their time is normalised (`t = frame / 149`), so the whole design follows the clip length, and they
carry full-frame translucent actors (96A a grey vignette of lines, scanlines and a seam; 96B a
vignette and a light band). Both are kept as approved. A version with a static stretchable hold and
alpha-only actors is a design change that needs its own creator review; not made.

### cov1x (Chapter A v4 / B v4, RECONSTRUCTED_APPROX)

The original v4 scripts are SOURCE_MISSING; the reference is `dafin_chapters_v4_recon.py`, rebuilt
from measurements of the approved MP4s (`claude/chapters-v4-reconstruction.md` in the project).
Every actor is a float coverage map over the frame, composited in order as
`colour·(1 − m) + ink·m` with `m = coverage · alpha · group opacity · own fade · wipe`.

- `render.ss` (1–4; a text may override it with its own `ss`, the one `ss` field): text is laid out at
  that factor and BOX-reduced. Layout is advance-rounded: each glyph at `(round(pen), y)` with
  PIL's anchor `la`, `at: {"ascender": [x, y]}` the ascender line, `pen += getlength(ch) + letterSpacing`.
- `rect` / `roundRect` (`fill`): the inclusive pixel box drawn at 4× and BOX-reduced.
- `alpha`: a constant opacity. `wipeRange: [x0, x1]` with a `wipe` channel: a crop edge moving
  from x0 to x1 with a 1 px anti-aliased edge, so a wiped box is cropped, not re-rounded.
- `clipTo: {"actor": id}`: the actor only shows where that actor's box has coverage and its wipe
  has passed (the B tag text in its tag, the subtitle in its panel).

## Preview and matte

- `preview.background` is the matte the proof was judged on. It is used only for previews and
  comparisons; the title itself always has alpha.
  - `{"kind": "base"}` is the Stage13+ BASE gradient: DARK + 7.2·x + 3.2·(1−y).
  - `{"kind": "video", "file": …, "overlays": [png…]}` is the Stage03b photo pan plus scrim, found
    with `--assets`. These files are not in the repo.
- `preview.encode` holds the proof's x264 preset and CRF, so that re-encoding the reference compares
  like with like.
- `preview.legacy.overlayRect` exists only to reproduce a proof that overlaid a smaller layer:
  ffmpeg's 4:2:0 overlay rounds chroma by layer position. Native ignores it.

## Reserved effects (Stage10)

`effect.type` values `sdfMorph`, `maskedLight` and `focusMix` run only in the **fx1x** profile
(`render.profile: "fx1x"`); every other profile still refuses them. In fx1x each text actor's
`effect` carries its own timing blocks (`{start, dur, ease}`, smoothstep or easeOutCubic) and the
numbers below as fields, because the effects mix their phases in ways one opacity channel cannot.
They draw over an opaque frame as `render_stage10.py` did (float32 masks, uint8 after each
composite); the alpha layer is solved from a render over black and over white. Native: exact EDT
(Felzenszwalb), cv2's Gaussian kernel (round(8σ + 1) | 1, reflect-101). Mechanisms:

- **sdfMorph** (Typography Morph): a real weight morph, not a crossfade.
  - Every glyph is drawn in two weights (Light and Black) into a cell, on the same baseline.
  - Each is turned into a signed distance field: `edt(inside) − edt(outside)`.
  - The two fields are interpolated by `shape`, then `alpha = clip((sdf + 0.8) / 1.6)`.
  - Advances are interpolated per glyph, tracking goes from 17 to 3.2 px, and the word stays
    centred.
  - Timing: `shape = morph·(1 − leave) + 0.08·leave`.
- **maskedLight** (Masked Light Reveal):
  - Visibility is `glyphMask · clip((beam − x) / 118 + 0.52)`, with the beam sweeping x over an
    eased 2.1 s.
  - The ink is warmed by a Gaussian (σ 165 px) around the beam.
  - The background gains a halo: the glyph mask blurred with σ 20, times a Gaussian (σ 210) around
    the beam, adding (24, 16, 8). The light never leaves glyph-derived areas, so there are no
    rectangles.
- **focusMix** (Precision Focus): per word.
  - `alpha = mix(blurred(σ 2.1), sharp, f)·(0.57 + 0.43 f)`, and the colour is mixed from soft
    grey to ink by `f`.
  - Focus travels from word 1 to word 2 and then both resolve. The blur is per word, never a
    blurred image of the whole title.

## Validation

- `tools/scene-ref/test_parity.py`: a port against its original script, frame by frame and before
  any encoding. Results:

  | Port | Result |
  |---|---|
  | 15_A_Step_Focus | 150/150 frames identical |
  | 03b_LT_B_25 | 150/150 frames identical |
  | 15_B_Definition_Card, 15_C_Pro_Tip | 150/150 frames identical |
  | 14_A_Menu_Path, 14_B_Setting_Change | 150/150 frames identical |
  | 13_A_Shortcut_Keys, 13_B_Source_Credit, 13_C_Editorial_Checklist | 150/150 frames identical |
  | 13C_U1/U2/U3 (Universal and macOS shortcuts) | 150/150 frames identical |
  | 03b_LT_A_25, 03b_LT_C_25_REV | 150/150 frames identical |
  | 03b_LT_B_60, 03b_LT_C_60_REV | 360/360 frames identical |
  | 05_TutorialStep, 05_PrecisionCallout, 05_PullQuote (pil1x, over a test plate: the proofs' photo is missing) | 150/150 frames identical |
  | 06_Metric, 06_Location (pil1x, over a test plate) | 150/150 frames identical |
  | 07_Kinetic, 07_Insights_v2, 07_QA_v3 (pil1x, RGB over the scripts' footage crops) | 150/150 frames identical |
  | 08_Cinematic_Garamond / Inter / RobotoSlab / Lato (pil1x over the script's charcoal) | 150/150 frames identical |
  | 04_Dark_Chapter_A_v2 (pil1x over the script's backdrop) | 150/150 frames identical |
  | 09_WordRelay_A1, 09_SplitMotion_C1, 09_WordShift_B7 (pil1x over the scripts' plates; C's photo is a test plate) | 150/150 frames identical |
  | 25A … 30C, the Golden Run 18 (gold1x into the scripts' black frame) | 150/150 frames identical |
  | 32A … 49A, the later stages (gold1x into the scripts' black frame) | 150/150 frames identical |
  | draft1x library and favourites vs each package's archived alpha.mkv | every frame identical |
  | 10_TypographyMorph, 10_MaskedLightReveal, 10_PrecisionFocus (fx1x over the script's backgrounds) | 150/150 frames identical |
  | 11_ArcResolve, 11_PhraseReflow (pil1x over the script's gradients) | 150/150 frames identical |
  | 04_Chapter_A_v4, 04_Chapter_B_v4 (cov1x against the reconstruction, RGB and alpha) | 150/150 frames identical |
  | 03b_LT_A_60 | 358/360 identical; frames 40 and 61 differ by 1 level on 1 pixel (Pillow's bicubic shift of a full-canvas mask vs the script's 1100×250 layer) |

  The Stage13 keycap, the check ring, the Stage15 plate and the route are also identical to the
  frozen helpers.
- `compare.py`: a render against the approved MP4, on the per-actor regions. It reports SSIM, PSNR,
  the largest difference and the position (phase correlation), and writes a CSV, a JSON summary and
  a contact sheet.
- **Environment floor.** Running the *original* scripts on this machine and re-encoding them gives
  the same numbers as the port. What is left is FreeType/x264 version noise at glyph edges:

  | Frame | 03b_LT_B_25 PSNR | 15_A_Step_Focus PSNR |
  |---|---|---|
  | 0 | ∞ | ∞ |
  | 10 | ∞ | 74.2 |
  | 20 | 66.3 | 64.9 |
  | 40 | 68.0 | 56.3 |
  | 65 | 68.5 | 56.4 |
  | 90 | 68.8 | 56.4 |
  | 115 | 68.9 | 56.4 |
  | 135 | 69.0 | 78.0 |
  | 149 | 67.5 | 78.0 |

  Whole-frame SSIM ≥ 0.9998. Lowest actor-region SSIM: 0.9987 (03b) and 0.9967 (15A). Largest
  position error: 0.006 px and 0.16 px.
- **Thresholds**, calibrated with `calibrate.py`: the faithful render must pass and deliberate
  errors must fail.

  | Case | min actor SSIM (15A / 03b) | max position error px (15A / 03b) |
  |---|---|---|
  | faithful | 0.9967 / 0.9987 | 0.16 / 0.006 |
  | one actor +1 px | 0.885 / 0.876 | 1.01 / 1.00 |
  | one actor +2 px | 0.776 / 0.749 | 2.03 / 2.00 |
  | wrong font weight | 0.637 / 0.653 | 19.3 / 5.8 |
  | all eases linear | 0.910 / 0.420 | 1.05 / 243 |
  | entrances 2 frames late | 0.780 / 0.704 | 4.04 / 119 |

  **Gate: actor SSIM ≥ 0.97 and position ≤ 0.5 px.** The proposed ±1 px would let a whole-pixel
  shift through: it measures 1.00–1.01 px. SSIM alone already catches it.

## Native notes and open points

- **Gaps found:**
  - an easeOutQuart function (polynomial easing);
  - the proofs' exact font files (see Fonts);
  - a sprite-at-2× text path, or proof that Skia's text at 1× passes the gate;
  - a replace-mode rect for mask1x seams, or an equivalent draw order.
- **Weak PCs (OpenGL < 3.3).** Every v1 primitive is plain 2D: text, rectangles, AA lines, circles.
  A CPU raster path (Skia CPU / QPainter) draws all of them, so compatibility mode needs no new
  shader and fast PCs keep the GPU path. The reserved Stage10 effects need per-glyph masks. They
  can be precomputed on the CPU once per text edit.
- **Step Focus**, two open points:
  - `smart_progress_reference.py` builds the label as `STEP 02 / 05` with single spaces, while the
    approved frame has `STEP 02  /  05` with two spaces on each side. The port keeps the approved
    frame.
  - The bar layout for `totalSteps ≠ 5` was never designed. The port keeps the 154 px pitch, so the
    row grows or shrinks. **Creator decision needed** before this is called done.
- Statuses: both ports are NATIVE_TESTED headless (below). They count as approved only after the
  creator reviews a native export from Dafin.

## Native renderer

- **Clip.** A Scene Title is one clip, `ClipType::Scene`, on a Graphic track. The clip embeds the
  scene file and the changed param values (`SceneSource`), so a project opens anywhere and never
  changes when the library's copy is updated. Project format 24.
- **Drawing.** One `VectorPainter` per frame. It draws on a premultiplied, transparent layer, so
  there is no opaque rectangle, and it works the same on the GPU and on the CPU raster (the
  low-spec path; no shader). Fonts, text sprites and masks, and fitted widths are built once per
  document + params. A frame keeps the same cache key as long as no channel moves, so the hold is
  drawn once.
- **Text, both profiles.** HarfBuzz shaping with the font's unhinted (fractional) advances, each
  glyph on a whole pixel, the outline hinted, as PIL does. sprite2x has kerning on and ligatures
  off (PIL's basic layout reads GPOS pair kerning through FreeType). mask1x has HarfBuzz's default
  features (RAQM). sprite2x draws at 2× and reduces with Pillow's exact Lanczos (premultiplied,
  fixed point), so the 2× grid sits where the proof's did.
- **Lines.** cv2's `LINE_AA` is emulated as measured. A width t ≥ 2 covers 2·⌈t/2⌉+1 whole pixels
  plus a 0.22 px ramp on each side; t = 1 covers 1.35 px. Ends are round, and about 0.25 px shorter
  on vertical lines.
- **Fonts.** The exact files ship in `scene-fonts/` (OFL), apart from `title-fonts/`.
- **Timing.** `scene::designTime` maps clip time to design time: cadence first, then stretch.
- **Measured** with `dafin --render-scene <scene> --frames all --out n/` and
  `tools/scene-ref/native_compare.py --native n/ --ref <approved mp4>`:

  | Port | min actor SSIM | max position error |
  |---|---|---|
  | 15_A_Step_Focus | 0.9787 | 0.458 px |
  | 03b_LT_B_25 | 0.9913 | 0.111 px |

- **CI.** `tests/tst_scenetitle.cpp` checks three things:
  - the loader against `scene_core.py`, value for value (`tools/scene-ref/core_values.py`);
  - the native frames against the reference frames in `tests/data/scene-titles/`, at the gate;
  - fitTo, cadence, saving, and the loader's refusals.
- **Still open:**
  - the inspector panel for the params (C6). The API is ready: `sceneParams`, `setSceneParam`, one
    undo step each;
  - the rounded shapes, which no port uses yet. They are drawn as Skia vectors, not measured
    against PIL;
  - other aspect ratios, which are fitted by height and centred.

## Progress, menu path and anchors (C10)

Seven scenes are params over the same engine. Each reproduces its approved static reference
exactly at the default values (150 of 150 frames identical to the Part6 scripts,
`tools/scene-ref/test_parity.py --stage12 --stage12b --anchor-v4 --stage14 --stage15`).

| Scene | What the params mean |
|---|---|
| `15_B_Definition_Card` | `entryIndex` (clamped to `1..totalEntries`) and `totalEntries` drive the eyebrow `GLOSSARY  /  04` and the gold accent: `accentTrack` (178 px) × index / total, so 4/8 is 89 px and the accent never grows into a bar. |
| `14_A_Menu_Path` | `itemCount` (2 to 5) and `item1..item5`. Each card is as wide as its label (`fitBox`: text width + 60 px, with a per-card minimum); the next card and the chevron follow the right edge of the previous one (`after`). The last card is the target card. |
| `14_B_Setting_Change` | `currentValue`, `newValue`, `currentLabel`, `newLabel`, `unit`. The unit follows the right edge of its value (`after`, gaps 71 and 73 px as in the approved frame). |
| `11_AnchorNote_v4` | `pointX/Y`, `label`, `labelX/Y`. The point is a `circle` drawn once and static after its entry. |
| `12_A_Anchor_Bracket` | `left/top/right/bottom` of the region, `label`, `labelX/Y`. |
| `12_B_Anchor_Measure` | `pointAX/AY`, `pointBX/BY`, `value`, optional `caption`. |
| `12B_C_Anchor_Index_Manual` | `point1X/Y`, `point2X/Y`, `badge1`, `badge2`, `label1`, `label2`. Badge letters are independent; an empty badge disables its text and leaves a plain ring, so there is no separate "blank" preset. |

The user places the points; binding them to motion tracking is not part of this.

Engine additions (reference renderer, `tools/scene-ref/render.py`):

- text `ss`: `1` or `2` (sprite supersampling; the anchor family draws its text at 1×);
  flattened `group` `ss`: `2` or `3`;
- actor `circle` (`center`, `radius`, `fill` or ring `width`, `mix: "trunc"`);
- `preview.background.kind: "solid"` with a colour;
- `fillGroup` (insets of a shape inside a flattened group), `fitBox` (a group is as wide as the
  text of one of its children, plus `padX`, with a `min`) and `after` (a group or text starts at the
  right edge of another actor, plus `gap`).

Not designed, so not done: text wrapping, more than two anchor items, and the bar layout of
`15_A_Step_Focus` for `totalSteps ≠ 5` (creator decision, see Native notes).

### Native mirror (C10n)

`core/scene/SceneTitle` loads every C10 field and `engine/render2d/scene/ScenePainter` draws it,
as a mirror of `render.py` (still the bit-exact reference). The native side is pure 2D Skia on the
CPU raster or the existing GPU path: no new shader, so compatibility mode (OpenGL < 3.3) is
unchanged.

- **Text `ss: 1`** (sprite1x): drawn once at 1×, no Lanczos. The sprite is PIL's `getbbox` (anchor
  `la`) plus 4 px left and right and 2 px below, the pen 4 px in on the ascender line, laid at
  `(bx − 4, by − ascender)`; the ascender is the hhea ascender scaled and rounded up, as
  FreeType's size metrics. `ss: 2` is the sprite2x path as before.
- **Flattened group `ss: 3`**: its texts are drawn at 3× and reduced to exactly 1/3 (the group
  reduces its whole 3× image in `render.py`); its shapes are Skia vectors whose inclusive PIL
  corners end 1/f px past the 1× corner, outline `int(stroke·f)/f` px.
- **Centred group text** (`align {h, v, dy}`) is centred on PIL's `textbbox`, which is not the ink:
  it reaches the pen on the left, the rounded advance on the right and the baseline vertically
  ("File" at 126 px is 0..203 although its ink is 10..198). `fitBox` measures the same box.
- **Layout** (`scene::resolveLayout`, run once per build before the texts are drawn, sprite2x
  only, as `Sprite2x.layout()`): `fitBox` (group width = `max(min, ceil(box/ss + 2·padX))`), then
  `after` in dependency order (x = the target's right edge + `gap`; a text's right edge is its pen
  plus its advance rounded half to even, a group's is x + width), then every `fillGroup` child
  gets `[l, t, w − r, h − b]` of its group. Advances are HarfBuzz's with kerning on, which is what
  PIL's `getlength` returns (checked to 0.02 px on the scenes' texts).
- **`circle`** (`cv2.circle`, `LINE_AA`): integer centre on a pixel centre. Measured against
  OpenCV with an area-coverage model: a disc covers radius r + 0.5; a ring of thickness t is centred
  on r and 1.3 px wide for t = 1, else `2·ceil(t/2) + 1.7` (t = 2: 3.7 px). SSIM against cv2 of
  that model: 0.997 (r = 22 ring, r = 4 and 6 discs). On the alpha layer opacity scales coverage;
  `opacityMode: "mixWith"` and `mix: "trunc"` only change the proofs' opaque compositing, so they
  are read and do not change native pixels.
- **`preview.background.kind: "solid"`**: `--render-scene --matte reference` writes the solid
  matte (`scenePreviewMatte`), and `native_compare.py` lays the native frames on the same matte.
- `rest_boxes` (render.py) and `sceneRestBoxes` (native) now put actors of plain groups at the
  group's position (the chevrons of 14_A were measured at 0,0 before); a flattened group is one
  box. Pixels are unchanged.

Tests: `tst_scenetitle` — `coreMatchesReference` (the 7 scenes, defaults and param variants,
`core_*.txt`), `layoutMatchesReference` (`core_values.py --layout`, `layout_*.txt`),
`nativeMatchesReference` (reference frames 10/20/40/65/135 of the 7 scenes and of 12B_C with empty
badges, gate SSIM ≥ 0.97 and ≤ 0.5 px), `menuCardsFollowTheirLabels`, `unitFollowsTheValue`,
`emptyBadgeIsAPlainRing`, `definitionAccentIsShort`; `loaderRefusesWhatTheSpecRefuses` covers the
values the spec does not allow (`ss` out of range, `fitBox` outside a flattened group or on a
non-child, `after` to an unknown actor or on a line). Bit parity with the Part6 scripts stays in
Python (`test_parity.py`).

Status: see DAFIN.md, row "Scene Titles: native mirror (C10n)". Not creator-approved until a
native export is reviewed.

83A Aurum is held back in `tools/scene-ref/scenes-pending/` too: its native drawing sits about 0.08 px
outside the 0.5 px centroid limit at frame 10 (shift 0.578 px) on Linux and Windows, all else passing.
It is out of the app and out of the CI checks until the cause is found; the native code stays in
`SceneDraftStage77.h`. Move the scene back to `scenes/`, re-add `83A` to `IDS` in `test_drafts77.py`
and to the draft1x rows of `tst_scenetitle.cpp`, and restore its `title-index.json` entry to ship it.

## Camera and motion (v2)

Version 2 of the format adds a small, deterministic 2.5D layer: one camera, nulls, parenting,
per-actor depth, motion blur and seeded camera shake. It started as the v1 proposal
`Dafin_Scene_Title_Camera_Motion_Spec.md` (Drive, 2026-12-09). This part is that proposal checked
against the repo and finalised. Where it differs from the proposal, the decision or the conflict
below says why.

| Part | Status |
|---|---|
| This part of the spec | written (v2) |
| Reference renderer: camera, nulls, parenting, depth, near plane, motion blur, shake (`render.py`, `scene_motion.py`) | IMPLEMENTED, self-tested (`test_scene_ref.py`, class `Motion`) |
| Golden matrices and frames, 7 scenes (`tools/scene-ref/motion/`) | IMPLEMENTED (`compare.py motion check` passes on the reference) |
| Masks and track mattes (section M7, branch `day14-mg-masks`) | reference IMPLEMENTED (`scene_masks.py`, `test_scene_masks.py` 32 tests, `compare.py masks check`, 5 golden scenes); native kernel, loader, edit API, panel logic and 10 MCP tools NATIVE_TESTED (`tst_scenemask`, `test_mask_kernel.py`); painter, `AppController`, MCP catalog and dispatcher, QML IMPLEMENTED_UNTESTED (see `docs/scene-mask-ui.md`) |
| Motion expressions (section M10, branch `day14-mg-expressions`) | reference IMPLEMENTED (`scene_fx.py`, `test_scene_fx.py` 26 tests, `compare.py fx check`, 6 golden scenes); native evaluator, loader, edit API, panel logic and 11 MCP tools NATIVE_TESTED (`tst_scenefx` 35 tests); painter use through `Track::at`, `AppController`, MCP catalog and dispatcher, QML IMPLEMENTED_UNTESTED (see `docs/scene-fx-ui.md`) |
| Repeater (section M7) | SPEC ONLY: nothing implemented |
| Masks, track mattes, expressions-lite (section M7) | SPEC ONLY: nothing implemented |
| Repeater, path actor, Offset Path, Merge Paths (part "Shapes and operators (v2)") | reference IMPLEMENTED; native geometry compared to the reference; native drawing IMPLEMENTED_UNTESTED |
| Native mirror: loader version 2, matrices, shake, sample times, edit API (`core/scene/SceneMotion*`) | NATIVE_TESTED: `tst_scenemotion` (tier A, 350 frames of the 7 scenes, 1e-9), built and run on Qt 6.4 / GCC 13 |
| Native mirror: drawing through H, motion blur, compositor blur mode, CLI (`ScenePainter.cpp`, `FrameCompositor.cpp`, `SceneTool.cpp`) | IMPLEMENTED_UNTESTED: compiled against Skia's headers (e7c90ec) only; `tst_scenetitle` tier A/B runs in CI, where Skia is built |
| UI (Select / Reframe / Camera tools, pickwhip, blur panel) | MISSING; requirements in `docs/scene-titles-ui-notes.md` |
| Creator approval | none |

### M0. Audit against the repo (origin/dafin-edition, c5b4643)

| Concept | Before v2 | Where |
|---|---|---|
| Camera | MISSING (the word only appears in title strings) | `SceneDraftEffects.h:1122` |
| Null | MISSING | `scene_core.py:20` (actor types) |
| Parent | PARTIAL: only the internal `_parent` of group children and keycaps. It passes offsets, opacity, wipe and progress, with no rotation, scale or matrix | `render.py:394–419` (`walk`), `SceneKeycaps.cpp:301–306` |
| Motion blur | MISSING. `Shutter` is a draft title effect (63D), not a shutter | `SceneDraftEffects.h:1574` |
| Wiggle / seeded noise | MISSING. The only noise is per-effect numpy-RNG grain | `SceneDraftHighlights.h:293`, `SceneDraftStage77.h:2038` |
| Actor transform today | `dx`/`dy` offsets (rounded half to even, or `trunc`) and reveal channels `opacity`, `wipe`, `progress`, `scale` (`scale` is refused in sprite2x). No anchor, no rotation | `scene_core.py:518–533`, `render.py:437–443` |
| Colour space | Gamma-encoded (sRGB) values with no conversion anywhere. The reference composites float32 premultiplied RGBA in 0…1 and rounds to straight 8-bit. Native uses 8-bit N32 premultiplied with no `SkColorSpace`, and text coverage at gamma 1 | `render.py:156–167, 429–435`, `ScenePainter.cpp:813–817, 874–883` |
| Time and sampling | Frame i is sampled at `t = i/fps`, then cadence, then stretch (`timeMap`) | `render.py:1389–1391`, `scene_core.py:479–514`, `SceneTitle.h:256–266` |
| Keyframes / Bézier | PARTIAL. There are named eases, `cubic-bezier` with a 24-step bisection, and Dafin's clip keyframes (Linear/Hold/Ease), but the scene format had no multi-key tracks | `scene_core.py:41–88`, `core/base/Bezier.h:6–19`, `SceneTitle.cpp:33, 815`, `core/animation/Keyframe.h:16` |
| Perspective / warp | EXISTS as gold1x helpers only: `homography` and a bilinear `warpPerspectiveToFrame` (cv2 mirrors). `ScenePainter` itself only translates and scales | `SceneGoldOps.h:369–402`, `ScenePainter.cpp:2197, 3046` |

### M1. Decisions

1. **Local matrix.** `Mlocal = T(position) · Rz(rotationDeg) · S(scale) · T(−anchor)`. The proposal
   had `T(position)·T(anchor)·Rz·S·T(−anchor)`, which counts the anchor twice. `position` is
   where the anchor lands in the parent's space, and it **defaults to the anchor**, so an actor
   with no `position` stays where its v1 geometry puts it.
2. **Draw order** is the order of the `actors` array, as in v1. There is no depth sorting: an
   actor further away still covers the ones before it in the array.
3. **Near plane.** Each drawn actor tests the four corners of its rest box (the box `rest_boxes`
   / `sceneRestBoxes` give, at its `depthPx`, through its world matrix). If any corner has camera
   depth `q.z ≤ nearPlanePx`, the actor is **hidden** for that sample. There is no clipping and no
   division by zero. With `nearFadePx > 0` (default 0) the actor also fades as it approaches:
   opacity × `clamp((min q.z − nearPlanePx) / nearFadePx, 0, 1)`. A group child uses its group's
   box, the union of the group's drawn children.
4. **Two-tier testing.**
   - Tier A: every transform matrix matches between Python and C++ to 1e-9 (relative).
   - Tier B: rendered frames with any non-identity matrix or more than one blur sample pass on
     tolerance: per-actor SSIM ≥ 0.97 and a whole-frame shift ≤ 1 px.
   - Flat frames (every actor at the identity, one sample) must be identical. Existing v1 ports
     keep their exact parity tests unchanged. See M8.
5. **Motion-blur accumulation** happens in the colour space the compositor really uses:
   gamma-encoded premultiplied RGBA. It is **not** linear light (see conflict C2). Accumulate in
   float (reference: float64 sum of float32 samples) or 16-bit integer (native: ≥ 16 bits per
   channel; 64 samples × 255 fits). Average once, then quantise once, the same way v1 frames are
   quantised. Preview is **Off**, or **≥ 4 samples at half resolution**. Final render never uses
   half resolution.
6. **Repeater scale** is clamped: copy i is scaled by `max(0, 1 + i·scaleStep)`, so copies never
   mirror. **v2 actors rotate only around Z**: `rotationDeg` on an actor or a null is one number.
   Only the camera has pitch, yaw and roll.
7. **Pixel convention.** Pixel i spans [i, i+1), as in Skia and as v1's inclusive PIL boxes already
   imply. H maps design coordinates to design coordinates. The reference warps with
   `S · H · S⁻¹`, S = T(−½, −½), because cv2 samples at pixel centres.
8. **Flat path.** When an actor's H equals the identity to 1e-12 (after dividing by H₃₃), it is drawn
   exactly as in v1, straight into the frame. A v2 scene with a default camera and every actor at
   depth 0 is therefore identical to the same scene without the camera (tested).
9. **No camera.** A scene has zero or one camera. With none, projection is orthographic: screen =
   world x, y, and depth is ignored. A camera, if present, must be `active: true`. The proposal's
   "exactly one active camera" is kept for scenes that have one.
10. **Frame time.** The blur centre `tc` is the v1 frame time `i/fps` after cadence, not
    `(i + ½)/fps`. With one sample, a v2 frame equals the v1 frame.
11. **Shake time.** Shake runs on clip time, so it keeps moving through the stretched hold.
    Keyframes (camera, nulls, transforms, depth) run on design time, like `in`/`out`.
12. **Hold rule.** The v1 rule ("every actor static in the hold") still holds for `in`/`out`
    channels. Camera, null and transform keys **may** move in the hold. Stretching the clip slows
    them down. On a clip shorter than `hs + tail` the hold disappears and they jump from their pose
    at `hs` to their pose at `he`. `render.py validate` reports `holdMotion: true` for such scenes,
    and the UI warns when a clip is cut below its minimum.
13. **Inherited opacity** is the product of `transform.opacity` along the parent chain, each at its
    own sample time, clamped to [0, 1]. A parent's `in`/`out` fades are part of its drawing and are
    **not** inherited.
14. **Uniform scale.** A number `s` means `[s, s, 1]`, so scaling a parent never pushes its children
    in depth. Write `[sx, sy, sz]` to scale depth too.

### M2. Conflicts between the proposal and the code

| # | Proposal | Code | Resolution |
|---|---|---|---|
| C1 | Both paths use the same Skia revision and raster backend, so frames match bit for bit | The reference is PIL + numpy + OpenCV, not Skia (`render.py`). There is no Skia in Python | Exact match only on flat frames. Warped frames use tier B (decision 4) |
| C2 | Blur and luma mattes in premultiplied **linear-light** RGBA | Nothing in either renderer is linear (M0, colour space) | Accumulate in the compositor's gamma-encoded space (decision 5). A linear pipeline is gap 3 of M7, for a later version |
| C3 | `Mlocal = T(position)·T(anchor)·Rz·S·T(−anchor)` | – | Decision 1 |
| C4 | "Repeater" duplicates geometry, `count` 1–256 | The `repeat` type already exists: a load-time generator of separate actors (`scene_core.py:340–357`) | The new feature is the `repeater` **field** of an actor. `repeat` is unchanged |
| C5 | Expressions-lite as a JSON AST | Expressions are already a safe Python-syntax subset in a string (`{"expr": "…"}`), parsed by both loaders | Keep the string grammar and add `time`, `value`, `clamp`, `lerp`, `mapRange` and `noise` to it. A second grammar is refused |
| C6 | Masks and track mattes | `clipTo` / `clipRect` exist (rectangles only) | Both kept. Masks are the general case (spec only) |
| C7 | "Positive roll rotates clockwise on screen" | – (new) | Positive roll turns the **camera** clockwise, so the picture turns counter-clockwise, as in After Effects. Positive yaw looks right (the picture moves left). Positive pitch looks up. Positive actor `rotationDeg` turns the actor clockwise on screen |
| C8 | Preview blur 2 samples | – | Decision 5: Off or ≥ 4 samples at half resolution |
| C9 | Every actor has `depthPx` and a transform | Children of groups and keycaps are positioned by their group (`_parent`) | `transform`, `parent`, `depthPx` and `motionBlur` are allowed on top-level actors only. A group's children follow the group |
| C10 | The hold is static (v1) and the camera animates over the title | `validate` compared hold frames pixel for pixel | Decision 12 |
| C11 | `tc` is the frame centre | Frames are sampled at `i/fps` | Decision 10 |

### M3. File

`"version": 2`. A version 1 file that uses any key from this part is refused ("need version 2").
Version 1 files load and render exactly as before. v2 is defined for the `sprite2x` profile only;
other profiles refuse it.

```json
{
  "format": "dafin.scene-title", "version": 2,
  "motionBlur": { "enabled": true, "shutterAngleDeg": 180, "shutterPhaseDeg": 0, "samples": 8 },
  "actors": [
    { "id": "camera", "type": "camera", "active": true,
      "position": [960, 540, -1920], "anchorWorld": [960, 540, 0], "rotationDeg": [0, 0, 0],
      "focalLengthPx": 1920, "zoom": { "keys": [ {"t": 0, "v": 1.0, "ease": "smoothstep"}, {"t": 2, "v": 1.12} ] },
      "principalPointPx": [960, 540], "nearPlanePx": 1, "nearFadePx": 0,
      "shake": { "seed": 1, "rateHz": 7, "positionAmp": [0, 0, 0], "rotationAmpDeg": [0, 0, 0] } },
    { "id": "rig", "type": "null", "transform": { "anchor": [960, 540], "rotationDeg": 0, "scale": 1, "opacity": 1 } },
    { "id": "title", "type": "text", "parent": "rig", "parentTimeOffsetFrames": -3, "depthPx": 0,
      "transform": { "anchor": [480, 560], "position": [480, 560], "rotationDeg": 0, "scale": [1, 1] },
      "motionBlur": true, "…": "v1 fields" }
  ]
}
```

- **Animated values.** Any camera field, any `transform` field and `depthPx` can be a constant or a
  track: `{"keys": [{"t": seconds, "v": value, "ease": name}, …]}`. Key times are in design
  seconds and must increase strictly. The `ease` of key k shapes the segment from k to k+1. Any
  v1 ease name or `cubic-bezier(…)` is allowed, and the default is `smoothstep`. Within a
  segment, `u = clamp((t − t0)/(t1 − t0), 0, 1)` and the value is `a + (b − a)·E(u)`, per component,
  in binary64. Before the first key and after the last, the value holds.
- **`camera`**: the fields above, with those defaults. Shake fields are constants. A camera has no
  `in`/`out`, no `parent`, and cannot be a parent.
- **`null`**: `transform`, `parent`, `parentTimeOffsetFrames`. It draws nothing and has no `in`/`out`.
- **Top-level actors** (any v1 type, groups included) may add `transform` (`anchor`, `position`,
  `rotationDeg`, `scale`, `opacity`), `parent`, `parentTimeOffsetFrames`, `depthPx` and
  `motionBlur` (default true).
- Points and vectors are `[x, y]` (z = 0) or `[x, y, z]`.

### M4. Camera model and maths

- **Coordinates.** World = design px, origin top-left. +X is right, +Y is down, +Z is away from
  the camera. Actor `z = 0` is the reference plane. Column vectors. Angles are degrees in JSON and
  radians in the maths. All evaluation is binary64, and native compiles it without fast-math or
  FMA contraction.
- **Look-at basis.** `F = normalize(anchorWorld − position)`,
  `R = normalize(cross((0, 1, 0), F))`, `D = cross(F, R)`.
  - If `|F| < 1e-9` (position = anchor), the scene is refused.
  - If `| |F·(0,1,0)| − 1 | < 1e-12`, the up vector is `(0, 0, 1)`.
  - `Rlook` has columns `[R, D, F]`.
- **Camera rotation.** `Rcam = Rlook · Rz(roll) · Ry(yaw) · Rx(pitch)`, with
  `rotationDeg = [pitch, yaw, roll]` and
  - `Rx(a) = [[1,0,0],[0,c,−s],[0,s,c]]`,
  - `Ry(a) = [[c,0,s],[0,1,0],[−s,0,c]]`,
  - `Rz(a) = [[c,−s,0],[s,c,0],[0,0,1]]`.
  For the signs, see C7.
- **Shake.** In camera-local axes:
  - `shakePosition[c] = positionAmp[c]·noise(tClip, rateHz, seed, c)` for c = 0…2;
  - `shakeAngle[c] = rotationAmpDeg[c]·noise(tClip, rateHz, seed, 3 + c)`;
  - `Ceff = position + Rcam·shakePosition`;
  - `Reff = Rcam · Rz(shakeRoll) · Ry(shakeYaw) · Rx(shakePitch)`.
  With both amplitudes at zero, `Ceff = position` and `Reff = Rcam`.
- **Projection.** For a world point p: `q = Reffᵀ (p − Ceff)`, then
  - `screenX = principalX + focalLengthPx·zoom·q.x/q.z`,
  - `screenY = principalY + focalLengthPx·zoom·q.y/q.z`.
  `FOVx = 2·atan(1920 / (2·focalLengthPx·zoom))`. `focalLengthPx` and `zoom` must be > 0.
- **The actor plane as one homography.** An actor's local point `(x, y)` sits at
  `(x, y, depthPx, 1)`, so its world point is `W·(x, y, 1)` with
  `W = Mworld · [[1,0,0],[0,1,0],[0,0,depthPx],[0,0,1]]` (4×3). Then:
  - `Q = Reffᵀ · (W[0..2] − Ceff ⊗ W[3])` (3×3);
  - `K = [[f·zoom, 0, px], [0, f·zoom, py], [0, 0, 1]]`;
  - **`H = K · Q`**.
  The renderer draws the actor's flat v1 layer through H. H is compared un-normalised (tier A). In
  orthographic mode, `H = [W[0]; W[1]; (0, 0, 1)]`.
- **Default camera = identity.** At `position (960, 540, −1920)`, `anchorWorld (960, 540, 0)`,
  `f = 1920` and `zoom = 1`, a point on z = 0 projects to itself. A v2 title that only adds the
  default camera looks exactly like its v1 form.
- **Moves and presets** (2 s, smoothstep, author conventions):

  | Preset | Start → end | Parallax |
  |---|---|---|
  | Static | the defaults | – |
  | Zoom in (no parallax) | `zoom 1.00 → 1.12` | no |
  | Dolly in | `position.z −1920 → −1745.45`, zoom fixed (z = 0 grows by 1920/1745.45 = 1.1) | yes |
  | Pan right | `anchorWorld.x 960 → 1060`, lens fixed (subjects move left) | no |
  | Handheld | continuous; `rateHz 7`, `positionAmp [2, 1.5, 0]`, `rotationAmpDeg [0, 0, 0.12]`, `seed 1` | slight |

  Moving the lens sideways (position and anchor together) is a **truck**, not a pan.

### M5. Nulls, parenting and time

- `Mworld(a, t) = Mworld(parent, t + a.parentTimeOffsetFrames / timing.fps) · Mlocal(a, t)`, and
  `Mworld = Mlocal` for a root. Offsets add up along the chain (a grandparent is sampled at the sum
  of the offsets below it). Positive means the child uses a later parent pose. The child's own keys
  still evaluate at t. `timing.fps` is the design fps.
- Parent translation, rotation and scale move the child and change its geometry. There are no
  partial inherit switches in v2.
- A missing parent, a cycle, a parent inside a group and a camera as parent or child are all load
  errors. An actor is never silently detached.
- Deleting a parent that has children converts it to a null by default (UI), which keeps the
  animation and the links. "Unparent and bake" is a separate action that bakes over the whole
  scene duration.

### M6. Motion blur and noise

- **Shutter.** `shutterAngleDeg ∈ [0, 360]`, exposure `T = (angle/360)/fps` (fps = render fps).
  `shutterPhaseDeg ∈ [−180, 180]` shifts the exposure centre by `(phase/360)/fps`; positive is
  later. `samples` is an integer from 1 to 64. Presets: Off, Crisp 90°, Natural 180°, Long 270°.
  Quality presets are Preview 4 (half resolution), Normal 8 and High 16.
- **Samples.** For frame i:
  - `tc = cadence(i/fps)`;
  - `sᵢ = clamp(tc + phase/(360·fps) + (((i + 0.5)/N) − 0.5)·T, 0, clipDuration)` (hold at the
    edges, never wrap);
  - design time `timeMap(sᵢ)` for keys, channels and parenting, and clip time `sᵢ` for shake.
  Midpoint samples only: nothing adaptive or random in a final render.
- **Composite.** Each sample is the whole scene composited as v1 does (premultiplied, actor
  order). The frame is the equal-weight mean of the samples (decision 5), quantised once. An
  actor with `motionBlur: false` uses the centre time in every sample. Its matrix and channels are
  then the same in each sample, so it stays sharp while the rest blurs. With one sample the result
  equals the unblurred frame.
- **Cost.** Grows about linearly with N. Static actors (`motionBlur: false`, or keys that do not
  move) may be cached across samples.
- **Seeded noise**, exactly (uint32 arithmetic, binary64 mix; `k` is a signed cell index taken
  modulo 2³²):

  ```text
  hash01(seed, channel, k):
    x = (seed XOR ((channel+1)·0x9E3779B9 mod 2³²) XOR (uint32(k)·0x85EBCA6B mod 2³²)) mod 2³²
    x ^= x >> 16;  x = x·0x7FEB352D mod 2³²
    x ^= x >> 15;  x = x·0x846CA68B mod 2³²
    x ^= x >> 16
    return x / 4294967295.0
  noise(t, rateHz, seed, channel):
    q = t·rateHz;  k = floor(q);  u = q − k;  s = u·u·(3 − 2u)
    return 2·(hash01(seed, channel, k)·(1 − s) + hash01(seed, channel, k + 1)·s) − 1
  ```

  - Pinned values: `hash01(1,0,0) = 0.644402112031`, `hash01(1,0,1) = 0.544121920025`,
    `hash01(1,5,−1) = 0.961511146967`, `noise(0.1, 7, 1, 0) = 0.131564882996`.
  - Channels: 0–2 are position x, y, z; 3–5 are rotation x, y, z.
  - `rateHz` is the number of knots per second, not a sine frequency.
  - Seeds are explicit integers, never a string hash.

### M7. Masks and track mattes (IMPLEMENTED), expressions, repeater (SPEC ONLY)

Masks and track mattes are implemented in format v2 (`"version": 2`, profile `sprite2x` only: a `mask1x`
or v1 scene that uses them is refused). Expressions-lite and the repeater are still spec only; the
loaders do not read them. Reference: `tools/scene-ref/scene_masks.py` (+ `render.py`). Native kernel
(Qt-free): `src/core/scene/SceneMaskKernel.*`. Loader: `SceneMotion.*`. Edit API: `SceneMaskEdit.*`.
Panel logic: `SceneMaskUi.*`. UI and MCP: `docs/scene-mask-ui.md`.

**Format.** A top-level drawn actor (not a camera or a null, not a child of a group) may carry:

```json
"masks": [
  { "id": "iris", "shape": "ellipse", "mode": "add",
    "center": [960, 540], "radii": {"keys": [{"t": 0, "v": [10, 10]}, {"t": 1.6, "v": [420, 260]}]},
    "rotationDeg": 0, "feather": 30, "expansion": 0, "opacity": 1, "invert": false, "enabled": true } ],
"matte": { "source": "title", "mode": "alpha", "invert": false, "hideSource": true, "enabled": true }
```

- `shape`: `rect` (`box` [x0, y0, x1, y1]), `ellipse` (`center`, `radii`), `path` (`points`, 3 to 512,
  closed). `rect` and `ellipse` may carry `rotationDeg` about their centre. Coordinates are the
  actor's own design px (the same space its box is in), so a camera or parent that moves the layer
  moves its masks.
- Any of `box`, `center`, `radii`, `points`, `rotationDeg`, `feather` (0..1000 px), `expansion`
  (−2000..2000 px, outward positive) and `opacity` (0..1) may be a number or an array, or a
  keyframed track `{"keys": [{"t", "v", "ease"}]}` (same easing as the camera; `t` in title seconds;
  a path's keys must all have the same number of points). `mode`, `invert` and `enabled` are never
  animated. At most 32 masks per actor.
- `mode`: `add` (default), `subtract`, `intersect`; the first **enabled-or-not** mask must be `add`.
  `enabled: false` (the eye) leaves the mask in the list but out of the result.
- `matte.source` is another **top-level drawn actor or group** (never a camera, a null, itself, or a
  child inside a group; a loop is refused naming the layers). `mode` `alpha` or `luma`; `invert`;
  `hideSource` (default true: the source is not drawn itself, as in After Effects).
- Every refusal has one sentence, identical in Python and C++ (`tools/scene-ref/masks/golden/refusals.json`
  holds 21 of them, and `tst_scenemask` checks the loader against them).

**Pipeline (per mask, in output px).** flatten (an ellipse is a 256-gon, a rotated rect four corners) →
project through the actor's H (homogeneous clip at W ≥ 0.5, so a layer past the near plane cannot
fold over) → mitred expansion by `expansion` (miter limit 4; an outline that collapses or turns over
gives an empty mask) → rasterise (non-zero winding; exact coverage in x, 8 sub-scanlines in y) →
Gaussian feather, σ = feather / 2, radius ⌈3σ⌉, border clamped → invert (`1 − c`). Masks fold in
list order with their `opacity` o: the first enabled mask seeds the accumulator `acc = c·o` whatever
its mode says; then `add`: `acc + c·o − acc·c·o`; `subtract`: `acc·(1 − c·o)`; `intersect`:
`acc·(1 − o + o·c)`. No enabled mask means the actor is not cut. The target's premultiplied RGBA is
multiplied by the combined plane.

**Matte.** `alpha`: the source's alpha. `luma`: `alpha·(0.2126R + 0.7152G + 0.0722B)` of the
unpremultiplied source colour (zero alpha gives zero), on the gamma-encoded values of the compositor
(C2), so a Rec.709-weighted luma, not linear luminance. `invert`: `1 − m`. The source is painted as an
isolated unit (its own masks and matte apply first) **at the same sub-frame sample time** as the
target, so motion blur lines up; with several samples each sample is cut and then averaged. The
target's RGBA is multiplied by the matte. A source with `hideSource` is not composed on its own.

**Isolation.** An actor with masks, a matte, or one a matte reads is painted as one isolated unit
(its members drawn under its H on a transparent layer, then cut, then composed over). Every other
actor keeps the exact old path, so scenes without masks render bit for bit as before.

**Decisions** (each one is a choice the creator can overrule):
1. A mask is evaluated at the owning actor's own sample time (its `motionBlur: false` opt-out keeps the
   centre time), so masks blur with their layer.
2. Feather is in output px, and with a scaled preview the painter scales feather and expansion with
   the canvas, so the preview matches the final.
3. Preview blur with masks or mattes renders the samples at full size (no half-size shortcut), because
   the planes are built at the layer's own size.
4. A matte's source must be a top-level actor or a group; nesting a matte source inside a group is
   refused rather than guessed at.
5. Matte and mask live on the actor (not a separate layer type), so the existing layer list, undo and
   parenting keep working.
6. Not in this step (still gap 2 of the list below): blend modes between layers, matte order across
   groups of groups, precomps.

- **Expressions-lite.** The v1 string grammar plus (spec only):
  - inputs: `time`, `value` (the animated value), and numeric properties by actor-id path;
  - functions: `clamp`, `lerp`, `mapRange` and the seeded `noise` above.
  The order is keys → expression → constraints → parenting/projection. Dependency cycles and
  non-finite results are errors. Nothing is ever executed as script.
- **Repeater** (`repeater` field, C4; spec only). `count` is 1–256. Copy i applies
  `T(anchor)·T(i·positionStep)·Rz(i·rotationStep)·S(max(0, 1 + i·scaleStep))·T(−anchor)` after the
  actor's own local geometry. Its opacity is `clamp(baseOpacity·(1 + i·opacityStep), 0, 1)`.
  Copies are painted in ascending index order.

Five gaps to close for a professional feel (unchanged from the proposal):
1. a graph editor with Bézier temporal easing and editable spatial paths;
2. a real compositing graph: precomps, blend modes, matte order and isolation;
3. one colour and alpha rule end to end (linear-light accumulation, premultiplied alpha, export
   profile);
4. production typography: shaping fallback, wrapping, text on a path, tracking/leading,
   title-safe guides;
5. depth beyond parallax: focus distance and an optional depth of field, behind a quality switch.

### M8. Testing

`tools/scene-ref/motion/` has seven scenes (2 s, 25 fps, the same plate, title, subtitle and bar):

| Scene | What it covers | Golden frames |
|---|---|---|
| `01_zoom_in` | the Zoom in preset | 0 (exact), 13, 25, 49 |
| `02_dolly_in` | the Dolly in preset, plate at `depthPx 400` | 0, 13, 25, 49 |
| `03_pan_right` | the Pan right preset | 0 (exact), 13, 25, 49 |
| `04_handheld` | the Handheld preset (seeded shake) | 0, 13, 25, 49 |
| `05_parallax` | a truck right with the plate at depth 900 and the bar at −400 | 0, 13, 25, 49 |
| `06_parent_chain` | null `rig` → null `arm` (offset −5 frames, opacity) → `title` → `subtitle` / `bar` (rotation and scale on the children) | 0 (exact), 13, 25, 49 |
| `07_blur_fast` | a puck crossing 1360 px in 0.5 s, 180°, 8 samples; the title opts out | 0, 10, 13, 18 |

- **Tier A: matrices.** `motion/golden/matrices.json` records, for every frame of every scene,
  every sample's design and shake time, every drawn actor's H (9 numbers, row-major,
  un-normalised; `null` when hidden) and opacity factor, and every null's `Mworld` (16 numbers)
  and opacity. The native mirror writes the same JSON. `compare.py motion check --test-matrices
  native.json` requires `|a − b| ≤ 1e-9·max(1, |a|)` on every number.
- **Tier B: frames.** `motion/golden/<scene>/NNNN.png` are straight-alpha frames.
  `compare.py motion check --test-frames dir/` reads `dir/<scene>/NNNN.png`.
  - A frame with one sample where every H is the identity must be identical.
  - Any other frame passes when the SSIM (luma over the BASE matte) of each actor's region is
    ≥ 0.97, and so is the SSIM of the whole visible area, and the whole-frame phase-correlation
    shift is ≤ 1 px. An actor's region is its rest box through every sample's H, plus 20 px.
  - A shift above 0.25 px is flagged `shift-warn`.
- **Calibration** (reference against deliberate errors; frame in brackets):

  | Case | min SSIM | shift px | Result |
  |---|---|---|---|
  | faithful (all 28 frames) | 1.0000 | 0 | pass |
  | bicubic warp instead of bilinear (parallax 25 / handheld 13 / blur 13) | 0.9997 / 0.9962 / 0.9989 | ≤ 0.02 | pass (an implementation choice) |
  | whole frame shifted 1 px | 0.8795 | 1.00 | fail |
  | zoom end 1.13 instead of 1.12 (zoom 49) | 0.7161 | 0.22 | fail |
  | plate depth 700 instead of 900 (parallax 25) | 0.9409 | 0 | fail |
  | parent offset 0 instead of −5 (chain 13) | 0.6600 | 1.46 | fail |
  | blur off / 4 samples / phase +90° instead of 8 samples (blur 13) | 0.8432 / 0.8791 / 0.8102 | 0 | fail |
  | half-pixel convention error, H shifted by ½ px (zoom 49) | 0.9394 | 0.41 | fail, shift-warn |
  | shake seed 2 instead of 1 (handheld 13) | 0.9847 | 0.11 | **pass**: a 2 px shake is inside the raster tolerance. Only tier A catches a wrong seed |

  This is why both tiers are needed. Tier B accepts honest raster differences (bilinear against
  Skia's sampling, vectors drawn under the matrix against a warped layer). Tier A catches any
  wrong number, however small its pixel effect.
- Flat v1 ports keep `test_parity.py` and the native SSIM ≥ 0.97 / ≤ 0.5 px gate unchanged.
  `test_scene_ref.py` checks that adding a default camera to a flat scene changes no pixel.

#### M8b. Masks and mattes tests

`tools/scene-ref/masks/` has five scenes (2 s, 25 fps, canvas 1920×1080, built by `build_scenes.py`):

| Scene | What it covers | Golden frames |
|---|---|---|
| `01_iris_feather` | animated ellipse, feather and expansion keys | 0, 12, 25, 49 |
| `02_combine_modes` | add, subtract, intersect and a rotated rect, a path, on three layers | 0, 13, 25, 49 |
| `03_matte_modes` | alpha, inverted alpha, luma, inverted luma, from a layer and from a group | 0, 25 |
| `04_matte_camera_blur` | a group matte, a dolly and 8-sample motion blur (same sub-frame time) | 0, 13, 25, 49 |
| `05_mask_perspective` | masks under a perspective H (camera yaw) | 0, 13, 25, 49 |

- **Tier A** (`golden/contract.json`, `golden/params.json`, `golden/refusals.json`): projected outline of every
  enabled mask (1e-9 relative), plane sums (1e-7), the evaluated mask numbers of every sample and the
  homographies, and the refusal sentences. `compare.py masks check [--test-contract native.json]`;
  natively `tst_scenemask` (loader numbers → kernel → outlines and sums) and `test_mask_kernel.py`
  (the kernel built with g++ `-ffp-contract=off` against the reference, 1e-9).
- **Tier B** (`golden/<scene>/NNNN.png`, straight alpha): SSIM ≥ 0.97 and centroid shift ≤ 1 px, the same
  gate as the motion goldens. `compare.py masks check [--test-frames dir/]`; natively
  `tst_scenetitle` `maskFramesMatchReference` (needs Skia: IMPLEMENTED_UNTESTED here).

### M9. Native mirror (branch day14-mg-engine)

1. The loader accepts version 2 (`SceneTitle.cpp:1697`), reads the M3 keys and refuses what
   `scene_motion.check_scene` refuses, with the same messages where practical.
2. A pure evaluator (tracks, `Mlocal`, `Mworld`, camera basis, H, near plane, sample times, the
   noise) in `core/scene`, binary64, without fast-math or FMA contraction. It dumps the
   `matrices.json` layout behind `--render-scene … --motion-matrices out.json`.
3. Drawing: the actor's flat v1 drawing (sprite, shape or line) under `SkCanvas::concat(H)`
   (perspective `SkMatrix`), with linear sampling and no mipmaps. Identity H keeps the exact v1
   path.
4. Blur: N samples into a ≥ 16-bit (or F16) premultiplied accumulator, averaged and quantised
   once. Preview is Off or ≥ 4 samples at half resolution.
5. CI: `tst_scenetitle` runs tier A on all seven scenes and tier B on the golden frames.

Where it is:

| Step | Where | Notes |
|---|---|---|
| 1 Loader | `SceneTitle.cpp` (`loadScene`: versions 1…2, `camera`/`null` types, `m_motionJson`), `SceneMotion.cpp` (`buildRig`) | Same refusals and messages as `check_scene`; also refuses shapes the reference would only trip on later (an anchor given as a number, keys mixing numbers and arrays, `shake.positionAmp` not 3 numbers) |
| 2 Evaluator | `SceneMotion.{h,cpp}` (`Track`, `localMatrix`, `world`, `cameraAt`, `project`, `sampleTimes`, `plan`, `frameMatrices`, `hash01`, `noise`) | `-ffp-contract=off -fno-fast-math` on the file (CMake), pragmas for clang/MSVC. Same multiplication order as the reference |
| 3 Drawing | `ScenePainter.cpp` (`drawPlanned`, `paintMotion`) | H is normalised by H33 and handed to Skia as floats (tier B) |
| 4 Blur | `ScenePainter.cpp` (`paintMotion`) | Each sample is 8-bit premultiplied, summed in 32 bits, averaged once (rounded). Actors identical in every sample below/above every moving actor are drawn once, straight onto the canvas (exact: "over" is linear in its destination). Preview: the scene's samples ≥ 4 → 4 at half size; 2–3 → its own count at full size. Live playback and scrubbing: Off |
| 5 Tests | `tests/tst_scenemotion.cpp` (core, any build), `tests/tst_scenetitle.cpp` (`motionMatricesMatchReference`, `motionFramesMatchReference`, `motionFlatFramesAreIdentical`, `motionPreviewBlurKeepsTheFrame`) | Tier B's shift is an alpha-weighted centroid in C++ (compare.py uses phase correlation, same 1 px gate). `tst_scenemotion` takes the reference's rest boxes (`tests/data/scene-motion/rest_boxes.json`); `tst_scenetitle` the painter's (ink boxes, not sprite boxes: they only matter for the near plane, which no golden scene reaches) |
| CLI | `dafin --render-scene … --motion-blur final\|off\|preview --motion-matrices native.json` | One scene per run, merged by file stem; then `compare.py motion check --test-matrices native.json --test-frames dir/` |
| API | `core/scene/SceneMotionEdit.h` (addCamera with the 5 presets, addNull, setKeyframe, removeKeyframe, setValue, setParent, setShutter, setActorMotionBlur, setDepth, convertToNull); `AppController::scene*` (one undo step each) | For the UI and MCP; no UI or MCP tool yet. MCP's existing `add_camera` is the timeline's 3D camera: name the scene tools apart (e.g. `scene_title_add_camera`) |

Native-only behaviour, not in the reference: a v2 scene asked for by design time alone (library
cards, hover previews: `makeScenePainter(renderer, designT, …)`) draws with clip time = design time
and no blur.

### M10. Motion expressions (IMPLEMENTED; branch `day14-mg-expressions`)

Version 2 files may carry a top-level array `motionFx` of **modifiers** on the animated properties of M3 (a
`version: 1` file with `motionFx` is refused: `motionFx needs "version": 2`). A scene without `motionFx` is
read, evaluated and drawn exactly as before. Reference: `tools/scene-ref/scene_fx.py`; native:
`src/core/scene/SceneFx.{h,cpp}`. Binary64 everywhere, no FMA contraction (`-ffp-contract=off`), so the two
agree to 1e-9 relative (tier A).

**Decision, flagged:** K1 (the authority) wants `expr` strings in the v1 grammar; the original spec wanted a "JSON AST
whitelist". Both are accepted: an `expr` is a string in a subset of the v1 grammar, **or** the same tree as JSON
(`{"op": "+", "args": [...]}`, `{"fn": "clamp", "args": [...]}`, `{"var": "time"}`, `{"prop": "title.transform.position.x"}`,
numbers as numbers). `describe_scene` and `list_scene_motion` return the JSON tree. The sliders (wiggle, loop,
link, time offset) are typed modifiers, not expressions.

```json
"motionFx": [
  {"id": "w1", "type": "wiggle",     "target": "title.transform.position", "freqHz": 3, "amp": [8, 8], "seed": 2},
  {"id": "l1", "type": "loop",       "target": "bar.transform.scale", "mode": "pingpong"},
  {"id": "k1", "type": "link",       "target": "subtitle.transform.opacity", "source": "bar.transform.scale.x", "scale": 0.5, "offset": 0.25, "mode": "replace"},
  {"id": "t1", "type": "timeOffset", "target": "subtitle.transform.position", "seconds": -0.2},
  {"id": "e1", "type": "expr",       "target": "plate.transform.scale", "expr": "value + 0.05 * sin(time * 4)"}
]
```

Every item has `id` (unique), `type`, `target` and optionally `enabled` (default true; a disabled item is ignored by
everything, including the dependency graph).

| type | fields | meaning |
|---|---|---|
| `wiggle` | `freqHz` (0 < f <= 120, default 2), `amp` (number, or one per component; abs <= 1e6), `seed` (uint32, default 1) | adds `amp * noise(t, freqHz, seed, channel)` (the M6 noise, in -1..1) to each component, so it never strays more than `amp` |
| `loop` | `mode`: `cycle` (default), `pingpong`, `offset` | after the last key the keys play again; `offset` adds each finished round's change (last key minus first key). Needs two or more keys; whole property only |
| `link` | `source` (a property path, a component allowed), `scale` (default 1), `offset` (default 0), `mode`: `replace` (default) or `add` | `value = source * scale + offset` (`add`: plus the property's own value) |
| `timeOffset` | `seconds` (abs <= 3600) | the keys are read at `t + seconds`: negative starts later (a delay), positive earlier; whole property only |
| `expr` | `expr` (string or JSON tree) | the property's value is the expression's result |

**Targets** are `<actor>.transform.{anchor, position, rotationDeg, scale, opacity}`, `<actor>.depthPx` (top-level
actors, longest actor-id prefix wins) and `camera.{position, anchorWorld, rotationDeg, focalLengthPx, zoom,
principalPointPx, nearPlanePx, nearFadePx}`. A vector may end in `.x`, `.y` or `.z` for one component (wiggle, link,
expr only). Masks and the camera shake are not addressable.

**Expressions** have no scripting and no eval. The whitelist is: numbers, `time` (design seconds), `value` (the property
before this item), `index` (the component), `+ - * /` and unary minus, `min`, `max`, `clamp(x, lo, hi)`, `lerp(a, b, t)`,
`mapRange(x, inLo, inHi, outLo, outHi)`, `sin`, `cos` (radians), `noise(t, rateHz, seed, channel)` and `prop("path")` (a
scalar property or one component, read at the same time). At most 400 characters, depth 24.

**Evaluation order** of one property at design time t: (1) time stage: `timeOffset`, then `loop`; (2) the keyframes (or
the constant), with the eases of M3 plus `overshoot` (goes a little past, settles) and `bounce`; (3) value stage in list
order: `wiggle`, `link`, `expr`; (4) constraints: every result must be a finite number, then the camera checks (zoom,
focal length, position differs from the anchor) run on the resolved values; (5) parenting and projection read the
resolved values. At most 64 items, 8 per property.

**Dependency graph.** Links and `prop()` reads form a graph over properties. A cycle is refused with its chain
(`motionFx: dependency cycle a -> b -> a`); an item that reads a disabled one is fine. At load, every result is
checked at every frame time and every key time: a NaN, an infinity or a division by zero there refuses the scene
(`... gives a division by zero at t=0.4 s (finite numbers only)`). **Between** those times the native and reference
evaluators fall back to the plain keyframe value and count it (`FxChain::hits`), so a stray frame cannot crash a render.

**Time.** Modifiers use *design* time, like keys, so a wiggle pauses in a stretched hold (open point below).

**Tests.** Tier A: `compare.py fx check` (values at every frame time and a third of a frame later, every matrix) and
`tst_scenefx` (same numbers natively, 64 refusal sentences equal to the reference's). Tier B: golden frames 0, 13, 25, 49
of six scenes (`tools/scene-ref/fx/`), SSIM >= 0.97, <= 1 px centroid shift (`compare.py fx check --test-frames`; native
frames need Skia: IMPLEMENTED_UNTESTED). Analytic checks: `tools/scene-ref/test_scene_fx.py`.

Open points: sin and cos are radians (the file has degrees elsewhere); `noise()` keeps the M6 knots-per-second meaning;
masks and the shake have no `target`; actors inside a group have no `target`; a stretched hold does not keep wiggling.
## Shapes and operators (v2)

Version 2 also carries the **path actor** and three operators on it: Offset Path, Merge Paths and
Repeater (the spec's section 5 repeater, now implemented). It reuses nothing of `route`/`line`
(polyline traced by `progress`, cv2 widths): a path has Bézier nodes, caps, joins, dashes, trim, an
optional fill and operators. Reference: `tools/scene-ref/scene_shapes.py`. Native:
`core/scene/SceneShapes.*` (geometry, binary64, no Skia) and `engine/render2d/scene/ScenePathDraw.*`
(Skia strokes and SkPathOps). A version 1 file that uses a path actor or `operators` is refused
("need version 2"). Like the rest of v2 it is defined for the `sprite2x` profile only.

| Part | Status |
|---|---|
| This part of the spec | written |
| Reference: path actor, trim/draw-on, caps, joins, dashes, Offset Path, Merge Paths, nested Repeater (`scene_shapes.py`) | IMPLEMENTED, self-tested (`test_shapes.py`, 24 tests) |
| Golden geometry (tier A) and frames (tier B), 6 scenes (`tools/scene-ref/shapes/`) | IMPLEMENTED |
| Native geometry mirror (`SceneShapes.cpp`) | compared with the golden geometry to 1e-9 against a test-only Qt stand-in (`shapes/standin/build.sh`: 35 actor-times, 0 failures; a planted rotation error fails it). `tst_sceneshapes` itself: written, NOT RUN (no Qt in the sandbox) |
| Native drawing (`ScenePathDraw.cpp`, `ScenePainter.cpp` dispatch) | IMPLEMENTED_UNTESTED: `ScenePathDraw.cpp` passes `-fsyntax-only` against Skia m148 headers; `ScenePainter.cpp` not compiled here; no pixel has been drawn natively |

### P1. The actor

```json
{ "id": "swoosh", "type": "path", "closed": false,
  "nodes": [ {"p": [300, 760], "out": [140, -260]}, {"p": [760, 360], "in": [-160, 160]} ],
  "fill": "AQUA",
  "stroke": { "color": "WHITE", "width": 12, "cap": "round", "join": "round", "miterLimit": 4,
              "dash": [1, 26], "dashOffset": 0 },
  "trim": { "start": 0, "end": 1, "offset": 0 },
  "operators": [ {"type": "offsetPath", "amount": 12, "join": "miter"},
                 {"type": "repeater", "count": 8, "rotationStepDeg": 45} ],
  "in": { "start": 0.2, "dur": 1.2, "from": {"progress": 0, "opacity": 1} } }
```

- **Nodes.** `{"p": [x, y], "in": [dx, dy], "out": [dx, dy]}`, handles relative to the node, default
  `[0, 0]`. `points: [[x, y], ...]` is nodes with no handles. `contours: [ {nodes|points, closed,
  mode}, ... ]` is a compound path; a plain actor is one contour. At least two nodes (three when
  closed).
- **Flattening.** A segment is a straight line when both of its handles are zero, otherwise a cubic
  with **24** uniform steps in t (the end point of each step is kept; the start point once). A closed
  contour does not repeat its first point. Consecutive points closer than 1e-12 are dropped.
  This is part of the contract: both sides flatten the same way, so every number below matches.
- **Stroke.** `cap` butt | round | square, `join` miter | round | bevel, `miterLimit` ≥ 1 (miter
  length over width, as Skia), `width` ≥ 0. No `stroke` means no outline. `fill` (colour) fills
  closed contours **even-odd**, so overlapping contours cut holes; no `fill` means no fill.
- **Trim / draw-on.** `trim.start|end|offset` are fractions of each contour's length (numbers or
  `{"keys": ...}` tracks, like camera values). The window is `[start, end]` (swapped when start >
  end), whose end moves from start to end with the actor's `progress` channel, so
  `"in": {"from": {"progress": 0, "opacity": 1}}` is a draw-on. On an open contour the window clamps to
  [0, 1] and `offset` is ignored; on a closed one it wraps (the offset moves the window round the
  loop) and the contour stays closed when the window covers all of it. Each contour is trimmed on its
  own.
- **Dashes.** `dash: [on, off, ...]` in px (an odd count is repeated), `dashOffset` shifts the
  pattern (a track is allowed), starting at the first point of each (trimmed) contour. Every dash is
  an open polyline with its own caps. A zero-length dash is dropped (use 1 px with round caps for
  dots). More than 20000 dashes is an error.
- **Opacity** is the actor's `opacity` channel times the copy's.

### P2. Operators

`operators` is an ordered list. Geometry operators run first, in the order written; **repeaters
must come last**.

- **`offsetPath`** `{amount, join, miterLimit}`: grows (positive) or shrinks (negative) each
  **closed** contour, whatever its winding. Outer corners follow `join` (miter, falling back to
  bevel past the limit; round arcs in steps of π/16; bevel); inner corners are the intersection of the
  offset edges. There is no self-intersection cleanup (as After Effects): a large negative amount can
  cross over itself. `amount` may be a track.
- **`mergePaths`**: combines the contours of a compound path in order with their `mode` (`add` =
  union, `subtract`, `intersect`, `exclude` = XOR); the first must be `add`; modes other than `add`
  need a `mergePaths`. Each contour is a closed even-odd shape. The result is one set of outlines
  that the fill, trim, dashes and stroke then use. Native: Skia's SkPathOps (exact). Reference: the
  masks are combined on a 4× grid and the outline is traced with OpenCV, so merged outlines agree to
  about a quarter pixel: **tier B only**.
- **`repeater`** `{count 1..256, anchor, positionStep, rotationStepDeg, scaleStep, opacityStep}`: copy
  i = 0 … count−1 draws the whole result with
  `T(anchor)·T(i·positionStep)·Rz(i·rotationStepDeg)·S(max(0, 1 + i·scaleStep))·T(−anchor)` and
  opacity `clamp(base·(1 + i·opacityStep), 0, 1)`, ascending (copy 0 first, so later copies paint
  over it). `anchor` defaults to the centre of the geometry's bounds. The scale never goes below 0, so
  copies never mirror. Steps may be tracks. **Repeaters nest**: a second one repeats the whole output
  of the first (a row, then rows); copies are painted by the last repeater's index, then the
  first's; the product of the counts is at most 256. This is how the Grid preset makes a 2-D grid.
  (The older `repeat` actor, a load-time generator of separate actors, is unchanged.)

Refusals (same words in both loaders where practical): version 1; unknown operator; `count` not an
integer in 1..256; more than 256 copies in all; a repeater followed by another operator; `offsetPath` or
`mergePaths` on an open contour; first contour not `add`; modes without `mergePaths`; fewer than two
(three, closed) nodes; unknown cap/join/mode; `operators` on a non-path actor.

### P3. Pixels and tests

- **Tier A** (`tools/scene-ref/shapes/golden/geometry.json`): per golden actor and time, the
  flattened, trimmed, dashed and offset polylines and every copy's `A` (2×2, row-major), `t` and
  opacity, plus the `progress` and `opacity` channels, to 1e-9 relative. `test_shapes.py` (reference),
  `shapes/standin/build.sh` and `tests/tst_sceneshapes.cpp` (native; the latter also takes the channels
  from the native loader). Merge Paths outlines are not listed (tier B).
- **Tier B** (`shapes/golden/<scene>/NNNN.png`): reference frames. The reference rasteriser samples
  4×4 per pixel with the even-odd or non-zero rule; native draws with Skia. The gate is the v2 one:
  per-actor SSIM ≥ 0.97 and a whole-frame shift ≤ 1 px (`tst_scenetitle` rows to add on a machine
  with Skia: NOT yet run).
- Scenes (2 s, 25 fps; golden frames in brackets): `01_pen_drawon` (draw-on, caps, joins, dashes, trim
  offset; 0, 10, 25, 49), `02_radial_burst` (0, 10, 25), `03_grid` (0, 25), `04_trail` (0, 25),
  `05_ripple` (animated `scaleStep`; 0, 25, 49), `06_offset_merge` (animated offset, miter and round,
  Merge Paths with subtract and exclude; 0, 25, 49). Scenes 02–05 are the editor's four presets.

### P4. Not done here

Text on path (not cheap: it needs per-glyph placement along an arc-length parameterisation of a path
under the text engine's sprite pipeline; left open), Lottie shape import (see the audit below), a
second dash origin for closed contours (they are walked as open ones), stroke-aware Offset Path of
open contours, expressions on the new fields (tracks only), and per-copy blend modes.

### P5. Audit before this work (origin/dafin-edition c5b4643 + K1 + K2)

| Item | Status | Where |
|---|---|---|
| The shape library (stickers panel) | EXISTS: 28 `ShapeKind`s, 33 catalogue entries (circle/ellipse and square/rectangle share kinds), as `ShapeStyle` on a `ClipType::Shape` clip. Not scene actors | `core/shapes/ShapeStyle.h:16`, `ShapeStyle.cpp:75`, `ShapePath.cpp` |
| Stroke trim (write-on) | EXISTS for shape clips and text layers: `trimStart` / `trimEnd` via `SkTrimPathEffect`. MISSING on scene actors | `engine/render2d/skia/SkiaShading.cpp:114` |
| Dashes, caps, joins | EXISTS for shape clips (`strokeDashIntervals`, `applyStrokeJoin`). Scene `line`/`route` have cv2 round ends only | `SkiaShading.cpp:95,116` |
| Line / route / path actor in scenes | PARTIAL: `line`, `route` (polyline, `progress`). No Bézier, no caps/dashes, no fill | `core/scene/SceneTitle.cpp:1259,1288` |
| Repeater | PARTIAL: `repeat` (load-time generator of separate actors, v1); the `repeater` field was SPEC ONLY | `scene_core.py:340-357` |
| Offset Path | MISSING | – |
| Merge Paths | MISSING (SkPathOps is in the Skia build, unused) | – |
| Pen tool on the preview | MISSING (the mask editor has its own point editing) | – |
| Text on path | MISSING | – |
| Lottie shape import | PARTIAL: Lottie plays through Skottie (`engine/render2d/vector/VectorClipRenderer.cpp`), shapes are never converted to scene actors | `SkiaVectorResources.cpp` |
| MCP `describe_scene` / `render_frame` | MISSING under those names. The server is `catalog` / `toolbox` / `inspect` / `apply` over ops; no scene-title op existed. `tools/renderframe.cpp` is a CLI | `app/mcp/tools/McpCatalog.cpp` |

### References

- Skia `SkCanvas::concat` and `SkMatrix` (perspective): https://api.skia.org/classSkCanvas.html,
  https://api.skia.org/classSkMatrix.html
- Adobe camera terms (position, zoom, focal length, point of interest):
  https://helpx.adobe.com/after-effects/desktop/work-with-layers/camera-layer/cameras-lights-points-interest.html
- Adobe composition motion-blur controls:
  https://helpx.adobe.com/after-effects/desktop/animate-in-after-effects/assorted-animation-tools/assorted-animation-tools.html
- ITU-R BT.709-6 (luma coefficients): https://www.itu.int/dms_pubrec/itu-r/rec/bt/r-rec-bt.709-6-201506-i!!pdf-e.pdf#page=6
