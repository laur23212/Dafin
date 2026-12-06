# Finish and check

Use when the edit is cut and the user wants it ready to publish, or before any export.

## 1. Mark the starting point

- `list_history({limit:1})`: note `current`. That index is the "before" of the final report.
- `take_snapshot({label:"before finishing"})`.

## 2. Measure

- `edit_report({platform})` with the destination if the user named one (`shorts`, `reels`, `tiktok`, `youtube`; `podcast` or `broadcast` for those deliveries). Without a destination, leave `platform` out.
- Read `verdict`, `counts` and the `findings` (fails first). Each finding has `at`, `detail` and a `fix` naming the op.

## 3. Fix, in this order

1. **flash_frame** (fail): a clip under 3 frames. Usually a leftover from a cut. `delete_clip`, or `set_duration` if it is meant to be there. Look first: `frames({at:[at]})`.
2. **empty_frame** (fail under 0.25 s): nothing on screen for a frame or a few. Close the gap (`move_clip`, or `close_gap`). A longer empty stretch may be intended (a beat of black); ask if unsure.
3. **hard_audio_cut** (warn): `declick_cuts()` fixes all of them in one undo step with 20 ms audio-only fades. Use a crossfade (`add_transition`) instead where the two sounds should blend.
4. **true_peak / clipping** (fail / warn): find the loud clip with `audio_measure` on clips, then `set_volume` on it, or a limiter with `add_audio_effect`. Never raise the whole mix to hit a number.
5. **loudness** (warn): only when a platform is named. Level the voice first (`normalize_volume` on the dialogue clips), then the music under it (`duck_under`). Measure again.
6. **caption_speed / caption_length / caption_duration** (warn): shorten the text (keep the meaning), split the cue, or hold it longer: `set_subtitle_cues` (replaces the whole list: read it from `inspect({clips:true, cues:true})` first) or `upsert_subtitle_cue`. Never change what the speaker said into something they did not say.
7. **safe_area** (warn): move the box out of the app's UI (`set_transform`), then `capture` to see it.
8. **jump_cut** (info): a style choice. In a talking head, a 10–20 % punch-in on one side (`set_transform`) or a cutaway makes it read as intended.
9. **audio_dropout** (info): a gap in the mix. Intended pause? Otherwise room tone or music under it.

Put the fixes for one category in one `apply` (one undo step each). Use `{"$ref":"N.id"}` when an op needs an id an earlier op in the same batch returned. Use `atomic:true` when a half-done fix would be worse than none.

## 4. Measure again

- `edit_report` again with the same arguments. Repeat step 3 until no fail remains. A warning you leave on purpose goes in the report with its reason.

## 5. Export and check the file

- `list_export_presets`, then `export_with_preset({path, preset})` (or `export_video`). Saving and exporting are outside undo.
- Poll `export_status` until it is done.
- `verify_export({path, platform})`. A fail here (aspect, codec, fps, true peak) means the file is not ready; fix and export again.

## 6. Report

- `history_diff({from:<the index from step 1>})`: what changed, by clip.
- Tell the user: what was fixed, what was left and why, the measured loudness and true peak of the file, and how to go back (`undo_to` the index from step 1).
