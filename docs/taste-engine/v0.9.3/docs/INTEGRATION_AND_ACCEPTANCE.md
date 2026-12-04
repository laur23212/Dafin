# Implementation-ready plan | 0.9.3 knowledge candidate

## Integration decisions
P0: configure existing private knowledge folder; verify live source and test. P1: route multi-intent and new directors via existing knowledge and any actual native router. P2: qualify editable native motion project with audio. P3: implement only demonstrated gaps; defer speculative feature work. P4: assess acquisition support and native listening/preview limits. No duplicate engines. Current `docs/MCP.md` on branch `dafin-edition`, blob bf2391ab16a1eb8ca98a4504d36dcea6d1fe1897, documents AI Assist skill folder and read-only `skill_list` / `skill_read`, user-controlled style learning, native vectors, GLB, camera, audio tools, protected ranges and confirmation gates. These are docs-level facts, not execution evidence. Verify current code and installed build.

## Acceptance matrix (not run natively here)
| ID | Test | Pass criteria |
|---|---|---|
| K01 | Knowledge folder + existing fallback | User folder root SKILL.md, list/read and next_offset work; fallback unaffected; only allowed root files. |
| K02 | New skill routes | Full motion reel selects production-director; footage/music links selects acquisition-director; relevant cards retrievable. |
| K03 | Multiple tasks | Fix hum + captions + cinematic title + sound design retains all 4; no captions exclusion wins. |
| K04 | Minimal task | Audio repair / export alone does not load broad creative style. |
| K05 | Private style | Opt-in only, category stays separate, existing learning unchanged. |
| K06 | Authorization and stale plan | Snapshot + history; changed state triggers replan; protection/confirmation obeyed; partial apply recoverable. |
| K07 | Asset links | Specific real item pages and license conditions; unknown/inaccessible status clear, no false inspection. |
| K08 | Native editable reel | Save, close/reopen, edit text and vector transform, separate audio stems on timeline, compare native frames, export and reopen again. No missing assets/fonts. |
| K09 | Visual/audio review | Consecutive transition frames; actual mix loudness/true peak, listen if supported, otherwise PARTIAL. Compare creator feedback independently. |
| K10 | Procedural deformation | Root stays fixed, local influence falls off, lag/recovery smooth; no rigid-motion mislabel. Compare V3 only if needed. |
| K11 | Archive | All 22 reference IDs, prior records intact, no reference media, versioned text logs, manifest. |
| K12 | Source safety | No unauthorized code/publishing, no automatic transfer of private assets, existing license/permissions retained. |

## Quality gate and engineering escalation
Technical pass (native open/save/export, media/font resolution, timing, clipping, editable keyframes) is independent from creative assessment. Review purpose, settled composition, hierarchy, continuity, pacing, rhythm, audio, restraint and originality in context. Label evidence: documented, structural, independent render, native render, human verdict; never conflate. If blocked by a native capability: exact build, minimal project, expected vs actual, source path, reproduction steps, current fallback and smallest proposed fix; qualify before promotion. No claims of native validation in this ZIP.

## Release and rollback
Keep source baseline and prior packages immutable. User folder switch is reversible; no public commit of private skill until owner resolves redistribution. If integration changes app code, preserve prior knowledge path and migration/rollback, run regression tests and report native proof. Research logs remain separate text-only; archive new versions, not references themselves.
