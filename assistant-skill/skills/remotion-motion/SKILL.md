---
name: remotion-motion
description: Remotion's motion-design practice (frame timing, easing and springs, sequencing, word captions, highlights, effects, audio visuals) carried over to Dafin's native ops, plus a guarded route to a real Remotion render for what Dafin cannot draw.
---

# Remotion motion, done in Dafin

Remotion makes video from code: every frame is computed from the frame number, motion is driven by `interpolate()` and springs, and scenes are placed with `<Sequence>`, `<Series>` and `<TransitionSeries>`. Its official agent skills (remotion-dev/skills, checked at v4.0.548, commit 10b5cd0, 2026-11-30) hold a lot of hard-won motion practice. This skill carries that practice over to **Dafin's own timeline, keyframes and text engine**. It is not a copy of Remotion's text and it does not run React.

Dafin's tools stay the authority. Ids of effects and transitions are their catalogue ids, not folder names: take them from `list_effects({q})` / `list_transitions({q})`. Discover exact ops with `search` / `toolbox({ops})` before calling, use `dry_run` where offered, and batch with `apply` for one undo step.

## When to read this skill

- The user names Remotion ("like Remotion", "Remotion-style", "spring animation", "programmatic video").
- A motion job needs precise timing: entrances that settle, staggered reveals, per-segment easing, stepped "on twos" motion, word-by-word captions, highlight marks, audio-reactive visuals.
- The user wants something Dafin cannot draw natively (a map, a data-driven batch, a React component) and asks how to get it into Dafin.

For general motion taste, motion-director still owns the "why". This skill is the "how, exactly". For effect recipes (button to player, chart morph, particle logo) read `../motion-graphics-recipes/SKILL.md`.

## Read only what the task needs

| Task | File |
|---|---|
| Fades, moves, scale, springs, overshoot, stagger, stepped motion | `references/timing-and-easing.md` |
| Scene order, transitions, groups, word captions, text highlights, fitting text, RTL | `references/sequencing-captions-text.md` |
| Light leaks, motion trails, vignettes, grain, audio visualisers, SFX, voice, silence, Lottie, 3D | `references/effects-audio-media.md` |
| Maps, data-driven batches, React components: building in a real Remotion project and bringing the result in | `references/external-remotion-render.md` |

## The five rules that matter most

1. **Think in frames, write in seconds.** Remotion counts frames at the composition fps; Dafin ops take seconds. Read the project fps (`inspect`), convert with `seconds = frame / fps`, and round every key time to a whole frame so no key lands between two frames.
2. **Every animation gets an explicit range.** Two keys minimum, a start and an end. Outside the keyed span Dafin holds the first or last key value, which is exactly Remotion's `clamp`. Nothing drifts past its end.
3. **Ease every segment on purpose.** Remotion's default advice is a bezier `(0.16, 1, 0.3, 1)` or a damped spring for entrances. In Dafin that bezier is the `expoOut` preset (`set_keyframe_easing({prop, all:true, preset:"expoOut"})`, or `at` for one segment). Linear spatial travel only when it is the style.
4. **No motion that is not tied to the timeline.** Remotion rejects CSS animations because they do not render frame-exact. The Dafin equivalent: do not rely on anything you cannot `capture` at an exact time. Lottie expressions are not evaluated, so bake them; SVG SMIL is ignored.
5. **Look at real frames.** Check with `capture({at})` at the start, the settled state, the exit and the cut after it, or `frames({at:[…]})` for several moments. An animation you have not seen rendered is not done. If frames are not allowed in this session (AI Assist can withhold them), read the keys back with `list_keyframes`, say the result is unchecked by eye, and ask the user to look at those times.

## Capability ladder (from NATIVE_CONTRACT.md)

Native Dafin feature first. Then a generated editable asset (SVG, Lottie, shape and text layers). Only then an external render, which needs the user's go-ahead, a licence check and kept sources. Remotion lives on the last rung; see `references/external-remotion-render.md`.

## Not claimed

Nothing here says Dafin has a Remotion runtime, a React renderer or a spring solver. Springs are approximated with bezier or elastic curves. OpenTimelineIO import exists in the source but is switched off in the current open path, so do not route a Remotion OTIO export into Dafin.
