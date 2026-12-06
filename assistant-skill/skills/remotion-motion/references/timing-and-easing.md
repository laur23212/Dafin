# Timing and easing: Remotion's model in Dafin keyframes

Remotion animates with `interpolate(frame, inputRange, outputRange, {easing, extrapolate})` and `spring()`. Each idea below has its Dafin form. Op names are from the `keyframes` toolbox; check their schemas with `toolbox({ops:[…]})` before the first call.

## Frames and seconds

- Get fps from `inspect()`. A Remotion range `[0, 0.3 * fps]` is simply 0 to 0.3 s in Dafin.
- Round key times to whole frames: `t = round(t * fps) / fps`. Keys between frames give uneven motion and make `capture` checks disagree with export.
- Key times are timeline seconds, clamped into the clip's span. A key before the clip starts lands on its first frame.

## interpolate() → two or more keys

| Remotion | Dafin |
|---|---|
| `interpolate(f, [a, b], [v0, v1])` | `set_keyframe({prop, at:a, value:v0})` and `set_keyframe({prop, at:b, value:v1})` |
| `extrapolateLeft/Right: "clamp"` | Built in: before the first key and after the last, the property holds that key's value |
| default `"extend"` (keeps moving past the range) | No equivalent. Add a further key where the drift should end |
| `easing: Easing.bezier(x1,y1,x2,y2)` | `set_keyframe_easing({prop, at:a, bezier:[x1,y1,x2,y2]})` shapes the segment that leaves key `a` |
| several keys with an easing array (n−1 easings) | One `set_keyframe_easing` per key, each at the key whose outgoing segment it shapes; `all:true` for one curve on every segment |
| `posterize: n` | Keys every n frames with `set_keyframe_hold({hold:true})`, so the value steps (see "Stepped motion") |

Property names: `x`, `y`, `width`, `height`, `rotation`, `opacity` (0..1), `anchorX/Y`, 3D `rotationX/Y`, `z`, plus `fx.<i>.<param>`, `mask.<x|y|w|h|rotation|feather>`, `text.<key>`, `text.layer.<id>.<field>`, `shape.<key>`, `vector.svg.<id>.<field>`. Keyframes use `width`/`height`; `set_transform` uses `w`/`h`.

## Easing presets (list_easing_presets)

Bezier families `sine`, `quad`, `cubic`, `quart`, `quint`, `expo`, `circ`, `back`, each as `…In`, `…Out`, `…InOut`; `elastic…` and `bounce…` as Penner curves; plus `linear`, `hold`, `ease`. Useful mappings:

| Remotion habit | Dafin |
|---|---|
| `Easing.bezier(0.16, 1, 0.3, 1)`, the house entrance curve | `expoOut` (same numbers) |
| `spring({damping: 200})`, smooth push with no bounce | `expoOut` or `quintOut`, 0.5 to 0.8 s |
| default `spring()`, a few visible wobbles | `fn:"elasticOut"`. `amplitude` below 1 is treated as 1; raise it for more overshoot. A longer `period` (0.45 to 0.6) gives fewer, calmer wobbles; for calmer still use `backOut` or a `bezier` |
| snappy spring, one small overshoot | `backOut` (0.34, 1.56, 0.64, 1); for less overshoot `bezier:[0.34, 1.2, 0.64, 1]` |
| exit | the matching `…In` curve, usually shorter than the entrance |
| `Easing.linear` | `linear`; only for constant drift, scrolling credits, a loop that must not breathe |

A spring has no fixed length in Remotion; in Dafin you choose it. Entrances of 0.4 to 0.8 s read well; longer feels sluggish unless the style is cinematic. Different elements can carry different "damping": a heavy card with `cubicOut`, a light one with `backOut`, the lead one with a calm `elasticOut`.

`set_keyframe_interpolation` (linear/hold/ease) moves the playhead; `set_keyframe_easing` does not. Prefer the second inside an `apply` batch.

## Scale that looks even

Remotion has `output: "perceptual-scale"` because the eye judges size by ratio, not by pixels: a plain 10% → 100% growth seems to rush at the start and crawl at the end. Dafin has no such switch, so:

- For a change under about 2x, animate `width` and `height` together with a gentle out-curve (`cubicOut` or `quadOut`), not `expoOut`, which would look frozen at the big end.
- For a bigger change, add keys in equal ratio steps: at times 0, ⅓, ⅔ and 1 of the move, values `v0 · r^(k/3)` where `r = v1 / v0`, linear between them, and `quadOut` only on the last segment.
- Keep the aspect ratio by scaling both by the same factor.
- `x`/`y` are the clip's **top-left corner** and keying `width`/`height` grows it from there; the anchor only sets the rotation pivot. To grow about the centre, key `x = cx − width/2` and `y = cy − height/2` at the same times; to grow upwards from a baseline, key `y = baseline − height`.

## Transform shorthands

Remotion prefers separate `scale`, `translate`, `rotate` over a combined transform string so each stays editable. Dafin is already built that way: give each property its own keys. Do not bake motion into the media.

## Stagger

- Text: one `set_text_animation` call with `unit` (character, word, line, block), `stagger` (seconds between units), `order` and `ease`. `duration` is per unit, so the reveal lasts roughly `duration + stagger × (units − 1)`. Keep that inside the clip, or a short caption is cut off mid-reveal; by default Dafin also squeezes In plus Out to fit the clip. To shorten it, lower `stagger` or `duration` (or `durationOverride`).
- Separate clips (cards, icons, bars): offset each one's keys by a fixed step. 2 to 4 frames (about 0.07 to 0.13 s at 30 fps) reads as a cascade; 0 reads as one slab sliding; more than about 0.2 s reads as separate events.
- The lead element moves first and least damped; followers are calmer.

## Stepped motion ("on twos", posterize)

For a hand-made, documentary or stop-motion feel, hold each pose for 2 frames: place keys every 2 frames (`2 / fps` s) and set `hold:true` on each, so the value steps instead of gliding. Keep the step consistent across layers in a shot, or it looks like dropped frames. Text animation presets play smoothly; if a title must step too, ask whether a smooth title is acceptable or use keyed text layers.

## Holds and reading time

The settled state is where the viewer reads. Leave at least the reading time (about 0.3 s per word, never under 1 s for a short title) between the end of the entrance and the start of the exit. Something small may keep living in the hold: a slow `tracking-drift` loop, a gentle opacity breath, a progress line creeping.

## Traps

- `set_transform` on an already animated property writes a key at the playhead. Seek first or mute keys with `set_property_keyframes_enabled(false)`.
- A fresh visual clip already has one key on x/y/width/height at its start. With auto-key off, `set_transform` moves that key; only properties with two or more keys get new ones.
- `remove_keyframe` deletes the nearest key with no distance limit. Read `list_keyframes` first.
- `set_keyframe_tangents` sends omitted handle fields as 0. Pass all four.
