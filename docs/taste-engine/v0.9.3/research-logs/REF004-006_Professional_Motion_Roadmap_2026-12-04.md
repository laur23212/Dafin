# REF004–006 — Professional Motion Production Roadmap (2026-12-04)
Status: proposed, source-documentation-grounded, not implemented or native-tested.
Purpose: creator asked how to achieve the quality of these three submitted references in or with Dafin.
Baseline: v0.9.2 REF002 R1; retain earlier research and versions. REF003 experiments are separate logs; user praised V1 but found reference more realistic/detailed. V2 improved volumetric fish; V3 moves whole reef layers with fish-proximity-driven x keys (not blade deformation); full preview and native playback unverified.

## Current documented capability
Fetched branch dafin-edition docs/MCP.md on this research turn; blob SHA 3dfabae1ed7eb5e2ad51925e40129e42abe60035.
https://github.com/laur23212/Dafin/blob/dafin-edition/docs/MCP.md
Lines 212, 243–256, 474–503, 505–544, 578–616, 655–680 describe composites (one level only), transform/keyframe/tangent tools, shapes/shading, SVG & Lottie vector assets, per-element color/opacity/visibility overrides, GLB model clips with animation/light controls, scene cameras, audio analysis/beat tools. SMIL/scripts ignored on imported SVG; GLB loader warns for skipped morph targets/Draco/extra textures. These are documentation claims, not tested current application behavior. No live MCP endpoint or native runtime tested. Verify implementation and build before any engineering recommendation becomes a confirmed gap.

## Three production paths
1. Native first: use native editable text, shape, vector, 3D layer, camera, model and audio operations. For reel prototype, design palette, motion envelope, composition and scene transitions, then use SVG/Lottie only where needed. No preset hoarding.
2. Procedural authoring: generate deterministic, parameterized SVG/Lottie/GLB assets or native curves from a semantic scene specification; validate supported features and import in Dafin. Keep sources/seeds/controls and meaningful semantic editability; do not treat hundreds of pose clips as a permanent architecture. Prefer explicit curves/path animation and compact reusable actors. Derive per-element motion from geometry/data (charts, grids, fields, particles, interaction). Not arbitrary executable code inside project.
3. Hybrid: externally generate complex 3D geometry/rigs or advanced simulations and render unsupported visual passes; bring them into Dafin as model or alpha media where supported. Keep separate plates, original sources, editable typography, timings, sound and grade. Rendering a whole scene externally is a valid fallback but less native-editable. Verify alpha handling, color management, fps and proxy/export parity before delivery.

## Implementation-first benchmark sequence
A (first): 12–15s original motion reel; coherent palette, one focal event per beat, bounce/contact, shape transformation, path ribbons, dot field, type conclusion and original/licensed sound. Native-first; create editable project plus actual native preview; frame/easing/phone-size review; compare reference-inspired direction without copying exact sequence.
B: 8–12s procedural scene (data-driven chart or wave grid). One meaningful parameter changed, regenerate deterministically, measure editability and performance, test seek/export at arbitrary frames; only then consider a native procedural scene abstraction.
C: 10–15s cinematic typography environment, original text, syntax roles, cursor, camera, motivated focus and light. Check native effects before adding focus/motion blur/shadow mechanisms. External passes allowed if clearly labelled.
D: improve aquarium interaction with localized root-pinned deformable blades, smooth falloff from body/tail, delayed propagation and damped recovery; show visual comparison and native preview. V3 whole-layer translations are not equivalent to this target.

## Acceptance and evidence
Deliver .drift plus assets/source, manifest, native-render preview where available, license provenance and editable controls; separate external/proxy renders from true native validation. Check reopen, seek forward/back, repeat render, text/glyph legibility, no collisions, correct hold, motion continuity and clip duration, media portability, peak/loudness and perceptual sound-picture relationships. No artistically approved label without creator review of actual output. Record time/performance on representative hardware. Native gaps must have reproducible failed case and smallest remedy; avoid speculative large engine redesign. Audio evaluation mandatory; each of REF004–006 remains partial.
