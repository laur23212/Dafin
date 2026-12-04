# Native integration contract — knowledge candidate 0.9.3

Source checked 2026-12-04: https://github.com/laur23212/Dafin/blob/dafin-edition/docs/MCP.md ; fetched documentation blob SHA `bf2391ab16a1eb8ca98a4504d36dcea6d1fe1897`. Documentation, not a native runtime test. Older audit in the handoff is historical, not authoritative for the current branch.

## Existing knowledge infrastructure (documented)
- AI Assist knowledge root is the chosen folder containing `SKILL.md`, else built-in. Point to this package's `assistant-skill/`, NOT its parent. `skill_list()` and `skill_read({path, offset})` in the project toolbox are read-only; only `.md` / `.json` below root, 12,000 characters per page, follow `next_offset`. The server directs agents to read SKILL.md first. Do not build a parallel server or knowledge UI. Verify this against the current source and running build.
- `style_list()` / `style_read({category, format})` are read-only learned-style access. Learning mode is user-operated, per category. Habits are not mandates; choose only by explicit request. Preserve privacy and existing category data.
- Tool discovery, `inspect`, `frames`, `capture`, `activity`, `get_waveform`, `analyze_loudness`, `list_history`, `take_snapshot`, `undo_to`, `apply`, `export_video`, `export_status` documented. Abstract labels in graph are not callable operations. Discover exact signatures and availability before use.
- `apply` is NOT atomic; inspect `done` / `stopped`, halt on failure and recover to agreed history checkpoint where appropriate. IDs generated within a batch cannot be referenced later in that same batch. Some operations (including media import and save/export) are outside undo. Use native protection, approval, snapshots and user-authorized working copies. Do not bypass confirmations.
- SVG via `add_svg` (no scripts or SMIL playback), Lottie via `add_lottie` (expressions not evaluated; bake authoring keys and check slotErrors), `set_lottie_source`/options/slots, native text/shape layers and keyframes, GLB via `add_model3d`, 3D clip transforms, scene camera and `camera_move`, composites (one level only). Discover support and check actual native frame/export. Documented does not mean every build has the feature.
- Audio: use timeline mix waveform when evaluating final audio, not source-file waveform; measure export separately. Signal metrics do not establish aesthetic or listening quality. Use existing native media import/placement for sound; do not infer project serializer from incomplete samples.
- Protected ranges and irreversible-action gates are documented in the live file. The old audit described gaps at a historical commit; re-audit before considering any code additions.

## Capability ladder
Native existing feature → generated editable SVG/Lottie/GLB with inspectable source and supported subset → justified external simulation/render with retained source and declared editability boundary. Prefer native save/pack and reopen/export, not handmade `.drift` bytes. No install or external service without authorization, licensing, privacy and source-backed need. No fabricated native capability or quality claim.

## Integration acceptance
`skill_list` identifies user folder and `skill_read` returns root and both new directors; multi-intent prompt keeps all deliverables; single repair/export stays cheap; no captions remains no captions; existing style/profile unchanged; native project proof uses save/reopen, editability and export. See Claude handoff for tests. This is a knowledge update, not proof of any application change.
