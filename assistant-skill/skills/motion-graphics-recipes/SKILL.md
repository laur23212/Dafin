---
name: motion-graphics-recipes
description: Launch-grade motion graphics recipes (UI morphs, animated charts, kinetic type, reveals, particle logos, explainers, loops, vertical Reels) rebuilt from native Dafin shapes, text, masks and keyframes, with the frame checks that catch a cheap-looking result.
---

# Motion graphics recipes in Dafin

Adapted for Dafin from Charlie Hills' *Motion Graphics Skill Pack* (github.com/charlie947/motion-graphics-skills, MIT licence, checked at commit 229022e, 2026-10-11; notice in `THIRD_PARTY_NOTICES.md`). The original builds HTML pages and renders them to MP4. Here the same recipes and review rules are built from Dafin clips, so every part stays editable on the timeline.

For exact keyframe and easing mechanics read `../remotion-motion/references/timing-and-easing.md`. For motion taste (one job per move, readable holds) motion-director still applies.

## Step 1: ask, then wait

Ask for what is missing in one message, and do not build on guesses. In AI Assist, `ask_user` is a single multiple-choice question, so use it only for a choice such as size or loop/hold; ask for words, numbers, colours and files in plain text:

1. **The job or the effect.** A named recipe, or what it must show ("our pricing", "the launch name"). If it is a job, offer the two recipes that fit best.
2. **The real content.** Exact words, labels and numbers. Never round, reformat or add a number. Sample figures carry a visible "Illustrative data" (or "Example") label on every frame.
3. **Brand.** Hex codes, a font that is installed (`list_fonts`), a logo file. If the user has none, offer a neutral default and call it a default. Never call a result on-brand without the real values. Learned styles (`style_read`) only when the user asks for them.
4. **Size and mode.** 1920×1080, 1080×1080, 1080×1350 or 1080×1920. **Loop** (plays forever, for posts and GIFs) or **hold** (plays once and stays on the finished frame, for use under a voiceover).

## Step 2: pick the recipe

Read `references/effect-recipes.md` for the 16 effects and how each is built in Dafin, plus the counter, the explainer look and the moving cover.

## Step 3: build on one clock

- Default loop: **move 0.0–2.2 s, hold 2.2–6.6 s, return 6.6–8.0 s**. Inside the move, "early" is the first 0.8 s, "middle" 0.8–1.4, "late" 1.4–2.2.
- Hold mode: the move once, then hold to the end. Under narration, cut the active move down to about 1.4 s.
- Every value comes from a keyframe or a preset. Nothing random unless it is fixed (`seed` params, generated documents written once).
- Fill the frame. Size elements from the canvas (`inspect` gives it), with real margins; a small tile in an empty canvas looks unfinished.
- Batch each recipe step with `apply` so the user can undo it as one step.

## Step 4: check before showing anything

Read `references/checks-and-delivery.md`. In short (if frames are not allowed in this session, say so and ask the user to look): `frames({at:[0, 1, 2.2, 4.4, 6.6, 7.9]})` plus the last frame; 0 and the last frame match in loop mode; 0, 1 and 2.2 all differ; nothing overflows; the 4.4 still tells the story by itself; only brand colours and fonts. Fix what fails, look again, then show the user the 2.2 and 4.4 frames.

## Rules learned from rejected drafts

- **Premium means one object changing shape.** A button grows into a player; bars become a line. A crossfade from one picture to another looks cheap.
- **The hold is where people look.** Keep something small alive in it: a creeping progress line, a slow drift, a second wave of light.
- **Leave a ghost of the start.** A faint dashed outline where the object began lets the eye follow the change.
- **Stagger by a beat.** Rows, letters, slats and dots start a fraction later than the one before. Everything at once reads as a slide transition.
- **Shared elements move, they are never duplicated.** The title that travels from a card into a window is the same clip.
- **The values never change.** A chart that morphs keeps its numbers exactly.
- **Check the first frame's font.** A missing font falls back silently; `capture` at 0 before anything else.
- **Fix one thing at a time.** When the user says "close, but…", change only that, keep timing and motion, and say what changed.

## Step 5: hand off

Say what was built, where it sits on the timeline, how to undo it (`list_history`), and offer one next step: another recipe from the same group, or the vertical Reel version (`references/checks-and-delivery.md`). Export only when the user asks.
