        ,
        { "remove_asset", "media", "Delete a bin row",
          "Remove an asset from the media bin. Clips already placed on the timeline keep playing and "
          "are NOT deleted.",
          objectSchema({{QStringLiteral("asset"), assetRefProp()}},
                       {QStringLiteral("asset")}),
          false, true },
        { "replace_asset", "media", "Swap source file",
          "Point an existing bin row at a different file. Every clip using the asset switches to the "
          "new media, keeping its trim and timeline position — trims past the new file's duration are "
          "clamped downstream.",
          objectSchema({{QStringLiteral("asset"), assetRefProp()},
                        {QStringLiteral("path"), stringProp(QStringLiteral("Absolute path or file:// URL; must exist"))}},
                       {QStringLiteral("asset"), QStringLiteral("path")}) },
        { "refresh_asset", "media", "Re-read a file changed on disk",
          "Re-probe an asset's own file after it was rewritten at the same path, and drop every "
          "cached decode, thumbnail, waveform and preview proxy of the old content. Keeps the asset's "
          "name, bin trim and rotation; clips keep the asset and are clamped if the media got "
          "shorter. Blocks until the probe lands (15s cap). import_media of the same path does this "
          "on its own when the file's size or modification time changed; use this when they did "
          "not (e.g. a copy that preserved mtime). Returns {assets:[{id, index, name, kind, dur, "
          "pending}], stale} — stale:true means the file could not be re-read (or is now another "
          "kind of media) and the asset still describes the old file.",
          objectSchema({{QStringLiteral("asset"), assetRefProp()}}, {QStringLiteral("asset")}) },
        { "export_asset_image", "media", "Export a still from an asset",
          "Write an image file from a bin asset (its poster frame for video). Creates parent folders. "
          "The format follows the path's extension.",
          objectSchema({{QStringLiteral("asset"), assetRefProp()},
                        {QStringLiteral("path"), stringProp(QStringLiteral("Absolute output path, extension picks the format"))}},
                       {QStringLiteral("asset"), QStringLiteral("path")}) },
        { "import_media_bytes", "media", "Import from base64",
          "Decode base64 bytes to a file, then import it like import_media. ALWAYS pass an explicit "
          "`path`: with only `name` the file is written to a temporary directory that is deleted as "
          "soon as the call returns, leaving the asset pointing at a missing file. Returns the same "
          "shape as import_media.",
          objectSchema({{QStringLiteral("data"), stringProp(QStringLiteral("Base64-encoded file bytes"))},
                        {QStringLiteral("name"), stringProp(QStringLiteral("Filename hint (e.g. clip.mp4). Used only when path is omitted."))},
                        {QStringLiteral("path"), stringProp(QStringLiteral("Absolute write path — strongly recommended; parent folders are created"))}},
                       {QStringLiteral("data")}) },
        { "import_url", "media", "Download a file from a web link into the bin",
          "Download a direct https link to a media file (mp4, webm, mov, mp3, wav, png, jpg, gif, Lottie .json) "
          "into the media bin: the Stock Media panel's \"Paste a direct file link\" box. For a page on a site "
          "(YouTube, Vimeo, Instagram…) use market_resolve instead; to find media use market_search on a "
          "library.* source (Internet Archive, NASA, Wikimedia Commons…). Blocks for wait seconds (default 120, "
          "0 returns {job} at once) and returns {result:{asset, path}, job}. place:{at, track, new_track} puts "
          "it on the timeline once it is in (one undo step) and adds {clip, placed, requested, reason?}. "
          "A failed download comes back {ok:false, error:download_failed, detail, job}. Not undoable.",
          objectSchema({{QStringLiteral("url"), stringProp(QStringLiteral("Direct https link to the file"))},
                        {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to block for the download; 0 returns immediately"), 0, 600), 120)},
                        {QStringLiteral("place"), objectSchema({{QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds (default: playhead)"))},
                                                                {QStringLiteral("track"), integerProp(QStringLiteral("Track index"))},
                                                                {QStringLiteral("new_track"), boolProp(QStringLiteral("Place on a new track"))}})}},
                       {QStringLiteral("url")}),
          false, false, false },

        { "load_project", "project", "Open a project file",
          "Load a .drift bundle or a JSON document from Save as JSON, replacing the open timeline. "
          "JSON is an import: inspect.path stays empty and save_project still needs a .drift path. "
          "DISCARDS unsaved changes without warning and clears the undo stack — save_project first "
          "if the current project matters (inspect.dirty tells you). Media whose file was rewritten "
          "in place since the project was saved is re-probed before this returns: those asset ids "
          "are in reprobed (new duration, clips clamped if it got shorter), and any that could not "
          "be re-read in stale.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute .drift or .json path"))}},
                       {QStringLiteral("path")}),
          false, true },
        { "new_project", "project", "Throw away the open timeline and start blank",
          "Discard the current timeline and create an empty project. DISCARDS unsaved changes without "
          "warning and clears the undo stack — check inspect.dirty and save_project first. "
          "Pass width+height (and optionally fps) to set the canvas in the same call; omitted values keep "
          "the project defaults. The user is never prompted with the layout chooser.",
          objectSchema({{QStringLiteral("width"), integerProp(QStringLiteral("Canvas width pixels; requires height"))},
                        {QStringLiteral("height"), integerProp(QStringLiteral("Canvas height pixels; requires width"))},
                        {QStringLiteral("fps"), integerProp(QStringLiteral("Frames per second"))}}),
          false, true },
        { "close_project", "project", "Close the open timeline and return to the start screen",
          "Discard the current timeline and show the start screen, like the header's Close project. "
          "DISCARDS unsaved changes without warning and clears the undo stack — check inspect.dirty "
          "and save_project first. Afterwards the open document is an empty, untitled project; "
          "new_project or load_project leaves the start screen.",
          objectSchema({}),
          false, true },
        { "package_project", "project", "Save bundled copy",
          "Write a copy of the project with all media embedded. Async: returns {started:true, path} "
          "immediately — poll inspect({detail:true}).jobs.package.{active,progress} until active is false.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute output .drift path"))}},
                       {QStringLiteral("path")}) },
        { "cancel_package", "project", "Abort a running package_project",
          "Cancel an in-flight package job. Returns ok even when nothing was running; confirm with "
          "inspect({detail:true}).jobs.package.active.",
          objectSchema({}) },
        { "cancel_export", "project", "Abort a running export_video",
          "Cancel an in-flight export. Returns ok even when nothing was running; confirm with "
          "export_status. Use this before a new export_video if one is already busy.",
          objectSchema({}) },
        { "apply_canvas_crop", "project", "Cut the canvas down to a pixel rectangle",
          "Crop the project canvas to a pixel rectangle, changing the project width/height. Clip "
          "transforms are rebased onto the new canvas. width and height must be > 0.",
          objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("Left pixels"))},
                        {QStringLiteral("y"), numberProp(QStringLiteral("Top pixels"))},
                        {QStringLiteral("width"), numberProp(QStringLiteral("Width pixels, must be > 0"))},
                        {QStringLiteral("height"), numberProp(QStringLiteral("Height pixels, must be > 0"))}},
                       {QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("width"), QStringLiteral("height")}) },

        { "move_track", "timeline", "Change which lane sits above which",
          "Move a track from one index to another; the tracks between them shift. Every track index "
          "and every track+index clip reference you hold is invalidated — re-read inspect after this.",
          objectSchema({{QStringLiteral("from"), integerProp(QStringLiteral("Source track index"))},
                        {QStringLiteral("to"), integerProp(QStringLiteral("Destination track index"))}},
                       {QStringLiteral("from"), QStringLiteral("to")}) },
        { "set_track_waveform", "timeline", "Toggle the waveform drawing on a lane (cosmetic)",
          "Toggle waveform display on an audio/video track row. Cosmetic — does not affect rendering "
          "or export.",
          objectSchema({{QStringLiteral("track"), integerProp(QStringLiteral("Track index"))},
                        {QStringLiteral("show"), boolProp(QStringLiteral("Show waveform"))}},
                       {QStringLiteral("track"), QStringLiteral("show")}) },
        { "set_track_height", "timeline", "Resize a lane",
          "Set the track's row height multiplier, 0.6..4.0. Cosmetic — does not affect "
          "rendering or export.",
          objectSchema({{QStringLiteral("track"), integerProp(QStringLiteral("Track index"))},
                        {QStringLiteral("scale"), numberProp(QStringLiteral("Height multiplier"), 0.6, 4.0)}},
                       {QStringLiteral("track"), QStringLiteral("scale")}) },
        { "select_clip", "timeline", "Focus one clip",
          "Select exactly one clip, replacing any previous selection. REQUIRED before the "
          "selection-based ops, which take no clip argument: separate_audio, unlink_audio, link_clips, "
          "merge_clips, align_clip_left, align_clip_right, copy_selection, cut_selection. "
          "freeze_frame and paste_at_playhead are playhead-based — seek first, do not select.",
          objectSchema(clipRefProps()) },
        { "clear_selection", "timeline", "Deselect every clip so selection-based ops stop applying",
          "Clear the clip selection. Selection-based ops fail afterwards until you select again.",
          objectSchema({}) },
        { "select_all_clips", "timeline", "Select every clip before copy_selection or cut_selection",
          "Select every clip on the timeline. Useful before copy_selection or cut_selection.",
          objectSchema({}) },
        { "copy_selection", "timeline", "Copy to clipboard",
          "Copy the selected clips to the internal clipboard. Acts on the current selection — call "
          "select_clip or select_all_clips first. Paste with paste_at_playhead.",
          objectSchema({}) },
        { "cut_selection", "timeline", "Cut to clipboard",
          "Cut the selected clips to the internal clipboard, removing them from the timeline. Acts on "
          "the current selection — call select_clip or select_all_clips first.",
          objectSchema({}), false, true },
        { "paste_at_playhead", "timeline", "Drop the copied/cut clips at the playhead",
          "Paste the internal clipboard at the playhead. Requires an earlier copy_selection or "
          "cut_selection; returns ok with no effect when the clipboard is empty. Playhead-based — "
          "seek first; selecting a clip does not change where this lands. Returns {ids:[…], n} of "
          "the new clips.",
          objectSchema({}) },
        { "separate_audio", "timeline", "Pull a video clip's audio onto its own lane",
          "Detach the audio of the selected video clip onto its own audio track. Acts on the current "
          "selection — call select_clip first; fails bad_args when nothing separable is selected.",
          objectSchema({}) },
        { "unlink_audio", "timeline", "Break A/V link",
          "Break the link between paired audio/video clips in the selection so they can be moved and "
          "trimmed independently. Acts on the current selection — call select_clip first; fails "
          "bad_args when no linked clips are selected.",
          objectSchema({}) },
        { "link_clips", "timeline", "Pair clips so they move and trim together",
          "Link two or more selected, currently unlinked clips (typically a video and an audio from "
          "different media) so they select, move, split and delete together, and trimming one moves the "
          "others' matching edge by the same amount, while each keeps its own duration and speed. Acts on the current selection — call select_clips first; fails "
          "bad_args when fewer than two unlinked clips are selected.",
          objectSchema({}) },
        { "make_composite", "timeline", "Collapse clips into one composite clip",
          "Move the selected clips (with their linked audio and pinned adjustments) into a new nested "
          "timeline and put one composite clip in their place, plus a composite item in the bin. "
          "Acts on the current selection — call select_clips first. Only on the main timeline, and "
          "the selection must not already contain a composite. Returns {clip, sequence, asset}.",
          objectSchema({}) },
        { "dissolve_composite", "timeline", "Turn a composite back into its clips",
          "Release the selected composite clip's inner clips onto the main timeline at their original "
          "times, cut to the composite's trim, and remove the composite. The composite's own effects, "
          "transform, fades and keyframes are discarded. Fails when the composite is ramped, reversed "
          "or not at 1x. Acts on the current selection — call select_clip first.",
          objectSchema({}) },
        { "open_composite", "timeline", "Edit inside a composite",
          "Open a composite's timeline in its own tab and make it the timeline every other op edits "
          "(tracks, clips, inspect). Name it by a composite clip (clip or track+index), by sequence "
          "id, or pass main:true to return to the main timeline. Export always renders the main "
          "timeline. Not an undo step.",
          objectSchema(mergeProps({{QStringLiteral("sequence"), stringProp(QStringLiteral("Sequence id from list_composites"))},
                                   {QStringLiteral("main"), boolProp(QStringLiteral("Switch back to the main timeline"))}},
                                  clipRefProps())) },
        { "list_composites", "timeline", "Composites, their tabs and which is open",
          "List every composite: {sequence, asset, name, duration, open, active}. active marks the "
          "timeline being edited; activeSequence is empty on the main timeline.",
          objectSchema({}), true },
        { "flatten_composite", "timeline", "Render a composite clip to a video file",
          "Render the composite clip's range to a new video file, add it to the bin and swap the "
          "clip (and audio separated from it) over to it. Async: returns {started:true}; poll "
          "export_status. Transparency around the composite's content becomes the project "
          "background.",
          objectSchema(clipRefProps()) },
        { "merge_clips", "timeline", "Join adjacent clips, or several subtitle clips into one",
          "Merge the selected adjacent clips on one track back into a single clip. Acts on the current "
          "selection — select the clips first; fails bad_args when the selection cannot be merged. "
          "Two or more subtitle clips on one track (select_clips) always merge, gaps allowed: the "
          "result spans first start to last end, holds every cue, and keeps the earliest clip's "
          "style and transform. Pass track instead to merge every subtitle clip on that track, "
          "ignoring the selection.",
          objectSchema({{QStringLiteral("track"),
                         integerProp(QStringLiteral("Merge every subtitle clip on this track"))}}) },
        { "align_clip_left", "timeline", "Snap start to zero",
          "Move the selected clip so it starts at 0. Acts on the current selection — call select_clip "
          "first.",
          objectSchema({}) },
        { "align_clip_right", "timeline", "Snap end to duration",
          "Move the selected clip so it ends at the project duration. Acts on the current selection — "
          "call select_clip first.",
          objectSchema({}) },
        { "set_clip_name", "timeline", "Rename a clip",
          "Set the clip's display name on the timeline. Cosmetic; does not touch the bin asset.",
          objectSchema(mergeProps({{QStringLiteral("name"), stringProp(QStringLiteral("New name, must be non-empty"))}},
                                  clipRefProps()),
                       {QStringLiteral("name")}) },
        { "add_bookmark", "timeline", "Mark a time",
          "Add a bookmark at `at` seconds. Does not return its index — bookmarks are addressed by "
          "position in inspect({detail:true}).bookmarks, so re-read that before removing or updating.",
          objectSchema({{QStringLiteral("at"), numberProp(QStringLiteral("Seconds"))},
                        {QStringLiteral("label"), stringProp(QStringLiteral("Label"))}},
                       {QStringLiteral("at")}) },
        { "remove_bookmark", "timeline", "Remove a marker by its position in the bookmark list",
          "Remove a bookmark by its position in inspect({detail:true}).bookmarks. Later bookmarks shift "
          "down one index.",
          objectSchema({{QStringLiteral("index"), bookmarkIndexProp()}},
                       {QStringLiteral("index")}),
          false, true },
        { "update_bookmark", "timeline", "Move or relabel an existing marker",
          "Update a bookmark's time and/or label. Pass BOTH at and label: an omitted field is read back "
          "from the existing bookmark, and an out-of-range index is not checked on that path. Verify "
          "the index against inspect({detail:true}).bookmarks first.",
          objectSchema({{QStringLiteral("index"), bookmarkIndexProp()},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Seconds; omitted keeps the current time"))},
                        {QStringLiteral("label"), stringProp(QStringLiteral("Label; omitted keeps the current label"))}},
                       {QStringLiteral("index")}) },
        { "go_to_bookmark", "timeline", "Seek to bookmark",
          "Move the playhead to a bookmark, addressed by its position in "
          "inspect({detail:true}).bookmarks.",
          objectSchema({{QStringLiteral("index"), bookmarkIndexProp()}},
                       {QStringLiteral("index")}) },
        { "freeze_frame", "timeline", "Hold current frame",
          "Insert a still of the frame under the playhead as a new clip. Uses the playhead, not a clip "
          "argument and not the selection — seek first. Returns {id, track, index} of the new still.",
          objectSchema({}) },

        { "set_flip", "canvas", "Mirror a clip",
          "Set horizontal and/or vertical flip. Omitted axes keep their current value. At least one of "
          "flipH/flipV is required.",
          objectSchema(mergeProps({{QStringLiteral("flipH"), boolProp(QStringLiteral("Flip horizontally"))},
                                   {QStringLiteral("flipV"), boolProp(QStringLiteral("Flip vertically"))}},
                                  clipRefProps())) },
        { "get_clip_crop", "canvas", "Read which part of the source a clip shows",
          "Read a video or image clip's crop. Returns crop: {x, y, w, h} as fractions 0..1 of the "
          "displayed (rotation-corrected) source, angle (straighten, degrees clockwise), cropped "
          "false for the full, unturned frame, and, when the "
          "source size is known, sourceWidth/sourceHeight and the same window in source pixels. The "
          "top-level x/y/w/h are the clip's canvas box, not the crop.",
          objectSchema(clipRefProps()),
          true, false, true },
        { "set_clip_crop", "canvas", "Crop a clip to part of its source",
          "Crop a video or image clip to a window of its source, undoable like the inspector's crop. "
          "units normalized (default) takes fractions 0..1; pixels takes source pixels and needs the "
          "source size (see get_clip_crop). Omitted fields keep their current value; reset: true "
          "restores the full, unturned frame. angle straightens: the picture turns clockwise by that "
          "many degrees about its centre (negative = anticlockwise) and the window is cut from the "
          "turned picture, so a tilted horizon can be levelled; corners the turned picture does not "
          "reach are transparent, so shrink w/h to hide them. Omit angle to keep the current one. "
          "The window is clamped inside the source. The clip's on-canvas "
          "size is rescaled to the new crop's aspect, the way the inspector does it. Does not crop "
          "the project canvas (apply_canvas_crop). Returns crop as get_clip_crop does.",
          objectSchema(mergeProps({{QStringLiteral("x"), numberProp(QStringLiteral("Left edge"))},
                                   {QStringLiteral("y"), numberProp(QStringLiteral("Top edge"))},
                                   {QStringLiteral("w"), numberProp(QStringLiteral("Width, > 0"))},
                                   {QStringLiteral("h"), numberProp(QStringLiteral("Height, > 0"))},
                                   {QStringLiteral("angle"), numberProp(QStringLiteral("Straighten, degrees clockwise"), -180, 180)},
                                   {QStringLiteral("units"),
                                    propWithDefault(enumProp(QStringLiteral("Units of x/y/w/h"),
                                                             {QStringLiteral("normalized"), QStringLiteral("pixels")}),
                                                    QStringLiteral("normalized"))},
                                   {QStringLiteral("reset"), boolProp(QStringLiteral("Restore the full frame; ignores x/y/w/h/angle"))}},
                                  clipRefProps())) },
        { "set_blend_mode", "canvas", "Multiply/screen/overlay a clip onto the layers below",
          "Set how the clip composites over the layers below it. Unrecognised values silently fall back "
          "to normal.",
          objectSchema(mergeProps({{QStringLiteral("mode"),
                                    enumProp(QStringLiteral("Blend mode; unknown values fall back to normal"),
                                             {QStringLiteral("normal"), QStringLiteral("multiply"),
                                              QStringLiteral("screen"), QStringLiteral("overlay"),
                                              QStringLiteral("add"), QStringLiteral("darken"),
                                              QStringLiteral("lighten")})}},
                                  clipRefProps()),
                       {QStringLiteral("mode")}) },
        { "set_mask", "canvas", "Show only part of a clip: rectangle, ellipse, freeform, matte",
          "Set the clip's mask. This REPLACES the whole mask — it is not a patch. Every omitted key "
          "reverts to its default, and omitting `shape` turns the mask off entirely, so read the "
          "current mask from inspect({clips:true,detail:true}) and send it back with your changes "
          "merged in.",
          objectSchema(mergeProps({{QStringLiteral("mask"), maskSchema()}},
                                  clipRefProps()),
                       {QStringLiteral("mask")}) },
        { "set_fade", "canvas", "Fade a clip's audio/video in or out over N seconds",
          "Set fade-in and fade-out lengths in seconds. Omitted ends keep their current value. A fade "
          "reveals the canvas background (the project background colour or blur), not black. Use "
          "set_fade_curve to change the fade's shape.",
          objectSchema(mergeProps({{QStringLiteral("in"), numberProp(QStringLiteral("Fade in seconds"))},
                                   {QStringLiteral("out"), numberProp(QStringLiteral("Fade out seconds"))}},
                                  clipRefProps())) },
        { "set_fade_curve", "canvas", "Make a fade linear, smooth, equal-power or custom",
          "Set the shape of this clip's fades, either by preset (`curve`) or by explicit control "
          "points (`points`, which selects the custom curve). Exactly one of the two is required; when "
          "both are sent, points wins. Passing points opens and closes a transient curve session and "
          "closes any fade-curve session already open. A clip whose fade animation is set to Fade "
          "inherits this curve.",
          objectSchema(mergeProps(
              {{QStringLiteral("curve"),
                enumProp(QStringLiteral("Fade curve preset. Unknown values fall back to smooth."),
                         {QStringLiteral("linear"), QStringLiteral("smooth"),
                          QStringLiteral("equalPower"), QStringLiteral("custom")})},
               {QStringLiteral("points"),
                arrayProp(objectSchema({{QStringLiteral("t"), numberProp(QStringLiteral("Time 0..1 across the fade"))},
                                        {QStringLiteral("g"), numberProp(QStringLiteral("Gain 0..1"))}}),
                          QStringLiteral("Custom curve points, at least two. Selects the custom curve."))}},
              clipRefProps())) },
        { "set_clip_speed", "canvas", "Play a whole clip faster or slower (ramps: set_speed_curve)",
          "Set a single playback rate for the whole clip (1.0 = normal, 2.0 = double speed), 0.25..4. "
          "Keeps the timeline duration and scales the source span (srcOut = srcIn + duration × speed); "
          "the duration only changes when that span would run past the end of the source, where it "
          "becomes (source end − srcIn) / speed. So an untrimmed clip shrinks to fit when sped up, and "
          "a trimmed one plays further into its media. Works on video, audio and composite clips (a "
          "composite plays its nested timeline at that rate); other clips fail bad_args. Clears any "
          "speed curve — use set_speed_curve for a ramp.",
          objectSchema(mergeProps({{QStringLiteral("speed"), numberProp(QStringLiteral("Playback rate, e.g. 0.5 half speed, 2.0 double"))}},
                                  clipRefProps()),
                       {QStringLiteral("speed")}) },
        { "set_clip_reverse", "canvas", "Play a clip backwards",
          "Play the clip backwards. For video this kicks off an async proxy render — poll "
          "inspect({detail:true}).jobs.reverseRender.{active,progress,status} until active is false before "
          "exporting, and cancel it with cancel_reverse_render.",
          objectSchema(mergeProps({{QStringLiteral("reverse"), boolProp(QStringLiteral("Reversed"))}},
                                  clipRefProps()),
                       {QStringLiteral("reverse")}) },
        { "cancel_reverse_render", "canvas", "Stop reverse proxy",
          "Cancel the in-flight reverse proxy render. Returns ok even when nothing was running; "
          "confirm with inspect({detail:true}).jobs.reverseRender.active.",
          objectSchema({}) },
        { "set_animation", "canvas", "Animate a clip on entrance, exit or in a loop",
          "Set the clip's entrance (animIn), exit (animOut) or loop (animLoop) animation. Only the "
          "supplied fields change. Setting kind to fade makes the animation follow the clip's fade "
          "curve. animIn / animOut take the entrance kinds (fade … glitch); animLoop takes the loop "
          "kinds (float, pulse, heartbeat, swing, sway, hop, orbit, wobble, rubberBand, tada, breathe, "
          "spinLoop, shake, tremble, blink, flicker), where duration is one period and strength (0-3) "
          "scales the motion. A kind from the other group falls back to none.",
          objectSchema(mergeProps({{QStringLiteral("which"), enumProp(QStringLiteral("Which slot to animate"),
                                                                       {QStringLiteral("animIn"),
                                                                        QStringLiteral("animOut"),
                                                                        QStringLiteral("animLoop")})},
                                   {QStringLiteral("kind"),
                                    enumProp(QStringLiteral("Animation kind; unknown values fall back to none"),
                                             [] {
                                                 QStringList kinds{QStringLiteral("none")};
                                                 for (const drift::ClipAnimKindInfo &info : drift::clipAnimKindTable())
                                                     kinds.append(QLatin1String(info.id));
                                                 return kinds;
                                             }())},
                                   {QStringLiteral("strength"), numberProp(QStringLiteral("animLoop only: 0-3, 1 = normal"))},
                                   {QStringLiteral("duration"), numberProp(QStringLiteral("Seconds (animLoop: one period)"))},
                                   {QStringLiteral("ease"),
                                    enumProp(QStringLiteral("Easing; unknown values fall back to easeOut"),
                                             {QStringLiteral("linear"), QStringLiteral("easeInOut"),
                                              QStringLiteral("easeOut"), QStringLiteral("back")})},
                                   {QStringLiteral("curve"),
                                    enumProp(QStringLiteral("Fade curve used when kind is fade"),
                                             {QStringLiteral("linear"), QStringLiteral("smooth"),
                                              QStringLiteral("equalPower"), QStringLiteral("custom")})}},
                                  clipRefProps()),
                       {QStringLiteral("which")}) },
        { "set_shape_style", "canvas", "Restyle a shape clip's shading layers or geometry",
          "Patch a shape clip. A shape's look is a shading stack like a caption's (fill / stroke / "
          "shadow / glow / extrude layers, each solid, gradient, texture or effect painted): replace it "
          "with `layers`, patch one with `layer`, or use the legacy flat fill/stroke keys, which land on "
          "the \"fill\" and \"stroke\" layers. Only supplied keys change. Applies to shape clips only — "
          "silently does nothing on any other clip type. Numeric fields are validated against the ranges "
          "in the schema, and each geometry knob is read by a subset of shape kinds only. Every layer "
          "field and geometry knob is keyframable as shape.<key> (see set_keyframe).",
          objectSchema(mergeProps({{QStringLiteral("style"), shapeStyleSchema()}},
                                  clipRefProps()),
                       {QStringLiteral("style")}) },

        { "list_shapes", "shapes", "Find a shape id before add_shape",
          "Returns {shapes:[{id, label, cat, kind, aspect}], n} — cat is basic|arrows|bubbles|fun, "
          "aspect the default box width/height. Use id with add_shape or as set_shape_style style.kind.",
          objectSchema({{QStringLiteral("q"), stringProp(QStringLiteral("Case-insensitive substring over id/label/cat"))}}),
          true, false, true },
        { "list_stickers", "shapes", "Find a sticker id before add_sticker",
          "Returns {stickers:[{id, label, cat}], n}. Use id with add_sticker.",
          objectSchema({{QStringLiteral("q"), stringProp(QStringLiteral("Case-insensitive substring over id/label/cat"))}}),
          true, false, true },
        { "list_emoji", "shapes", "Search emoji by name or group before add_emoji",
          "Returns {emoji:[{id, label, cat}], n, groups:[…]} — id IS the emoji character, which is what "
          "add_emoji takes. q or group is required (the full catalog is ~1900 rows); q also matches "
          "hidden keywords.",
          objectSchema({{QStringLiteral("q"), stringProp(QStringLiteral("Case-insensitive substring over name, group and keywords"))},
                        {QStringLiteral("group"), stringProp(QStringLiteral("Exact group name from the groups list"))},
                        {QStringLiteral("limit"), propWithDefault(integerProp(QStringLiteral("Max rows"), 1, 2000), 50)}}),
          true, false, true },
        { "list_text_presets", "text", "Text style packs",
          "Returns {presets:[{id, label, sampleText, font, accent?, anim:{in?, out?, loop?}}], n} "
          "— accent is the word-accent rule of caption packs, anim the pack's animation preset ids. "
          "Use id as the preset argument to add_text or apply_text_preset. q also matches font and "
          "accent.",
          objectSchema({{QStringLiteral("q"), stringProp(QStringLiteral("Case-insensitive substring over id/label"))}}),
          true, false, true },
        { "list_fonts", "text", "Find a font family for set_text style.fontFamily",
          "Returns {fonts:[{id, label, cat}], n} for fonts available on this machine. label is the "
          "family name — use it as style.fontFamily in set_text.",
          objectSchema({{QStringLiteral("q"), stringProp(QStringLiteral("Case-insensitive substring over id/label/cat"))},
                        {QStringLiteral("limit"), propWithDefault(integerProp(QStringLiteral("Max rows"), 1, 2000), 100)}}),
          true, false, true },
        { "add_shape", "shapes", "Place a shape",
          "Add a builtin shape clip (5 s, centred), creating a shape track when needed. Returns "
          "{id, track, index}; an unknown id fails not_found. Style it afterwards with "
          "set_shape_style (layers fill + stroke, geometry knobs) and animate with set_keyframe "
          "shape.<key>.",
          objectSchema({{QStringLiteral("shape"), stringProp(QStringLiteral("Shape id from list_shapes"))},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Start seconds (default: playhead)"))},
                        {QStringLiteral("track"), integerProp(QStringLiteral("Optional destination track; omitted picks or creates one"))}},
                       {QStringLiteral("shape")}) },
        { "add_sticker", "shapes", "Place a sticker",
          "Add a sticker clip, creating a track when needed. Returns {id, track, index}.",
          objectSchema({{QStringLiteral("sticker"), stringProp(QStringLiteral("Sticker id from list_stickers"))},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Start seconds (default: playhead)"))}},
                       {QStringLiteral("sticker")}) },
        { "add_emoji", "shapes", "Put an emoji character on the timeline",
          "Add an emoji clip. Takes the emoji CHARACTER (e.g. \"🎬\"), not a catalog id. Graphics share "
          "one track type, so with the target span already occupied this stacks onto its own lane "
          "rather than sliding down the timeline; pass track to choose one. Returns {id, track, index}.",
          objectSchema({{QStringLiteral("emoji"), stringProp(QStringLiteral("The emoji character itself, e.g. 🎬"))},
                        {QStringLiteral("name"), stringProp(QStringLiteral("Optional display name for the clip"))},
                        {QStringLiteral("track"), integerProp(QStringLiteral("Graphic track to place on (default: the first free one)"))},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Start seconds (default: playhead)"))}},
                       {QStringLiteral("emoji")}) },

        { "add_text_layer", "text", "Add a fill / stroke / shadow / glow / extrude layer to a caption",
          "Append a shading layer to the clip's text look, at its natural place in the stack "
          "(shadows behind, strokes under the fills, fills on top) unless `at` is given. Returns "
          "{layerId}. Adjust it with set_text_layer; inspect the stack via clip.textStyle.layers. Also "
          "accepts a shape clip (its stack is clip.shapeStyle.layers); add_shape_layer is the same tool.",
          objectSchema(mergeProps({{QStringLiteral("kind"), enumProp(QStringLiteral("Layer kind"),
                                                                      {QStringLiteral("fill"), QStringLiteral("stroke"), QStringLiteral("shadow"), QStringLiteral("glow"), QStringLiteral("extrude")})},
                                   {QStringLiteral("at"), integerProp(QStringLiteral("Insert index (0 = back-most); omitted = natural position"))}},
                                  clipRefProps()),
                       {QStringLiteral("kind")}) },
        { "set_text_layer", "text", "Change one shading layer of a caption or shape",
          "Partial patch of one layer by id (or index). Nested objects (paint, paint.gradient, "
          "paint.effect) merge key by key. Paint kinds: solid, gradient (multi-stop, animatable "
          "offset, offsetSpeed for a moving gradient, space block|line|word|glyph|accentRun), "
          "texture (image path), effect (shine, shimmer, neon-pulse, glitch, chrome, dissolve). "
          "Strokes take strokeAlign center|outside|inside, a dash pattern with dashOffset, trimStart/"
          "trimEnd for a write-on, and sketchLength/sketchDeviation for a hand-drawn wobble. "
          "set_shape_layer is the same tool.",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Layer id"))},
                                   {QStringLiteral("index"), integerProp(QStringLiteral("Layer index, when no id"))},
                                   {QStringLiteral("layer"), textLayerSchema(QStringLiteral("Fields to change"))}},
                                  clipRefProps()),
                       {QStringLiteral("layer")}) },
        { "remove_text_layer", "text", "Delete a shading layer",
          "Remove the layer and any keyframes on it. Works on text and shape clips.",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Layer id"))}}, clipRefProps()),
                       {QStringLiteral("id")}) },
        { "move_text_layer", "text", "Reorder shading layers",
          "Move the layer to index `to` (0 = back-most, drawn first). Works on text and shape clips.",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Layer id"))},
                                   {QStringLiteral("to"), integerProp(QStringLiteral("Destination index"))}},
                                  clipRefProps()),
                       {QStringLiteral("id"), QStringLiteral("to")}) },
        { "add_shape_layer", "canvas", "Add a fill / stroke / shadow / glow / extrude layer to a shape",
          "Same as add_text_layer, on a shape clip: returns {layerId}; a fresh shape already has layers "
          "\"fill\" and \"stroke\". Inspect the stack via clip.shapeStyle.layers.",
          objectSchema(mergeProps({{QStringLiteral("kind"), enumProp(QStringLiteral("Layer kind"),
                                                                      {QStringLiteral("fill"), QStringLiteral("stroke"), QStringLiteral("shadow"), QStringLiteral("glow"), QStringLiteral("extrude")})},
                                   {QStringLiteral("at"), integerProp(QStringLiteral("Insert index (0 = back-most); omitted = natural position"))}},
                                  clipRefProps()),
                       {QStringLiteral("kind")}) },
        { "set_shape_layer", "canvas", "Change one shading layer of a shape",
          "Same as set_text_layer, on a shape clip: partial patch of one layer by id (or index).",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Layer id"))},
                                   {QStringLiteral("index"), integerProp(QStringLiteral("Layer index, when no id"))},
                                   {QStringLiteral("layer"), textLayerSchema(QStringLiteral("Fields to change"))}},
                                  clipRefProps()),
                       {QStringLiteral("layer")}) },
        { "remove_shape_layer", "canvas", "Delete a shape's shading layer",
          "Remove the layer and any keyframes on it.",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Layer id"))}}, clipRefProps()),
                       {QStringLiteral("id")}) },
        { "move_shape_layer", "canvas", "Reorder a shape's shading layers",
          "Move the layer to index `to` (0 = back-most, drawn first).",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Layer id"))},
                                   {QStringLiteral("to"), integerProp(QStringLiteral("Destination index"))}},
                                  clipRefProps()),
                       {QStringLiteral("id"), QStringLiteral("to")}) },
        { "list_text_looks", "text", "One-click text looks",
          "Returns {looks:[{id, label, params:[{id,type,label,default,min,max}]}]}: Plain, Shadow, "
          "Lift, Hollow, Splice, Outline, Echo, Glitch, Neon, Background, Curve, Gradient, Shine, "
          "Chrome, Holographic. apply_text_look rewrites the layer stack from one.",
          objectSchema({}), true, false, true },
        { "apply_text_look", "text", "Give a caption a look (Neon, Shadow, Gradient…)",
          "Rewrite the clip's shading stack from the look's recipe and its params. The style keeps "
          "the look id: re-applying the SAME look with params adjusts just those params (the rest "
          "stay as they are), a different look starts from its defaults. Editing a layer by hand "
          "detaches the look. Clears packId. Fails type_mismatch on a non-text clip.",
          objectSchema(mergeProps({{QStringLiteral("look"), stringProp(QStringLiteral("Look id from list_text_looks"))},
                                   {QStringLiteral("params"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                                          {QStringLiteral("description"), QStringLiteral("Param overrides {id: value}")}}}},
                                  clipRefProps()),
                       {QStringLiteral("look")}) },
        { "list_text_animations", "text", "In / Out / Loop text animation presets",
          "Returns {presets:[{id, label, category, slots:[in|out|loop], sampleText, params:[…], "
          "flags:{unitLocked, orderLocked, easeLocked, durationLocked, mirrorForOut, mode}, builtIn, "
          "order}]}. `which` filters to one slot. Every In/Out preset takes duration, stagger, unit "
          "(block|character|word|line), order and ease plus its own params, except the controls its "
          "flags lock; Loop presets take period and amount. Categories: basic, character, word, "
          "kinetic, light, colour, hold, imported (user: ids from import_text_animation).",
          objectSchema({{QStringLiteral("which"), enumProp(QStringLiteral("Slot to list for (default all)"),
                                                            {QStringLiteral("in"), QStringLiteral("out"), QStringLiteral("loop")})},
                        {QStringLiteral("q"), stringProp(QStringLiteral("Filter by id/label substring"))}}),
          true, false, true },
        { "set_text_animation", "text", "Animate a caption in, out, or while on screen",
          "Set one of the three animation slots. `preset` picks a preset (a different id resets the "
          "params to its defaults unless keepControls is true; \"none\" clears). `duration`, "
          "`stagger`, `unit`, `order`, `ease` and `params` then fine-tune it — check the preset's "
          "flags from list_text_animations first: unitLocked/orderLocked/easeLocked/durationLocked "
          "mean that control is ignored. `animators` installs an inline AE-style animator tree "
          "instead of a preset (expert). Loop slots take `period` (0 = one pass over the whole clip: "
          "hold motion like tracking-drift) and `amount`. Fails type_mismatch on a non-text clip.",
          objectSchema(mergeProps({{QStringLiteral("which"), enumProp(QStringLiteral("Slot"),
                                                                       {QStringLiteral("in"), QStringLiteral("out"), QStringLiteral("loop")})},
                                   {QStringLiteral("preset"), stringProp(QStringLiteral("Preset id, or none"))},
                                   {QStringLiteral("params"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                                          {QStringLiteral("description"), QStringLiteral("Preset params {id: value}")}}},
                                   {QStringLiteral("duration"), numberProp(QStringLiteral("Seconds per unit"), 0.0, 10.0)},
                                   {QStringLiteral("stagger"), numberProp(QStringLiteral("Seconds between units"), 0.0, 2.0)},
                                   {QStringLiteral("unit"), enumProp(QStringLiteral("Unit"),
                                                                     {QStringLiteral("block"), QStringLiteral("character"), QStringLiteral("word"), QStringLiteral("line")})},
                                   {QStringLiteral("order"), enumProp(QStringLiteral("Order"),
                                                                      {QStringLiteral("forward"), QStringLiteral("backward"), QStringLiteral("centerOut"), QStringLiteral("random")})},
                                   {QStringLiteral("ease"), enumProp(QStringLiteral("Ease"),
                                                                     {QStringLiteral("linear"), QStringLiteral("easeIn"), QStringLiteral("easeOut"), QStringLiteral("easeInOut"), QStringLiteral("back"), QStringLiteral("bounce"), QStringLiteral("smooth")})},
                                   {QStringLiteral("period"), numberProp(QStringLiteral("Loop period seconds"), 0.0, 60.0)},
                                   {QStringLiteral("amount"), numberProp(QStringLiteral("Loop strength shortcut, for presets with an amount param"))},
                                   {QStringLiteral("delay"), numberProp(QStringLiteral("Seconds"), 0.0, 10.0)},
                                   {QStringLiteral("durationOverride"), numberProp(QStringLiteral("Seconds: total motion length overriding the preset's timing; 0 = preset default"), 0.0, 60.0)},
                                   {QStringLiteral("keepControls"), boolProp(QStringLiteral("When switching preset, keep duration/stagger/unit/order/ease/period/amount"))},
                                   {QStringLiteral("enabled"), boolProp(QStringLiteral("On/off"))},
                                   {QStringLiteral("animators"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                                                             {QStringLiteral("description"), QStringLiteral("Inline animator tree (expert)")}}}},
                                  clipRefProps()),
                       {QStringLiteral("which")}) },
        { "clear_text_animation", "text", "Remove a caption's in/out/loop animation",
          "Empties the slot.",
          objectSchema(mergeProps({{QStringLiteral("which"), enumProp(QStringLiteral("Slot"),
                                                                       {QStringLiteral("in"), QStringLiteral("out"), QStringLiteral("loop")})}},
                                  clipRefProps()),
                       {QStringLiteral("which")}) },
        { "import_text_animation", "text", "Import an After Effects / Lottie text animation as a preset",
          "Reads a Lottie JSON (or .lottie) whose text layer carries animators, or a Dafin preset "
          "file, and saves it as a user preset in the given slot's Imported category. Returns {id, "
          "unsupported:[…]} — the list says what the importer had to drop (expressions, 3D rotation…).",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute path to a .json / .lottie / .drifttextanim file"))},
                        {QStringLiteral("which"), enumProp(QStringLiteral("Slot to file it under (default: guessed from the motion)"),
                                                            {QStringLiteral("in"), QStringLiteral("out"), QStringLiteral("loop")})}},
                       {QStringLiteral("path")}) },
        { "apply_text_style_to_all", "text", "Copy a caption's style to every other subtitle clip",
          "Copies this clip's style (layers, look, animation; not its keyframes) to every other "
          "SUBTITLE clip on its track, or in the project with scope project — title (text) clips "
          "are left alone. Returns {changed}.",
          objectSchema(mergeProps({{QStringLiteral("scope"), enumProp(QStringLiteral("track (default) or project"),
                                                                       {QStringLiteral("track"), QStringLiteral("project")})}},
                                  clipRefProps())) },

        { "add_lottie", "motion", "Place a Lottie animation",
          "Add a Lottie (Bodymovin JSON) clip on a graphic track, creating one when needed. The "
          "document is the JSON text itself (inline, up to 8 MB) or an absolute .json path. Plays "
          "once at its own length unless duration is given; loop decides what happens past the "
          "end. Returns {id, track, index} plus the inspect summary: durationSec, width, height, "
          "fps, slots:[{id,type}], namedProperties, expressions, unsupported, hints. Read "
          "unsupported and expressions — Skottie evaluates no expressions, so an animation that "
          "relies on them renders static. A slot override that fails is reported in slotErrors "
          "and does not fail the add.",
          objectSchema({{QStringLiteral("json"), stringProp(QStringLiteral("Lottie JSON text, or an absolute path to a .json file"))},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Start seconds (default: playhead)"))},
                        {QStringLiteral("track"), integerProp(QStringLiteral("Optional destination graphic track; omitted picks or creates one"))},
                        {QStringLiteral("duration"), numberProp(QStringLiteral("Clip length in seconds (default: the animation's own length)"))},
                        {QStringLiteral("fit"), enumProp(QStringLiteral("How the animation fills the clip box (default contain)"),
                                                          {QStringLiteral("contain"), QStringLiteral("cover"), QStringLiteral("stretch")})},
                        {QStringLiteral("loop"), enumProp(QStringLiteral("Past the animation's end: hold the last frame, loop, ping-pong, or hide (default hold)"),
                                                           {QStringLiteral("hold"), QStringLiteral("loop"), QStringLiteral("pingpong"), QStringLiteral("hide")})},
                        {QStringLiteral("offset"), numberProp(QStringLiteral("Seconds into the animation at the clip's start (default 0)"))},
                        {QStringLiteral("slots"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                              {QStringLiteral("description"), QStringLiteral("Slot overrides {id: value}, typed as in set_lottie_slot")}}},
                        {QStringLiteral("name"), stringProp(QStringLiteral("Clip name (default: the document's title)"))}},
                       {QStringLiteral("json")}) },
        { "add_svg", "motion", "Place an SVG as a vector still",
          "Add an SVG clip on a graphic track, drawn as vectors at any size (unlike an image import, "
          "which rasterises once). The document is the SVG text itself or an absolute .svg path. "
          "SMIL animation and scripts are ignored and reported in unsupported. Returns {id, track, "
          "index, width, height, elements:[{id, tag, classes, inDefs, fill, stroke, strokeWidth, "
          "opacity}], unsupported, hints}. Restyle it through slots: svg.fill, svg.stroke, "
          "svg.strokeWidth, svg.opacity for the whole drawing (drawing-wide colours replace paints "
          "the file already has, so fill=\"none\" outlines stay hollow and no stroke is added), or "
          "svg.<elementId>.<fill|stroke|strokeWidth|opacity|visible> for one element from "
          "`elements`. Colour and scalar overrides are keyframable as vector.svg.<…> (colour "
          "channels .r/.g/.b/.a in 0..1); visible takes 0/1 and is not.",
          objectSchema({{QStringLiteral("svg"), stringProp(QStringLiteral("SVG text, or an absolute path to a .svg file"))},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Start seconds (default: playhead)"))},
                        {QStringLiteral("track"), integerProp(QStringLiteral("Optional destination graphic track"))},
                        {QStringLiteral("duration"), numberProp(QStringLiteral("Clip length in seconds (default 5)"))},
                        {QStringLiteral("fit"), enumProp(QStringLiteral("How the drawing fills the clip box (default contain)"),
                                                          {QStringLiteral("contain"), QStringLiteral("cover"), QStringLiteral("stretch")})},
                        {QStringLiteral("slots"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                              {QStringLiteral("description"), QStringLiteral("Overrides {key: value}: svg.fill / svg.stroke (colour), svg.strokeWidth / svg.opacity (number), svg.<id>.<fill|stroke|strokeWidth|opacity|visible>")}}},
                        {QStringLiteral("name"), stringProp(QStringLiteral("Clip name"))}},
                       {QStringLiteral("svg")}) },
        { "inspect_lottie", "motion", "Check a Lottie/SVG before or after placing it",
          "Parse a document and report what it declares and what this renderer will skip, without "
          "touching the timeline: version, fps, durationSec, width, height, layers, slots, "
          "namedProperties, fonts, markers, expressions (property paths that carry an expression — "
          "these render as their static value), unsupported, hints; for an SVG also elements:[{id, "
          "tag, classes, inDefs, fill, stroke, strokeWidth, opacity}], the ids set_lottie_slot's "
          "svg.<id>.* keys address. Give json, svg or path for a document, or clip for one already "
          "on the timeline.",
          objectSchema(mergeProps({{QStringLiteral("json"), stringProp(QStringLiteral("Lottie JSON text"))},
                                   {QStringLiteral("svg"), stringProp(QStringLiteral("SVG text"))},
                                   {QStringLiteral("path"), stringProp(QStringLiteral("Absolute .json or .svg path"))}},
                                  clipRefProps())),
          true, false, true },
        { "set_lottie_source", "motion", "Swap the document under a vector clip",
          "Replace the clip's Lottie/SVG document, keeping its position, length, fit and loop. Slot "
          "overrides survive only for slots the new document declares with the same type. Returns "
          "the inspect summary of the new document.",
          objectSchema(mergeProps({{QStringLiteral("json"), stringProp(QStringLiteral("Lottie JSON text"))},
                                   {QStringLiteral("svg"), stringProp(QStringLiteral("SVG text"))},
                                   {QStringLiteral("path"), stringProp(QStringLiteral("Absolute .json or .svg path"))}},
                                  clipRefProps())) },
        { "set_lottie_options", "motion", "Fit, loop, offset or name of a vector clip",
          "Change how a vector clip plays; only supplied keys change.",
          objectSchema(mergeProps({{QStringLiteral("fit"), enumProp(QStringLiteral("contain | cover | stretch"),
                                                                     {QStringLiteral("contain"), QStringLiteral("cover"), QStringLiteral("stretch")})},
                                   {QStringLiteral("loop"), enumProp(QStringLiteral("hold | loop | pingpong | hide"),
                                                                      {QStringLiteral("hold"), QStringLiteral("loop"), QStringLiteral("pingpong"), QStringLiteral("hide")})},
                                   {QStringLiteral("offset"), numberProp(QStringLiteral("Seconds into the animation at the clip's start"))},
                                   {QStringLiteral("name"), stringProp(QStringLiteral("Clip name"))}},
                                  clipRefProps())) },
        { "set_lottie_slot", "motion", "Override a Lottie slot (template input)",
          "Set one of the animation's declared slots — see list_lottie_slots or the slots array "
          "add_lottie returned. The value must match the slot's type: color takes \"#rrggbb\", "
          "\"#aarrggbb\", a colour name or [r,g,b,a] in 0..1; scalar a number; vec2 [x,y]; text a "
          "string; image an absolute image path. Pass value:null to remove the override (and any "
          "keyframes on it). Fails bad_args on an undeclared slot or a wrong type. Slots are the way "
          "to re-theme an animation; documents without slots can only be edited as JSON and re-sent "
          "with set_lottie_source. An SVG declares no slots and takes the svg.* override keys "
          "instead (see add_svg): svg.fill, svg.stroke, svg.strokeWidth, svg.opacity, or "
          "svg.<elementId>.<fill|stroke|strokeWidth|opacity|visible>.",
          objectSchema(mergeProps({{QStringLiteral("name"), stringProp(QStringLiteral("Slot id"))},
                                   {QStringLiteral("value"), QJsonObject{{QStringLiteral("description"), QStringLiteral("Typed value, or null to clear")}}}},
                                  clipRefProps()),
                       {QStringLiteral("name")}) },
        { "list_lottie_slots", "motion", "Slots a vector clip's document declares",
          "Returns {slots:[{id, type, value?}], n}: every declared slot with the clip's current "
          "override where one is set. For an SVG: the four whole-drawing svg.* keys plus whichever "
          "element overrides are set.",
          objectSchema(clipRefProps()), true, false, true },
        { "get_lottie_source", "motion", "Read a vector clip's document",
          "Returns {kind, inline, path, hash, source} — the full document text, which can be large. "
          "Read it to edit a document that has no slots, then send it back with set_lottie_source.",
          objectSchema(clipRefProps()), true, false, true },

        { "add_model3d", "model3d", "Place a 3D model (.glb) or Gaussian splat",
          "Add a glTF binary, or a Gaussian splat scene (.sog, a 3DGS .ply, a .zip or folder bundle holding meta.json/lod-meta.json, or that meta.json), as a model clip on a graphic track, creating one when needed. A model "
          "clip is a 3D layer like any other: its rect (x, y, w, h) is the front face of the "
          "model's bounding box, z pushes it in depth (+ away from the viewer), rotationX/rotationY/rotation "
          "turn it about the clip's anchor (intrinsic, X then Y then the in-plane spin, the same as a "
          "tilted clip; the world is right-handed, y down, z away), and "
          "perspective is the eye it is seen through when there is no scene camera — set them with "
          "set_transform or set_keyframe like any clip. It occludes and is occluded by other 3D "
          "layers by distance (\"Occlude by depth\", on for new models; set_transform depthOcclude). It starts centred with its largest extent half "
          "the canvas height, or at its true size with realSize:true (see model3d_real_size). scale/depth/rotX/rotY/rotZ are older shorthands still accepted: scale "
          "resizes the box about its centre to that fraction of canvas height, depth sets the "
          "perspective, rotX/rotY/rotZ set the rotations about the model's glTF axes (+y up, +z toward "
          "the viewer; written as rotationX = rotX, rotationY = -rotY, rotation = -rotZ). "
          "modelScale (default 1) resizes the model about the anchor and modelScaleZ (default 1) "
          "multiplies its depth, which is otherwise the geometric mean of the box's width and height "
          "scales. "
          "It is lit by ambient plus up to four point or spot lights (lights), placed like 3D "
          "Relight's across the clip's rect and near or far of the model's centre; they follow the "
          "clip's position and size but not its rotation. Their numbers are keyframable as "
          "model3d.ambient, model3d.modelScale, model3d.modelScaleZ and model3d.light<n>_<x|y|z|intensity|radius|cone|aimX|aimY>. A light's z is in clip heights, + away from the viewer, like the world's. An animated file plays its first animation at its own length unless "
          "duration is given; loop decides what happens past the end. Returns {id, track, index, "
          "animations:[{name, durationSec}], vertexCount, warning?, model3d:{…}}. A splat has no animations or lights "
          "(those options have no effect) and reports splatCount instead of vertexCount.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute path to a .glb, .sog, .ply, .zip or meta.json file"))},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Start seconds (default: playhead)"))},
                        {QStringLiteral("track"), integerProp(QStringLiteral("Optional destination graphic track; omitted picks or creates one"))},
                        {QStringLiteral("duration"), numberProp(QStringLiteral("Clip length in seconds (default: the first animation's length, 5 s for a static model)"))},
                        {QStringLiteral("animation"), integerProp(QStringLiteral("Index into the file's animations (default 0)"))},
                        {QStringLiteral("loop"), enumProp(QStringLiteral("Past the animation's end: hold the last frame, loop, ping-pong, or hide (default loop)"),
                                                           {QStringLiteral("hold"), QStringLiteral("loop"), QStringLiteral("pingpong"), QStringLiteral("hide")})},
                        {QStringLiteral("offset"), numberProp(QStringLiteral("Seconds into the animation at the clip's start (default 0)"))},
                        {QStringLiteral("realSize"), boolProp(QStringLiteral("Place it at its true size (1 m = the app's px per metre, 100 by default) instead of half the canvas height"))},
                        {QStringLiteral("scale"), numberProp(QStringLiteral("Shorthand: largest extent as a fraction of canvas height (default 0.5); writes w/h"), 0.01, 10.0)},
                        {QStringLiteral("depth"), numberProp(QStringLiteral("Shorthand: perspective strength 0 (flat) .. 1 (strong); writes perspective"), 0.0, 1.0)},
                        {QStringLiteral("rotX"), numberProp(QStringLiteral("Shorthand: degrees about the model's X axis; writes rotationX = rotX"))},
                        {QStringLiteral("rotY"), numberProp(QStringLiteral("Shorthand: degrees about the model's up axis; writes rotationY = -rotY"))},
                        {QStringLiteral("rotZ"), numberProp(QStringLiteral("Shorthand: degrees about the model's Z axis; writes rotation = -rotZ"))},
                        {QStringLiteral("lights"), model3dLightsProp()},
                        {QStringLiteral("ambient"), numberProp(QStringLiteral("Ambient light 0..1 (default 0.35)"), 0.0, 1.0)},
                        {QStringLiteral("modelScale"), numberProp(QStringLiteral("Uniform size multiplier about the anchor (default 1)"), 0.01, 100.0)},
                        {QStringLiteral("modelScaleZ"), numberProp(QStringLiteral("Extra multiplier on the model's depth only (default 1)"), 0.01, 100.0)},
                        {QStringLiteral("name"), stringProp(QStringLiteral("Clip name (default: the file name)"))}},
                       {QStringLiteral("path")}) },
        { "inspect_model3d", "model3d", "Check a .glb or splat before or after placing it",
          "Parse a model and report what it carries without touching the timeline: animations:[{name, "
          "durationSec}], vertexCount, primitiveCount, materialCount, textureCount, warning (what "
          "the loader had to skip — Draco compression, extra material textures, …). Give path for a "
          "file, or clip for one already on the timeline (adds its model3d options).",
          objectSchema(mergeProps({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute .glb, .sog, .ply, .zip or meta.json path"))}},
                                  clipRefProps())),
          true, false, true },
        { "set_model3d_source", "model3d", "Swap the file under a model clip",
          "Replace the clip's .glb or splat, keeping its transform, length, lighting and keyframes; the "
          "animation index is clamped to the new file. Returns the inspect summary of the new file.",
          objectSchema(mergeProps({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute .glb, .sog, .ply, .zip or meta.json path"))}},
                                  clipRefProps()),
                       {QStringLiteral("path")}) },
        { "set_model3d_options", "model3d", "Animation, loop or lighting of a model clip",
          "Change how a model clip plays and looks; only supplied keys change. Light values set here "
          "are plain (non-keyed) values — use set_keyframe with model3d.<key> to animate them. The "
          "model's placement is its clip transform (set_transform, rotationX/rotationY/z/"
          "perspective keyframes); scale/depth/rotX/rotY/rotZ are accepted as the shorthands "
          "add_model3d describes.",
          objectSchema(mergeProps({{QStringLiteral("animation"), integerProp(QStringLiteral("Index into the file's animations"))},
                                   {QStringLiteral("loop"), enumProp(QStringLiteral("hold | loop | pingpong | hide"),
                                                                      {QStringLiteral("hold"), QStringLiteral("loop"), QStringLiteral("pingpong"), QStringLiteral("hide")})},
                                   {QStringLiteral("offset"), numberProp(QStringLiteral("Seconds into the animation at the clip's start"))},
                                   {QStringLiteral("scale"), numberProp(QStringLiteral("Shorthand: largest extent as a fraction of canvas height; writes w/h"), 0.01, 10.0)},
                                   {QStringLiteral("depth"), numberProp(QStringLiteral("Shorthand: perspective strength 0..1; writes perspective"), 0.0, 1.0)},
                                   {QStringLiteral("rotX"), numberProp(QStringLiteral("Shorthand: writes rotationX = rotX"))},
                                   {QStringLiteral("rotY"), numberProp(QStringLiteral("Shorthand: writes rotationY = -rotY"))},
                                   {QStringLiteral("rotZ"), numberProp(QStringLiteral("Shorthand: writes rotation = -rotZ"))},
                                   {QStringLiteral("lights"), model3dLightsProp()},
                                   {QStringLiteral("ambient"), numberProp(QStringLiteral("Ambient light 0..1"), 0.0, 1.0)},
                                   {QStringLiteral("modelScale"), numberProp(QStringLiteral("Uniform size multiplier about the anchor"), 0.01, 100.0)},
                                   {QStringLiteral("modelScaleZ"), numberProp(QStringLiteral("Extra multiplier on the model's depth only"), 0.01, 100.0)},
                                   {QStringLiteral("castShadow"), boolProp(QStringLiteral("Casts a shadow from the project sun (set_sun); default true"))},
                                   {QStringLiteral("receiveShadow"), boolProp(QStringLiteral("Shadows from the project sun fall on it; default true"))},
                                   {QStringLiteral("name"), stringProp(QStringLiteral("Clip name"))}},
                                  clipRefProps())) },

        { "model3d_real_size", "model3d", "Set 3D models to their true size",
          "Resizes a mesh model clip's box (w/h, about its centre at the playhead; position keys all "
          "move by the same amount) so the model shows at its file's true size: one metre (one glTF "
          "unit) is pxPerMetre px (default: the app's setting, 100 unless changed), so a 1.8 m person is "
          "180 px tall and a car and a building keep their proportions. all:true does every mesh model "
          "clip on the open timeline instead of `clip`. Scale (modelScale) still multiplies on top. "
          "Splats are skipped. One undo step. Returns {w, h, depth, metres:[x,y,z], pxPerMetre} for one "
          "clip, {n} for all.",
          objectSchema(mergeProps({{QStringLiteral("all"), boolProp(QStringLiteral("Every mesh model clip of the open timeline"))},
                                   {QStringLiteral("pxPerMetre"), numberProp(QStringLiteral("World px per metre (default: the app setting, 100)"), 0.01, 100000.0)}},
                                  clipRefProps())) },
        { "get_sun", "model3d", "Read the project sun",
          "Read-only. {enabled, azimuth, elevation, strength, softness, ground, groundY}: see set_sun.",
          objectSchema({}), true, false, true },
        { "set_sun", "model3d", "The project sun: shadows between 3D models",
          "One sun for the whole 3D world. It only casts shadows (it adds no light): every 3D model clip "
          "that casts (castShadow, on by default) throws a shadow onto every model that receives "
          "(receiveShadow, on by default), e.g. a car on a street model, a person on a car; with a "
          "ground, also onto an invisible floor that darkens what is drawn below the models (a street "
          "photo or video behind them). azimuth (degrees) turns it around the vertical: 0 = the sun on "
          "the viewer's side so shadows fall away from the viewer, 90 = from the right; elevation 1..90 "
          "is its height. strength 0..1 is how dark a full shadow is; softness 0..1 blurs the edge. "
          "ground: off (default), auto (at the bottom of the lowest casting model) or fixed (at groundY, "
          "world px from the canvas top, + down). Splats neither cast nor receive. Preview and export "
          "draw the same shadows; without a sun nothing extra is drawn. Only the given keys change; one "
          "undo step. Returns the sun.",
          objectSchema({{QStringLiteral("enabled"), boolProp(QStringLiteral("Sun on"))},
                        {QStringLiteral("azimuth"), numberProp(QStringLiteral("Degrees around the vertical; 0 = from the viewer's side, 90 = from the right"))},
                        {QStringLiteral("elevation"), numberProp(QStringLiteral("Degrees above the horizon"), 1.0, 90.0)},
                        {QStringLiteral("strength"), numberProp(QStringLiteral("Shadow darkness"), 0.0, 1.0)},
                        {QStringLiteral("softness"), numberProp(QStringLiteral("Shadow edge blur"), 0.0, 1.0)},
                        {QStringLiteral("ground"), enumProp(QStringLiteral("The shadow-only floor"),
                                                             {QStringLiteral("off"), QStringLiteral("auto"), QStringLiteral("fixed")})},
                        {QStringLiteral("groundY"), numberProp(QStringLiteral("Floor height for ground:fixed, world px from the canvas top (+ down)"))}}) },
        { "set_sky", "model3d", "Use an image or video clip as a 360-degree sky",
          "enabled:true turns an image or video clip into an equirectangular (2:1) sky around the whole "
          "3D world: seen through the scene camera, it turns when the camera turns and never moves when "
          "it moves, so a top-down or street-level shot keeps a sky. The clip's rotation turns the sky "
          "about the vertical (degrees, to the right). Its position, size and 3D pose do not apply; "
          "effects and opacity do. Put it on the lowest track. false makes it a flat picture again. "
          "One undo step.",
          objectSchema(mergeProps({{QStringLiteral("enabled"), boolProp(QStringLiteral("true = 360-degree sky, false = flat picture"))}},
                                  clipRefProps()),
                       {QStringLiteral("enabled")}) },
        // Dafin: 360° / 180° / VR video, the 360° project and the Pilot keyframe camera
        // (docs/pilot-keyframe-camera.md).
        { "set_sky_format", "model3d", "360-degree, 180-degree and VR (stereo) format of a sky clip",
          "For a clip that is a sky (set_sky; this also turns it on): projection 360 (2:1 per eye) or 180 "
          "(VR180, the front half; nothing behind), stereo mono, top-bottom (left eye on top) or "
          "side-by-side (left eye on the left), swap when the file stores the right eye first, and view: "
          "what a VR sky shows: merged (one normal picture, like a flat 360 player), left, right, both "
          "(each eye's view side by side) or anaglyph (red/cyan). set_sky reads the file's spherical "
          "tags when it turns a sky on. Any subset; one undo step. Returns the format.",
          objectSchema(mergeProps({{QStringLiteral("projection"), enumProp(QStringLiteral("360 or 180"), {QStringLiteral("360"), QStringLiteral("180")})},
                                   {QStringLiteral("stereo"), enumProp(QStringLiteral("How the eyes are stored"),
                                                                       {QStringLiteral("mono"), QStringLiteral("top-bottom"), QStringLiteral("side-by-side")})},
                                   {QStringLiteral("swap"), boolProp(QStringLiteral("The right eye is stored first"))},
                                   {QStringLiteral("view"), enumProp(QStringLiteral("What a VR sky shows"),
                                                                     {QStringLiteral("merged"), QStringLiteral("left"), QStringLiteral("right"),
                                                                      QStringLiteral("both"), QStringLiteral("anaglyph")})}},
                                  clipRefProps())) },
        { "set_project_panorama", "model3d", "Export the project as a 360-degree, 180-degree or VR video",
          "mode flat (the camera's view, the default), 360 or 180: the export writes every frame as an "
          "equirectangular panorama of the 3D world round the scene camera's eye, world-aligned (the "
          "front of the file is the world's +Z, as a 360 source video's), tagged for YouTube and 360 "
          "players. Titles and clips are cards in that world, so they come out undistorted in a 360 "
          "player wherever they were placed. stereo top-bottom or side-by-side renders each eye from "
          "its own position, eyeDistance px apart (6.4 px = 64 mm at 100 px per metre), so titles have "
          "real depth in a headset. The project should be 2:1 per eye for 360 and 1:1 for 180 "
          "(suggestedSize). The preview still shows the camera's view. One undo step.",
          objectSchema({{QStringLiteral("mode"), enumProp(QStringLiteral("Output"), {QStringLiteral("flat"), QStringLiteral("360"), QStringLiteral("180")})},
                        {QStringLiteral("stereo"), enumProp(QStringLiteral("VR stereo layout"),
                                                            {QStringLiteral("mono"), QStringLiteral("top-bottom"), QStringLiteral("side-by-side")})},
                        {QStringLiteral("eyeDistance"), numberProp(QStringLiteral("Eye distance in px"), 0.1, 999.0)}}) },
        { "get_project_panorama", "model3d", "Read the project's 360 / VR output",
          "Read-only. {mode, stereo, eyeDistance, suggestedSize {width, height}}: see set_project_panorama.",
          objectSchema({}), true, false, true },
        { "pilot_camera", "model3d", "The Pilot keyframe camera: fly through the scene and key as you go",
          "The preview's helicopter-style flight (the button beside Video Scopes, Alt+P). on:true starts "
          "it: the main preview flies the scene camera (or a clip: target camera, selected or a clip "
          "id). Moves (pilot_fly) show only in the preview until pilot_key keys them at the playhead; "
          "on:false finishes and keeps any unkeyed move (keys where the value is animated, the value "
          "where not), so the view stays where it was flown. mode helicopter (forward stays level) or "
          "free; advance: seconds the playhead moves on after each key; speed: factor for the UI's "
          "keys; stereoPreview off, both or anaglyph renders each eye for the VR check; panoramaFrame "
          "shows a 360 project's flat equirectangular frame. Returns the pilot state.",
          objectSchema({{QStringLiteral("on"), boolProp(QStringLiteral("Start or finish piloting"))},
                        {QStringLiteral("target"), stringProp(QStringLiteral("camera, selected, or a clip id"))},
                        {QStringLiteral("mode"), enumProp(QStringLiteral("Flight"), {QStringLiteral("helicopter"), QStringLiteral("free")})},
                        {QStringLiteral("advance"), numberProp(QStringLiteral("Seconds after each key"), 0.0, 60.0)},
                        {QStringLiteral("speed"), numberProp(QStringLiteral("Speed factor"), 0.0625, 16.0)},
                        {QStringLiteral("stereoPreview"), enumProp(QStringLiteral("VR stereo check in the preview"),
                                                                   {QStringLiteral("off"), QStringLiteral("both"), QStringLiteral("anaglyph")})},
                        {QStringLiteral("panoramaFrame"), boolProp(QStringLiteral("Preview a 360 project's flat frame"))}}) },
        { "pilot_fly", "model3d", "Move what the pilot flies",
          "Starts the pilot when it is off. forward / right / up in px as W, D and E move it (helicopter: "
          "forward along the level heading; up is straight up the screen), then lookRight / lookUp in "
          "degrees: the camera turns its view (right, up), a clip turns (its face toward the right, its "
          "top edge away). zoom: lens steps (+ in, 1.1x each). pin:true puts the clip in the middle of "
          "the view facing the camera. bendH / bendV / twist / thickness add to a clip's bend (degrees) "
          "and thickness (px). skewX / skewY add skew (degrees, +-80). slideX / slideY slide the clip "
          "across the view in canvas px (it stays at its distance); push: steps away (+) or toward the "
          "camera (-), 1.15x the distance each, along the line of sight. stickAt {x, y} (canvas px) lays "
          "the clip flat on the other element under that point. arrange (tunnel, ring, wall, row) lays the "
          "selected clips out round the camera, written as one undo step. Nothing else is keyed: call "
          "pilot_key. Returns the pilot state.",
          objectSchema({{QStringLiteral("forward"), numberProp(QStringLiteral("px forward (- back)"))},
                        {QStringLiteral("right"), numberProp(QStringLiteral("px right (- left)"))},
                        {QStringLiteral("up"), numberProp(QStringLiteral("px up (- down)"))},
                        {QStringLiteral("lookRight"), numberProp(QStringLiteral("Degrees"))},
                        {QStringLiteral("lookUp"), numberProp(QStringLiteral("Degrees"))},
                        {QStringLiteral("zoom"), numberProp(QStringLiteral("Lens steps"))},
                        {QStringLiteral("pin"), boolProp(QStringLiteral("Pin the clip in front of the view"))},
                        {QStringLiteral("bendH"), numberProp(QStringLiteral("Degrees to add"))},
                        {QStringLiteral("bendV"), numberProp(QStringLiteral("Degrees to add"))},
                        {QStringLiteral("twist"), numberProp(QStringLiteral("Degrees to add"))},
                        {QStringLiteral("thickness"), numberProp(QStringLiteral("px to add"))},
                        {QStringLiteral("skewX"), numberProp(QStringLiteral("Degrees to add"))},
                        {QStringLiteral("skewY"), numberProp(QStringLiteral("Degrees to add"))},
                        {QStringLiteral("slideX"), numberProp(QStringLiteral("Canvas px right (- left)"))},
                        {QStringLiteral("slideY"), numberProp(QStringLiteral("Canvas px down (- up)"))},
                        {QStringLiteral("push"), numberProp(QStringLiteral("Steps away (- toward the camera)"))},
                        {QStringLiteral("stickAt"), objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("Canvas px"))},
                                                                  {QStringLiteral("y"), numberProp(QStringLiteral("Canvas px"))}})},
                        {QStringLiteral("arrange"), enumProp(QStringLiteral("Lay the selected clips out round the camera"),
                                                             {QStringLiteral("tunnel"), QStringLiteral("ring"),
                                                              QStringLiteral("wall"), QStringLiteral("row")})}}) },
        { "pilot_key", "model3d", "Key what the pilot flies at the playhead",
          "Keys every channel the pilot flies (camera: position and turn, the lens when zoomed; clip: "
          "position, depth, turn, and bend / thickness once used) at the playhead, adding a camera over "
          "the whole timeline when the project has none, then moves the playhead on by advance. One "
          "undo step. revert:true instead drops the unkeyed moves.",
          objectSchema({{QStringLiteral("revert"), boolProp(QStringLiteral("Drop unkeyed moves instead"))}}) },
        { "pilot_move", "model3d", "Add a preset camera move: orbit, dronie, dolly zoom, FPV, walk",
          "The Pilot's Camera moves: a preset shot written as ordinary camera keys from the playhead, "
          "starting where the pilot's camera is (flown or keyed), one undo step; keys already on those "
          "channels inside the move's time are replaced. list:true returns the moves and their settings. "
          "move: orbit, orbit-handoff, spiral, parallax, dronie, reverse-reveal, forward-tilt-up, "
          "pan-reveal, track, fly-over, top-down-rise, boom, push-in, pull-out, dolly-zoom, fpv-route, "
          "fpv-dive, ninja-walk, arc, whip-pan, or path (your own: points [{x, y, z, yaw, pitch}] world px, "
          "or {x, y} canvas px; yaw / pitch give that point its own look; look along, subject, fixed or "
          "point). subject / second: a clip id (followed if it moves) or "
          "auto; subjectAt / secondAt {x, y}: what is under that canvas point. route: points to fly "
          "through, {x, y} canvas px (picked like a click) or {x, y, z} world px; clearRoute empties it. "
          "Settings (missing ones take the move's default): seconds, angle (degrees), travel and rise "
          "(fractions of the distance to the subject), tilt (degrees), side (left/right, up/down, "
          "in/out or -1/1), amount, metres, ease (smooth, linear, in, out). planOnly:true returns the "
          "plan {keys, seconds, distanceM, path} without writing. A move longer than the camera clip is "
          "sped up to fit (fitted:true).",
          objectSchema({{QStringLiteral("move"), stringProp(QStringLiteral("The move's id"))},
                        {QStringLiteral("list"), boolProp(QStringLiteral("List the moves and their settings"))},
                        {QStringLiteral("planOnly"), boolProp(QStringLiteral("Plan without writing keys"))},
                        {QStringLiteral("subject"), stringProp(QStringLiteral("Clip id, or auto"))},
                        {QStringLiteral("subjectAt"), objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("Canvas px"))},
                                                                    {QStringLiteral("y"), numberProp(QStringLiteral("Canvas px"))}})},
                        {QStringLiteral("second"), stringProp(QStringLiteral("Orbit hand-off: the next clip id"))},
                        {QStringLiteral("secondAt"), objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("Canvas px"))},
                                                                   {QStringLiteral("y"), numberProp(QStringLiteral("Canvas px"))}})},
                        {QStringLiteral("route"), arrayProp(objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("px"))},
                                                                          {QStringLiteral("y"), numberProp(QStringLiteral("px"))},
                                                                          {QStringLiteral("z"), numberProp(QStringLiteral("World px; omit for a canvas point"))}}),
                                                             QStringLiteral("FPV route points, in order"))},
                        {QStringLiteral("clearRoute"), boolProp(QStringLiteral("Forget the route points first"))},
                        {QStringLiteral("points"), arrayProp(objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("px"))},
                                                                           {QStringLiteral("y"), numberProp(QStringLiteral("px"))},
                                                                           {QStringLiteral("z"), numberProp(QStringLiteral("World px; omit for a canvas point"))},
                                                                           {QStringLiteral("yaw"), numberProp(QStringLiteral("Own look, degrees"))},
                                                                           {QStringLiteral("pitch"), numberProp(QStringLiteral("Own look, degrees"))}}),
                                                              QStringLiteral("path: its points, replacing any drawn"))},
                        {QStringLiteral("look"), enumProp(QStringLiteral("path: where the camera looks"),
                                                          {QStringLiteral("along"), QStringLiteral("subject"),
                                                           QStringLiteral("fixed"), QStringLiteral("point")})},
                        {QStringLiteral("seconds"), numberProp(QStringLiteral("Length"), 0.2, 60.0)},
                        {QStringLiteral("angle"), numberProp(QStringLiteral("Degrees"))},
                        {QStringLiteral("travel"), numberProp(QStringLiteral("x the distance to the subject"))},
                        {QStringLiteral("rise"), numberProp(QStringLiteral("x the distance to the subject"))},
                        {QStringLiteral("tilt"), numberProp(QStringLiteral("Degrees"))},
                        {QStringLiteral("side"), stringProp(QStringLiteral("left/right, up/down, in/out, or -1/1"))},
                        {QStringLiteral("amount"), numberProp(QStringLiteral("Bank or float strength"))},
                        {QStringLiteral("metres"), numberProp(QStringLiteral("Ninja walk distance"))},
                        {QStringLiteral("ease"), enumProp(QStringLiteral("Feel"), {QStringLiteral("smooth"), QStringLiteral("linear"),
                                                                                   QStringLiteral("in"), QStringLiteral("out")})}}) },
        { "pilot_state", "model3d", "Read the Pilot keyframe camera",
          "Read-only. {on, target, targetName, dirty, recording, mode, speed, advance, eye {x,y,z}, yaw, "
          "pitch, lensMm, fov, distanceM, tooClose, panorama, stereo, vr, hasSky, markers [{x, y, "
          "behind, time, current}]}: the keyed camera positions seen from the pilot, project px.",
          objectSchema({}), true, false, true },
        { "set_view_360", "model3d", "Look around 360° content in the preview",
          "The preview's 360° navigator, for 360° content at the playhead (a 360° / 180° project, or a "
          "360° clip in a flat one). In a 360° or 180° project the view is the editor's own: not saved, "
          "no undo step, and the export is unchanged (it keeps every direction); handles and clicks "
          "follow it, so titles can be placed where you look. In a flat project with a 360° clip the "
          "view is the camera's turn, i.e. the shot: written to the scene camera (one made over the "
          "whole timeline when there is none) as one undo step, refused while playing. While the pilot "
          "flies it turns the pilot's camera. front:true faces forward, level; yaw / pitch (degrees, 0 "
          "front, + right, + up) aim it; lookRight / lookUp turn it by that much; fov sets the vertical "
          "field of view (10..140) and zoom adds lens steps (+ in). Returns the view as get_view_360.",
          objectSchema({{QStringLiteral("front"), boolProp(QStringLiteral("Face forward, level, first"))},
                        {QStringLiteral("yaw"), numberProp(QStringLiteral("Heading, degrees: 0 front, + right"), -360.0, 360.0)},
                        {QStringLiteral("pitch"), numberProp(QStringLiteral("Degrees, + up"), -89.0, 89.0)},
                        {QStringLiteral("lookRight"), numberProp(QStringLiteral("Degrees to turn right (- left)"))},
                        {QStringLiteral("lookUp"), numberProp(QStringLiteral("Degrees to look up (- down)"))},
                        {QStringLiteral("fov"), numberProp(QStringLiteral("Vertical field of view, degrees"), 10.0, 140.0)},
                        {QStringLiteral("zoom"), numberProp(QStringLiteral("Lens steps, + in"))}}) },
        { "get_view_360", "model3d", "Read the preview's 360° view",
          "Read-only. {available, kind (view: preview only in a 360° project; camera: the scene camera's "
          "turn in a flat project; pilot), previewOnly, yaw, pitch, fov, hfov, lensMm, heading (front, "
          "right, behind, left), span (360 or 180), mapX, mapY, mapWidth, mapHeight (the view on the "
          "navigator's map, 0..1), moved, atFront, lookLocked (the camera aims at a clip it follows), "
          "canLook, markers [{x, y, yaw, pitch, track, clip, name, selected, outside}]} (the clips at the "
          "playhead as seen from the eye; outside: behind a 180° picture).",
          objectSchema({}), true, false, true },
        { "add_model3d_object", "model3d", "Add a model to a 3D scene clip",
          "A model clip can hold more models (objects), which makes it a 3D scene: many models on one "
          "track (a crowd of 20 people is one clip, not 20 tracks), drawn in one pass so they cover each "
          "other by distance and share the clip's lights and shadows, and moved, turned and scaled "
          "together by the clip's own transform. An object sits in the clip's frame: x/y/z in px from "
          "the clip box's centre (+x right, +y down, +z away from the viewer), turned by rotationX/Y/Z "
          "(degrees, X then Y then Z), standing on its base (the bottom centre of its bounding box: y = 0 "
          "puts its feet at the box's centre height). It is drawn at real size (the clip's pxPerMetre, "
          "100 px per metre unless model3d_real_size set another) times scale. Its animation plays on "
          "the clip's time (animation, loop, offset). Its pose is plain values, not keyframes; keyframe "
          "the whole clip, or keep a moving model (a driving car) as its own clip. path takes a .glb, "
          ".gltf or glTF .zip. Returns {index, object}.",
          objectSchema(mergeProps({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute path to a .glb, .gltf or glTF .zip"))},
                                   {QStringLiteral("name"), stringProp(QStringLiteral("Object name"))},
                                   {QStringLiteral("x"), numberProp(QStringLiteral("px from the clip box's centre, + right"))},
                                   {QStringLiteral("y"), numberProp(QStringLiteral("px, + down; the object's base sits here"))},
                                   {QStringLiteral("z"), numberProp(QStringLiteral("px, + away from the viewer"))},
                                   {QStringLiteral("rotationX"), numberProp(QStringLiteral("Degrees"))},
                                   {QStringLiteral("rotationY"), numberProp(QStringLiteral("Degrees; turns it about the vertical"))},
                                   {QStringLiteral("rotationZ"), numberProp(QStringLiteral("Degrees"))},
                                   {QStringLiteral("scale"), numberProp(QStringLiteral("Times real size (default 1)"), 0.0001, 10000.0)},
                                   {QStringLiteral("animation"), integerProp(QStringLiteral("Index into the object's animations"))},
                                   {QStringLiteral("loop"), enumProp(QStringLiteral("hold | loop | pingpong | hide"),
                                                                      {QStringLiteral("hold"), QStringLiteral("loop"), QStringLiteral("pingpong"), QStringLiteral("hide")})},
                                   {QStringLiteral("offset"), numberProp(QStringLiteral("Seconds into its animation at the clip's start"))}},
                                  clipRefProps()),
                       {QStringLiteral("path")}) },
        { "set_model3d_object", "model3d", "Move, turn, scale or hide one object of a 3D scene clip",
          "object is the index list_model3d_objects gives. Takes the keys add_model3d_object takes "
          "(but path) plus hidden. Only the given keys change; one undo step. Returns {index, object}.",
          objectSchema(mergeProps({{QStringLiteral("object"), integerProp(QStringLiteral("Object index"))},
                                   {QStringLiteral("name"), stringProp(QStringLiteral("Object name"))},
                                   {QStringLiteral("x"), numberProp(QStringLiteral("px from the clip box's centre, + right"))},
                                   {QStringLiteral("y"), numberProp(QStringLiteral("px, + down"))},
                                   {QStringLiteral("z"), numberProp(QStringLiteral("px, + away from the viewer"))},
                                   {QStringLiteral("rotationX"), numberProp(QStringLiteral("Degrees"))},
                                   {QStringLiteral("rotationY"), numberProp(QStringLiteral("Degrees"))},
                                   {QStringLiteral("rotationZ"), numberProp(QStringLiteral("Degrees"))},
                                   {QStringLiteral("scale"), numberProp(QStringLiteral("Times real size"), 0.0001, 10000.0)},
                                   {QStringLiteral("hidden"), boolProp(QStringLiteral("Hide without removing"))},
                                   {QStringLiteral("animation"), integerProp(QStringLiteral("Index into the object's animations"))},
                                   {QStringLiteral("loop"), enumProp(QStringLiteral("hold | loop | pingpong | hide"),
                                                                      {QStringLiteral("hold"), QStringLiteral("loop"), QStringLiteral("pingpong"), QStringLiteral("hide")})},
                                   {QStringLiteral("offset"), numberProp(QStringLiteral("Seconds into its animation at the clip's start"))}},
                                  clipRefProps()),
                       {QStringLiteral("object")}) },
        { "remove_model3d_object", "model3d", "Remove one object from a 3D scene clip",
          "object is the index list_model3d_objects gives. One undo step.",
          objectSchema(mergeProps({{QStringLiteral("object"), integerProp(QStringLiteral("Object index"))}}, clipRefProps()),
                       {QStringLiteral("object")}) },
        { "list_model3d_objects", "model3d", "The objects of a 3D scene clip",
          "Read-only. [{index, name, path, x, y, z, rotationX, rotationY, rotationZ, scale, hidden, "
          "animation, animations, loop, offset, realSize:[x,y,z] metres}].",
          objectSchema(clipRefProps()), true, false, true },
        { "merge_model3d_clips", "model3d", "Turn several model clips into one 3D scene clip",
          "Moves the model clips `clips` (ids) into `clip` as objects, placed where they stand at the "
          "playhead, and removes them from the timeline: 20 people on 20 tracks become one clip. Their "
          "keyframed motion and effects are not carried (warnings say which); a stretched model comes "
          "in at its average scale. Splats and non-model clips are skipped with a reason. One undo "
          "step. Returns {merged, skipped:[{id, reason}], warnings}.",
          objectSchema(mergeProps({{QStringLiteral("clips"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                                                        {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
                                                                        {QStringLiteral("description"), QStringLiteral("Ids of the model clips to merge in")}}}},
                                  clipRefProps()),
                       {QStringLiteral("clips")}) },
        { "camera_follow", "timeline", "Make the scene camera ride along with a clip",
          "The camera keeps its own keyed pose and, on top of it, moves by however far `target` (a clip "
          "id: a car, a person) has moved since the camera clip began, so the shot travels with it. "
          "aim:true also keeps the camera facing the target's centre (its own rotation is then ignored). "
          "target null or an empty string stops following. get_camera_state reports {follow:{clip, aim, "
          "offset}}, and its eye includes the follow (its x/y/z stay the camera's own keyed values). "
          "`clip` defaults to the camera covering the playhead. One undo step.",
          objectSchema(mergeProps({{QStringLiteral("target"), QJsonObject{{QStringLiteral("type"), QJsonArray{QStringLiteral("string"), QStringLiteral("null")}},
                                                                         {QStringLiteral("description"), QStringLiteral("Clip id to follow; null or empty stops")}}},
                                   {QStringLiteral("aim"), boolProp(QStringLiteral("Keep facing the target (default false)"))}},
                                  clipRefProps()),
                       {QStringLiteral("target")}) },

        { "inspect_pdf", "media", "Page count of a PDF, and whether the viewer addon is installed",
          "Read-only. Give path for a file, or clip for a PDF clip already on the timeline (adds its "
          "options: firstPage, lastPage, layout, gridColumns, gap, scrollX, scrollY, zoom, keyframes). "
          "Returns pageCount (0 when the pdfium addon is missing), addonAvailable and addonId; "
          "install_addon with that id when it is missing.",
          objectSchema(mergeProps({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute .pdf path"))}},
                                  clipRefProps())),
          true, false, true },
        { "set_pdf_options", "media", "Pages shown and layout of a PDF clip",
          "Choose which pages a PDF clip shows and how they are laid out; only supplied keys change. "
          "Pages are 1-based and clamp to the document once its page count is known. Scrolling and "
          "zoom are not set here: keyframe pdf.scrollX, pdf.scrollY (page units) and pdf.zoom "
          "(0.1..10) with set_keyframe.",
          objectSchema(mergeProps({{QStringLiteral("firstPage"), integerProp(QStringLiteral("First page shown, 1-based"), 1, 9999)},
                                   {QStringLiteral("lastPage"), integerProp(QStringLiteral("Last page shown; 0 = through the last page"), 0, 9999)},
                                   {QStringLiteral("layout"), enumProp(QStringLiteral("Pages stacked in a column, side by side in a row, or in a grid"),
                                                                        {QStringLiteral("column"), QStringLiteral("row"), QStringLiteral("grid")})},
                                   {QStringLiteral("gridColumns"), integerProp(QStringLiteral("Columns of the grid layout"), 1, 20)},
                                   {QStringLiteral("gap"), numberProp(QStringLiteral("Space between pages in PDF points (default 12)"), 0.0, 200.0)}},
                                  clipRefProps())) },

        { "add_subtitle_clip", "subtitles", "Empty subtitle lane",
          "Add an empty subtitle clip, creating a subtitle track when needed. Returns {id, track, index}. "
          "Fill it with set_subtitle_cues or import_subtitle_into_clip.",
          objectSchema({{QStringLiteral("at"), numberProp(QStringLiteral("Start seconds (default: playhead)"))}}) },
        { "import_subtitle_file", "subtitles", "Bring an .srt/.vtt file in as a new subtitle clip",
          "Import an .srt or .vtt file as a NEW subtitle clip. Returns {id, track, index}. Use "
          "import_subtitle_into_clip to fill an existing clip instead.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute .srt or .vtt path"))},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Start seconds (default: playhead)"))}},
                       {QStringLiteral("path")}) },
        { "import_subtitle_into_clip", "subtitles", "Load into clip",
          "Import a subtitle file into an existing subtitle clip, replacing its cues.",
          objectSchema(mergeProps({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute .srt or .vtt path"))}},
                                  clipRefProps()),
                       {QStringLiteral("path")}) },
        { "export_subtitle_file", "subtitles", "Save a subtitle clip's cues as .srt/.vtt",
          "Write a subtitle clip's cues to a file. The format follows the path's extension (.srt/.vtt). "
          "Cue times are clip-local unless timeline_times is true.",
          objectSchema(mergeProps({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute output path; extension picks the format"))},
                                   {QStringLiteral("timeline_times"), boolProp(QStringLiteral("Offset cues by the clip's start so they match the exported video"))}},
                                  clipRefProps()),
                       {QStringLiteral("path")}) },
        { "set_subtitle_cues", "subtitles", "Replace all cues",
          "REPLACE every cue on a subtitle clip. This is not a merge — cues you leave out are deleted, "
          "so read the current list from inspect({clips:true,cues:true}) or "
          "inspect({clips:true,detail:true}).subtitleCues first when editing. Times "
          "are timeline seconds.",
          objectSchema(mergeProps(
              {{QStringLiteral("cues"),
                arrayProp(objectSchema({{QStringLiteral("start"), numberProp(QStringLiteral("Start seconds"))},
                                        {QStringLiteral("end"), numberProp(QStringLiteral("End seconds"))},
                                        {QStringLiteral("text"), stringProp(QStringLiteral("Caption"))}}),
                           QStringLiteral("Full cue list; replaces the existing one"))}},
              clipRefProps()),
                       {QStringLiteral("cues")}) },
        { "upsert_subtitle_cue", "subtitles", "Edit cue at playhead",
          "Set the text of the cue under the playhead, creating one if there is none. Uses the "
          "playhead, not a time argument — seek first.",
          objectSchema(mergeProps({{QStringLiteral("text"), stringProp(QStringLiteral("Caption text, must be non-empty"))}},
                                  clipRefProps()),
                       {QStringLiteral("text")}) },
        { "list_whisper_languages", "subtitles", "Pick a language id before generate_subtitles",
          "Returns {languages:[{id, label}]}. Pass an id as generate_subtitles.language.",
          objectSchema({}), true, false, true },
        { "generate_subtitles", "subtitles", "Auto transcribe, including word-by-word captions",
          "Transcribe audio with Whisper into a new subtitle clip. Sources: clips (several UUIDs), "
          "else track+start+end (every video/audio clip on that track in the range), else one clip "
          "ref. Several sources produce ONE subtitle clip spanning them; they must not overlap in "
          "time (bad_args). Async: returns {started:true} immediately — poll "
          "inspect({detail:true}).jobs.subtitleGen.{active,progress,status} until active is false. Cancel "
          "with cancel_subtitle_generation. For word-by-word captions pass max_words_per_cue:1. Run "
          "this AFTER remove_silence — silence removal shifts the timeline and would invalidate cue "
          "times.",
          objectSchema(mergeProps({{QStringLiteral("language"), stringProp(QStringLiteral("Language id from list_whisper_languages; omitted auto-detects"))},
                                   {QStringLiteral("max_words_per_cue"), numberProp(QStringLiteral("Cap words per caption; omit or 0 for the recommended length. Short caps drift slightly out of sync."))},
                                   {QStringLiteral("clips"), arrayProp(stringProp(QStringLiteral("Clip UUID")),
                                                                        QStringLiteral("Video/audio clips to caption together"))},
                                   {QStringLiteral("start"), numberProp(QStringLiteral("Range start seconds (with track and end)"))},
                                   {QStringLiteral("end"), numberProp(QStringLiteral("Range end seconds (with track and start)"))}},
                                  clipRefProps())) },
        { "transcribe", "transcript", "Word-level transcript of a clip's media",
          "Transcribe the whole source file behind an asset or clip, once: the result is stored on "
          "the asset (in source time) and survives every later cut, trim, reorder and undo, so "
          "get_transcript, cut_words and generate_subtitles reuse it. engine \"local\" = Whisper "
          "+ word-timing aligner (align-model addon for the language) + Silero VAD when "
          "installed; \"elevenlabs\" = Scribe, which keeps fillers (um, uh), tags audio events "
          "and can label speakers (BILLABLE, needs the user's key). Async: returns {jobs:[{asset, "
          "job_id}], cached:[asset]}; poll get_job. Already-transcribed media returns cached unless force.",
          objectSchema(mergeProps(
              {{QStringLiteral("asset"), stringProp(QStringLiteral("Asset id (alternative to clip)"))},
               {QStringLiteral("clips"), arrayProp(stringProp(QStringLiteral("Clip UUID")), QStringLiteral("Transcribe each clip's media"))},
               {QStringLiteral("engine"), propWithDefault(enumProp(QStringLiteral("Transcriber"), {QStringLiteral("local"), QStringLiteral("elevenlabs")}), QStringLiteral("local"))},
               {QStringLiteral("language"), stringProp(QStringLiteral("Language code (en, de, …); omit to auto-detect"))},
               {QStringLiteral("diarize"), propWithDefault(boolProp(QStringLiteral("Label who speaks each word (local needs diarize-model)")), false)},
               {QStringLiteral("num_speakers"), numberProp(QStringLiteral("Known speaker count; helps diarization"))},
               {QStringLiteral("align"), propWithDefault(boolProp(QStringLiteral("local: measure word timings with the aligner when one is installed")), true)},
               {QStringLiteral("keyterms"), arrayProp(stringProp(QStringLiteral("Term")), QStringLiteral("elevenlabs: names and jargon to bias recognition toward"))},
               {QStringLiteral("force"), propWithDefault(boolProp(QStringLiteral("Re-transcribe even if a transcript exists")), false)}},
              clipRefProps())) },
        { "get_transcript", "transcript", "Read what was said, with times",
          "The primary way to read footage. Pass asset (source seconds), clip (timeline seconds, "
          "only the part of the media that clip plays) or start+end (timeline, every audible clip). "
          "view phrases (default): lines broken on silence >= break_on_silence or speaker change, "
          "plus `compact` text \"[start-end] S1 text\" — the cheapest way to read a whole take. "
          "view words: every word with a stable index i (into the asset's transcript) for cut_words. "
          "Paginate with offset/limit; next_offset is set when more remain. Fillers and audio events "
          "are included unless include narrows it. `stale` = the source file changed since.",
          objectSchema(mergeProps(
              {{QStringLiteral("asset"), stringProp(QStringLiteral("Asset id"))},
               {QStringLiteral("start"), numberProp(QStringLiteral("Timeline start seconds (range mode)"))},
               {QStringLiteral("end"), numberProp(QStringLiteral("Timeline end seconds (range mode)"))},
               {QStringLiteral("view"), propWithDefault(enumProp(QStringLiteral("Shape of the answer"), {QStringLiteral("phrases"), QStringLiteral("words"), QStringLiteral("text")}), QStringLiteral("phrases"))},
               {QStringLiteral("break_on_silence"), propWithDefault(numberProp(QStringLiteral("phrases: start a new line after a gap this long (s)")), 0.7)},
               {QStringLiteral("max_words"), numberProp(QStringLiteral("phrases: cap words per line"))},
               {QStringLiteral("include"), arrayProp(enumProp(QStringLiteral("Token kind"), {QStringLiteral("fillers"), QStringLiteral("events")}), QStringLiteral("Only these extra token kinds (default: all)"))},
               {QStringLiteral("offset"), numberProp(QStringLiteral("First entry to return"))},
               {QStringLiteral("limit"), numberProp(QStringLiteral("Entries per page (phrases 200, words 400)"))}},
              clipRefProps())),
          true, false, true },
        { "cut_words", "transcript", "Cut words out of a clip",
          "Remove words from a clip by transcript index ([i, j] runs from get_transcript view "
          "words, stable across edits) or by text (\"um\", or match phrase for an exact word "
          "sequence). Cuts land between words: snap boundary (default) also takes the pause "
          "around the removed words, keeping `padding` of air beside the words that stay; snap "
          "silence cuts at the quietest point of each gap instead. Linked audio/video are cut "
          "together, what follows ripples, each cut gets a de-click ramp. One undo step. "
          "dry_run returns the plan without editing. Returns {removed:[{start,end,text}] "
          "(timeline, before the edit), removed_words, clips, delta}.",
          objectSchema(mergeProps(
              {{QStringLiteral("words"), arrayProp(arrayProp(numberProp(QStringLiteral("Word index")), QStringLiteral("[i, j] inclusive")),
                                                   QStringLiteral("Runs of word indices to remove"))},
               {QStringLiteral("text"), QJsonObject{{QStringLiteral("description"), QStringLiteral("A word or phrase (or a list) to remove wherever it is said in this clip")}}},
               {QStringLiteral("match"), propWithDefault(enumProp(QStringLiteral("text matches single words, or the whole phrase in order"), {QStringLiteral("word"), QStringLiteral("phrase")}), QStringLiteral("word"))},
               {QStringLiteral("snap"), propWithDefault(enumProp(QStringLiteral("Where in each gap to cut"), {QStringLiteral("boundary"), QStringLiteral("silence")}), QStringLiteral("boundary"))},
               {QStringLiteral("padding"), propWithDefault(numberProp(QStringLiteral("Air kept beside remaining words, seconds (0.03–0.2)"), 0.03, 0.2), 0.05)},
               {QStringLiteral("declick"), propWithDefault(numberProp(QStringLiteral("Audio ramp at each cut, seconds; 0 = off"), 0, 0.5), 0.03)},
               {QStringLiteral("dry_run"), propWithDefault(boolProp(QStringLiteral("Report the cuts without making them")), false)}},
              clipRefProps())) },
        { "set_protected_ranges", "timeline", "Protect source footage from cuts",
          "Dafin. Replace the project's list of protected source ranges: stretches of a source file "
          "that cut_words, keep_ranges and remove_silence must keep (a safety warning, a backup step, "
          "the moment a button is pressed). Each range: asset id (or clip uuid, whose asset is used), "
          "start/end in SOURCE seconds (get_transcript({asset}) times), optional reason. A cut that "
          "would remove any part of one fails protected_range (dry_run too); move the cut instead. "
          "Adding ranges is free; removing or changing one asks the user in the editor first "
          "(not_confirmed if they decline). One undo step. Returns {ranges, n}.",
          objectSchema({{QStringLiteral("ranges"),
                         arrayProp(objectSchema({{QStringLiteral("asset"), stringProp(QStringLiteral("Asset id"))},
                                                 {QStringLiteral("clip"), stringProp(QStringLiteral("Clip uuid; its asset is used"))},
                                                 {QStringLiteral("start"), numberProp(QStringLiteral("Source seconds"))},
                                                 {QStringLiteral("end"), numberProp(QStringLiteral("Source seconds"))},
                                                 {QStringLiteral("reason"), stringProp(QStringLiteral("Why it must stay, shown to the user"))}},
                                                {QStringLiteral("start"), QStringLiteral("end")}),
                                   QStringLiteral("The complete new list; [] removes all (asks the user)"))}},
                       {QStringLiteral("ranges")}) },
        { "list_protected_ranges", "timeline", "Read protected source footage",
          "Dafin. The project's protected source ranges, optionally for one asset. Read-only. "
          "Returns {ranges:[{asset, start, end, reason}], n}.",
          objectSchema({{QStringLiteral("asset"), stringProp(QStringLiteral("Only this asset id"))}}),
          true, false, true },
        { "link_variant", "project", "Link this project to another edition",
          "Dafin. Link this project to another edition of the same material (a 9:16 version of a "
          "16:9 tutorial). Identified by the source file's CONTENT (sampled SHA-256 + size), never "
          "by title or file name. Give asset (or clip) and the source range both editions share. "
          "To link the second edition, first call get_variant_link in the first one and pass its "
          "hash/start/end as expect_hash/expect_start/expect_end: a different file fails "
          "source_mismatch, non-overlapping ranges fail range_mismatch. One undo step. Layout, "
          "captions and history stay separate per project. Returns get_variant_link's reply.",
          objectSchema({{QStringLiteral("asset"), stringProp(QStringLiteral("Asset id in this project"))},
                        {QStringLiteral("clip"), stringProp(QStringLiteral("Clip uuid; its asset is used"))},
                        {QStringLiteral("start"), numberProp(QStringLiteral("Shared range start, source seconds"))},
                        {QStringLiteral("end"), numberProp(QStringLiteral("Shared range end, source seconds"))},
                        {QStringLiteral("other_project"), stringProp(QStringLiteral("Path of the other edition's project file"))},
                        {QStringLiteral("expect_hash"), stringProp(QStringLiteral("hash from get_variant_link in the other edition"))},
                        {QStringLiteral("expect_start"), numberProp(QStringLiteral("start from the other edition"))},
                        {QStringLiteral("expect_end"), numberProp(QStringLiteral("end from the other edition"))}},
                       {QStringLiteral("start"), QStringLiteral("end"), QStringLiteral("other_project")}) },
        { "get_variant_link", "project", "Read this project's edition link",
          "Dafin. Returns {linked:false} or {linked:true, other_project, asset, hash, size, start, "
          "end, source_unchanged} (source_unchanged:false = the file on disk is no longer the one "
          "that was linked). Read-only.",
          objectSchema({}), true, false, true },
        { "clear_variant_link", "project", "Remove this project's edition link",
          "Dafin. Removes the link set by link_variant. One undo step.",
          objectSchema({}), false, false, true },
        { "keep_ranges", "transcript", "Keep only these source ranges of a clip",
          "Rebuild a clip from source-time ranges, in the order given (reordering is fine): an "
          "edit decision list for one clip. Ranges are source seconds (get_transcript({asset}) "
          "times), padded by `padding`, may reach outside the clip's current trim, and touching "
          "ranges play as one. Linked partners follow; later clips ripple; cut edges get a "
          "de-click ramp. Refuses speed-ramped clips. One undo step. Returns {clips:[{id, "
          "src_start, src_end, start, end}], duration, delta}.",
          objectSchema(mergeProps(
              {{QStringLiteral("ranges"), arrayProp(objectSchema({{QStringLiteral("start"), numberProp(QStringLiteral("Source seconds"))},
                                                                  {QStringLiteral("end"), numberProp(QStringLiteral("Source seconds"))}},
                                                                 {QStringLiteral("start"), QStringLiteral("end")}),
                                                    QStringLiteral("Source ranges to keep, in play order"))},
               {QStringLiteral("padding"), propWithDefault(numberProp(QStringLiteral("Seconds added to both ends of each range"), 0, 1), 0.0)},
               {QStringLiteral("declick"), propWithDefault(numberProp(QStringLiteral("Audio ramp at each cut, seconds; 0 = off"), 0, 0.5), 0.03)},
               {QStringLiteral("ripple"), propWithDefault(boolProp(QStringLiteral("Move later clips to follow the new length")), true)}},
              clipRefProps()),
                       {QStringLiteral("ranges")}) },
        { "assemble", "transcript", "Build a sequence from an edit decision list",
          "Place takes from several assets back to back: edl [{asset, start, end}] in source "
          "seconds, in play order (best take of each beat, any source). Appends to the end of "
          "`track` (default: the usual track for the first asset) unless `at` is given; video "
          "brings its linked audio. One undo step; nothing is left behind on failure. Returns "
          "{clips:[{id, src_start, src_end, start, end}], track, end}.",
          objectSchema({{QStringLiteral("edl"), arrayProp(objectSchema({{QStringLiteral("asset"), stringProp(QStringLiteral("Asset id"))},
                                                                        {QStringLiteral("start"), numberProp(QStringLiteral("Source seconds"))},
                                                                        {QStringLiteral("end"), numberProp(QStringLiteral("Source seconds"))}},
                                                                       {QStringLiteral("asset"), QStringLiteral("start"), QStringLiteral("end")}),
                                                          QStringLiteral("Ranges in play order"))},
                        {QStringLiteral("track"), numberProp(QStringLiteral("Target track index"))},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds to start at (default: after the track's last clip)"))},
                        {QStringLiteral("padding"), propWithDefault(numberProp(QStringLiteral("Seconds added to both ends of each range"), 0, 1), 0.0)},
                        {QStringLiteral("declick"), propWithDefault(numberProp(QStringLiteral("Audio ramp at each cut, seconds"), 0, 0.5), 0.03)}},
                       {QStringLiteral("edl")}) },
        { "diarize", "transcript", "Who speaks when",
          "Label speakers in an asset's (or clip's) whole source file with the local diarize-model "
          "addon. Async: returns {job_id}; the job result is {speakers, segments:[{start,end,speaker}]} "
          "in source seconds, and an existing transcript gets its words labelled S1, S2… (read with "
          "get_transcript). transcribe({diarize:true}) does both in one pass.",
          objectSchema(mergeProps(
              {{QStringLiteral("asset"), stringProp(QStringLiteral("Asset id (alternative to clip)"))},
               {QStringLiteral("num_speakers"), numberProp(QStringLiteral("Known speaker count; otherwise estimated"))},
               {QStringLiteral("threshold"), propWithDefault(numberProp(QStringLiteral("Cosine distance cut; lower finds more speakers"), 0, 2), 0.5)},
               {QStringLiteral("min_on"), propWithDefault(numberProp(QStringLiteral("Drop turns shorter than this (s)")), 0.3)},
               {QStringLiteral("min_off"), propWithDefault(numberProp(QStringLiteral("Bridge same-speaker gaps shorter than this (s)")), 0.5)}},
              clipRefProps())) },
        { "cancel_subtitle_generation", "subtitles", "Abort a running generate_subtitles",
          "Cancel in-flight subtitle generation. Returns ok even when nothing was running; confirm "
          "with inspect({detail:true}).jobs.subtitleGen.active.",
          objectSchema({}) },

        { "set_effect_enabled", "effects", "Bypass a video effect without losing its settings",
          "Bypass or re-enable a video effect without removing it. The effect keeps its stack position "
          "and parameters.",
          objectSchema(mergeProps({{QStringLiteral("index"), effectIndexProp()},
                                   {QStringLiteral("enabled"), boolProp(QStringLiteral("Enabled"))}},
                                  clipRefProps()),
                       {QStringLiteral("index"), QStringLiteral("enabled")}) },
        { "move_effect", "effects", "Change the order a clip's effects render in",
          "Move a video effect to a different stack position. Effects render in stack order, so this "
          "changes the result. All indices between from and to shift.",
          objectSchema(mergeProps({{QStringLiteral("from"), effectIndexProp()},
                                   {QStringLiteral("to"), integerProp(QStringLiteral("Destination stack position"))}},
                                  clipRefProps()),
                       {QStringLiteral("from"), QStringLiteral("to")}) },
        { "set_effect_color_param", "effects", "Color effect param",
          "Set a color-typed effect parameter. Use this instead of set_effect_param for params whose "
          "type is color in list_effects. Not validated — an unknown key or bad index still returns ok.",
          objectSchema(mergeProps({{QStringLiteral("index"), effectIndexProp()},
                                   {QStringLiteral("key"), stringProp(QStringLiteral("Parameter key from list_effects"))},
                                   {QStringLiteral("value"), stringProp(QStringLiteral("Color #RRGGBB; alpha is not carried, effect colours bind as vec3"))}},
                                  clipRefProps()),
                       {QStringLiteral("index"), QStringLiteral("key"), QStringLiteral("value")}) },
        { "set_audio_effect_enabled", "effects", "Toggle audio effect",
          "Bypass or re-enable an audio effect without removing it.",
          objectSchema(mergeProps({{QStringLiteral("index"), effectIndexProp()},
                                   {QStringLiteral("enabled"), boolProp(QStringLiteral("Enabled"))}},
                                  clipRefProps()),
                       {QStringLiteral("index"), QStringLiteral("enabled")}) },
        { "move_audio_effect", "effects", "Reorder audio effect",
          "Move an audio effect to a different stack position. Audio effects process in stack order.",
          objectSchema(mergeProps({{QStringLiteral("from"), effectIndexProp()},
                                   {QStringLiteral("to"), integerProp(QStringLiteral("Destination stack position"))}},
                                  clipRefProps()),
                       {QStringLiteral("from"), QStringLiteral("to")}) },
        { "list_effect_templates", "effects", "Find a preset bundle id before apply_effect_template",
          "Returns {templates:[{id, label, cat}]} — preset bundles of effects and parameters. Use id "
          "with apply_effect_template.",
          objectSchema({}), true, false, true },
        { "apply_effect_template", "effects", "Drop a preset effect bundle onto a clip",
          "Apply a preset effect pack to a clip, appending its effects to the clip's stack.",
          objectSchema(mergeProps({{QStringLiteral("template"), stringProp(QStringLiteral("Template id from list_effect_templates"))}},
                                  clipRefProps()),
                       {QStringLiteral("template")}) },
        { "set_transition_kind", "effects", "Change transition type",
          "Swap an existing transition to another kind. This clears its parameter overrides.",
          objectSchema({{QStringLiteral("track"), integerProp(QStringLiteral("Track index the transition lives on"))},
                        {QStringLiteral("id"), transitionIdProp()},
                        {QStringLiteral("kind"), stringProp(QStringLiteral("Transition id from list_transitions"))}},
                       {QStringLiteral("track"), QStringLiteral("id"), QStringLiteral("kind")}) },
        { "set_transition_duration", "effects", "Make a transition longer or shorter",
          "Set a transition's length in seconds. Ignored when the two clips physically overlap — the "
          "overlap dictates the duration there.",
          objectSchema({{QStringLiteral("track"), integerProp(QStringLiteral("Track index"))},
                        {QStringLiteral("id"), transitionIdProp()},
                        {QStringLiteral("duration"), numberProp(QStringLiteral("Seconds"))}},
                       {QStringLiteral("track"), QStringLiteral("id"), QStringLiteral("duration")}) },
        { "set_transition_param", "effects", "Tweak one numeric setting of a transition",
          "Set one numeric transition parameter. Not validated — an unknown key or id still returns "
          "ok. Take keys from the transition's params in list_transitions and verify with "
          "inspect({clips:true,detail:true}).",
          objectSchema({{QStringLiteral("track"), integerProp(QStringLiteral("Track index"))},
                        {QStringLiteral("id"), transitionIdProp()},
                        {QStringLiteral("key"), stringProp(QStringLiteral("Param key from list_transitions"))},
                        {QStringLiteral("value"), numberProp(QStringLiteral("Value"))}},
                       {QStringLiteral("track"), QStringLiteral("id"), QStringLiteral("key"),
                        QStringLiteral("value")}) },

        { "move_keyframe", "keyframes", "Move a key",
          "Move a keyframe from one time to another, optionally changing its value. `from` must match "
          "an existing key — confirm with list_keyframes. When value is omitted the property's current "
          "value at `from` is carried over.",
          objectSchema(mergeProps({{QStringLiteral("prop"), animPropProp()},
                                   {QStringLiteral("from"), numberProp(QStringLiteral("Existing key's timeline seconds"))},
                                   {QStringLiteral("to"), numberProp(QStringLiteral("New timeline seconds"))},
                                   {QStringLiteral("value"), numberProp(QStringLiteral("Optional new value; omitted keeps the value at `from`"))}},
                                  clipRefProps()),
                       {QStringLiteral("prop"), QStringLiteral("from"), QStringLiteral("to")}) },

        { "list_fade_curve", "speed", "Read custom fade shape",
          "Returns {points:[{t,g}]} for the clip's custom fade curve. Despite being a read, this opens "
          "and closes a transient session and will CLOSE any fade-curve session already open. Fails "
          "bad_args on clips that cannot carry a custom fade. Write with set_fade_curve (canvas).",
          objectSchema(clipRefProps()), false, false, true },

        { "segmentation_status", "segmentation", "Check the cutout models are installed before segmenting",
          "Returns {available, model, backends}. Check available is true before any other segmentation "
          "op — the models ship separately and the session ops do not report their absence. backends "
          "lists what is installed: sam2 takes hint points and can cut out anything; rvm takes no "
          "points at all and cuts out people only, with a soft edge.",
          objectSchema({}), true, false, true },
        { "begin_segmentation_session", "segmentation", "Open segment UI state",
          "Open an interactive segmentation session on one frame of a clip. REQUIRED before "
          "set_segmentation_frame, add/remove/clear_segmentation_point, and run_segmentation — those "
          "ops do not check, and return ok while doing nothing when no session is open. Close with "
          "end_segmentation_session. Prefer segment_clip for a single one-shot cutout.",
          objectSchema(mergeProps({{QStringLiteral("at"), numberProp(QStringLiteral("Frame seconds (default: playhead)"))},
                                   {QStringLiteral("forTemplate"), boolProp(QStringLiteral("Template mode: produce a reusable mask instead of editing this clip"))}},
                                  clipRefProps())) },
        { "end_segmentation_session", "segmentation", "Abandon a segmentation session without applying it",
          "End the segmentation session, discarding its points without applying them. Always call this "
          "when abandoning a session — a stale session interferes with later segmentation ops.",
          objectSchema({}) },
        { "set_segmentation_frame", "segmentation", "Move an open segmentation session to another frame",
          "Move the segmentation preview to another frame. Requires an open session from "
          "begin_segmentation_session; returns ok with no effect otherwise.",
          objectSchema({{QStringLiteral("at"), numberProp(QStringLiteral("Seconds"))}},
                       {QStringLiteral("at")}) },
        { "add_segmentation_point", "segmentation", "Add SAM point",
          "Add an include or exclude hint point. Requires an open session; returns ok with no effect "
          "otherwise. Coordinates are normalised 0..1 across the frame, not pixels.",
          objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("X, 0..1 across the frame"))},
                        {QStringLiteral("y"), numberProp(QStringLiteral("Y, 0..1 down the frame"))},
                        {QStringLiteral("include"), propWithDefault(boolProp(QStringLiteral("true keeps this region, false excludes it")), true)}},
                       {QStringLiteral("x"), QStringLiteral("y")}) },
        { "remove_segmentation_point", "segmentation", "Remove SAM point",
          "Remove a hint point by the order it was added. Requires an open session; returns ok with no "
          "effect otherwise.",
          objectSchema({{QStringLiteral("index"), integerProp(QStringLiteral("0-based position in the order points were added"))}},
                       {QStringLiteral("index")}) },
        { "clear_segmentation_points", "segmentation", "Drop every hint point but keep the session open",
          "Remove all hint points but keep the session open. Requires an open session.",
          objectSchema({}) },
        { "run_segmentation", "segmentation", "Run from session",
          "Run segmentation using the session's current points. Requires an open session. Async and "
          "with no progress field — re-read inspect({clips:true,detail:true}) and compare to detect "
          "completion. Cancel with cancel_segmentation.",
          objectSchema({{QStringLiteral("output"),
                         propWithDefault(enumProp(QStringLiteral("adjustment adds the cutout as a mask layer on the clip's own lane, leaving the clip itself untouched. clips and mask are older spellings of the same thing, kept working."),
                                                  {QStringLiteral("adjustment"), QStringLiteral("clips"), QStringLiteral("mask")}),
                                         QStringLiteral("adjustment"))},
                        {QStringLiteral("backend"),
                propWithDefault(enumProp(QStringLiteral("sam2 needs hint points and cuts out anything; rvm ignores points and cuts out people automatically"),
                                         {QStringLiteral("sam2"), QStringLiteral("rvm")}),
                                QStringLiteral("sam2"))}}) },
        { "segment_clip", "segmentation", "Cut a subject out of a clip in one call",
          "Segment a clip with explicit points in a single call — no session needed. Prefer this over "
          "the session ops for scripted use. Async and with no progress field: re-read "
          "inspect({clips:true,detail:true}) and compare to detect completion. points are required for "
          "the sam2 backend and ignored by rvm, which finds people on its own.",
          objectSchema(mergeProps(
              {{QStringLiteral("points"),
                arrayProp(objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("X, 0..1 across the frame"))},
                                        {QStringLiteral("y"), numberProp(QStringLiteral("Y, 0..1 down the frame"))},
                                        {QStringLiteral("include"), boolProp(QStringLiteral("true keeps this region, false excludes it (default true)"))}}),
                           QStringLiteral("Hint points, at least one"))},
               {QStringLiteral("output"),
                propWithDefault(enumProp(QStringLiteral("adjustment adds the cutout as a mask layer on the clip's own lane, leaving the clip itself untouched. clips and mask are older spellings of the same thing, kept working."),
                                         {QStringLiteral("adjustment"), QStringLiteral("clips"), QStringLiteral("mask")}),
                                QStringLiteral("adjustment"))},
               {QStringLiteral("backend"),
                propWithDefault(enumProp(QStringLiteral("sam2 needs hint points and cuts out anything; rvm ignores points and cuts out people automatically"),
                                         {QStringLiteral("sam2"), QStringLiteral("rvm")}),
                                QStringLiteral("sam2"))}},
              clipRefProps())) },
        { "cancel_segmentation", "segmentation", "Stop segment job",
          "Cancel an in-flight segmentation. Returns ok even when nothing was running.",
          objectSchema({}) },

        { "denoise_status", "ai", "Check the denoise model is installed before apply_denoise",
          "Returns {available}. Check this before apply_denoise — the model ships separately.",
          objectSchema({}), true, false, true },
        { "apply_denoise", "ai", "Remove hiss/hum/background noise from a clip's audio",
          "Run AI audio denoise over the clip — this removes background noise (hiss, HVAC, rumble), "
          "not reverb. \"Sounds like a bathroom\" is reverb and this will not fix it. Async and with "
          "no progress field — re-read inspect({clips:true,detail:true}) and compare to detect "
          "completion. Cancel with cancel_denoise.",
          objectSchema(clipRefProps()) },
        { "cancel_denoise", "ai", "Abort a running apply_denoise",
          "Cancel an in-flight denoise. Returns ok even when nothing was running.",
          objectSchema({}) },
        { "ai_capabilities", "ai", "What models are installed",
          "Which optional model add-ons are present and what each unlocks, plus the active ONNX "
          "Runtime. Call this before an op that needs a model, or after one fails, so you can "
          "tell the user exactly what to install instead of retrying. Returns "
          "{models:[{kind, installed, unlocks}], runtime, hint}. Missing models install with "
          "install_addon after list_addons; set_acceleration picks the ONNX Runtime.",
          objectSchema({}), true, false, true },
        { "face_detection_status", "ai", "Face track availability",
          "Returns {available}. Check this before detect_faces — the model ships separately.",
          objectSchema({}), true, false, true },
        { "detect_faces", "ai", "Track faces so auto_reframe can follow them",
          "Run face detection over a clip and store a face-track sidecar (per-frame anchors: eyes, "
          "nose, mouth, chin, forehead). Read it with list_face_track; auto_reframe consumes it to "
          "write transform keyframes that keep a face in frame. inspect({clips:true,detail:true}) "
          "reports hasFaceTrack. Async and with no progress field — re-read inspect and compare. "
          "Cancel with cancel_face_detection.",
          objectSchema(clipRefProps()) },
        { "cancel_face_detection", "ai", "Cancel face detect",
          "Cancel an in-flight face detection. Returns ok even when nothing was running.",
          objectSchema({}) },
        { "clear_face_track", "ai", "Remove face track",
          "Delete the stored face track from a clip, undoing detect_faces.",
          objectSchema(clipRefProps()), false, true },
        { "estimate_depth", "ai", "Estimate depth for the depth effects",
          "Estimate a video or image clip's depth with the depth-model addon (Video Depth Anything), "
          "which the depth effects read: depth.relight (3D lights), depth.focus (depth of field), "
          "depth.fog, depth.view, and depth.occlude (put a layer above it behind whatever is nearer). "
          "Without it those effects pass the frame through. Pass the media clip or the effects "
          "adjustment pinned to it. Slow: roughly 0.5 s per frame on CPU at quality \"draft\", about "
          "twice that at \"high\"; re-estimating the same pixels returns the cached result at once. "
          "Async: returns {job_id}; poll get_job, whose result is {path, frames, cached}, then "
          "inspect({clips:true,detail:true}) reports hasDepth. Cancel with cancel_job.",
          objectSchema(mergeProps(
              clipRefProps(),
              {{QStringLiteral("quality"),
                propWithDefault(enumProp(QStringLiteral("draft (short side 392) or high (518)"),
                                         {QStringLiteral("draft"), QStringLiteral("high")}),
                                QStringLiteral("draft"))}})) },
        { "clear_depth", "ai", "Remove estimated depth",
          "Detach the estimated depth from a clip, undoing estimate_depth. Its depth effects then pass "
          "the frame through.",
          objectSchema(clipRefProps()), false, true },
        { "sample_depth", "ai", "Read depth at a point",
          "Normalised depth (0 = farthest thing in the clip, 1 = nearest) at a point of the clip's "
          "frame, x/y in 0..1 from the top-left, at a timeline time (default: the playhead). Use it "
          "to set depth.focus focusDepth or depth.occlude depth from what is at a spot. Returns "
          "{depth}; errors when the clip has no depth (run estimate_depth).",
          objectSchema(mergeProps(
                           clipRefProps(),
                           {{QStringLiteral("x"), numberProp(QStringLiteral("0..1 across the clip's frame"), 0, 1)},
                            {QStringLiteral("y"), numberProp(QStringLiteral("0..1 down the clip's frame"), 0, 1)},
                            {QStringLiteral("time"), numberProp(QStringLiteral("Timeline seconds (default: playhead)"))}}),
                       {QStringLiteral("x"), QStringLiteral("y")}),
          true, false, true },

        { "audio_summary", "audio", "What carries sound",
          "List every clip that actually reaches the mix — audio clips, plus video clips whose "
          "embedded audio is not suppressed — with per-clip volume keyframe count, audio effect "
          "count, fades, and the asset's sampleRate/channels/hasAudio. Cheaper and far smaller than "
          "inspect({clips:true,detail:true}) when all you need is a range worth analysing. Also "
          "returns beats.{analysed, bpm, stale, gridVisible, onsetsVisible}.",
          objectSchema({}), true, false, true },
        { "get_waveform", "audio", "See the amplitude",
          "Amplitude peaks as an array of numbers in 0..1, one per bucket, evenly spaced across the "
          "range. Three modes: pass clip (or track+index) for that clip's trimmed source window, "
          "asset for a media file, or neither (with start and duration) for the MIXED TIMELINE — "
          "every track summed with volume, fades and mutes applied. WARNING: clip and asset mode "
          "read the source file, so clip speed, reverse and volume are NOT applied; only timeline "
          "mode is what you would actually hear. Silence reads as a true 0, so this is usable for "
          "finding dead air. Blocks while decoding, so the data is there on the first call. "
          "image:true returns a PNG instead — mixed lane, speech-band lane, silence shaded, onset "
          "ticks when detect_beats is current, the transcript's words (reply `words` carries their "
          "indices for cut_words) when the media is transcribed, optional spectrogram — plus a summary_buckets "
          "numeric summary; clip mode is then timeline-space (through the clip's volume and fades), "
          "asset mode draws the mixed lane only. image:true cannot be used inside apply.",
          objectSchema(mergeProps(
              {{QStringLiteral("asset"), assetRefProp()},
               {QStringLiteral("image"), propWithDefault(boolProp(QStringLiteral("Return a waveform PNG instead of numbers")), false)},
               {QStringLiteral("width"), propWithDefault(integerProp(QStringLiteral("image only: PNG width"), 200, 2000), 1400)},
               {QStringLiteral("height"), propWithDefault(integerProp(QStringLiteral("image only: PNG height (grows by 120 with a spectrogram)"), 120, 800), 300)},
               {QStringLiteral("words"), propWithDefault(boolProp(QStringLiteral("image: a lane of the transcript's words (with their indices in the reply) when the media is transcribed")), true)},
               {QStringLiteral("spectrogram"), propWithDefault(boolProp(QStringLiteral("image only: add a 64-bin log spectrogram lane")), false)},
               {QStringLiteral("summary_buckets"), propWithDefault(integerProp(QStringLiteral("image only: how many numeric peaks to return beside the image"), 1, 4096), 50)},
               {QStringLiteral("start"), numberProp(QStringLiteral("Range start in seconds. Timeline seconds in timeline mode, source seconds in asset mode. Ignored in clip mode, which always spans the whole trimmed clip."))},
               {QStringLiteral("duration"), numberProp(QStringLiteral("Range length in seconds, max 3600. Required for timeline mode; in asset mode omit it for the whole file."))},
               {QStringLiteral("buckets"), propWithDefault(integerProp(QStringLiteral("How many peaks to return"), 1, 4096), 400)}},
              clipRefProps())),
          true, false, true },
        { "detect_beats", "audio", "Find the tempo",
          "Detect beats and onsets over a range of the mixed timeline. BLOCKS until done (a few "
          "seconds for a long range) and returns bpm, confidence, beatsPerBar, firstDownbeat, "
          "beats (absolute timeline seconds) and onsets [{at, s}] where s is 0..1 strength. "
          "duration must be at least 4 seconds and at most 600. WARNING: bpm 0 means no trustworthy "
          "tempo was found — the beats array is then empty, but onsets are still valid and "
          "unit:\"onset\" works everywhere a grid is accepted. Re-running the same range returns "
          "the cached result with cached:true unless force is set. The result is transient: any "
          "edit that changes the mix drops it. Returns error conflict when the editor is already "
          "analysing. Long lists are trimmed to 2000 beats / 500 strongest onsets, flagged as "
          "truncated. Call set_beat_layers next to make these beats snap targets.",
          objectSchema({{QStringLiteral("start"), propWithDefault(numberProp(QStringLiteral("Range start in timeline seconds")), 0)},
                        {QStringLiteral("duration"), numberProp(QStringLiteral("Range length in seconds"), 4, 600)},
                        {QStringLiteral("force"), boolProp(QStringLiteral("Re-analyse even when this exact range is already cached"))}},
                       {QStringLiteral("duration")}) },
        { "set_beat_layers", "audio", "Arm beat snapping",
          "Show or hide the detected beat grid and onset markers. SIDE EFFECT, and the reason to "
          "call it: only visible layers become snap targets, so with grid:true every later "
          "place_clip, move_clip and move_to_track magnets to the nearest beat within 150 ms, and "
          "so do the user's own drags. Turn it off to place something at an exact time instead. "
          "Onsets are thinned against beats so a dense track still leaves un-snapped positions. "
          "Returns the resulting flags plus snapTargets and snapEnabled — snapping does nothing "
          "when snapEnabled is false.",
          objectSchema({{QStringLiteral("grid"), propWithDefault(boolProp(QStringLiteral("Show the beat grid")), true)},
                        {QStringLiteral("onsets"), propWithDefault(boolProp(QStringLiteral("Show onset markers")), false)}}) },
        { "bookmark_beats", "audio", "Beats as markers",
          "Write the detected grid into the project as bookmarks, which persist with the project, "
          "show in the bookmark lane, and are snap targets in their own right — this is how a grid "
          "outlives the transient analysis. Skips any beat within 150 ms of an existing bookmark, "
          "since stacked markers make the magnet ambiguous rather than stronger. Requires "
          "detect_beats first. Returns {added}.",
          objectSchema({{QStringLiteral("unit"), beatUnitProp()},
                        {QStringLiteral("start"), propWithDefault(numberProp(QStringLiteral("Only mark from this timeline second on")), 0)},
                        {QStringLiteral("duration"), numberProp(QStringLiteral("Only mark this many seconds; omit for the rest of the analysed range"))},
                        {QStringLiteral("min_strength"), propWithDefault(numberProp(QStringLiteral("For unit:\"onset\" only — drop onsets weaker than this"), 0, 1), 0.0)},
                        {QStringLiteral("label"), propWithDefault(stringProp(QStringLiteral("Label prefix; each mark gets its grid number appended")), QStringLiteral("Beat"))}}) },
        { "split_on_beats", "audio", "Cut to the beat",
          "Split one clip at every grid time strictly inside it — the beat-cut edit. Requires "
          "detect_beats first. Cuts run back to front so the clip id you passed stays valid "
          "throughout; it ends up naming the FIRST piece. Returns clips (all resulting ids in "
          "timeline order, including the original) and at (the times actually cut). One undo step "
          "however many cuts it makes. min_gap drops cuts that would leave a sliver.",
          objectSchema(mergeProps(
              {{QStringLiteral("unit"), beatUnitProp()},
               {QStringLiteral("min_strength"), propWithDefault(numberProp(QStringLiteral("For unit:\"onset\" only — drop onsets weaker than this"), 0, 1), 0.0)},
               {QStringLiteral("min_gap"), propWithDefault(numberProp(QStringLiteral("Skip a cut that would leave a piece shorter than this many seconds")), 0.1)}},
              clipRefProps())) },
        { "snap_clips_to_beats", "audio", "Quantise to the grid",
          "Move clip starts onto the nearest grid time. Requires detect_beats first. Pass clips "
          "(a list of UUIDs) or track (every clip on that lane); clips wins when both are given. "
          "Clips further than max_distance from any grid time are left alone and reported in "
          "skipped. WARNING: the placed time can still differ from the beat — overlap resolution "
          "pushes a clip to the next free gap when overlap is off — so read the `to` values back "
          "rather than assuming. One undo step for the whole pass.",
          objectSchema(mergeProps(
              {{QStringLiteral("clips"), arrayProp(stringProp(QStringLiteral("Clip UUID")), QStringLiteral("Clip UUIDs to quantise"))},
               {QStringLiteral("unit"), beatUnitProp()},
               {QStringLiteral("min_strength"), propWithDefault(numberProp(QStringLiteral("For unit:\"onset\" only — drop onsets weaker than this"), 0, 1), 0.0)},
               {QStringLiteral("max_distance"), propWithDefault(numberProp(QStringLiteral("Leave a clip alone when the nearest grid time is further than this many seconds")), 0.25)}},
              {{QStringLiteral("track"), integerProp(QStringLiteral("Quantise every clip on this track index; ignored when clips is given"))}})) },
        { "set_volume", "audio", "Make a clip louder or quieter, or keyframe a duck",
          "Set a clip's volume. 1 is unity, 0 is silent, 2 is the maximum the mixer allows. "
          "Without `at` this sets the clip's constant level; with `at` it writes a keyframe at that "
          "TIMELINE second, which is how you ramp or duck. WARNING: once a clip has more than one "
          "volume keyframe, a call without `at` retargets the key nearest the playhead rather than "
          "flattening the animation — read the keys back with list_keyframes({prop:\"volume\"}). "
          "Track-level volume does not exist; mute a whole lane with set_track instead.",
          objectSchema(mergeProps(
              {{QStringLiteral("value"), numberProp(QStringLiteral("Volume (1 = unity, 2 = mixer maximum)"), 0, 2)},
               {QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds for a keyframe; omit to set the constant level"))}},
              clipRefProps()),
              {QStringLiteral("value")}) },

        // --- scene ---
        { "detect_scenes", "scene", "Find the shots in a clip",
          "Scan a video clip for shot boundaries and rank each shot by how much is happening. "
          "ASYNC: returns {started:true} immediately — poll inspect({detail:true}).jobs.sceneDetect "
          "{active, progress, status} until active is false, then read the result with "
          "list_scenes or describe_clip. Returns {cached:true} instead when this clip and these "
          "settings were already scanned, in which case the result is ready at once.\n"
          "Unlike detect_beats, the analysis does NOT go stale on edits: it describes the source "
          "file, is cached against that file's timestamp, and survives edits, undo and reload. "
          "Re-trimming the clip does change the scanned range, so that scans afresh.\n"
          "with_objects needs the object-model addon; without it the op fails with a message "
          "naming what to install.",
          objectSchema(mergeProps(
              {{QStringLiteral("threshold"), propWithDefault(numberProp(QStringLiteral("Sensitivity on a mean-HSV-delta scale. Lower finds more cuts. The engine still falls back to an adaptive threshold when this one finds implausibly little on flat or graded footage"), 4, 100), 27.0)},
               {QStringLiteral("min_scene"), propWithDefault(numberProp(QStringLiteral("Shortest shot to emit, in seconds")), 0.5)},
               {QStringLiteral("with_objects"), propWithDefault(boolProp(QStringLiteral("Also label each shot with the objects in it. Slower; needs the object-model addon")), false)}},
              clipRefProps())) },
        { "list_scenes", "scene", "Read shots; sort:score for a highlight reel",
          "The shots found by detect_scenes, as {scenes:[{index, start, end, duration, "
          "timeline_start, timeline_end, motion, loudness, objects, score, labels}]}. start/end "
          "are seconds into the SOURCE file; timeline_start/timeline_end are the same moments on "
          "the timeline, already mapped through the clip's trim, speed and reverse — use those to "
          "seek or cut. score is 0..1 and combines motion, loudness and objects. thumb/timeline_thumb "
          "is each shot's representative frame.\n"
          "Pass clip (or track+index) for any clip that has been scanned; without one it reads the "
          "last scanned clip. Fails not_found for a clip that was never scanned.",
          objectSchema(mergeProps(
              {{QStringLiteral("label"), stringProp(QStringLiteral("Keep only shots containing this object class (needs with_objects)"))},
               {QStringLiteral("min_score"), propWithDefault(numberProp(QStringLiteral("Drop shots scoring below this"), 0, 1), 0.0)},
               {QStringLiteral("sort"), propWithDefault(enumProp(QStringLiteral("time = in order; score = most active first"), {QStringLiteral("time"), QStringLiteral("score")}), QStringLiteral("time"))},
               {QStringLiteral("limit"), propWithDefault(integerProp(QStringLiteral("Return at most this many shots")), 200)}},
              clipRefProps())),
          true, false, true },
        { "describe_clip", "scene", "What is this footage",
          "One-call summary of the analysed clip, for forming an impression without walking every "
          "shot. Returns {clip, duration, scenes (count), cuts, shortest, longest, mean_score, objects_scanned, "
          "labels:[{name, scenes, seconds}] and top:[the highest-scoring shots]}. labels is empty "
          "unless detect_scenes ran with_objects.\n"
          "Pass clip (or track+index) for any clip that has been scanned; without one it reads the "
          "last scanned clip. Fails not_found for a clip that was never scanned.",
          objectSchema(mergeProps(
              {{QStringLiteral("top"), propWithDefault(integerProp(QStringLiteral("How many of the highest-scoring shots to include")), 5)}},
              clipRefProps())),
          true, false, true },
        { "find_scenes", "scene", "Search shots across the timeline",
          "Search every clip that has a cached analysis, not just the one last scanned — the op "
          "for gathering material: \"every shot with a person in it, best first\". Returns "
          "{scenes:[{clip, index, start, end, timeline_start, timeline_end, score, labels}]} "
          "sorted by score descending.\n"
          "Only clips already scanned by detect_scenes are searched; unscanned clips are listed "
          "in unscanned:[clip ids] so you know what you are missing.",
          objectSchema({{QStringLiteral("label"), stringProp(QStringLiteral("Keep only shots containing this object class"))},
                        {QStringLiteral("min_score"), propWithDefault(numberProp(QStringLiteral("Drop shots scoring below this"), 0, 1), 0.0)},
                        {QStringLiteral("track"), integerProp(QStringLiteral("Restrict to clips on this track index"))},
                        {QStringLiteral("limit"), propWithDefault(integerProp(QStringLiteral("Return at most this many shots")), 50)}}),
          true, false, true },
        { "split_on_scenes", "scene", "Cut at every shot boundary",
          "Split one clip at every detected shot boundary strictly inside it. Requires "
          "detect_scenes on that clip first. Cuts run back to front so the clip id you passed "
          "stays valid throughout; it ends up naming the FIRST piece. Returns clips (all "
          "resulting ids in timeline order, including the original) and at (the timeline times "
          "actually cut). One undo step however many cuts it makes. min_gap drops cuts that would "
          "leave a sliver.",
          objectSchema(mergeProps(
              {{QStringLiteral("min_gap"), propWithDefault(numberProp(QStringLiteral("Skip a cut that would leave a piece shorter than this many seconds")), 0.1)},
               {QStringLiteral("min_score"), propWithDefault(numberProp(QStringLiteral("Only cut at boundaries opening a shot that scores at least this"), 0, 1), 0.0)}},
              clipRefProps())) },
        { "bookmark_scenes", "scene", "Mark the shots",
          "Write the detected shot boundaries into the project as bookmarks, which survive "
          "re-analysis and show on the timeline ruler. Requires detect_scenes first. Returns "
          "{added, at:[timeline seconds]}. One undo step.",
          objectSchema(mergeProps(
              {{QStringLiteral("min_score"), propWithDefault(numberProp(QStringLiteral("Only mark boundaries opening a shot that scores at least this"), 0, 1), 0.0)},
               {QStringLiteral("label"), stringProp(QStringLiteral("Only mark shots containing this object class"))},
               {QStringLiteral("prefix"), propWithDefault(stringProp(QStringLiteral("Bookmark label prefix; the shot number is appended")), QStringLiteral("Scene"))}},
              clipRefProps())) },

        { "set_ui_preferences", "ui", "Change autoKey, media grid or reopen-last-project",
          "Set editor preferences; only supplied keys change. Note followSystem only acts when TRUE "
          "(it clears the dark-mode override); passing false does nothing — use set_theme to pin a "
          "theme. autoKey matters for set_transform: when on, transform writes become keyframes at the "
          "playhead. Returns the resulting flags plus theme {overridden, dark}.",
          objectSchema({{QStringLiteral("autoKey"), boolProp(QStringLiteral("Auto-keyframe: transform edits create keyframes at the playhead"))},
                        {QStringLiteral("mediaGrid"), boolProp(QStringLiteral("Media bin grid mode"))},
                        {QStringLiteral("reopenLastProject"), boolProp(QStringLiteral("Reopen last project on launch"))},
                        {QStringLiteral("followSystem"), boolProp(QStringLiteral("true clears the theme override so the OS theme wins; false is a no-op"))}}) },

        { "get_camera_state", "timeline", "Read the scene camera's pose at a time",
          "The camera clip covering `at` (default the playhead), or `clip`, as it is posed then, "
          "keyframes included. Returns {active, at, clip, track, x, y, z, rotationX, rotationY, "
          "rotation, aimAtTarget, poi:[x,y,z], zoom, focalLength, fov, eye:[x,y,z]}; active:false when "
          "no camera covers that time. Units: x/y/z (and eye) are the camera's position in the 3D "
          "world: canvas px from the top-left, y down, +z away from the viewer, so a camera at rest "
          "has eye [w/2, h/2, -zoom]. rotationX/Y/rotation are pitch/yaw/roll in degrees, right-handed "
          "in that world and applied yaw first (+rotationX looks up, +rotationY looks toward +x, "
          "+rotation rolls clockwise on screen); the horizon stays level when roll is 0. With "
          "aimAtTarget the camera faces poi (a world point, level horizon) and the rotation is an "
          "extra offset in the camera's own frame. zoom is the distance in px at which the canvas "
          "fills the frame; focalLength is the same value in mm on a 36 x 24 mm film back and fov the "
          "vertical field of view in degrees (set zoom, i.e. perspective, to change any of them). "
          "Read-only.",
          objectSchema(mergeProps({{QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds (default: the playhead)"))}},
                                  clipRefProps())),
          true, false, true },
        { "reset_camera", "timeline", "Return the scene camera to rest",
          "Clears the camera clip's position, rotation and point of interest, keyframes included, and "
          "switches aimAtTarget off, and clears the zoom (perspective) back to its default, so it "
          "looks exactly like no camera. One undo step. `clip` defaults to "
          "the camera covering the playhead; not_found when there is no camera (add_camera).",
          objectSchema(clipRefProps()) },
        { "camera_look_at", "timeline", "Aim the scene camera at a clip or point",
          "Turns the camera in place (its eye stays put) so `target` lands at the canvas centre with a "
          "level horizon: rotationX/rotationY are set and the roll is reset to 0; zoom is kept. With "
          "aimAtTarget:true the camera instead stays locked on the target (a two-node camera): the "
          "point of interest is written (anchorX/Y/Z) and the rotation offset cleared; aimAtTarget:false "
          "switches that off again. "
          "target is a clip id (its centre in the 3D world, including z; transform-layer parents "
          "are ignored) or a world point {x,y,z} in canvas px from the top-left (y down, +z away "
          "from the viewer; z defaults to 0). `at` (default the playhead) is where the aim is "
          "computed and, with keyframe:true, where keys are written; a property that is already "
          "animated always takes a key, otherwise the plain value is written (like set_transform). "
          "One undo step. Returns the new pose and eye. Needs a camera: add_camera first.",
          objectSchema(mergeProps(
              {{QStringLiteral("target"), QJsonObject{{QStringLiteral("type"), QJsonArray{QStringLiteral("string"), QStringLiteral("object")}},
                                                      {QStringLiteral("description"), QStringLiteral("Clip id to look at, or a world point {x,y,z} in canvas px from the canvas top-left (+z away)")}}},
               {QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds (default: the playhead)"))},
               {QStringLiteral("keyframe"), boolProp(QStringLiteral("Write keyframes at `at` instead of plain values"))},
               {QStringLiteral("aimAtTarget"), boolProp(QStringLiteral("true = lock on the target via the point of interest; false = free rotation (default: unchanged)"))}},
              clipRefProps()),
                       {QStringLiteral("target")}) },
        { "camera_move", "timeline", "Animate a classic camera move",
          "Writes a start and an end keyframe on the camera props the move changes, from the pose "
          "at `start`; one undo step. Moves and `amount` (default): dolly_in/dolly_out along the view "
          "direction (px, 300); truck_left/truck_right sideways (px, 200); crane_up/crane_down "
          "(px, 200); pan_left/pan_right and tilt_up/tilt_down turn the camera in place (degrees, 20 and "
          "15); orbit_left/orbit_right circle `target` about the vertical axis while keeping it "
          "centred (degrees, 45; target is a clip id or {x,y,z} world point, default the canvas "
          "centre); push_in/pull_out zoom the lens in or out (zoom x(1+amount) or x(1-amount), a "
          "fraction 0..0.9, default 0.35) without moving the eye; use dolly to "
          "move closer. Orbit keys interpolate pose linearly, so an orbit past ~90 degrees is a "
          "chord rather than an arc; split it. easing is ease (default) or linear. start..end must "
          "lie inside the camera clip (default: the one covering `start`). Needs add_camera first.",
          objectSchema(mergeProps(
              {{QStringLiteral("move"), enumProp(QStringLiteral("The move"),
                                                {QStringLiteral("dolly_in"), QStringLiteral("dolly_out"), QStringLiteral("push_in"),
                                                 QStringLiteral("pull_out"), QStringLiteral("pan_left"), QStringLiteral("pan_right"),
                                                 QStringLiteral("tilt_up"), QStringLiteral("tilt_down"), QStringLiteral("truck_left"),
                                                 QStringLiteral("truck_right"), QStringLiteral("crane_up"), QStringLiteral("crane_down"),
                                                 QStringLiteral("orbit_left"), QStringLiteral("orbit_right")})},
               {QStringLiteral("start"), numberProp(QStringLiteral("Timeline seconds the move begins"))},
               {QStringLiteral("end"), numberProp(QStringLiteral("Timeline seconds the move ends"))},
               {QStringLiteral("amount"), numberProp(QStringLiteral("Size: px, degrees or lens fraction depending on the move"))},
               {QStringLiteral("easing"), enumProp(QStringLiteral("Interpolation between the two keys"),
                                                  {QStringLiteral("ease"), QStringLiteral("linear")})},
               {QStringLiteral("target"), QJsonObject{{QStringLiteral("type"), QJsonArray{QStringLiteral("string"), QStringLiteral("object")}},
                                                      {QStringLiteral("description"), QStringLiteral("Orbit centre: clip id or {x,y,z} world point (default the canvas centre)")}}}},
              clipRefProps()),
                       {QStringLiteral("move"), QStringLiteral("start"), QStringLiteral("end")}) },

        { "set_preview_view", "ui", "Move the 3D viewport's free viewpoint",
          "Drive the preview panel's view; only supplied keys act, in this order: mode, reset, axis, "
          "ortho, fov, orientation, frame_selection, frame_all, orbit, pan, dolly, look_through. mode 3d shows the 3D "
          "viewport (the world from a free viewpoint with the scene camera and stage drawn in it) by "
          "opening a workspace that has one; 2d changes nothing, the Edit preview is always the "
          "camera's picture. reset returns to the overview. axis snaps to a standard view of the "
          "current target (leaves look_through). frame_selection frames the selected clip, or the "
          "whole stage when none. frame_all frames every clip at the playhead, the stage and the camera. ortho "
          "toggles the orthographic projection, fov is the editor lens in degrees (10-120), orientation is the "
          "gizmo's axes (world|local|view). orbit [dx,dy] is degrees, pan [dx,dy] canvas px, dolly wheel steps "
          "(+ toward the target). look_through true views through the scene camera (what exports), "
          "false returns to the free viewpoint. Navigation changes the viewpoint even while the 3D "
          "viewport is closed but is only seen in it. Editor state: not part of the project, not undoable. Returns {mode, "
          "look_through, target:[x,y,z], yaw, pitch, distance, fov, ortho, orientation, eye:[x,y,z]} in the 3D world (canvas "
          "px from the top-left, y down, +z away from the viewer). See it with capture({view:\"editor3d\"}).",
          objectSchema({{QStringLiteral("mode"), enumProp(QStringLiteral("3d shows the 3D viewport; 2d is accepted and does nothing"),
                                                         {QStringLiteral("2d"), QStringLiteral("3d")})},
                        {QStringLiteral("axis"), enumProp(QStringLiteral("Standard view of the current target"),
                                                         {QStringLiteral("front"), QStringLiteral("back"), QStringLiteral("left"),
                                                          QStringLiteral("right"), QStringLiteral("top"), QStringLiteral("bottom")})},
                        {QStringLiteral("orbit"), arrayProp(numberProp(QStringLiteral("Degrees")), QStringLiteral("[dx, dy] degrees of yaw and pitch"))},
                        {QStringLiteral("pan"), arrayProp(numberProp(QStringLiteral("Canvas px")), QStringLiteral("[dx, dy] canvas px the scene follows"))},
                        {QStringLiteral("dolly"), numberProp(QStringLiteral("Wheel steps; + moves toward the target"))},
                        {QStringLiteral("frame_selection"), boolProp(QStringLiteral("Frame the selected clip, or the whole stage"))},
                        {QStringLiteral("ortho"), boolProp(QStringLiteral("Orthographic projection for the free viewpoint"))},
                        {QStringLiteral("fov"), numberProp(QStringLiteral("Editor lens, vertical degrees (10-120, default 32)"))},
                        {QStringLiteral("orientation"), enumProp(QStringLiteral("Gizmo axes"), {QStringLiteral("world"), QStringLiteral("local"), QStringLiteral("view")})},
                        {QStringLiteral("frame_all"), boolProp(QStringLiteral("Frame every clip at the playhead, the stage and the camera"))},
                        {QStringLiteral("look_through"), boolProp(QStringLiteral("true = through the scene camera, false = free viewpoint"))},
                        {QStringLiteral("reset"), boolProp(QStringLiteral("Return to the overview viewpoint"))}}) },

        { "set_ripple", "timeline", "Ripple delete and trim",
          "Project setting. When on, deleting or shortening a clip pulls later clips on that track "
          "left to close the hole. Off (default): every delete leaves a gap. Not undoable.",
          objectSchema({{QStringLiteral("enabled"), boolProp(QStringLiteral("Ripple later clips into holes"))}},
                       {QStringLiteral("enabled")}) },
        { "close_gap", "timeline", "Close one hole on a track",
          "Shift every clip on `track` that starts at or after `at` left by the width of the gap "
          "whose left edge is `at` (typically the end of the preceding clip, or 0 for the hole before "
          "the first clip, which moves the track to the start of the timeline). Linked A/V partners "
          "follow. With overlap off this is how you delete without leaving a hole, or how you put an "
          "intro at the front: place then close_gap behind. When moving several clips toward zero with "
          "overlap off, sequence back-to-front or each move is pushed into the clip ahead.",
          objectSchema({{QStringLiteral("track"), integerProp(QStringLiteral("Track index"))},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Left edge of the hole, timeline seconds"))}},
                       {QStringLiteral("track"), QStringLiteral("at")}) },
        { "set_snap", "timeline", "Turn magnetic snapping on or off",
          "Editor snap-to-clips/beats/bookmarks. Not undoable.",
          objectSchema({{QStringLiteral("enabled"), boolProp(QStringLiteral("Snap on"))}},
                       {QStringLiteral("enabled")}) },
        { "set_loop_work_area", "playback", "Loop the In/Out range",
          "When on, playback loops over the work area. Not undoable.",
          objectSchema({{QStringLiteral("enabled"), boolProp(QStringLiteral("Loop the work area"))}},
                       {QStringLiteral("enabled")}) },
        { "select_clips", "timeline", "Select several clips",
          "Replace the selection with the given clips (UUIDs). Linked A/V partners are included.",
          objectSchema({{QStringLiteral("clips"),
                         arrayProp(stringProp(QStringLiteral("Clip UUID")),
                                   QStringLiteral("Clip UUIDs to select"))}},
                       {QStringLiteral("clips")}) },
        { "copy_clip_effects", "effects", "Copy a clip's effect stack",
          "Copy the clip's video and audio effects to the effect clipboard.",
          objectSchema(clipRefProps()) },
        { "paste_clip_effects", "effects", "Paste an effect stack",
          "Paste the effect clipboard onto a clip. Fails bad_args when the clipboard is empty.",
          objectSchema(clipRefProps()) },
        { "set_effect_string_param", "effects", "File/string effect param",
          "Set a file- or string-typed effect parameter (e.g. face_swap's sourceImage). Value is an "
          "absolute path or file:// URL. Not validated — confirm with inspect({clips:true,detail:true}).",
          objectSchema(mergeProps({{QStringLiteral("index"), effectIndexProp()},
                                   {QStringLiteral("key"), stringProp(QStringLiteral("Parameter key from list_effects"))},
                                   {QStringLiteral("value"), stringProp(QStringLiteral("Absolute path, file:// URL, or string value"))}},
                                  clipRefProps()),
                       {QStringLiteral("index"), QStringLiteral("key"), QStringLiteral("value")}) },
        { "apply_text_preset", "text", "Restyle an existing title",
          "Apply a text style pack (builtin from list_text_presets, or a user: id from "
          "list_user_text_presets) to a text or subtitle clip. Replaces the whole style — font, "
          "layers AND the in/out/loop animation slots — and records it as packId. Unknown id fails "
          "not_found; a non-text clip fails type_mismatch.",
          objectSchema(mergeProps({{QStringLiteral("preset"), stringProp(QStringLiteral("Preset id from list_text_presets"))}},
                                  clipRefProps()),
                       {QStringLiteral("preset")}) },
        { "list_user_text_presets", "text", "User-saved text styles",
          "Returns {presets:[{id, label}]}. Apply with apply_user_text_preset.",
          objectSchema({}), true, false, true },
        { "apply_user_text_preset", "text", "Apply a saved text style",
          "Apply a user-saved text style from list_user_text_presets.",
          objectSchema(mergeProps({{QStringLiteral("preset"), stringProp(QStringLiteral("Preset id from list_user_text_presets"))}},
                                  clipRefProps()),
                       {QStringLiteral("preset")}) },
        { "save_text_preset", "text", "Save this clip's text style",
          "Save the clip's current text style as a user preset. Returns {id, label}.",
          objectSchema(mergeProps({{QStringLiteral("label"), stringProp(QStringLiteral("Preset name"))}},
                                  clipRefProps()),
                       {QStringLiteral("label")}) },
        { "rename_user_text_preset", "text", "Rename a saved text style",
          "Rename a user text preset. Not a project edit, so not undoable.",
          objectSchema({{QStringLiteral("preset"), stringProp(QStringLiteral("user: id from list_user_text_presets"))},
                        {QStringLiteral("label"), stringProp(QStringLiteral("New name"))}},
                       {QStringLiteral("preset"), QStringLiteral("label")}) },
        { "delete_user_text_preset", "text", "Delete a saved text style",
          "Delete a user text preset from disk. Clips that used it keep their style. Not undoable.",
          objectSchema({{QStringLiteral("preset"), stringProp(QStringLiteral("user: id from list_user_text_presets"))}},
                       {QStringLiteral("preset")}),
          false, true, true },
        { "export_user_text_preset", "text", "Write a saved text style to a file",
          "Export a user text preset as a .drifttext JSON file. Returns {path}.",
          objectSchema({{QStringLiteral("preset"), stringProp(QStringLiteral("user: id from list_user_text_presets"))},
                        {QStringLiteral("path"), stringProp(QStringLiteral("Absolute destination path"))}},
                       {QStringLiteral("preset"), QStringLiteral("path")}),
          false, false, true },
        { "import_user_text_preset", "text", "Load a text style file as a user preset",
          "Import a .drifttext file exported by export_user_text_preset. Returns {id, label}. Not undoable.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute path to the file"))}},
                       {QStringLiteral("path")}) },
        { "rename_text_animation_preset", "text", "Rename an imported animation preset",
          "Rename a user: animation preset from import_text_animation. Not undoable.",
          objectSchema({{QStringLiteral("preset"), stringProp(QStringLiteral("user: id from list_text_animations"))},
                        {QStringLiteral("label"), stringProp(QStringLiteral("New name"))}},
                       {QStringLiteral("preset"), QStringLiteral("label")}) },
        { "delete_text_animation_preset", "text", "Delete an imported animation preset",
          "Delete a user: animation preset from disk. Slots that use it fall back to no motion. Not undoable.",
          objectSchema({{QStringLiteral("preset"), stringProp(QStringLiteral("user: id from list_text_animations"))}},
                       {QStringLiteral("preset")}),
          false, true, true },
        { "export_text_animation_preset", "text", "Write an imported animation preset to a file",
          "Export a user: animation preset as a .drifttextanim JSON file. Returns {path}.",
          objectSchema({{QStringLiteral("preset"), stringProp(QStringLiteral("user: id from list_text_animations"))},
                        {QStringLiteral("path"), stringProp(QStringLiteral("Absolute destination path"))}},
                       {QStringLiteral("preset"), QStringLiteral("path")}),
          false, false, true },
        { "list_gradient_presets", "text", "Ready-made gradient stop sets",
          "Returns {presets:[{id, label, kind, angle, stops:[{pos, color}]}], n}: sunset, ocean, "
          "candy, gold, chrome, rainbow, fire, ice, mono, holo, mint, berry. Copy stops/kind/angle "
          "into a layer's paint.gradient (set_text_layer / set_shape_layer), or pass the id as the "
          "gradient look's preset param.",
          objectSchema({{QStringLiteral("q"), stringProp(QStringLiteral("Case-insensitive substring over id/label"))}}),
          true, false, true },
        { "list_text_effects", "text", "Shader effects a fill can be painted with",
          "Returns {effects:[{id, label, params:[{id, type, label, default, min, max, options?}]}], "
          "n}: shine, shimmer, neon-pulse, glitch, chrome, dissolve. Use as paint:{kind:\"effect\", "
          "effect:{id, params:{<id>:{type, value}}}} on a text or shape layer; scalar params keyframe "
          "as layer.<layerId>.effect.<param>.",
          objectSchema({}), true, false, true },
        { "duplicate_text_layer", "text", "Copy a shading layer in place",
          "Insert a copy of the layer right above it. Returns {layerId}. Works on text and shape "
          "clips; duplicate_shape_layer is the same tool.",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Layer id"))}}, clipRefProps()),
                       {QStringLiteral("id")}) },
        { "duplicate_shape_layer", "canvas", "Copy a shape's shading layer in place",
          "Same as duplicate_text_layer, on a shape clip: returns {layerId}.",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Layer id"))}}, clipRefProps()),
                       {QStringLiteral("id")}) },
        { "set_asset_rotation", "media", "Fix a sideways video in the bin",
          "Override the bin asset's orientation losslessly (the decoder rotates; nothing is "
          "re-encoded). degrees is absolute 0/90/180/270; -1 returns to the file's own rotation "
          "tag. Clips already on the timeline keep their own correction — use set_clip_orientation "
          "for those. Returns {asset, degrees, changed}.",
          objectSchema({{QStringLiteral("asset"), assetRefProp()},
                        {QStringLiteral("degrees"), integerProp(QStringLiteral("0, 90, 180, 270, or -1 for the file's tag"), -1, 359)}},
                       {QStringLiteral("asset"), QStringLiteral("degrees")}) },
        { "set_clip_orientation", "canvas", "Fix a sideways video clip",
          "Set a video clip's absolute orientation (0/90/180/270, snapped to the nearest quarter "
          "turn) as a lossless decode-time correction; the clip box is re-fitted when the aspect "
          "flips. inspect detail rows show it as orientation (absolute) and rotationCorrection "
          "(stored delta). Video clips only — fails type_mismatch otherwise.",
          objectSchema(mergeProps({{QStringLiteral("degrees"), integerProp(QStringLiteral("Absolute orientation in degrees"), 0, 359)}},
                                  clipRefProps()),
                       {QStringLiteral("degrees")}) },
        { "list_user_effect_presets", "effects", "User-saved effect stacks",
          "Returns {presets:[{id, label, effectCount, audioEffectCount, labels}]}.",
          objectSchema({}), true, false, true },
        { "apply_effect_preset", "effects", "Apply a saved effect stack",
          "Apply a user-saved effect stack from list_user_effect_presets onto a clip.",
          objectSchema(mergeProps({{QStringLiteral("preset"), stringProp(QStringLiteral("Preset id from list_user_effect_presets"))}},
                                  clipRefProps()),
                       {QStringLiteral("preset")}) },
        { "save_effect_preset", "effects", "Save this clip's effects",
          "Save the clip's current video+audio effect stack as a user preset, or with effect_index "
          "just that one effect (audio:true for an audio effect). Returns {id, label}.",
          objectSchema(mergeProps({{QStringLiteral("label"), stringProp(QStringLiteral("Preset name"))},
                                   {QStringLiteral("effect_index"), effectIndexProp()},
                                   {QStringLiteral("audio"), boolProp(QStringLiteral("effect_index is in the audio effect stack"))}},
                                  clipRefProps()),
                       {QStringLiteral("label")}) },
        { "rename_effect_preset", "effects", "Rename a saved effect stack",
          "Rename a preset from list_user_effect_presets. Not a project edit, so not undoable.",
          objectSchema({{QStringLiteral("preset"), stringProp(QStringLiteral("Preset id from list_user_effect_presets"))},
                        {QStringLiteral("label"), stringProp(QStringLiteral("New name"))}},
                       {QStringLiteral("preset"), QStringLiteral("label")}) },
        { "delete_effect_preset", "effects", "Delete a saved effect stack",
          "Delete a preset from disk. Clips that used it keep their effects. Not undoable.",
          objectSchema({{QStringLiteral("preset"), stringProp(QStringLiteral("Preset id from list_user_effect_presets"))}},
                       {QStringLiteral("preset")}),
          false, true, true },
        { "export_effect_preset", "effects", "Write a saved effect stack to a file",
          "Export a preset as a JSON file. Returns {path}.",
          objectSchema({{QStringLiteral("preset"), stringProp(QStringLiteral("Preset id from list_user_effect_presets"))},
                        {QStringLiteral("path"), stringProp(QStringLiteral("Absolute destination path"))}},
                       {QStringLiteral("preset"), QStringLiteral("path")}),
          false, false, true },
        { "import_effect_preset", "effects", "Load an effect stack file as a preset",
          "Import a file written by export_effect_preset. Returns {id, label}. Not undoable.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute path to the file"))}},
                       {QStringLiteral("path")}) },
        { "effect_authoring_guide", "effects", "How to write a custom effect",
          "Read before create_effect. Returns {guide} — manifest grammar for effects, transitions and "
          "audio effects, every parameter type and the inspector control it becomes, GLSL rules and "
          "a working example — plus {processors:[{processor, examples, params}]} for audio effects.",
          objectSchema({{QStringLiteral("kind"), effectKindProp()}}), true, false, true },
        { "create_effect", "effects", "Write a new effect into My Effects",
          "Create a GPU video effect, transition or audio effect from a manifest and shader sources. "
          "The package is parsed and its shaders compiled before anything is installed; failures "
          "return bad_manifest or shader_compile_failed with the driver log. Returns {id, kind, "
          "shaderCheck: ok|skipped|n/a}; id is user.<slug> and works with add_effect / "
          "add_transition / add_audio_effect immediately. Not undoable.",
          objectSchema({{QStringLiteral("kind"), effectKindProp()},
                        {QStringLiteral("slug"), stringProp(QStringLiteral("a-z, 0-9, _ (max 48); the id becomes user.<slug>"))},
                        {QStringLiteral("manifest"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                                 {QStringLiteral("description"), QStringLiteral("effect.json / transition.json / audio-effect.json body; id is set for you")}}},
                        {QStringLiteral("files"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                              {QStringLiteral("description"), QStringLiteral("{\"main.frag\": \"<GLSL>\"} — .frag/.glsl sources named by the pipeline")}}},
                        {QStringLiteral("binary_files"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                                     {QStringLiteral("description"), QStringLiteral("{\"name.png\": \"<base64>\"} — static textures, thumbnail.png")}}}},
                       {QStringLiteral("kind"), QStringLiteral("slug"), QStringLiteral("manifest")}) },
        { "update_effect", "effects", "Replace a My Effects package",
          "Same as create_effect but replaces an existing user package by id, keeping the id so "
          "clips already using it pick up the change. Bundled and add-on effects are refused "
          "(not_user_effect) — fork those with create_effect. Not undoable.",
          objectSchema({{QStringLiteral("kind"), effectKindProp()},
                        {QStringLiteral("id"), stringProp(QStringLiteral("Existing user effect id"))},
                        {QStringLiteral("manifest"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                                 {QStringLiteral("description"), QStringLiteral("Full manifest body")}}},
                        {QStringLiteral("files"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                              {QStringLiteral("description"), QStringLiteral("All shader sources; the package is replaced, not merged")}}},
                        {QStringLiteral("binary_files"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                                     {QStringLiteral("description"), QStringLiteral("{\"name.png\": \"<base64>\"}")}}}},
                       {QStringLiteral("kind"), QStringLiteral("id"), QStringLiteral("manifest")}),
          false, false, true },
        { "get_effect_source", "effects", "Read an effect's manifest and shaders",
          "Returns {id, kind, user, uses, manifest, files:{name: source}, binaryFiles:[names]} for any "
          "package-backed effect, transition or audio effect — bundled ones too, to learn from or fork. uses (user packages only) is how many times the project uses it.",
          objectSchema({{QStringLiteral("kind"), effectKindProp()},
                        {QStringLiteral("id"), stringProp(QStringLiteral("Id from list_effects / list_transitions / list_audio_effects"))}},
                       {QStringLiteral("kind"), QStringLiteral("id")}), true, false, true },
        { "import_effect", "effects", "Install a .driftfx file",
          "Install an effect, transition or audio effect package exported by export_effect or Drift "
          "Forge into My Effects. Returns {ids, kind, name}; the id works with add_effect / "
          "add_transition / add_audio_effect. Fails exists when that package is already installed "
          "unless overwrite:true. Not undoable.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute path to the .driftfx file"))},
                        {QStringLiteral("overwrite"), boolProp(QStringLiteral("Replace an installed package with the same folder"))}},
                       {QStringLiteral("path")}) },
        { "delete_effect", "effects", "Remove a My Effects package",
          "Delete a user effect, transition or audio effect. Refuses with in_use when the project "
          "uses it unless force:true (those uses then render as passthrough). Not undoable.",
          objectSchema({{QStringLiteral("kind"), effectKindProp()},
                        {QStringLiteral("id"), stringProp(QStringLiteral("User effect id"))},
                        {QStringLiteral("force"), boolProp(QStringLiteral("Delete even if the project uses it"))}},
                       {QStringLiteral("kind"), QStringLiteral("id")}), false, true },
        { "export_effect", "effects", "Save a shareable .driftfx",
          "Pack a My Effects package into a .driftfx the user can import elsewhere. Without path, or "
          "when Dafin is sandboxed (flatpak, snap) and path is outside its data folder, or the write "
          "fails, the file goes to Dafin's exports folder instead. Returns {path, fellBack, reason?} "
          "— tell the user the returned path.",
          objectSchema({{QStringLiteral("kind"), effectKindProp()},
                        {QStringLiteral("id"), stringProp(QStringLiteral("User effect id"))},
                        {QStringLiteral("path"), stringProp(QStringLiteral("Absolute .driftfx output path (optional)"))},
                        {QStringLiteral("author"), stringProp(QStringLiteral("Shown in the import dialog"))},
                        {QStringLiteral("description"), stringProp(QStringLiteral("Shown in the import dialog"))}},
                       {QStringLiteral("kind"), QStringLiteral("id")}) },
        { "list_export_presets", "project", "Named export sizes",
          "Returns {presets:[{id, label}]} — 1080p, YouTube, vertical, and the rest. Use id with "
          "export_with_preset.",
          objectSchema({}), true, false, true },
        { "export_with_preset", "project", "Export using a named size",
          "Start an async encode with a scale preset from list_export_presets. Same polling as "
          "export_video.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute output path"))},
                        {QStringLiteral("preset"), stringProp(QStringLiteral("Scale preset id from list_export_presets"))}},
                       {QStringLiteral("path"), QStringLiteral("preset")}) },
        { "stabilize_clip", "canvas", "Stabilise shaky footage",
          "Start a two-pass stabilise on a video clip's source range. bake renders a '<name> (stabilized)' "
          "bin asset with the clip's audio, points the clip at it and deletes its linked audio clip. "
          "Re-running always starts from the original video. Async: poll "
          "inspect({clips:true,detail:true}) for that clip's stabilizing/stabilizeProgress/stabilizeStatus.",
          objectSchema(mergeProps(
              {{QStringLiteral("smoothing"), integerProp(QStringLiteral("Smoothing window, typical 10–30"))},
               {QStringLiteral("tripod"), boolProp(QStringLiteral("Lock camera translation"))},
               {QStringLiteral("mode"), enumProp(QStringLiteral("bake renders a stabilized bin asset; keyframes write transform keys"),
                                                 {QStringLiteral("bake"), QStringLiteral("keyframes")})}},
              clipRefProps())) },
        { "cancel_stabilize", "canvas", "Stop stabilise job",
          "Cancel an in-flight stabilize_clip. Returns ok even when nothing was running.",
          objectSchema(clipRefProps()) },
        { "remove_stabilize", "canvas", "Undo stabilize_clip's keyframes",
          "Restore the rest pose of a clip stabilized in keyframes mode. Errors on a bake: that is a "
          "bin asset of its own, so point the clip back at the original instead.",
          objectSchema(clipRefProps()), false, true },
        { "list_addons", "ai", "What add-ons exist",
          "Returns {addons:[{id, name, kind, version, state, installed, categories, tagline, requires}]}. "
          "state is available, queued, downloading, installing, installed, update-available, failed or "
          "needs-newer-app. requires lists the add-on ids it needs. Use id with install_addon; "
          "addon_details has the full store entry.",
          objectSchema({}), true, false, true },
        { "install_addon", "ai", "Install a model or pack",
          "Queue an add-on from list_addons for download and install, after whatever it requires "
          "(an AI model pulls in the AI engine). Downloads run one at a time. Async: poll list_addons "
          "for state. Returns the plan {ids, added:[{id, name, reason, forName}], missing, downloadSize}; "
          "ids is empty when nothing needed doing; an id list_addons does not show answers not_found "
          "{unknown} (busy with retry_after while the list is still loading). A model whose licence "
          "the user has not accepted "
          "answers terms_required with {addons}: ask the user, and open_settings({page:\"extras\", "
          "addon}) shows them the page — never accept it for them. Not undoable.",
          objectSchema({{QStringLiteral("id"), stringProp(QStringLiteral("Add-on id from list_addons"))}},
                       {QStringLiteral("id")}) },
        { "uninstall_addon", "ai", "Remove an installed model or pack",
          "Uninstall an add-on from list_addons and free its disk space. The folder is deleted in the "
          "background ({uninstalling:true}); list_addons shows it gone once it is. Features that "
          "need it stop working until it is installed again. Not undoable.",
          objectSchema({{QStringLiteral("id"), stringProp(QStringLiteral("Installed add-on id from list_addons"))}},
                       {QStringLiteral("id")}),
          false, true },
        { "install_addon_file", "ai", "Install an add-on from a .driftpkg file",
          "Install a signed .driftpkg add-on file from disk (a model or pack someone sent the user). "
          "Runs in the background: list_addons shows it once it is in. An unsigned zip answers "
          "unverified (the user installs those from Extras, where Dafin asks them); a .driftfx "
          "effect package answers unsupported (use import_effect). Not undoable.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute path to the .driftpkg"))}},
                       {QStringLiteral("path")}),
          false, false, false },
        { "list_addon_updates", "ai", "Which installed add-ons have a newer version",
          "Returns {updates:[{id, name, version, installedVersion, downloadSize}], n}. "
          "install_addon({id}) installs the newer version.",
          objectSchema({}),
          true, false, true },
        { "open_settings", "ui", "Show the user a Settings page or an add-on's Extras page",
          "For what only the user may do: type an API key or sign in (page assetproviders or ai), accept "
          "a model's licence (page extras with addon, after install_addon answered terms_required), "
          "check updates and so on. Opens the page in the editor window; tell the user what to do "
          "there. Pages: general, appearance, layout, workspaces, timeline, toolbar, keymap, controls, "
          "preview, screenshot, performance, audio, ai, assetproviders, style, storage, network, "
          "updates, about, extras. Fails needs_gui when no window is open (headless).",
          objectSchema({{QStringLiteral("page"), stringProp(QStringLiteral("Settings page id, or extras"))},
                        {QStringLiteral("addon"), stringProp(QStringLiteral("With page extras: the add-on id to show"))}},
                       {QStringLiteral("page")}),
          false, false, true },
        { "run_action", "ui", "Run any editor menu or shortcut action by id",
          "The catch-all: runs an editor action exactly as its shortcut would — split, merge, "
          "removeAllGaps, chromaKey, autoDuck, beatMarkers, syncAudio, markIn, toggleLoop, nudgeLeft, "
          "nextEdit… Ids come from list_shortcuts (runnable:true). Selection-based actions act on the "
          "selection: pass clip (or clips) to select first. Actions that only open a dialog answer "
          "unsupported with the op to use instead (new_project, load_project, save_project, "
          "setup_multicam). Prefer a dedicated op when one exists: they take arguments and report "
          "more. Returns {action, edited, playhead, playing}; an edit is one undo step.",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Action id from list_shortcuts"))},
                                   {QStringLiteral("clips"), arrayProp(stringProp(QStringLiteral("Clip UUID")),
                                                                       QStringLiteral("Select these clips first"))}},
                                  clipRefProps()),
                       {QStringLiteral("id")}) },
        { "add_adjustment_clip", "effects", "Put an effect over everything below (adjustment layer)",
          "Add an adjustment layer: a clip on a standalone adjustment track whose effects grade "
          "everything composited under it (a vignette or look over the whole edit). effect (from "
          "list_effects) starts it with that effect; add more with add_effect on the new clip. at "
          "defaults to the playhead, dur to the still-image length. A free adjustment track is "
          "reused, else one is added on top. Effects that read one clip's faces or depth refuse "
          "(bad_args). Returns the new clip {id, track, index, …}.",
          objectSchema({{QStringLiteral("effect"), stringProp(QStringLiteral("Effect id from list_effects (optional)"))},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Timeline start, seconds (default playhead)"))},
                        {QStringLiteral("dur"), numberProp(QStringLiteral("Duration, seconds"))},
                        {QStringLiteral("track"), integerProp(QStringLiteral("An existing adjustment track to use"))}}) },
        { "set_audio_stream", "audio", "Pick which audio track of a multi-track file a clip plays",
          "For files with several audio streams (OBS recordings: game, mic, Discord…). Without stream "
          "it only lists them: {streams:[{index, label, language, channels}], stream}. With stream "
          "(0-based index from that list) the clip plays that one. One undo step.",
          objectSchema(mergeProps({{QStringLiteral("stream"), integerProp(QStringLiteral("0-based audio stream index"))}},
                                  clipRefProps())) },
        { "install_addons", "ai", "Install several add-ons",
          "install_addon for a list, planned together so shared requirements download once. Returns the "
          "same plan. Not undoable.",
          objectSchema({{QStringLiteral("ids"),
                         arrayProp({{QStringLiteral("type"), QStringLiteral("string")}},
                                   QStringLiteral("Add-on ids from list_addons"))}},
                       {QStringLiteral("ids")}) },
        { "addon_details", "ai", "Describe an add-on",
          "The store entry for one add-on: name, tagline, summary, useCases, howTo, unlocks, requires "
          "(with installed flags), recommends, size, state and categories.",
          objectSchema({{QStringLiteral("id"), stringProp(QStringLiteral("Add-on id from list_addons"))}},
                       {QStringLiteral("id")}), true, false, true },
        { "cancel_addon_install", "ai", "Stop an add-on install",
          "Cancel an in-flight install_addon. Not undoable.",
          objectSchema({{QStringLiteral("id"), stringProp(QStringLiteral("Add-on id"))}},
                       {QStringLiteral("id")}) },
        { "set_acceleration", "ai", "Pick ONNX Runtime",
          "Set the ONNX Runtime used by AI features. A change may require an app restart. Not undoable.",
          objectSchema({{QStringLiteral("variant"), stringProp(QStringLiteral("Acceleration id (auto, cpu, cuda, …)"))}},
                       {QStringLiteral("variant")}) },
        { "list_face_track", "ai", "Read face anchors",
          "The per-frame face-track sidecar written by detect_faces. Returns {fps, n, frames:[{t, "
          "faces:[{cx, cy, rx, ry, valid}]}]}. t is source seconds. Long tracks are subsampled.",
          objectSchema(clipRefProps()), true, false, true },
        { "auto_reframe", "canvas", "Keep a face in frame",
          "Write x/y/w/h transform keyframes so the subject stays in frame at the requested aspect. "
          "Does not crop the project canvas, so a 16:9 timeline can still export a 9:16 deliverable. "
          "mode face follows list_face_track (run detect_faces first); center is a static centre crop; "
          "motion is face with heavier smoothing. Returns scale — how much of the source ends up "
          "across the canvas at the tightest point — plus upscaled:true when that is above 1, which "
          "means the crop is being blown up past the source's own resolution and will look soft.",
          objectSchema(mergeProps(
              {{QStringLiteral("aspect"), numberProp(QStringLiteral("Target width/height, e.g. 0.5625 for 9:16"))},
               {QStringLiteral("width"), integerProp(QStringLiteral("Target width pixels — only used to derive aspect when aspect is omitted"))},
               {QStringLiteral("height"), integerProp(QStringLiteral("Target height pixels — only used to derive aspect when aspect is omitted"))},
               {QStringLiteral("mode"),
                propWithDefault(enumProp(QStringLiteral("How to pick the crop"),
                                         {QStringLiteral("face"), QStringLiteral("center"),
                                          QStringLiteral("motion")}),
                                QStringLiteral("face"))}},
              clipRefProps())) },
        { "set_scene_threshold", "scene", "Tune shot detection",
          "Persist the default scene-detect sensitivity (4–100, lower finds more cuts).",
          objectSchema({{QStringLiteral("threshold"), numberProp(QStringLiteral("Sensitivity; lower finds more cuts"), 4, 100)}},
                       {QStringLiteral("threshold")}) },
        { "clear_scenes", "scene", "Drop the shot index",
          "Clear the in-memory scene analysis.",
          objectSchema({}), false, true },
        { "cancel_scene_detection", "scene", "Stop a scene scan",
          "Cancel an in-flight detect_scenes. Returns ok even when nothing was running.",
          objectSchema({}) },
        { "clear_beat_analysis", "audio", "Drop the beat grid",
          "Clear the transient beat analysis so the next detect_beats is not cached.",
          objectSchema({}), false, true },
        { "tts_generate", "voice", "Voiceover from text (billable)",
          "Speak `text` with an ElevenLabs or Fish Audio voice and import the MP3 into the bin (and "
          "onto the timeline with place). BILLABLE on the user's account. Needs a key and the user's "
          "consent (errors not_configured / consent_required tell you what to ask for). Async: "
          "returns {job_id}; the job result has {asset, clip?, duration, path}. Voice ids come from "
          "list_voices; omitted = the default set in Settings. provider \"local\" runs this machine's voice "
          "engine for the language instead (Chatterbox, Supertonic 3, MOSS-TTS v1.5, Kitten TTS or Audio8-TTS, "
          "whichever is installed and chosen): free, no key (local_tts_status); voice is a list_local_voices id "
          "or an engine's preset voice, language/exaggeration apply, engine and engine_options override the "
          "user's choice for this one reading, and place defaults to off (bin only). "
          "Local text may mark how parts are read with [id]...[/id] (styles news, theatre, casual, story; "
          "tones cheerful, excited, calm, wistful, sad, irritated, furious, disgusted, nervous, scared, "
          "surprised, sarcastic), stress words with [stress]...[/stress], and pauses with [pause 1.5s]; a mark "
          "the voice or engine has no sample for is read plainly.",
          objectSchema({{QStringLiteral("provider"), propWithDefault(enumProp(QStringLiteral("Voice service"), {QStringLiteral("elevenlabs"), QStringLiteral("fish"), QStringLiteral("local")}), QStringLiteral("elevenlabs"))},
                        {QStringLiteral("text"), stringProp(QStringLiteral("What to say (≤5000 characters)"))},
                        {QStringLiteral("voice"), stringProp(QStringLiteral("Voice id (ElevenLabs voice_id / Fish reference_id / local list_local_voices id)"))},
                        {QStringLiteral("model"), stringProp(QStringLiteral("Model id; omitted = Settings default (eleven_multilingual_v2 / s2.1-pro)"))},
                        {QStringLiteral("language"), stringProp(QStringLiteral("ElevenLabs: ISO language code to enforce. local: language code (local_tts_status), default the last used"))},
                        {QStringLiteral("engine"), stringProp(QStringLiteral("local only: an engine id from local_tts_status; default the user's choice"))},
                        {QStringLiteral("engine_options"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}, {QStringLiteral("description"), QStringLiteral("local only: {option_id: value} from that engine's options in local_tts_status")}}},
                        {QStringLiteral("exaggeration"), numberProp(QStringLiteral("local only: expressiveness, default the last used (0.5 at first)"), 0.25, 2)},
                        {QStringLiteral("speed"), numberProp(QStringLiteral("Speaking rate (ElevenLabs 0.7–1.2, Fish 0.5–2)"))},
                        {QStringLiteral("stability"), numberProp(QStringLiteral("ElevenLabs voice setting"), 0, 1)},
                        {QStringLiteral("similarity_boost"), numberProp(QStringLiteral("ElevenLabs voice setting"), 0, 1)},
                        {QStringLiteral("style"), numberProp(QStringLiteral("ElevenLabs voice setting"), 0, 1)},
                        {QStringLiteral("place"), QJsonObject{{QStringLiteral("description"), QStringLiteral("true = at the playhead on a free audio lane; or {at, track}")}}}},
                       {QStringLiteral("text")}) },
        { "sfx_generate", "voice", "Sound effect from a prompt (billable)",
          "ElevenLabs text-to-sound-effects: import the result into the bin (and onto the timeline "
          "with place). BILLABLE. Async: returns {job_id}; the job result has {asset, clip?, duration}.",
          objectSchema({{QStringLiteral("prompt"), stringProp(QStringLiteral("Describe the sound"))},
                        {QStringLiteral("duration"), numberProp(QStringLiteral("Seconds (0.5–30); omitted = the model picks"))},
                        {QStringLiteral("prompt_influence"), propWithDefault(numberProp(QStringLiteral("How literally to follow the prompt"), 0, 1), 0.3)},
                        {QStringLiteral("loop"), propWithDefault(boolProp(QStringLiteral("Make it loop seamlessly")), false)},
                        {QStringLiteral("place"), QJsonObject{{QStringLiteral("description"), QStringLiteral("true = at the playhead; or {at, track}")}}}},
                       {QStringLiteral("prompt")}) },
        { "list_voices", "voice", "Voices you can speak with",
          "Voices on the user's ElevenLabs or Fish Audio account (and public ones they can use). "
          "Returns {voices:[{id, name, …}], next?, default_voice}; pass next back as page.",
          objectSchema({{QStringLiteral("provider"), propWithDefault(enumProp(QStringLiteral("Voice service"), {QStringLiteral("elevenlabs"), QStringLiteral("fish")}), QStringLiteral("elevenlabs"))},
                        {QStringLiteral("search"), stringProp(QStringLiteral("Filter by name"))},
                        {QStringLiteral("mine"), propWithDefault(boolProp(QStringLiteral("Fish: only the user's own voices")), false)},
                        {QStringLiteral("page"), QJsonObject{{QStringLiteral("description"), QStringLiteral("next from the previous page")}}},
                        {QStringLiteral("limit"), propWithDefault(numberProp(QStringLiteral("Voices per page"), 1, 100), 30)}}),
          true, false, true },
        { "cloud_provider_status", "voice", "Which cloud services are ready",
          "For elevenlabs and fish: {configured, key_source, consent, tts_model, default_voice, "
          "stt_model}. Keys are never returned.",
          objectSchema({}), true, false, true },
        { "local_tts_status", "voice", "Is local TTS ready",
          "Local voice engines: {available, model_loaded, loading, running, addon_id, languages:[{code,label}], "
          "engines:[{id,name,preset_voices,options}] (installed ones, for last_language), last_voice, "
          "last_language, last_exaggeration}. available false = "
          "install addon_id first. warm_up starts loading the model now (about a minute) so the next "
          "generation doesn't wait; it returns at once.",
          objectSchema({{QStringLiteral("warm_up"), propWithDefault(boolProp(QStringLiteral("Start loading the model if it isn't loaded")), false)}}),
          false, false, true },
        { "list_local_voices", "voice", "Local voice library",
          "Voices for tts_generate provider local and voiceover_from_subtitles: {voices:[{id, name, "
          "built_in, source}]}. The built-in voice has id \"default\".",
          objectSchema({}), true, false, true },
        { "add_voice", "voice", "Clone a voice from a sample",
          "Add a voice to the local library from 3-20 s of clean speech: a file (path, absolute) or "
          "a clip's source audio (clip; the clip's trimmed range unless in/out are given). in/out are "
          "seconds in the source file; a longer range keeps its first 20 s. Needs the tts.chatterbox-multilingual add-on. "
          "Async: returns {job_id}; the job result has {voice, name}.",
          objectSchema(mergeProps(clipRefProps(),
                       {{QStringLiteral("path"), stringProp(QStringLiteral("Absolute path of an audio or video file (instead of clip)"))},
                        {QStringLiteral("name"), stringProp(QStringLiteral("Name for the voice"))},
                        {QStringLiteral("in"), numberProp(QStringLiteral("Sample start, seconds in the source file"))},
                        {QStringLiteral("out"), numberProp(QStringLiteral("Sample end, seconds in the source file"))}}),
                       {QStringLiteral("name")}) },
        { "rename_voice", "voice", "Rename a local voice",
          "Rename a cloned voice. The built-in voice can't be renamed.",
          objectSchema({{QStringLiteral("voice"), stringProp(QStringLiteral("Voice id from list_local_voices"))},
                        {QStringLiteral("name"), stringProp(QStringLiteral("New name"))}},
                       {QStringLiteral("voice"), QStringLiteral("name")}),
          false, false, true },
        { "remove_voice", "voice", "Delete a local voice",
          "Delete a cloned voice and its stored sample. The built-in voice can't be removed.",
          objectSchema({{QStringLiteral("voice"), stringProp(QStringLiteral("Voice id from list_local_voices"))}},
                       {QStringLiteral("voice")}),
          false, true },
        { "voiceover_from_subtitles", "voice", "Speak a subtitle clip",
          "Speak every caption of a subtitle clip with a local voice, each line placed at its cue "
          "time on new audio tracks (one undo step). Needs the tts.chatterbox-multilingual add-on. Async: returns "
          "{job_id}; the job result has {placed, longer} (longer = lines that ran past their caption).",
          objectSchema(mergeProps(clipRefProps(),
                       {{QStringLiteral("voice"), stringProp(QStringLiteral("list_local_voices id; omitted = the last used"))},
                        {QStringLiteral("language"), stringProp(QStringLiteral("Chatterbox language code (local_tts_status); omitted = the last used"))},
                        {QStringLiteral("exaggeration"), numberProp(QStringLiteral("Expressiveness; omitted = the last used"), 0.25, 2)}}),
                       {}) },
        { "get_job", "ai", "Progress of a background job",
          "State of a job started by transcribe, diarize, tts_generate, sfx_generate, add_voice or voiceover_from_subtitles: {id, kind, "
          "target, active, progress, status}; once active is false, ok plus result or error. "
          "inspect({detail:true}).jobs.list shows every recent job.",
          objectSchema({{QStringLiteral("id"), stringProp(QStringLiteral("Job id"))}}, {QStringLiteral("id")}),
          true, false, true },
        { "cancel_job", "ai", "Stop a background job",
          "Cancel a running job by id. Returns {cancelled}; false when it had already finished.",
          objectSchema({{QStringLiteral("id"), stringProp(QStringLiteral("Job id"))}}, {QStringLiteral("id")}) },
        { "detect_silence", "audio", "Find dead air",
          "Find ranges with no speech. method \"energy\" (default) thresholds speech-band amplitude; "
          "\"vad\" uses the Silero voice-activity model (addon vad-model), which ignores music, "
          "breath and room noise that energy mistakes for speech. BLOCKS. Pass clip for that clip, "
          "or start+duration for the mixed timeline. Returns {ranges:[{start,end}], threshold, "
          "source, method} in timeline seconds.",
          objectSchema(mergeProps(
              {{QStringLiteral("start"), numberProp(QStringLiteral("Timeline start seconds (timeline mode)"))},
               {QStringLiteral("duration"), numberProp(QStringLiteral("Range length seconds (timeline mode)"))},
               {QStringLiteral("method"), propWithDefault(enumProp(QStringLiteral("Detector"), {QStringLiteral("energy"), QStringLiteral("vad")}), QStringLiteral("energy"))},
               {QStringLiteral("threshold"), numberProp(QStringLiteral("energy: speech-band amplitude below which a bucket is silence (default 0.02). vad: speech probability below which audio is silence (default 0.5)"), 0, 1)},
               {QStringLiteral("min_duration"), propWithDefault(numberProp(QStringLiteral("Ignore silences shorter than this many seconds")), 0.35)},
               {QStringLiteral("padding"), propWithDefault(numberProp(QStringLiteral("Seconds of room tone to keep on each side of speech")), 0.08)}},
              clipRefProps())),
          true, false, true },
        { "remove_silence", "audio", "Cut dead air in one step",
          "Cut the silences out of a clip (or every clip on a track) and ripple what follows. Linked "
          "audio/video are cut together. Each cut edge gets a short audio-only de-click ramp. One "
          "undo step. Returns {removed:[{start,end}] (timeline seconds before the edit), clips:[surviving ids]}.",
          objectSchema(mergeProps(
              {{QStringLiteral("method"), propWithDefault(enumProp(QStringLiteral("Same as detect_silence"), {QStringLiteral("energy"), QStringLiteral("vad")}), QStringLiteral("energy"))},
               {QStringLiteral("threshold"), numberProp(QStringLiteral("Same as detect_silence"), 0, 1)},
               {QStringLiteral("min_duration"), propWithDefault(numberProp(QStringLiteral("Same as detect_silence")), 0.35)},
               {QStringLiteral("padding"), propWithDefault(numberProp(QStringLiteral("Same as detect_silence")), 0.08)},
               {QStringLiteral("declick"), propWithDefault(numberProp(QStringLiteral("Audio ramp in seconds at each cut; 0 turns it off"), 0, 0.5), 0.03)}},
              clipRefProps())) },
        { "declick_cuts", "audio", "Stop clicks at hard audio cuts",
          "Puts short audio-only fades (default 20 ms, 5-100 ms) on both sides of every hard audio cut in "
          "the range: two audible clips that meet with no fade, no transition and no continuous source, the "
          "cuts edit_report lists as hard_audio_cut. The picture is untouched (unlike set_fade). Existing "
          "longer audio fades are kept. One undo step. Returns {fixed, ramp, cuts:[{track, at}]}.",
          objectSchema({{QStringLiteral("start"), numberProp(QStringLiteral("Range start, timeline seconds (default 0)"))},
                        {QStringLiteral("end"), numberProp(QStringLiteral("Range end, timeline seconds (default: timeline end)"))},
                        {QStringLiteral("seconds"), propWithDefault(numberProp(QStringLiteral("Fade length on each side"), 0.005, 0.1), 0.02)}}) },
        { "analyze_loudness", "audio", "Measure LUFS and true peak",
          "Integrated loudness (EBU R128 / BS.1770) plus a 4×-interpolated true-peak estimate. Pass "
          "clip or start+duration. BLOCKS. Returns {lufs, true_peak_db, duration}.",
          objectSchema(mergeProps(
              {{QStringLiteral("start"), numberProp(QStringLiteral("Timeline start seconds (timeline mode)"))},
               {QStringLiteral("duration"), numberProp(QStringLiteral("Range length seconds (timeline mode)"))}},
              clipRefProps())),
          true, false, true },
        { "audio_measure", "audio", "Full loudness report",
          "Everything a loudness meter shows over a range: integrated LUFS, loudness range (LRA, needs 6 s), "
          "4x-oversampled true peak, sample peak, loudest momentary (0.4 s) and short-term (3 s) readings, "
          "clipping runs, and gaps (0.1 s loudness under max(-60, integrated-20) LUFS for at least 0.25 s: "
          "{start,end,level_lufs,kind:digital silence|near silence|drop,where?:lead-in|tail|whole file}). "
          "curve:true adds the momentary and short-term LUFS curves (thinned to 600 points; dt says the step). "
          "Three modes like get_waveform: clip (or track+index) measures that clip through its volume and fades "
          "on the timeline, asset a media file in source seconds (omit duration for the whole file), neither "
          "(with start and duration) the MIXED TIMELINE as it would export, master clipper off. Range is capped at "
          "3600 s. BLOCKS. A missing lufs/lra/true_peak_db key means it cannot be computed (all gated out, too "
          "short, or digital silence — then silent:true).",
          objectSchema(mergeProps(
              {{QStringLiteral("asset"), assetRefProp()},
               {QStringLiteral("curve"), propWithDefault(boolProp(QStringLiteral("Include the momentary and short-term loudness curves")), false)},
               {QStringLiteral("start"), numberProp(QStringLiteral("Range start in seconds. Timeline seconds in timeline mode, source seconds in asset mode. Ignored in clip mode."))},
               {QStringLiteral("duration"), numberProp(QStringLiteral("Range length in seconds, max 3600. Required for timeline mode; in asset mode omit it for the whole file."))}},
              clipRefProps())),
          true, false, true },
        { "audio_events", "audio", "Find the hits and swells",
          "Sound events in a range: transient hits (superflux onsets on a 96-band log-mel, refined to the attack "
          "on 1 ms envelopes, so at is where the sound actually begins) and swells (whoosh / riser build-ups, "
          "timed at their peak). Each event has strength 0..1, level_db (dBFS peak), prominence_db (rise of the "
          "K-weighted level over the bed just before — the number to rank by; a hit after silence is huge), band "
          "(full, low < 200 Hz, high > 2 kHz) and length_ms. Use it to find where a sound effect lands, what is "
          "loud enough to be an accent, or to place a cut on a hit. Same clip / asset / timeline modes as "
          "audio_measure; range capped at 600 s. BLOCKS. Returns {n, swells, truncated, events:[{at,kind:hit|swell,"
          "strength,level_db,prominence_db,band,length_ms}]} in chronological order; over limit keeps the most "
          "prominent. Dense music always has some onset nearby, so read audio_sync's chance figures before "
          "trusting a match.",
          objectSchema(mergeProps(
              {{QStringLiteral("asset"), assetRefProp()},
               {QStringLiteral("limit"), propWithDefault(integerProp(QStringLiteral("Most events to return, strongest kept"), 1, 500), 200)},
               {QStringLiteral("min_prominence_db"), propWithDefault(numberProp(QStringLiteral("Skip events less than this many dB over their bed (6 = deliberate accents)")), 0)},
               {QStringLiteral("start"), numberProp(QStringLiteral("Range start in seconds. Timeline seconds in timeline mode, source seconds in asset mode. Ignored in clip mode."))},
               {QStringLiteral("duration"), numberProp(QStringLiteral("Range length in seconds, max 600. Required for timeline mode; in asset mode omit it for the whole file."))}},
              clipRefProps())),
          true, false, true },
        { "audio_sync", "audio", "Check sound lands on the cuts",
          "For each cut, the audio event that answers it. Cuts are the video-track clip boundaries inside the "
          "range, or pass at:[…] for explicit times (required in asset mode, which has no timeline). status: ok = "
          "an onset within tolerance_ms; near = within 100 ms; swell = a build-up peaking within 300 ms; peak = no "
          "onset, only a soft level peak within 150 ms (check it); off = only a strong onset within 250 ms; "
          "no_sound = nothing. offset_ms = sound minus picture (negative = sound early). stats carry hit rates "
          "next to chance_* — what random cue times would score at this event density — and accent_* for strong "
          "accents only (>= 6 dB over the bed, top 20%): on a dense mix read those, a plain hit rate means little "
          "when chance is high. no_sound lists the cuts with no hit. Same clip / asset / timeline modes as "
          "audio_measure; range capped at 600 s; at beyond 400 cues is trimmed (truncated:true). BLOCKS. Fix a "
          "miss by moving the sound clip by offset_ms.",
          objectSchema(mergeProps(
              {{QStringLiteral("asset"), assetRefProp()},
               {QStringLiteral("at"), arrayProp(numberProp(QStringLiteral("Seconds")), QStringLiteral("Cue times to check instead of the timeline's cuts (timeline seconds, or source seconds in asset mode)"))},
               {QStringLiteral("tolerance_ms"), propWithDefault(numberProp(QStringLiteral("How close an onset must be to count as ok (a frame is 33 at 30 fps)"), 5, 250), 40)},
               {QStringLiteral("start"), numberProp(QStringLiteral("Range start in seconds. Timeline seconds in timeline mode, source seconds in asset mode. Ignored in clip mode."))},
               {QStringLiteral("duration"), numberProp(QStringLiteral("Range length in seconds, max 600. Required for timeline mode; in asset mode omit it for the whole file."))}},
              clipRefProps())),
          true, false, true },
        { "audio_tag", "audio", "Name the sounds and sections",
          "What a range sounds like, from the audio.clap addon (and audio.ast for speech and music). sections: the "
          "range cut where the sound changes (3 s windows merged while neighbours stay alike, split at strong "
          "timbre or level changes), each with a label (genre, instruments, mood, 'also:' sources from AST, ambience, "
          "voice), the top two vocabulary tags per category (music_genre, music_mood, instruments, ambience, voice) "
          "with z, and speech / music / silence probabilities. events: the most important hits and swells of "
          "audio_events (limit of them; those at a cut first), each with sound (WHOOSH, RISER, HIT, KEY, UI, STEP, "
          "FOLEY, NOTE, DRUM, VOICE), label, the top 3 sound tags with z, exposed (>= 12 dB over its bed, so the tag "
          "is more reliable) and sounds_like (calibrated vocabulary terms with verdict strong|plausible|weak). "
          "Tags on music mixes are guesses; trust exposed hits and z >= 2.5 sections. Same clip / asset / timeline "
          "modes as audio_measure; range capped at 600 s. BLOCKS (about a second per tagged event and per 2 s of "
          "section; a minute of audio takes tens of seconds on CPU). Missing addons return addon_missing.",
          objectSchema(mergeProps(
              {{QStringLiteral("asset"), assetRefProp()},
               {QStringLiteral("limit"), propWithDefault(integerProp(QStringLiteral("Most events to tag, most important first"), 1, 96), 20)},
               {QStringLiteral("sections"), propWithDefault(boolProp(QStringLiteral("Also split the range into labelled sections")), true)},
               {QStringLiteral("at"), arrayProp(numberProp(QStringLiteral("Seconds")), QStringLiteral("Cut or cue times: events within 100 ms of one are always tagged (timeline seconds, or source seconds in asset mode)"))},
               {QStringLiteral("start"), numberProp(QStringLiteral("Range start in seconds. Timeline seconds in timeline mode, source seconds in asset mode. Ignored in clip mode."))},
               {QStringLiteral("duration"), numberProp(QStringLiteral("Range length in seconds, max 600. Required for timeline mode; in asset mode omit it for the whole file."))}},
              clipRefProps())),
          true, false, true },
        { "audio_find", "audio", "Find a sound by name",
          "Where in a range a described sound happens. term is one of the 322 vocabulary terms (sound, music "
          "and ambience descriptions such as \"heavy rain\", \"a fast whoosh\", \"applause\", \"crisp hi-hats\"), or "
          "words that all appear in one (\"whoosh\" picks the shortest such term); the reply's term is the one used. "
          "There is no free-text search: anything else returns error unknown_term with the closest vocabulary terms in "
          "closest. Sliding windows plus excerpts around the strongest hits are scored with the calibrated CLAP "
          "match. Returns moments:[{start,end,z,cosine,verdict,source:window|event}] best first, non-overlapping, "
          "in the scope's seconds (timeline seconds, or source seconds in asset mode). z >= 3 strong (right 98% of "
          "the time on a held-out set), 2.5 plausible, 2 weak, below 2 nothing in this range sounds like the term. "
          "Same clip / asset / timeline modes as audio_measure; range capped at 600 s. BLOCKS (up to ~90 model "
          "runs). Needs the audio.clap addon (addon_missing otherwise).",
          objectSchema(mergeProps(
              {{QStringLiteral("term"), stringProp(QStringLiteral("A vocabulary term, e.g. \"heavy rain\", \"a door slam\", \"upbeat pop music\""))},
               {QStringLiteral("asset"), assetRefProp()},
               {QStringLiteral("top"), propWithDefault(integerProp(QStringLiteral("Most moments to return"), 1, 20), 5)},
               {QStringLiteral("start"), numberProp(QStringLiteral("Range start in seconds. Timeline seconds in timeline mode, source seconds in asset mode. Ignored in clip mode."))},
               {QStringLiteral("duration"), numberProp(QStringLiteral("Range length in seconds, max 600. Required for timeline mode; in asset mode omit it for the whole file."))}},
              clipRefProps()), {QStringLiteral("term")}),
          true, false, true },
        { "audio_rank", "audio", "Rank media by a sound",
          "Rank media-bin audio and video assets by how well their sound matches one vocabulary term (same terms as "
          "audio_find; unknown_term lists the closest). Each file is embedded from up to six 10 s windows spread "
          "over it. Returns results:[{asset,name,z,cosine,verdict,near_silent,sounds_most_like}] best first; "
          "near-silent files (peak under -60 dBFS) rank last with verdict no match. z >= 3 strong, 2.5 plausible, "
          "2 weak. Pick a sound effect or a clip from the bin by what it sounds like. Files without an audio track "
          "are listed in skipped_no_audio. At most 100 assets per call. BLOCKS (roughly a second per asset). Needs "
          "the audio.clap addon.",
          objectSchema(
              {{QStringLiteral("term"), stringProp(QStringLiteral("A vocabulary term, e.g. \"a deep cinematic whoosh\", \"applause\""))},
               {QStringLiteral("assets"), arrayProp(assetRefProp(), QStringLiteral("Assets to rank; omit for every audio and video asset in the bin"))},
               {QStringLiteral("top"), propWithDefault(integerProp(QStringLiteral("Most results to return"), 1, 100), 5)}},
              {QStringLiteral("term")}),
          true, false, true },
        { "audio_presence", "audio", "Where speech and music are",
          "Speech, music and silence along a range, from the audio.ast addon (AudioSet classifier, 5.12 s windows "
          "every 2.56 s). Returns segments:[{start,end,kind}] with kind speech | music | speech+music | silence | "
          "other (sound that is neither), plus speech_seconds, music_seconds and silence_seconds. Music under "
          "speech reads as speech+music. A window counts as speech or music from probability 0.3. Use it to find "
          "where dialogue is before ducking music, or where nothing is said. Same clip / asset / timeline modes as "
          "audio_measure; range capped at 600 s. BLOCKS. Needs the audio.ast addon.",
          objectSchema(mergeProps(
              {{QStringLiteral("asset"), assetRefProp()},
               {QStringLiteral("start"), numberProp(QStringLiteral("Range start in seconds. Timeline seconds in timeline mode, source seconds in asset mode. Ignored in clip mode."))},
               {QStringLiteral("duration"), numberProp(QStringLiteral("Range length in seconds, max 600. Required for timeline mode; in asset mode omit it for the whole file."))}},
              clipRefProps())),
          true, false, true },
        { "audio_sheet", "audio", "See the soundtrack",
          "One annotated image of the sound over a range, on a shared time axis: a frame after each cut, "
          "labelled hits and swells, a 30 Hz-16 kHz spectrogram (silence is black), the waveform, momentary and "
          "short-term loudness with the integrated level and gaps shaded yellow, beat ticks, and a marker per cut "
          "coloured by sync (green onset within tolerance, amber within 100 ms, blue swell, violet level peak "
          "only, red no hit) with dashed cut lines through every lane. Use it to judge a whole mix at a glance "
          "— where the sound dies, what clips, whether hits land on the cuts. Same clip / asset / timeline modes "
          "as audio_measure; range capped at 600 s (zoom with start+duration). BLOCKS. Returns a summary, the "
          "measure numbers, events, cuts, sync stats and items (as audio_measure / audio_sync) and an inline "
          "JPEG (long edge <= 1600 px); return:\"path\" writes the full-width PNG next to the project's frame "
          "captures and returns its path instead. Asset mode draws frames only for video files and only at the "
          "at times. With the audio.clap / audio.ast addons installed the sheet also gets a sections lane, sound "
          "names on the hits and a speech / music lane (tags:false skips that and its model time; the reply then "
          "carries sections, tagged_events and presence, or tags_missing naming the addons to install). image "
          "result cannot run inside apply unless return is path.",
          objectSchema(mergeProps(
              {{QStringLiteral("asset"), assetRefProp()},
               {QStringLiteral("at"), arrayProp(numberProp(QStringLiteral("Seconds")), QStringLiteral("Cue times to mark and sync-check instead of the timeline's cuts (timeline seconds, or source seconds in asset mode)"))},
               {QStringLiteral("frames"), propWithDefault(boolProp(QStringLiteral("Draw a frame after each cut")), true)},
               {QStringLiteral("tags"), propWithDefault(boolProp(QStringLiteral("Add sections, sound names and speech / music when audio.clap / audio.ast are installed")), true)},
               {QStringLiteral("width"), propWithDefault(integerProp(QStringLiteral("Sheet width in px"), 1000, 2400), 2000)},
               {QStringLiteral("return"), propWithDefault(enumProp(QStringLiteral("image is an inline JPEG; path writes the full-size PNG to disk"),
                                                                   {QStringLiteral("image"), QStringLiteral("path")}),
                                                          QStringLiteral("image"))},
               {QStringLiteral("start"), numberProp(QStringLiteral("Range start in seconds. Timeline seconds in timeline mode, source seconds in asset mode. Ignored in clip mode."))},
               {QStringLiteral("duration"), numberProp(QStringLiteral("Range length in seconds, max 600. Required for timeline mode; in asset mode omit it for the whole file."))}},
              clipRefProps())),
          true, false, true },
        { "normalize_volume", "audio", "Match a LUFS target",
          "Measure the clip, then set its scalar volume so integrated loudness matches target_lufs. "
          "Clamped to 0..2.",
          objectSchema(mergeProps(
              {{QStringLiteral("target_lufs"), propWithDefault(numberProp(QStringLiteral("Target integrated LUFS")), -16.0)}},
              clipRefProps())) },
        { "duck_under", "audio", "Lower music under speech",
          "Write volume keyframes on this (music) clip that dip whenever speech is present on "
          "over_track or over_clips. amount is the volume multiplier during speech. One undo step.",
          objectSchema(mergeProps(
              {{QStringLiteral("over_track"), integerProp(QStringLiteral("Track whose non-silent ranges drive the duck"))},
               {QStringLiteral("over_clips"), arrayProp(stringProp(QStringLiteral("Clip UUID")), QStringLiteral("Speech clips; wins over over_track"))},
               {QStringLiteral("amount"), propWithDefault(numberProp(QStringLiteral("Multiplier during speech"), 0, 1), 0.3)},
               {QStringLiteral("attack"), propWithDefault(numberProp(QStringLiteral("Seconds to ramp down before speech")), 0.12)},
               {QStringLiteral("release"), propWithDefault(numberProp(QStringLiteral("Seconds to ramp back after speech")), 0.25)}},
              clipRefProps())) },
        { "setup_multicam", "multicam", "Open a multi-camera session",
          "With two or more video clips selected, start punching those as angles. Otherwise place "
          "every video asset onto its own track and start a session. Returns {active, angles}.",
          objectSchema({}) },
        { "switch_angle", "multicam", "Cut to another camera",
          "Punch `angle` (0-based) at the playhead. Session-only until save_multicam_*; not undoable.",
          objectSchema({{QStringLiteral("angle"), integerProp(QStringLiteral("0-based angle index"))}},
                       {QStringLiteral("angle")}) },
        { "end_multicam", "multicam", "Abandon the session",
          "Close the multicam session without writing cuts into the project. Not undoable.",
          objectSchema({}) },
        { "save_multicam_separate", "multicam", "Keep each camera on its track",
          "Write the session as separate tracks and end it.",
          objectSchema({}) },
        { "save_multicam_combined", "multicam", "Bake a single program track",
          "Write the session as one combined program track and end it.",
          objectSchema({}) },
        { "market_status", "market", "See every media source (Internet Archive, NASA…) before searching",
          "Whether this build has a marketplace and what it serves: {configured, offline, revision, features, "
          "sources:[{id, kind, label, mediaKind, searchable, canResolve, categories (with children), providers?, sorts?}]}. "
          "Sources are stock.<type> (video, photo, audio, music, greenscreen), drift-assets, sfx and "
          "community.<kind> (effect, transition, audio-effect, look, theme, effect-template), plus library.<kind> "
          "(video, image, music, sfx, sticker, title, model3d): the Stock Media, Audio, Stickers, Titles and 3D "
          "panels' own providers (Internet Archive, NASA, Wikimedia Commons, Europeana, The Met, Smithsonian, "
          "Library of Congress, Pixabay, Coverr, Freesound, Jamendo and more), with no quota and listed even when "
          "the marketplace is not configured. Their providers rows are {id, label, usable, own_section, license, account?}. "
          "source:<id> returns that one source in full. layout:true adds pages:[{id, title, sections:[{id, type, "
          "title, source}]}] so a section can be searched by its \"page/section\" name. refresh:true re-reads the "
          "server's manifest first (waits up to 15 s).",
          objectSchema({{QStringLiteral("source"), stringProp(QStringLiteral("Source id for the full detail of one source"))},
                        {QStringLiteral("layout"), boolProp(QStringLiteral("Include the pages and sections"))},
                        {QStringLiteral("refresh"), boolProp(QStringLiteral("Re-fetch the manifest from the server first"))}}),
          true, false, true },
        { "market_search", "market", "Find stock media (Internet Archive, NASA…), assets, sounds or add-ons",
          "List one source, or run a section's own binding with section:\"page/section\" (its sort, category and "
          "page size become defaults). Returns {source, items:[{id, title, kind, dur?, w?, h?, by?, tags, category?, "
          "thumb, preview?, variants:n, installed}], next_cursor?, has_more, quota?, warnings?}. Omit q for the "
          "featured listing. category, sort and period use the values market_status lists for the source; "
          "provider \"*\" asks every provider; filters is a map of filter id to value. more:true fetches the next "
          "page of the previous search of that source (earlier ids stay valid); cursor restarts from a returned "
          "next_cursor. type is an alias for source:\"stock.<type>\". Blocks until the service answers. "
          "library.<kind> sources: provider is a provider id from market_status (e.g. \"internet-archive\", \"nasa\", "
          "\"wikimedia\") or \"*\" (default: every usable provider that is not own_section, like the panel's All "
          "row); they return {source, provider, items, page, has_more, next_cursor?, warnings?} and item ids look "
          "like \"internet-archive:<id>\". "
          "A resolve-only source needs market_resolve. Errors rate_limited, app_too_old and quota_exceeded come back "
          "as {ok:false, error, detail}.",
          objectSchema({{QStringLiteral("source"), stringProp(QStringLiteral("Source id from market_status"))},
                        {QStringLiteral("section"), stringProp(QStringLiteral("page/section from market_status({layout:true}); runs that section's binding"))},
                        {QStringLiteral("q"), stringProp(QStringLiteral("Free-text query; empty = featured"))},
                        {QStringLiteral("category"), stringProp(QStringLiteral("Category id from market_status"))},
                        {QStringLiteral("sort"), stringProp(QStringLiteral("Sort id from market_status"))},
                        {QStringLiteral("period"), stringProp(QStringLiteral("Trending window, for sources that have one"))},
                        {QStringLiteral("provider"), stringProp(QStringLiteral("Provider id; * searches all of them"))},
                        {QStringLiteral("filters"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}, {QStringLiteral("description"), QStringLiteral("Filter id -> value, using the filters market_status lists for the source")}}},
                        {QStringLiteral("limit"), propWithDefault(integerProp(QStringLiteral("Items per page"), 1, 50), 24)},
                        {QStringLiteral("cursor"), stringProp(QStringLiteral("next_cursor from an earlier result"))},
                        {QStringLiteral("more"), boolProp(QStringLiteral("Fetch the next page of the previous search instead of a new one"))},
                        {QStringLiteral("type"), stringProp(QStringLiteral("Alias for source:\"stock.<type>\""))}}),
          true, false, false },
        { "market_item", "market", "Read one listing in full",
          "One item fetched from the service: description, license, variants:[{id, label, w, h}], thumb, preview, "
          "web_url, min_app_version, installed, install_state, extra. Use it to pick a variant for market_install.",
          objectSchema({{QStringLiteral("source"), stringProp(QStringLiteral("Source id"))},
                        {QStringLiteral("id"), stringProp(QStringLiteral("Item id from market_search"))}},
                       {QStringLiteral("source"), QStringLiteral("id")}),
          true, false, true },
        { "market_resolve", "market", "Turn a pasted page URL into a listing",
          "For sources that resolve links (YouTube-style) rather than search. Returns {item} with variants; pass its "
          "source and id to market_install. Can take a while: blocks for wait seconds (default 90).",
          objectSchema({{QStringLiteral("url"), stringProp(QStringLiteral("Page URL the user pasted"))},
                        {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to wait for the link to resolve"), 1, 300), 90)}},
                       {QStringLiteral("url")}),
          true, false, false },
        { "market_preview", "market", "Look at a listing's thumbnail or preview",
          "Fetches the item's thumbnail (what:thumb) or preview (what:preview), caches it under the app cache and "
          "returns a downscaled JPEG as image content with meta {path, w, h, mime}. Video and audio previews return "
          "meta {path, mime, dur} only, no image. image:false returns just the meta. Not batchable in apply: call it "
          "directly.",
          objectSchema({{QStringLiteral("source"), stringProp(QStringLiteral("Source id"))},
                        {QStringLiteral("id"), stringProp(QStringLiteral("Item id"))},
                        {QStringLiteral("what"), propWithDefault(enumProp(QStringLiteral("Which image"), {QStringLiteral("thumb"), QStringLiteral("preview")}), QStringLiteral("thumb"))},
                        {QStringLiteral("image"), propWithDefault(boolProp(QStringLiteral("Return the image itself")), true)},
                        {QStringLiteral("max"), propWithDefault(integerProp(QStringLiteral("Longest side in pixels"), 128, 1024), 512)}},
                       {QStringLiteral("source"), QStringLiteral("id")}),
          true, false, true },
        { "market_install", "market", "Install a listing into the project or the app",
          "Install an item: stock media, library.* media (Internet Archive, NASA…), Dafin assets and sounds land in "
          "the media bin; community items install as an "
          "effect, theme, look or template; face props go to the face-prop library. Stock items SPEND the provider's "
          "per-machine quota (see market_search quota). Not undoable. Without wait it returns {job} at once; with wait:<seconds> "
          "(max 600) it blocks and returns {ok, job, result} where result is {asset} | {prop} | {effect} | {theme} | "
          "{look} | {template}. A failed or cancelled install comes back {ok:false, error, detail, job}. variant is a "
          "variant id from market_item; dir (stock only) is an absolute folder to save into. place:{at, track, new_track} "
          "puts the asset on the timeline once installed (needs wait > 0 and a bin asset) and adds {clip, placed, "
          "requested, reason?}; the placement is one undo step. An item that is still installing fails conflict.",
          objectSchema({{QStringLiteral("source"), stringProp(QStringLiteral("Source id"))},
                        {QStringLiteral("id"), stringProp(QStringLiteral("Item id from market_search or market_resolve"))},
                        {QStringLiteral("variant"), stringProp(QStringLiteral("Variant id from market_item (default: the source's default)"))},
                        {QStringLiteral("dir"), stringProp(QStringLiteral("Absolute folder to save into (stock sources only; default: Dafin's own media area)"))},
                        {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to block for completion; 0 returns immediately"), 0, 600), 0)},
                        {QStringLiteral("place"), objectSchema({{QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds (default: playhead)"))},
                                                                {QStringLiteral("track"), integerProp(QStringLiteral("Track index"))},
                                                                {QStringLiteral("new_track"), boolProp(QStringLiteral("Place on a new track"))}})}},
                       {QStringLiteral("source"), QStringLiteral("id")}),
          false, false, false },
        { "market_downloads", "market", "Poll marketplace, add-on and update downloads",
          "Every transfer the app runs: {active, jobs:[{id, kind, title, status, phase, progress, bytes, total, speed, "
          "error?, error_code?, retryable, cancellable, result?}]}. kind is stock | community | drift-asset | sfx | "
          "addon | update | library (library.* installs and import_url: id is the item id, status queued | "
          "downloading | failed; finished ones leave the list).status runs waiting -> queued/processing -> downloading -> importing/installing -> done, "
          "or failed/cancelled. result carries the asset id or path once done. kind filters; clear:true forgets "
          "finished jobs.",
          objectSchema({{QStringLiteral("kind"), stringProp(QStringLiteral("Only jobs of this kind"))},
                        {QStringLiteral("clear"), boolProp(QStringLiteral("Forget finished, failed and cancelled jobs"))}}),
          true, false, true },
        { "market_cancel_download", "market", "Stop a running download",
          "Cancel a running job of any kind by its id from market_downloads. Finished jobs fail conflict. Not undoable.",
          objectSchema({{QStringLiteral("id"), stringProp(QStringLiteral("Job id from market_downloads"))}},
                       {QStringLiteral("id")}),
          false, true, true },
        { "market_retry_download", "market", "Retry a failed or cancelled download",
          "Restart a failed or cancelled job of any kind by its id from market_downloads. Stock retries spend quota "
          "again. Jobs that are not retryable fail conflict.",
          objectSchema({{QStringLiteral("id"), stringProp(QStringLiteral("Job id from market_downloads"))}},
                       {QStringLiteral("id")}),
          false, false, false },
        { "market_open", "market", "Show the user a marketplace page",
          "Ask the app window to open the Marketplace on a page (ids from market_status({layout:true})), on the "
          "downloads tab (tab:\"downloads\"), or on one item's detail. Returns {opened:true} once requested; "
          "a headless instance has no window to show it in.",
          objectSchema({{QStringLiteral("page"), stringProp(QStringLiteral("Page id"))},
                        {QStringLiteral("tab"), stringProp(QStringLiteral("\"downloads\" for the downloads tab"))},
                        {QStringLiteral("item"), objectSchema({{QStringLiteral("source"), stringProp(QStringLiteral("Source id"))},
                                                               {QStringLiteral("id"), stringProp(QStringLiteral("Item id"))}},
                                                              {QStringLiteral("source"), QStringLiteral("id")})}}),
          false, false, true },
        { "skill_list", "project", "List the editing knowledge (Taste Engine, Creator Style)",
          "The text files of the editing skill AI Assist uses: the user's own knowledge folder when it holds a "
          "SKILL.md, otherwise the skill built into Dafin. Returns {source: built-in|user-folder, entry: SKILL.md, "
          "files:[{path, bytes}]}. Read-only. Start with skill_read (no path) for the entry file, then read the "
          "files it points to.",
          objectSchema({}), true, false, true },
        { "skill_read", "project", "Read one editing-knowledge file",
          "Reads a .md or .json file of the editing skill (Taste Engine, Creator Style, style presets). path is "
          "relative to the skill root and defaults to SKILL.md. Long files come in 12000-character pages: pass "
          "offset (next_offset from the previous page) for the rest. Returns {source, path, offset, total, text, "
          "truncated, next_offset?}. Follow it where it applies; Dafin's own tool results win over it.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Relative .md/.json path from skill_list; default SKILL.md"))},
                        {QStringLiteral("offset"), propWithDefault(integerProp(QStringLiteral("Character offset for the next page"), 0, 10000000), 0)}}),
          true, false, true },
        { "style_list", "project", "List the editing styles the user has taught Dafin",
          "The categories of learned editing style (tutorial, wedding, event, amv, ... or the user's own), with "
          "sessions and minutes learned: {folder, categories:[{category, sessions, minutes, updatedAt}]}. "
          "Read-only: only the user starts and stops learning, in the editor (Learn my style).",
          objectSchema({}), true, false, true },
        { "style_read", "project", "Read the user's learned editing style for one category",
          "Pacing (shot length, cuts and transitions per minute, titles, effects, speed, fades), working habits and "
          "the most used actions, from the sessions the user taught Dafin. Default is readable text; format:\"json\" "
          "gives the numbers. Edit in a category's style only when the user asks for that category; categories are "
          "never mixed. Treat it as habits, not rules. Errors: not_found, bad_args.",
          objectSchema({{QStringLiteral("category"), stringProp(QStringLiteral("Category from style_list; optional when only one exists"))},
                        {QStringLiteral("format"), stringProp(QStringLiteral("\"markdown\" (default) or \"json\""))}}),
          true, false, true }

        ,
        // --- Dafin: Scene Title v2 shapes and operators (docs/scene-titles.md "Shapes and operators (v2)") ---
        { "scene_add_path", "scenetitle", "Add a path (the pen tool) to a scene title",
          "Adds a path actor with corner nodes at `points` (design px, 1920x1080 space, [[x,y],...], at least 2, or 3 "
          "when closed): white 8 px outline, round caps and joins, no fill. Bend a corner afterwards with scene_set_node. "
          "One undo step. Returns {id}. A version 1 scene becomes version 2. Errors: type_mismatch (not a scene title), "
          "bad_args.",
          objectSchema(mergeProps({{QStringLiteral("points"),
                                    arrayProp(arrayProp(numberProp(QStringLiteral("Coordinate")), QStringLiteral("[x, y]")),
                                              QStringLiteral("Corner points in design px"))},
                                   {QStringLiteral("closed"), boolProp(QStringLiteral("Close the outline (default false)"))},
                                   {QStringLiteral("id"), stringProp(QStringLiteral("Actor id (default path, path2, ...)"))}},
                                  clipRefProps()),
                       {QStringLiteral("points")}) },
        { "scene_set_node", "scenetitle", "Move a path point or drag its curve handles",
          "Sets node `index` of a path to (x, y) design px; `in` / `out` are the handle offsets [dx, dy] relative to the "
          "node (omit or [0,0] for a sharp corner). index -1 appends a node. One undo step.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Path actor id"))},
                                   {QStringLiteral("index"), integerProp(QStringLiteral("Node index, or -1 to append"))},
                                   {QStringLiteral("x"), numberProp(QStringLiteral("Design px"))},
                                   {QStringLiteral("y"), numberProp(QStringLiteral("Design px"))},
                                   {QStringLiteral("in"), arrayProp(numberProp(QStringLiteral("dx or dy")), QStringLiteral("[dx, dy]"))},
                                   {QStringLiteral("out"), arrayProp(numberProp(QStringLiteral("dx or dy")), QStringLiteral("[dx, dy]"))}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("index"), QStringLiteral("x"), QStringLiteral("y")}) },
        { "scene_remove_node", "scenetitle", "Delete a path point",
          "Removes node `index`. A path keeps at least two points (three when closed); the edit is refused below that.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Path actor id"))},
                                   {QStringLiteral("index"), integerProp(QStringLiteral("Node index"))}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("index")}) },
        { "scene_set_closed", "scenetitle", "Close or open a path",
          "A closed path joins its last point to the first; only closed paths can be filled, offset or merged.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Path actor id"))},
                                   {QStringLiteral("closed"), boolProp(QStringLiteral("true to close"))}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("closed")}) },
        { "scene_set_stroke", "scenetitle", "Style a path's outline: colour, width, caps, joins, dashes",
          "Patches the stroke; only the supplied keys change and a null key returns to its default. Keys: color (palette name "
          "or [r,g,b(,a)]), width px, cap butt|round|square, join miter|round|bevel, miterLimit, dash [on, off, ...] px "
          "(dots: [1, 26] with round caps), dashOffset.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Path actor id"))},
                                   {QStringLiteral("stroke"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                                          {QStringLiteral("description"), QStringLiteral("Stroke keys to change")}}}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("stroke")}) },
        { "scene_set_fill", "scenetitle", "Fill a closed path, or remove the fill",
          "`fill` is a palette colour name or [r,g,b(,a)]; null removes it. Overlapping contours cut holes (even-odd).",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Path actor id"))},
                                   {QStringLiteral("fill"), QJsonObject{{QStringLiteral("description"), QStringLiteral("Colour, or null")}}}},
                                  clipRefProps()),
                       {QStringLiteral("actor")}) },
        { "scene_set_trim", "scenetitle", "Show only part of a path (trim paths)",
          "start / end / offset are fractions of the path length (0..1). 0, 1, 0 removes the trim. On a closed path the offset "
          "turns the visible part around the loop.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Path actor id"))},
                                   {QStringLiteral("start"), numberProp(QStringLiteral("Fraction, default 0"))},
                                   {QStringLiteral("end"), numberProp(QStringLiteral("Fraction, default 1"))},
                                   {QStringLiteral("offset"), numberProp(QStringLiteral("Fraction, default 0"))}},
                                  clipRefProps()),
                       {QStringLiteral("actor")}) },
        { "scene_set_draw_on", "scenetitle", "Make a path draw itself on",
          "The path is drawn from its first point to its last over `duration` seconds, starting `start` seconds into the title.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Path actor id"))},
                                   {QStringLiteral("start"), numberProp(QStringLiteral("Seconds, default 0"))},
                                   {QStringLiteral("duration"), numberProp(QStringLiteral("Seconds, default 1"))}},
                                  clipRefProps()),
                       {QStringLiteral("actor")}) },
        { "scene_add_operator", "scenetitle", "Add Repeater, Offset Path or Merge Paths to a path",
          "type repeater (count 1..256, anchor, positionStep [dx,dy], rotationStepDeg, scaleStep, opacityStep: copy i is moved, "
          "turned, scaled by 1+i*scaleStep (never below 0) and faded by 1+i*opacityStep), offsetPath (amount px, positive "
          "grows; join miter|round|bevel; closed paths only) or mergePaths (contour modes add|subtract|intersect|exclude). "
          "Repeaters always run last, so a row-then-column grid is two repeaters. `values` are the operator's fields.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Path actor id"))},
                                   {QStringLiteral("type"), enumProp(QStringLiteral("Operator"),
                                                                     {QStringLiteral("repeater"), QStringLiteral("offsetPath"),
                                                                      QStringLiteral("mergePaths")})},
                                   {QStringLiteral("values"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                                          {QStringLiteral("description"), QStringLiteral("Operator fields")}}}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("type")}) },
        { "scene_set_operator", "scenetitle", "Change an operator's values",
          "Patches operator `index` (the order in describe_scene); null removes a key (back to its default). The type cannot change.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Path actor id"))},
                                   {QStringLiteral("index"), integerProp(QStringLiteral("Operator index"))},
                                   {QStringLiteral("values"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                                          {QStringLiteral("description"), QStringLiteral("Fields to change")}}}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("index"), QStringLiteral("values")}) },
        { "scene_remove_operator", "scenetitle", "Remove one operator",
          "Removes operator `index` from the path.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Path actor id"))},
                                   {QStringLiteral("index"), integerProp(QStringLiteral("Operator index"))}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("index")}) },
        { "scene_clear_operators", "scenetitle", "Reset: remove all of a path's operators",
          "The path goes back to its plain shape.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Path actor id"))}}, clipRefProps()),
                       {QStringLiteral("actor")}) },
        { "scene_apply_preset", "scenetitle", "Apply a repeater preset: radialBurst, grid, trail or ripple",
          "radialBurst: 12 copies turned 30 degrees each, fading. grid: 6 across by 4 down. trail: 10 shrinking, fading copies "
          "behind the shape. ripple: 5 growing rings that fade (the growth is animated). Replaces the path's repeaters and "
          "keeps its Offset Path / Merge Paths.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Path actor id"))},
                                   {QStringLiteral("preset"), enumProp(QStringLiteral("Preset"),
                                                                       {QStringLiteral("radialBurst"), QStringLiteral("grid"),
                                                                        QStringLiteral("trail"), QStringLiteral("ripple")})}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("preset")}) }
