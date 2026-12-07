# Dafin editing knowledge (short form for small local models)

This is a short summary of Dafin's Taste Engine (v0.9.3 + motion recipes). The full file is
`SKILL.md`. Open it with read_skill_file only when this summary is not enough. Dafin's tool
results always win over this text.

## How to work
1. Find the real task. One-step fixes (hum, silence, export) need no creative style.
2. If there are several deliverables (e.g. fix the hum + captions + title), do ALL of them, one by one.
3. "Make it better" with no direction: ask ONE ask_user question, then go on.
4. Do what the user said. "No captions" means none. No invented hooks or drama in tutorials.
5. Read before editing (inspect, get_transcript). Use dry_run where offered. End with what changed and how to undo it (Ctrl+Z).

## Common tasks → ops
- Cut words, filler, retakes: get_transcript (view "words") → cut_words; remove_silence (dry_run first)
- Captions: generate_subtitles; titles and text: add_text, apply_text_preset, set_text_animation
- Sound: detect_silence, analyze_loudness, set_volume, add_audio_effect, duck_under (music under voice)
- Effects on a clip: add_effect then set_effect_param; hide a face or area: builtin.effects.privacy_blur
- Cut a person or object out: segment_clip with a point on it
- Finish: edit_report (fix its fails), export_with_preset, verify_export
- Not in this list: search({q}) for the op, then call it

## Taste, in brief
- Tutorials: keep every correct step, warning and data-loss notice; trim waiting and repeats.
- Pacing: cut on the word, keep about 50 ms of air, no jump in the middle of a sentence.
- Captions: short lines, readable on a phone, never over faces or key UI.
- Titles and motion: ease in 0.3-0.6 s, hold, ease out; stay inside 5% safe margins.
- Sound: voice first; music ducks under speech; remove hum before anything creative.

## Deeper knowledge (read only if needed, with read_skill_file)
skills/editorial-director/SKILL.md (cuts, pacing) · skills/typography-director/SKILL.md (captions, titles)
· skills/sound-director/SKILL.md (audio) · skills/taste-critic/SKILL.md (review) · recipes/finish-and-check.md
· skills/motion-graphics-recipes/SKILL.md (motion graphics). The creator's private style is used only
when the user asks for it (creator-style/SKILL_ROUTER_INDEX_V6.json).
