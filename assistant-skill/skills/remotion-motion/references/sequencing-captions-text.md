# Sequencing, captions and text: Remotion's structure in Dafin

## Scenes and timing boundaries

| Remotion | Dafin |
|---|---|
| `<Sequence from>` delays a layer | The clip's start on the timeline; keys are timeline seconds |
| `<Sequence durationInFrames>` limits it | The clip's length (`set_duration`, trims) |
| one `<Sequence>` shared by several layers, so they move, trim or fade together | A **transform layer** (`make_transform_layer`) moves, scales, rotates and fades the tracks under it as one. For a true group fade or a group that must be cut as one unit, use a **composite**: `select_clips` first, then `make_composite` (one level only) |
| `<Series>`, items back to back | Clips placed end to end on one track; ripple (`set_ripple`, `close_gap`) keeps them butted when one changes |
| connected composition (a scene with its own timeline) | `open_composite({clip})` edits inside, `open_composite({main:true})` returns |
| `calculateMetadata` (length set by data) | Measure first (`inspect`, transcript, `get_waveform`), then set lengths. Nothing in Dafin resizes itself from data |

Plan the editing units first, as Remotion's guidance says: decide what the user will want to move or retime on its own, give each of those its own clip, and only group what must stay locked together.

## Transitions

Remotion's `TransitionSeries` overlaps two scenes during a transition, so the film gets shorter by the transition length, while an *overlay* (a light leak over the cut) does not change length. In Dafin:

- `add_transition({clip, kind, duration})` bridges a clip and the next one on its track. Clips are not moved, so the timeline does **not** get shorter. Check the result with `frames` across the transition: whether media past the cut is used is documented for audio, so look at the picture too.
- Ids come from `list_transitions({q})` and are catalogue ids, not folder names: `crossfade`, `dip`, `push_left`, `radial_zoom_blur`, `dafin.v3.transition.whip-pan-left`, `dafin.v3.transition.vintage-light-leak-cut`, `dafin.v3.transition.crash-zoom-cut`, `chatgpt.tr.route-line-reveal` … `set_transition_duration`, `set_transition_kind` and `set_transition_param` adjust one afterwards.
- For a Remotion-style overlay on a cut (flash, light leak, film burn) without mixing the two shots, keep the hard cut, add the effect to both clips (`add_effect`, e.g. `light_leak`) and key its strength parameter (`fx.<i>.intensity` for `light_leak`) up to a peak at the cut and back down on the other side. See `effects-audio-media.md`.
- Motivate it. A cut is the default; a transition needs a job (time passing, place change, energy).

## Word captions, TikTok style

Remotion groups transcript tokens into short pages (a few words shown together) and highlights the word being spoken. Dafin does this natively:

1. Cut first, caption last. `generate_subtitles` runs as a job (it returns `{started:true}`; poll `inspect({detail:true}).jobs.subtitleGen`) and is word-exact on transcribed media; `max_words_per_cue` sets the page size (2 to 4 words for Shorts and Reels, a full line for tutorials). Several cut clips can share one caption clip (`generate_subtitles({clips:[…]})`).
2. Pick a style pack built for spoken words: `karaoke-highlight`, `karaoke-pop`, `one-word-color`, `word-background`, `hormozi`, `pop`. `list_text_presets` gives each pack's font, accent rule and animations without applying it.
3. `apply_text_style_to_all({clip, scope})` copies the look to the other caption clips.
4. If cues need regrouping, read `inspect({clips:true, cues:true})`, merge, and send all cues back with `set_subtitle_cues` (it replaces every cue).
5. Keep words where they were spoken. Never retime a cue away from its word to make an animation fit; shorten the animation instead (smaller `stagger` or `duration`, or `durationOverride`).

Remotion keeps the leading space on each word; in Dafin the cue text is whole words, so do not add or strip spaces by hand.

## Text highlights and annotations

Remotion draws rough-notation highlights, circles, underlines, strike-throughs and boxes that grow with a `progress` value. Dafin equivalents:

- **Underline drawn on:** turn on the text's underline (`underlineEnabled`) and key `text.underlineReveal` from 0 to 1 (accepted by the code though not listed in the `prop` schema text; check with `list_keyframes`).
- **Strike-through or box drawn on:** a `rectangle`/`rounded-rectangle` shape with only a stroke, `shape.layer.stroke.trimEnd` keyed 0 → 1. `sketchLength`/`sketchDeviation` give a hand-drawn wobble. (A text layer's own `trimEnd` writes on the letter outlines, not a line.)
- **Highlighter behind a word:** the `word-background` or `sentence-background` pack, or a `rectangle` shape on the track below whose `width` grows left to right (its `x` is the left edge, so keep `x` fixed).
- **Circle around a word:** an `ellipse` shape with only a stroke layer, `trimEnd` 0 → 1 with `cubicOut`, slight `sketchDeviation`.
- **Wipe reveal:** a rectangular mask. Mask `x`/`y` are its **centre**, so keying `mask.w` alone opens from the middle; for left to right key `mask.w` and `mask.x` together (`x = left + w/2`).
- Draw the mark after the word has landed and is readable, not with it. One mark per idea.

## Fitting and measuring text

Remotion measures text before laying it out. In Dafin you check: `capture` the frame at the longest line and at the settled state, at the export size. For portrait, check at phone size. If a line overflows, shorten the copy, then reduce `pixelSize`, then widen the box; never let a caption run past the safe area. `text.pixelSize` and `text.letterSpacing` are keyable if size must change over time.

## Fonts

Use `list_fonts` and the fonts already in Dafin. A font that is not installed falls back silently, which wrecks a design; check the first frame with `capture`. Do not download fonts without the user's go-ahead and a licence check.

## Right-to-left scripts (Arabic, Persian, Urdu, Hebrew)

Animate by **word**, not character, so joined letters stay joined (`unit:"word"`). Check the reading order on a captured frame. Do not use letter-by-letter presets (`typewriter`, `type-on-blur`, `fade-up-char`) on joined scripts.
