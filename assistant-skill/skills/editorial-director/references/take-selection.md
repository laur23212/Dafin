# Choosing takes from a multi-take talking-head recording

**Provenance:** adapted for Dafin's real ops from the take-selection notes of Ghost Editor (kurbaitaev, MIT), which in turn credit talking-head-reel (MIT). The numbers below (padding, pause lengths) are that project's tested starting values, not Dafin-verified rules. Dafin's own tool results and the user's wishes outrank this file.

Use it when one recording holds the same script read two or three times: restarts, "okay, again", false starts, a clean run near the end. The job is to keep one version of each sentence, in script order, with as few cuts as possible.

## Before cutting

1. Get the script the speaker meant to say. Ask once, or rebuild it from the fullest take and say you did.
2. `get_transcript` (or `transcribe` when there is none; Dafin's own Whisper, never another model). Check whether the word times are **aligned** (measured) or estimated. Estimated times do not support frame-accurate cuts; say so instead of promising them.
3. `list_protected_ranges` and `inspect`. A protected range is never cut, whatever the take.

## Picking a take for each sentence

1. Number the script's sentences. Tag every transcript segment with the sentence it is a take of, or `x` for restarts, mutters and abandoned starts.
2. For each sentence prefer the take that:
   - carries the script's meaning (live wording is often better than the written one);
   - has no stumble or filler inside it that the speaker would cut;
   - comes later when all else is equal, because people warm up.
3. When consecutive sentences come in one breath, keep the run as one segment instead of the best of each. One cut beats four, and the delivery stays continuous.
4. Take a one-liner from another run only if the framing and light match. A different lighting or framing shows at the cut.
5. A line the speaker never said does not appear, not as a caption and not as a card. If a joke in the script was not delivered, say so in the final report.

## Cut points

- Start about 0.10 to 0.15 s before the first word; end about 0.20 to 0.30 s after the last word, and never later than the next spoken word.
- A pause inside a take longer than about 1 s can go. A pause under about 0.5 s stays: it is the speaker's rhythm.
- A word that lasts seconds in the transcript is a smeared word: the real sound is somewhere inside it. Check with `detect_silence` and `get_waveform` on that range and start just before the last sound.
- Use `keep_ranges` or `cut_words` with `dry_run` first. Several edits go in one `apply`, so the whole cut is one undo step. `apply` is not atomic: read `done` and `stopped`, and stop on the first failure.

## Hidden restarts

On a long recording Whisper can merge a restart into one clean sentence, or skip a short false start. Before calling the cut done, transcribe the result again (or `get_transcript` on the new timeline) and look for an opening that repeats. If words are suspiciously long or a quick restart vanished, split that stretch at its silences and transcribe the pieces.

## Glances

Blinks, quick glances and small nods are part of talking; they stay. Only a real look-away (eyes down at notes or closed for about half a second or more, head turned well away) needs a fix: trim it, punch in, hold the graphic already on screen, and only then cover it (see `broll-discipline.md`). Judge from `frames`, never from the transcript.

## Report

End by saying which takes were kept, which sentences came from a spliced take, anything not delivered, and how to undo (`undo_to` the snapshot taken before the cut).
