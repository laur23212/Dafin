# Checks, loops and delivery

## The frame check (before showing anything)

Take `frames({at:[0, 1, 2.2, 4.4, 6.6, 7.9]})` and a `capture` of the last frame (8 − 1/fps), at the times of the piece on the timeline. Look at every one.

- **The move runs:** 0, 1 and 2.2 all differ. If two match, part of the recipe is not animating (a key on the wrong clip, a muted property, a preset that was reset).
- **The fit:** no text runs past its box or the frame, nothing is cut off, at any of the moments.
- **The still:** pause on 4.4. The point of the piece reads from that one frame.
- **The brand:** every colour and font on screen is one the user gave (or an agreed default).
- **The facts:** every number and name matches the source character for character; sample data still shows its label.
- **The first frame:** the font at 0 is the real one, not a fallback.

Fix what fails, look again, keep the earlier version (`list_history` makes it easy to compare), and report only problems actually seen. If nothing is wrong, say so and do not invent a revision.

## Loops

- In loop mode every animated property ends where it began. Put the return's last key on the clip's last frame (8 − 1/fps) with the start values; an eased return arrives with almost no speed, so the one repeated frame at the seam is invisible.
- Compare frame 0 and the last frame with `capture`. They must look the same; anything that differs (a creeping bar that never resets, a loop preset out of phase) is a visible jump.
- Loop presets on text (`period`) must divide the loop length evenly, or set `period:0` for one pass over the clip.
- Do not judge motion at the halfway frame of a back-and-forth move: a sine is back at its start there. Compare the frame of greatest change with frame 0.
- For a GIF, `export_video({gif:true})` (15 fps unless set). Look at the GIF at the size it will be seen.

## Hold mode (under narration)

The move plays once and the finished frame holds to the end of the clip, so nothing resets mid-sentence. Cut the active move to about 1.4 s for a fast edit. Check the frame on which the narration names the thing: it must already be settled.

## Vertical Reel / TikTok version

A portrait version is its own sequence or project, with its own layout and captions; never only a centre crop of the wide one (`auto_reframe` can help with footage, not with designed graphics).

- Canvas 1080×1920. The apps draw buttons, captions and the profile over the edges: keep every word and logo between y 360 and y 1420, and out of the right 120 px.
- A two-line hook at the top of the safe zone, short enough to read in a second with the sound off. A 16:9 shot scaled to 1080 wide is 608 px tall and sits well at about y 660.
- A logo over footage vanishes on bright frames: give it its own dark rounded tile.
- Check at phone size with `capture`.

## Export

Export only when the user asks. `list_export_presets` then `export_with_preset`, or `export_video` with every setting you care about (it inherits what you leave out). Dafin's ordinary (SDR) export is tagged limited (TV) range, which is what Instagram and TikTok expect; pick H.264 MP4, not HEVC, for upload. If the user's agent has `ffprobe`, check the file: `h264`, the right size, `yuv420p`, one audio stream. A silent piece may need a silent audio track for some uploaders; mention it, do not assume.

## When the user says "it looks a bit cheap"

Go through these in order and change one thing at a time:

1. Is anything crossfading that should be one object changing shape?
2. Is the hold dead? Add one small living detail.
3. Do things move all at once? Stagger by 2–4 frames.
4. Are entrances linear or bouncing without reason? Use `expoOut` or `cubicOut`; keep overshoot for one accent.
5. Is it small in the frame? Scale the composition up to the margins.
6. Are colours or fonts off-brand? Replace them with the given values.
