# Opaque-black image-layer stickers: Windows/GPU validation (runtime status: PENDING)

Fix under test: `SkiaRuntime.cpp` SamplerScope (commit on `claude/cp36-native-fix`). Not yet run on a
real GPU. Premip (`withDefaultMipmaps`) is a separate branch/commit and a separate question
(retained-seek mismatches, not black frames). Nothing here touches `particle_wind` or any filter choice.

## A. Red/green on the app (needs a Windows build of the branch; build the same way as usual)
1. Before: the build you already tested (black square). After: the build of this branch.
2. Fresh project, Video 1 = any video. Drag the 10 pilot stickers (CP36_pilot_10.zip) to Graphic tracks.
3. Expect, after the fix: stickers visible with transparent surroundings; play 30 s, scrub, jump: the
   preview never goes black; Open Library stickers still correct.
4. Export DOODLE_CP18_01_V1 (480x480, 4 s, 30 fps, ProRes 4444 alpha if available), then:
   `python3 -I tools/cp36/count_black_frames.py export.mov`
   PASS = `opaque_black=0` and 120 frames decoded. Red AEL12 had indices 30-44 and 80-94 black.
   (Separate known issue, not part of this fix: AEL12/13 exports report 3.966667 s / 3600/119.)
5. Repeat each sticker 20 times (play to end, restart) and 20 random seeks: no black, no stale frame.
6. Alpha: put a sticker over a bright colour clip: the background around it must show through.

## B. Native tests (CI "Tests" or a local Qt 6.10 build)
`ctest --test-dir build -R "tst_skia|tst_vector|tst_engine|tst_editorstate|tst_projectbundle" --output-on-failure`
Record pass/fail/skip per suite. Baseline in the lab: Engine 372/1/34 with `transitionRenderingIsDeterministic`
(particle_wind, delta 89) failing in the full-suite run: that failure exists without this change; do not
count it as caused by it. Keep every original failure in the report.

## C. GL state check (optional, RenderDoc or `GL_SAMPLER_BINDING`)
After a Lottie image-layer paint, `GL_SAMPLER_BINDING` on units 0-3 must equal what it was before.

## Rollback
`git revert <fix commit>`; nothing else depends on it.
