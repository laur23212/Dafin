# Clean a talking head

Use for a person speaking to camera: dead air, fillers, restarts, then captions. Read `skills/editorial-director/references/take-selection.md` when the recording holds several takes of the same lines.

1. **Start point:** `list_history({limit:1})` (note `current`), `list_protected_ranges`, `take_snapshot`.
2. **Transcript:** `get_transcript({clip})`. If there is none, `transcribe({clips:[id]})`, poll `get_job` until done, then `get_transcript` again. Check whether the word times are aligned before promising frame-accurate cuts.
3. **Dead air:** `detect_silence({clip, method:"vad"})` to see the ranges (energy when the VAD addon is missing). Then `remove_silence({clip, method, min_duration, padding})`; it adds a short de-click at each cut. Keep pauses under about half a second: they are the speaker's rhythm.
4. **Fillers and restarts:** `cut_words({clip, words:[...]})` by transcript index runs or text. Do not cut a hesitation that carries meaning, a joke's timing or a breath before a key line.
5. **Retakes:** pick one take per sentence (take-selection.md), then `keep_ranges({clip, ranges:[...]})` in source seconds, in script order.
6. **Check the cut:** `edit_report({audio:false})` for flash frames, empty frames and hard audio cuts (`declick_cuts` for the last). `get_transcript` on the result and read it once: a repeated opening means a hidden restart survived.
7. **Captions, after cutting:** `generate_subtitles` (instant and word-exact from the stored transcript). Style with `apply_text_look` or `apply_text_preset`. Then `edit_report({platform})` for caption speed, length and safe area.
8. **Report:** `history_diff({from})` and how to undo.
