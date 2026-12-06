# The recipes, built from Dafin clips

All times are seconds on the 8 s loop (move 0–2.2, hold 2.2–6.6, return 6.6–8). Colours are roles: **ground**, **surface**, **ink**, **muted**, **accent**, **second accent**; take each from the user's brand. Swap demo words for the user's real ones.

Building blocks used throughout:
- **Shapes** (`add_shape`): `rounded-rectangle`, `rectangle`, `circle`/`ellipse`, `triangle`, `arrow` … Keyable `shape.cornerRadius` and layer fields `shape.layer.<id>.<opacity|width|trimStart|trimEnd|dashOffset|color.r…>`. A stroke with `dash:"dash"` is a ghost or a guide.
- **Text** (`add_text`), its layers, and In/Out/Loop presets with `unit`, `stagger`, `order` (`forward`, `backward`, `centerOut`, `random`), `ease`.
- **Transform keys**: `x`, `y`, `width`, `height`, `rotation`, `opacity`, `anchorX/Y`, 3D `rotationX/Y`, `z`, `perspective`.
- **Masks**: `set_mask` (shapes: rectangle, ellipse, star, heart, bars, freeform, media, matte; no rounded rectangle) then key `mask.x|y|w|h|feather`. Mask `x`/`y` are the centre: for a left-to-right wipe key `mask.w` and `mask.x` together (`x = left + w/2`).
- **Geometry**: clip `x`/`y` are the top-left corner and `width`/`height` grow from there; the anchor is only the rotation pivot. To grow from the centre key `x = cx − w/2`, `y = cy − h/2` too; to grow up from a baseline key `y = baseline − height`.
- **Ids**: effects and transitions by catalogue id (`list_effects({q})`, `list_transitions({q})`), not folder name.
- **Groups**: `make_transform_layer` to move several tracks as one; `select_clips` then `make_composite` when a group needs its own effects or a true group fade.

Where a recipe needs path morphing, hundreds of particles or text that counts, Dafin has no direct tool: the recipe says what to do instead.

## Interfaces

**01 Button → player.** One `rounded-rectangle` is the button and becomes the player: key its `x`, `y`, `width`, `height` and `shape.cornerRadius` (pill radius down to a small card radius) across 0–2.2 with `cubicInOut`. The "Preview" text fades out in the first quarter; the player contents (thumbnail as an image clip masked to the card, title, time readout, progress bar) fade in over the second half. The play triangle moves to the card centre and grows; a dark disc grows behind it. Ghost: a copy of the starting pill with only a dashed stroke at low opacity stays put. Through the hold the progress bar's `width` creeps and the readout steps (hold keys). Play-to-pause: Dafin cannot morph one path into another; cross-fade the two icons over 3–4 frames at the same spot, or use a Lottie with a shape morph (`add_lottie`).

**02 Search → results.** A short pill widens to full width early; the query types in from about 0.75 with the `typewriter` In preset (`unit:"character"`); three result cards (shape + text, each a transform layer or composite) rise 14 px into place from 1.1, a beat apart. Return: results leave first, then the bar shrinks.

**03 Card → workspace.** A small card grows from its own corner into a window: key `width`/`height` (and `x`/`y` unless that corner is the top-left one) across 0–1.4. The card's own text fades out in the first fifth; the window's contents appear only past halfway. The card title is the same text clip travelling into the title bar (`x`, `y`, `text.pixelSize`). Dashed guide lines from corner to corner draw on with `trimEnd`. Ghost of the closed card at the origin.

**04 Tabs → panels.** The selection pill stretches: key its leading edge first and the trailing edge a beat later (in practice `x` and `width` keyed so it grows long, then short as it lands). Tab label colours follow the pill's position (key `text.layer.fill.color.*`). From 0.9 the panel header and rows slide 14–16 px sideways while fading, top row first.

## Data and lists

**05 Chart morph.** Bars are `rectangle` shapes standing on one baseline; heights come from the exact values, scaled to the plot area (key `y = baseline − height` with `height`). Early, each bar slims to a hairline about its centre (`width` with `x` keyed to keep the centre), left to right, a beat apart. The line is an SVG (`add_svg`) through the same bar tops, revealed left to right by keying a rectangular mask's `mask.w` and `mask.x` together from 0.84 with `cubicInOut`. Each point is a small circle that pops in about its centre (`width`/`height` from near 0 with `x`/`y` keyed to match, `backOut`) as the wipe reaches it; the last point in the accent colour gets a value tag that rises at 1.5. Gridlines, title and axis never move. "Illustrative data" stays on screen for sample numbers.

**06 Dashboard zoom.** Four accent corner brackets snap around the chosen tile in the first 0.9 s (small shapes, `backOut`). The rest of the dashboard dims (`opacity`, or a ground-coloured rectangle fading to 0.6 above it). From 0.7 the tile scales forward **from its real position and size** to the big card; card contents fade in over the second half; dashed guides join tile corners to card corners.

**07 Spring stack.** Three cards (each a composite or a transform-layer group), stacked at one angle, fan out to three angles (set each card's anchor where it should pivot). Each card's `rotation` gets its own "damping": back card `cubicOut`, middle `backOut`, top card `elasticOut` with a long `period`, so the top one overshoots and settles by about 1.8. The top card leads; the others follow 0.05 and 0.1 s later. A dashed ghost shows the top card's resting angle. Return: all three ease back with no overshoot (`cubicInOut`).

**08 Magnetic dock.** Seven icons whose size follows a bell curve of their distance from a moving cursor. Work the sizes out per sample time (every 2–3 frames), write `width`/`height` keys for each icon at those times with `linear` between, and key the dock background's `width` so it grows around the cursor. A label sits over the largest icon. This is many keys; keep the samples sparse and check smoothness with `frames`.

## Type

**09 Masked type.** A big word drawn as outline only (stroke layer, no fill). Above it the same word with an artwork fill (a `texture` paint, or an image clip masked to the text by putting the word in a composite with the artwork). Reveal the filled copy bottom to top over the first 1.35 s by keying its mask `mask.y`/`mask.h`; a thin accent line marks the edge as it climbs. The second line rises from behind a hard mask edge from about 0.95, not a fade.

**10 Elastic type.** `set_text_animation` In with the `squash` preset (`stretch` up to 400 %), `unit:"character"`, `order:"centerOut"`, a small `stagger`, so the stretch starts at the middle letter and spreads outwards. Accent rules work on words, not letters, so a single accent letter needs its own text clip placed over the word. The baseline never moves. A small readout can count a width value down with hold keys on stepped text clips.

**11 Text → layout.** The headline is split into two text clips that travel to their places and grow (`x`, `y`, `text.pixelSize`); the second half drops first, then slides, so the halves never share a line. Then in reading order: the kicker fades in at 1.0, the image wipes open left to right from 1.05 (`mask.w` with `mask.x`), the body lines draw on from 1.1 (thin rectangles growing `width` from their left edge), the quote card rises last at 1.2.

**12 Image reveal.** Seven dark vertical `rectangle` slats over the image, each narrowing to its own centre line (`width` to 0 with `x` keyed to `cx − w/2`), left to right a beat apart, the last gone by 1.7; a faint light stroke on each slat's edge sells them as objects. A label pill fades in from 1.05. Quicker native alternative: the `linear_blinds` or `chatgpt.tr.typebar-shutter-rows` transition from a ground-coloured clip.

## Systems

**13 Perspective shift.** Three flat layers pull apart in depth towards one vanishing point. Make each a 3D layer (`layer3d`), give all three the same `perspective` and anchor, then key `z` and `rotationY` back to front, a beat apart. For a truly shared viewpoint use the scene camera (`add_camera`, then `camera_move`) instead of per-clip perspective. In the hold, drift the camera or the anchor slightly so the stack breathes. Each layer keeps real content.

**14 Glass focus.** A report card, blurred (`gaussian_blur`). Above it a sharp copy at 1.1× inside a rectangle mask with some `feather` (the lens; there is no rounded-rectangle mask) whose `mask.y` steps from row to row on eased keys; a light `chromatic_aberration` on the sharp copy gives the glass fringe; a rounded-rectangle with two stroke layers draws the rim and a highlight. Through the hold the lens travels down and back.

**15 Flowing paths.** Five labelled pills joined by curved SVG connectors. Pulses are small accent circles moved along each curve by `x`/`y` keys sampled every 2–3 frames (`linear` between). A connector lights as its pulse passes: reveal a bright copy of the curve with a mask wipe, or key its `vector.svg.<id>.opacity`. On arrival the node answers with a ring (an ellipse stroke growing `width`/`height` about its centre, `x`/`y` keyed to match, while fading). A second wave around 3.6 keeps the hold alive.

**16 Particle logo.** Hundreds of dots are too many for clip-by-clip keys. Use a generated Lottie: a seeded script writes one document with dot layers flying on arcs into the mark's real shape (sampled on a grid), colours exposed as slots, then `add_lottie` and check `slotErrors` and frames. If that is not possible, it is a case for `../../remotion-motion/references/external-remotion-render.md`.

## Other formats from the pack

**Milestone counter / number reveal.** A real figure from a source the user shows you, typed exactly ("250,000"). Dafin has no counting text. Options: reveal the finished number with particles (recipe 16) or a strong In preset; or a generated Lottie with text keyframes, checked frame by frame; or an external render. Never show intermediate values that the source does not support as if they were data.

**Documentary explainer (30–60 s).** One "why" question; 8–14 shots of one sentence each; every on-screen fact sourced before it goes in. Look: paper and print textures (`chatgpt.fx.masked-paper-grain-overlay`, `halftone_comic`, `film_grain`), fringe only at the frame edges, a soft vignette, bold condensed type. Motion stepped on twos (keys every 2 frames with `hold`). No typewriter, no glow, no bounce. Cards and real images moving in depth, not lone lines. Sound is required: a low bed, a hit on each new shot (`sfx_generate` or the marketplace), a lift on the last line, ducked under the voice (`duck_under`). The question is said big in the first 3 seconds.

**Moving cover (loop).** Animate only the one element the user named, one kind of move (pulse, draw-on, drift or glow). The camera never moves. Check it at the size it will be seen (about 240 px wide in an inbox).
