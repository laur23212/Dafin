# Effects, audio and media: Remotion's toolkit mapped to Dafin

Remotion reaches for `@remotion/effects`, `@remotion/media`, light leaks, motion blur and audio visualisation. Dafin has native counterparts for most. Ids are catalogue ids, not folder names (e.g. `key.chroma`, `depth.focus`, `stylize.vignette`); take them and their parameters from `list_effects({q})` before setting them; `set_effect_param` fails `not_found` on a key the effect does not declare. Keep addressing the original clip: Dafin hosts its effect stack on a linked adjustment clip and reports it as `host`.

## Choosing the target first

Remotion's rule holds: decide which element or group the effect should touch before picking it. One clip → `add_effect` on that clip. A group → a composite, then the effect on the composite clip. The whole frame → the effect on every visible clip of that span, or a composite of the span. A transform layer moves a group but does not carry effects.

## Effect equivalents

| Remotion | Dafin effect ids (check `list_effects({q})`) | Notes |
|---|---|---|
| `lightLeak()`, light-leak overlay on a cut | `light_leak` (`intensity`, `hue`, `angle`, `speed`, `softness`, `flicker`), `chatgpt.fx.pinhole-light-leak`; transition `dafin.v3.transition.vintage-light-leak-cut` | Key `fx.<i>.intensity` for a burst at the cut |
| motion blur, movement trail | `motion_trail` (`amount`, `angle`, `length`), `spin_blur`, transition `radial_zoom_blur` | Key `amount` up only during the fast move; leave it at 0 when still |
| `vignette()` | `stylize_vignette` | |
| `noise()`, film texture | `film_grain` (`animated` on) | Keep it subtle under text |
| `chromaticAberration()` | `chromatic_aberration` | Edges only, small amounts |
| `blur()`, progressive blur | `gaussian_blur`, depth effects (`depth.focus`) | Depth effects need `estimate_depth` first |
| zoom punch, shake on a hit | `zoom_pulse` (`punch`), `beat_shake` (`amount`), `shockwave_pulse`, `camera_flash` | Key the strength to 0 outside the hit; tie hits to `detect_beats` |
| `colorCorrection()`, `levels()`, `curves()`, `lut()` | `color_grade`, `cinematic_grade`, the `adjust_*` effects; `.cube` looks live in the Looks panel (find the op with `search({q:"look"})`, it may not be exposed) | Grade before stylising; colour params use `set_effect_color_param` |
| `colorKey()`, matting | `key.chroma`; `segment_clip` / `run_segmentation` for cut-outs | Text behind a subject: cut-out clip on a track above the text |

An effect's numeric parameters can be keyed as `fx.<effectIndex>.<param>` with the easing rules in `timing-and-easing.md`. The index comes from `inspect({clips:true, detail:true})`.

## Audio visualisation

Remotion draws spectrum bars and waveforms from decoded audio. Dafin has two GPU effects that read audio:

- `audio_spectrum_bars` (`bars` 8..128, `color`, `gap`, `heightScale`, `mirror`)
- `audio_waveform_line` (`color`, `thickness`, `amplitude`)

Over MCP they follow the whole timeline mix: their `audio` parameter (one audio track instead of the mix) has no op that sets it, so if only the music or only the voice should drive the visual, ask the user to pick the track in the effect's panel. Check the result with `frames` at a loud and a quiet moment. Put the effect on a clip that has room for it (a background shape or image) and keep the visual's colours in the design's palette. For a bass-reactive pulse, `zoom_pulse` or `beat_shake` keyed on `detect_beats` hits gives a steadier, more readable result than raw reactivity.

## Sound

| Remotion | Dafin |
|---|---|
| `<Audio volume>` and fades | `set_volume`, `set_fade` / `set_fade_curve`, `volume` keyframes |
| music under speech | `duck_under` |
| silence trimming with FFmpeg | `detect_silence` is the preview; then `remove_silence`, which has no dry run and cuts at once (`cut_words` is the op with `dry_run`) |
| sound effects | `sfx_generate` (ElevenLabs, with the user's key) or the marketplace (`market` toolbox), placed on the hit frame |
| AI voiceover (ElevenLabs) | `tts_generate`, local voices, `voiceover_from_subtitles` |
| audio effects | `add_audio_effect` (EQ, compressor, reverb, telephone …) |

Every cloud call needs the user's provider set up and their consent; it can cost them money. Measure the final mix with the timeline form of `get_waveform` and `analyze_loudness`, not the source file.

## Media

| Remotion | Dafin |
|---|---|
| `<Video>` with `trimBefore`, `playbackRate`, `loop` | clip trims, `set_clip_speed`, `set_speed_curve`, reverse |
| `<Img>`, `<AnimatedImage>`, GIFs | `import_media` then place; GIF and WebP import as media (check that an animated one actually moves with `frames`) |
| `@remotion/lottie` | `add_lottie` (bake expressions first; check `slotErrors`) |
| `@remotion/shapes` | `add_shape` (29 kinds) and its shading-layer stack |
| SVG | `add_svg`, restyle and key through `vector.svg.<id>.<field>` |
| `@remotion/three` | `add_model3d` (GLB), 3D clip transforms, scene camera, `camera_move` |
| maps | none native; see `external-remotion-render.md` |
| `<HtmlInCanvas>` | none; build it from shapes and text, or render externally |

## Checking

Effects that move (grain, flicker, leaks) can hide problems at a single moment. Look at three frames: before, at the peak and after. For anything audio-reactive, look at a loud and a silent moment.
