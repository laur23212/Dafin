# Taste Engine 0.9.3 — native integration record R1 (2026-12-04)

Research delta for the Dafin Research Hub. Media-free. Evidence labels as in the package's
`INTEGRATION_AND_ACCEPTANCE.md`: documented, structural, independent render, native render, human verdict.

## Inputs
- Package: `Dafin_Taste_Engine_v0.9.3_Claude_Integration.zip`, SHA-256
  `65c12ebdd528995d6a92284d216c7b8b753e63c0f2141e09bce9bc80e22ab4d7`, 145 files, own `MANIFEST.sha256` 144/144 OK.
  Kept unchanged; its contents are mirrored in this repository (see Layout).
- Source baseline: `laur23212/dafin`, branch `dafin-edition`, HEAD `9763fb9f527476df2aa3ee833af4836a6925bfdc`
  ("Fix skill_read: refuse backslash paths on Windows too"). `docs/MCP.md` blob `bf2391ab…` = the one the package's
  `NATIVE_CONTRACT.md` checked.
- Integration branch: `claude/taste-engine-0.9.3` (not pushed).

## Layout (three layers stay separate)
| Layer | Where | Changed here |
|---|---|---|
| Native runtime | `src/app/assistant/`, `src/app/mcp/tools/McpSkill.*` | `read_skill_file` paging only |
| General skill + research knowledge | `assistant-skill/` (compiled to `:/assistant-skill`), `docs/taste-engine/v0.9.3/` | replaced by 0.9.3 (superset) |
| Personal editing intelligence | user's style folder (`StyleStore`, default Documents/Dafin Style), user's knowledge folder | untouched |

`assistant-skill/` + `docs/taste-engine-integration-plan.md` + `docs/taste-engine/v0.9.3/` reproduce every
`MANIFEST.sha256` entry byte for byte (checked by `tools/taste-engine/acceptance_v093.py`).

## What the audit found (live source, not the historical audit)
- Loader: `CMakeLists.txt` globs `assistant-skill/*.md|*.json` into the `dafin_assistant_skill` resource. MCP
  `skill_list` / `skill_read` (`McpSkill.cpp`) page 12,000 characters, cap the listing at 400 files, refuse paths
  outside the root and symlinks out of a user folder. Matches `NATIVE_CONTRACT.md`.
- Gap (demonstrated): AI Assist's own `read_skill_file` cut files at 12,000 characters with no offset. 0.9.3 has two
  longer files: `graph/skill_graph.json` (15,053 UTF-16 units, 3,053 lost) and
  `skills/reference-director/references/creator-selected-index.json` (14,390, 2,390 lost). It also lacked the
  symlink guard. Fix: delegate to `drift::mcp::skillRead`, add `offset`, end a partial page with the next offset.
- `SKILL.md` 0.9.3 names `skill_read`; AI Assist's tool is `read_skill_file` (it can also reach `skill_read` via
  `apply`). The tool description now says the two are the same reader. Package text not edited.
- Learning mode (Learn my style, per-category profiles, `.dafinstyle`, read-only `style_list` / `style_read`) already
  exists natively and is not touched by this integration.

## Acceptance matrix status
| ID | Status | Evidence |
|---|---|---|
| K01 | PASS native + structural | `builtInSkillIsTasteEngine093`, `skillOpsReadTheKnowledgeFolder`, `assistantReadsLongSkillFilesInPages` on Qt 6.10.3 Linux; harness mirror |
| K02 | PASS structural (routing data) | graph owners + entry table; live-model run NOT_RUN |
| K03 | PASS structural (primary path) | SKILL.md rule 3 + table; see finding F1 |
| K04 | PASS structural | audio repair → sound-director only; export → no creative owner |
| K05 | PASS structural | Creator Style v6 + 10 styles byte-identical; opt-in wording; learned profiles not touched |
| K06 | NOT_RUN | needs running app (snapshot/history/protection) |
| K07 | NOT_RUN | no live acquisition attempted; no links invented |
| K08 | PARTIAL native | disposable reel via in-process MCP ops: save → reopen → edit text + keyframe → save → reopen → export 8.0 s H.264 1280×720 + stereo AAC, two separate audio tracks kept, wipe visible in exported frames. Text pixels absent: no-Skia build draws no text by design; needs a Skia build |
| K09 | PARTIAL native | consecutive transition frames inspected; `analyze_loudness` −30.0 LUFS / −15.4 dBTP = ffmpeg `ebur128` on the file −30.0 LUFS. No listening, no creator verdict |
| K10 | NOT_RUN | |
| K11 | PASS structural | REF001–022 present, no base file removed, manifest reproduced, text only |
| K12 | PASS structural | no secrets or personal paths in added text; nothing pushed or published |

## Findings for the next knowledge revision
- F1 (pre-existing since 0.9.2, advisory graph only): `audio_repair.phrases` has no "hum" or "sound design", so the
  graph alone routes "fix the hum, captions, cinematic title and sound design" without a sound task. The primary
  `SKILL.md` covers it. Candidate: add `hum`, `remove hum`, `sound design` phrases (or a `sound_design` task).
- F2: `skills/README.md` dropped the v0.9.0 Python-prototype description (superseded, 4 lines); `SKILL.md`,
  `taste-critic`, graph each replace ≤3 superseded lines. No other content removed.

## Native lab (added after the user supplied the "Dafin Qt" Drive lab)
Qt 6.10.3 + ICU 73, FFmpeg n7.1 GPL, JUCE 8.0.15, Debian 13 dev packages (private sysroot), clang, `DRIFT_WITH_SKIA=OFF`,
Xvfb + Mesa llvmpipe. `tst_mcp` 226 passed / 0 failed / 12 skipped (11 Skia, 1 audio model data). With the old
reader restored the paging test fails. Lab-only: a GL/gl.h generated from JUCE's Khronos-registry header (the lab
has no Mesa dev headers); not part of Dafin.

## Not claimed
No Windows build, no text rendering (no Skia), no listening test, no live-model routing run and no creator verdict. Redistribution licence of the knowledge remains for the owner to resolve before public distribution.
