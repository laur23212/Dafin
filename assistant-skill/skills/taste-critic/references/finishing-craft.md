# Finishing craft: what separates a finished edit from a rough one

**Provenance:** general post-production practice, written for Dafin's ops. Numbers are conventions with their source named, not rules. The user's style and request outrank this file; a deliberate choice (a hard cut to silence, a jump cut as rhythm) is not a fault.

`edit_report` measures part of this. The rest needs `frames`, `capture` and listening through the mix waveform.

## Measured by edit_report

| Tell | Why it reads as amateur | Fix |
|---|---|---|
| Flash frame (a clip under 3 frames) | A one-frame image flickers; viewers notice even when they cannot name it | delete it or extend it |
| Black flash (a gap of a few frames) | Reads as a mistake, not a pause | close the gap |
| Hard audio cut | Two sounds meeting with no ramp can click | `declick_cuts`, or a crossfade |
| Captions too fast | Over about 20 characters a second (Netflix English guide) viewers stop reading or stop watching | fewer words, longer cue |
| Captions too long | Over 42 characters a line or more than 2 lines (same guide) | split or break |
| Text under the app's buttons | On a phone the like column and caption block cover it | move the box |
| True peak above -1 dBTP | Lossy encoding can clip it | lower or limit |
| Speaker hidden most of the time | Too many full-frame inserts in a talking head | fewer, framed inserts |

## Checked by looking and listening

- **Split edits (J and L cuts).** In interviews and dialogue, let the next shot's sound start before its picture (J) or the previous sound carry over the new picture (L). A straight cut where sound and picture change on the same frame is fine for impact, tiring everywhere. Only where the source has handles; never invent sound that was not recorded.
- **Cut on action or on a change of thought.** A cut lands best during a movement or right after a sentence turns. Check two or three cuts with `frames({at:[t-0.2, t, t+0.2]})`.
- **Shot-to-shot colour.** Adjacent shots of the same scene should match in warmth and brightness, and a speaker's skin should not change between cuts. Compare neighbouring frames; correct the insert, not the speaker (`broll-discipline.md`).
- **Music under speech.** Speech stays clear: `duck_under` the music on the dialogue track; avoid music that fights the voice's frequency range.
- **Room tone.** A pause cut to digital silence sounds like a dropout (`audio_dropout` in the report). Keep a little room tone or music under it.
- **Consistency.** One caption style, one title style, one transition family per video unless the change means something.
- **Endings.** Fade the music out or end it on a beat; do not cut it mid-phrase. Give the last frame a moment to breathe.

## Order

Picture lock → audio clean and level → music and effects → captions and titles → colour → `edit_report` → export → `verify_export`. Fixing audio levels after captions are timed is fine; re-cutting after captions are timed means regenerating them.
