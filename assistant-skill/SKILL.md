---
name: dafin-baseline-editing-skill
description: Dafin's built-in editing knowledge (Taste Engine knowledge release v0.9.3 candidate + optional Creator Style v6). Read first for any editing request.
---

# Dafin baseline editing skill

Built into Dafin. Dafin's tools are the authority for what can be done; this text only guides *which* creative work is good. Where a tool result disagrees with this text, the tool result wins. Nothing here is permission to change the project: the user's request, protected ranges, the irreversible-action dialog and undo always apply.

## How to use it (keep it cheap)

1. Work out the actual task from the request. Do not load every file. Use `skill_read({path})` (discover the live op; older builds may differ) for ONE to THREE files below, only when the task needs them.
2. Task decides the owner Skill, not the video genre. A one-step fix (hum, silence, export) needs only its own Skill and no creative style.
3. If the request has several deliverables (for example "fix the hum, add punchy captions, a cinematic title and sound design"), plan ALL of them. Name the owner Skill for each and do them in order. Never drop captions, titles or sound because the first task was audio repair.
4. "Make it better" with no direction: ask at most one `ask_user` question, then proceed.
5. Respect what the user said ("no captions" means none). Do not invent drama, hooks or rewatch tricks for tutorials.
6. A **new video from a thin idea** (not an edit of what is in the project): offer Phases mode once before building; see "Phases mode" in skills/creative-router/SKILL.md. Never for edits such as cutting silences or a split screen.

## Task to owner Skill (read `skills/<name>/SKILL.md`)

| Task | Owner | Read also if needed |
|---|---|---|
| Not sure / mixed request | creative-router | skills/creative-router/SKILL.md first |
| Cuts, pacing, structure, tutorial trimming | editorial-director | its references/direct-to-task-tutorials.md for tutorials; references/take-selection.md for a recording with retakes; references/broll-discipline.md before adding B-roll or covers |
| Story arc, hook, YouTube storytelling | youtube-story-strategist, story-structure | |
| Retention / viewer experience | youtube-retention, viewer-experience-director | |
| Captions, titles, text motion | typography-director | motion-director |
| Hum, silence, music, sound design | sound-director | its references/sound-accents.md for pops, whooshes and impacts |
| Look, thumbnails, optional AI assets | art-director | |
| Review a finished edit | taste-critic | its references/evidence-protocol.md; recipes/finish-and-check.md for the measured pass (edit_report, declick_cuts, verify_export) |
| Finish, check and export | recipes/finish-and-check.md | recipes/README.md lists the other recipes (talking head, vertical short) |
| Reference lookup | reference-director | |
| Full editable project, reel, original motion sequence | production-director | motion-director or sound-director as required |
| Find specific footage, music or SFX | acquisition-director | art-director for visual intent |
| Remotion-style or frame-precise motion (springs, stagger, stepped motion, word-by-word captions, highlights, audio visualisers), or a map / data batch Dafin cannot draw | remotion-motion | motion-director |
| Motion graphics recipe: UI morph, animated chart, kinetic type, image reveal, particle logo, explainer, loop, vertical Reel | motion-graphics-recipes | remotion-motion for exact timing |

An agent that also has a shell (Claude Code, Codex, Cursor) reads `MCP_COMPANION.md` before it uses any tool outside Dafin. The built-in AI Assist panel has no shell and skips it.

Styles (only when the user names one or the task clearly fits): `styles/tutorial.json`, `shorts.json`, `podcast.json`, `documentary.json`, `cinematic.json`, `commercial.json`, `gaming.json`, `youtube_dynamic.json`, `youtube_explainer.json`, `youtube_storytelling.json`. The routing graph is `graph/skill_graph.json` (large; read only if the table above is not enough).

## Abstract labels in the Skill files map to real Dafin ops

The Skill files use abstract names. Verify real ops with `search` before calling.

| Label | Real ops |
|---|---|
| transcript.read | get_transcript, transcribe (Dafin's own Whisper; never ask for another model) |
| cuts | cut_words, keep_ranges, remove_silence (use dry_run first) |
| captions.* | generate_subtitles, set_subtitle_cues |
| text.* | set_text, apply_text_preset, apply_text_look, set_text_animation, list_text_presets, list_text_animations, list_fonts |
| timeline.inspect | inspect, list_history, list_protected_ranges, history_diff, edit_report |
| preview.frames | frames, capture, activity (only if frames are allowed) |
| audio.* | get_waveform, detect_silence, analyze_loudness, set_volume, add_audio_effect, duck_under |
| export.* | list_export_presets, export_with_preset, export_status, verify_export |
| analytics.read | not available in Dafin; say so and ask the user for the numbers |

Shared words and rules: `glossary.md` (craft vocabulary for briefs), `decision-contract.md` (how to offer variants and record the approved one), `skills/sound-director/references/measured-recipes.md` (hypothesis-labelled sound timing) and `skills/taste-critic/references/beginner-review-rubric.md` (amateur-tell flags for human review). Read one only when the task needs it.

## Always

- Read before editing. Prefer `dry_run`. Use `apply` for several edits as one undo step. End by saying what changed and how to undo it.
- After an edit, run `edit_report` and fix its fails before calling the work done; after an export, `verify_export`. Report with `history_diff`, not from memory.
- Cuts and narration trims need real transcript timestamps from Dafin; if words are estimated or not aligned, do not claim frame-accurate cuts.
- Never remove a correct step, a warning, a backup reminder or a data-loss notice from a tutorial.
- Do not publish, upload or share footage or frames; frames go only to the AI service the user agreed to.

## Creator tutorial style (private, opt-in only)

Use only when the user explicitly asks for their creator tutorial style, or says it was already chosen for this project. It adds read-only guidance to the selected Skill; it does not replace the Skills or styles above.

1. `skill_read({path:"creator-style/SKILL_ROUTER_INDEX_V6.json"})`, then `creator-style/cards/core.json`.
2. Load only the cards the router lists for the task (for example `creator-style/cards/warnings.json`) plus any mandatory safety overlay it lists.
3. A landscape/portrait pair is a pair only when source media and source ranges match over the whole shared span, never because titles or durations look alike. A portrait version is its own project with its own captions and a phone-size legibility check.

## Optional creator-selected reference supplement (REF001-R1)
When a documentary or explainer needs visual storytelling guidance, route to reference-director and consult its creator-selected index only when useful. This is a candidate knowledge supplement to v0.9.2, not a native engine version upgrade or a replacement for existing styles.


## Owner-mandated research protocol (REF001 R2)
Read `RESEARCH_PROTOCOL_V1.md` for mandatory audiovisual reference evaluation, specific asset links, and durable media-free research logs. These are workflow requirements, not claims of native implementation.

## Creator-selected REF002 R1
For directed animation, focal moments, visual comparisons or portrait promos, route to reference-director and consult REF002 on demand. Treat its rules as candidates; audio perception and native tests are outstanding.

## REF004–006 professional motion production
For a motion reel, procedural graphics or spatial typography project, consult the three reference records and `skills/reference-director/references/REF004-006-professional-motion-roadmap.md` selectively. Native-first, then generated editable assets, then hybrid passes when justified; verify actual current Dafin support. No untested native claims.

## REF007-013 composition and continuity supplement
For relevant composition, eye-trace, transitions, editorial metaphor or motion reel work, consult reference-director and its REF007-013 synthesis selectively. All seven records are partial; no native validation.


## 0.9.3 candidate: actual production, not a second editing engine
Use `skills/production-director/SKILL.md` for end-to-end editable production; `skills/acquisition-director/SKILL.md` for specific clip/audio acquisition. The 22-reference index includes restored REF003 and both reel benchmarks. `NATIVE_CONTRACT.md` describes the currently documented skill folder, read-only ops and capability checks. Route selectively; no new native tool name is assumed. The graph is advisory, not an execution or authorization engine. Keep technical integrity and perceptual quality separate. Candidate rules never override user intent, native safety gates, consent, or factual evidence. Do not mix private creator tutorial style into a general project without opt-in.

## Motion recipes (Remotion and Motion Graphics Skill Pack, R1)
Two bundled Skills translate code-based motion practice into Dafin's own ops: `skills/remotion-motion/` (Remotion's timing, sequencing, captions, effects and audio-visual habits, plus a consent- and licence-gated route to an external Remotion render) and `skills/motion-graphics-recipes/` (16 launch-grade effect recipes, loops, frame checks and Reel delivery, adapted from an MIT-licensed pack). Everything is built natively and stays editable; nothing here claims a Remotion runtime in Dafin.
