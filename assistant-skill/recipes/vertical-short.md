# A vertical short from a horizontal edit

Use when the user wants a 9:16 version for Shorts, Reels or TikTok. A portrait version is its own project when the landscape one must stay as it is: save it under a new name first (or use AI › Smart short clips in the app, which makes linked editions).

1. **Start point:** `list_history({limit:1})`, `take_snapshot`.
2. **Canvas:** `set_project_setup({width:1080, height:1920})`. Clips keep their place on the new canvas; the picture will be letterboxed until reframed.
3. **Reframe:** for footage with a person, `detect_faces` (poll `face_detection_status`), then `auto_reframe({clip, mode:"face", aspect})` on each clip. Without a face model, `mode:"center"`. `auto_reframe` cannot make a crop sharper than the canvas: say so if the source is small.
4. **Length:** the table behind `verify_export` lists Shorts at 180 s, Reels 90 s, TikTok 600 s (guidance; platforms change limits). Cut to the strongest part with `keep_ranges` or `cut_words` if it is longer.
5. **Captions:** large, short lines, one keyword highlighted at most (see `styles/shorts.json`). `generate_subtitles` with a small `max_words_per_cue`.
6. **Check:** `edit_report({platform:"shorts"})` (or `reels`, `tiktok`): caption boxes outside the app's buttons and captions, reading speed, flash frames, loudness about -14 LUFS with true peak under -1 dBTP.
7. **Export and verify:** an export preset for vertical (`list_export_presets`), `export_status`, then `verify_export({path, platform})`.
8. **Report:** `history_diff({from})`, what was reframed and how, anything the reframe could not keep in frame.
