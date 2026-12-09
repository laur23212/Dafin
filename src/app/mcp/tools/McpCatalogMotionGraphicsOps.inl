        // --- motiongraphics: the Motion Graphics workspace (docs/motion-graphics-workspace.md). Each tool calls
        // the same core as the workspace's buttons (core/scene/MotionGraphicsTools). Inside the workspace the
        // graphic is an ordinary Scene clip, so the camera / mask / motion / shape tools, describe_scene and
        // render_frame work on it too (describe_motion_graphic gives its clip id). ---
        ,
        { "create_motion_graphic", "motiongraphics", "Start a new motion graphic",
          "Opens the Motion Graphics workspace on a new graphic from a starter preset: title-zoom (default; a title "
          "card with a slow camera zoom), title-dolly (dolly in with depth, parallax), lower-third-wipe (a mask wipes "
          "a name strap open), badge-wiggle (a wiggling accent), burst-lines (a drawn line repeated into a burst) or "
          "blank. Only the length (0.5..60 s, default 6) and the aspect ratio (16:9 default, 9:16, 1:1, 4:5) are "
          "asked. The workspace has its own undo history: nothing here touches the main timeline. Errors: bad_args. "
          "Returns {name, preset}.",
          objectSchema({{QStringLiteral("preset"), propWithDefault(enumProp(QStringLiteral("Starter preset"), {QStringLiteral("title-zoom"), QStringLiteral("title-dolly"), QStringLiteral("lower-third-wipe"), QStringLiteral("badge-wiggle"), QStringLiteral("burst-lines"), QStringLiteral("blank")}), QStringLiteral("title-zoom"))},
                        {QStringLiteral("duration"), propWithDefault(numberProp(QStringLiteral("Length in seconds"), 0.5, 60.0), 6.0)},
                        {QStringLiteral("aspect"), propWithDefault(enumProp(QStringLiteral("Aspect ratio"), {QStringLiteral("16:9"), QStringLiteral("9:16"), QStringLiteral("1:1"), QStringLiteral("4:5")}), QStringLiteral("16:9"))},
                        {QStringLiteral("name"), stringProp(QStringLiteral("Name (default: the preset's)"))}}) },
        { "open_in_workspace", "motiongraphics", "Edit a Scene clip in Motion Graphics",
          "Opens the Motion Graphics workspace on the Scene clip `clip` (its id, from list_clips). Pinned controls "
          "come in with the clip's values as plain values. Closing the workspace (the Close button) puts the graphic "
          "back into this clip only, as one undo step of the main timeline; save_to_media updates the asset instead. "
          "Errors: not_found. Returns {clip}.",
          objectSchema({{QStringLiteral("clip"), stringProp(QStringLiteral("Scene clip id"))}}, {QStringLiteral("clip")}) },
        { "pin_property", "motiongraphics", "Show a property on the main timeline",
          "Pins one value of the open graphic to its Controls box, so a Scene clip of it on the main timeline shows "
          "only these controls. `path`: \"<layer>.text\", \"<layer>.color\", \"<layer>.font\", \"<layer>.size\", "
          "\"<layer>.stroke.color\", the value a move ends on (\"camera.zoom.keys.1.v\", "
          "\"<layer>.transform.scale.keys.N.v\") or \"scene.speed\" (how fast every move plays, 0.5..2). "
          "describe_motion_graphic lists them all. `label` names the control; `index` moves it in the box; "
          "unpin:true takes it off (the value stays). Errors: bad_args, refused (no graphic open, cannot be pinned). "
          "Returns {id, controls}.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Property path"))},
                        {QStringLiteral("label"), stringProp(QStringLiteral("Control label"))},
                        {QStringLiteral("index"), numberProp(QStringLiteral("Position in the Controls box"))},
                        {QStringLiteral("unpin"), boolProp(QStringLiteral("Take the control off"))}},
                       {QStringLiteral("path")}) },
        { "save_to_media", "motiongraphics", "Save the open graphic to Media",
          "Saves the open graphic under Media > Motion Graphics (the scene, a thumbnail and an animated hover "
          "preview). A graphic that came from Media is saved as the next revision of the same asset unless "
          "as_new:true. `uses` says how many Scene clips use the asset; update them with update_asset_instances "
          "(the workspace asks once). Errors: bad_args, refused (no graphic open). Returns {assetId, revision, name, "
          "uses, justSaved}.",
          objectSchema({{QStringLiteral("name"), stringProp(QStringLiteral("Name in Media"))},
                        {QStringLiteral("as_new"), boolProp(QStringLiteral("Save as a new asset"))}}) },
        { "insert_motion_graphic", "motiongraphics", "Put a motion graphic on the timeline",
          "Places the Media asset `asset` on the main timeline as one Scene clip, like dragging it there: at `time` "
          "seconds (default the playhead) on `track` (default the first free graphic track). Stretching the clip "
          "keeps the entrance at its start and the exit at its end. Errors: not_found, bad_args. Returns {clip}.",
          objectSchema({{QStringLiteral("asset"), stringProp(QStringLiteral("Asset id (describe_motion_graphic lists them)"))},
                        {QStringLiteral("time"), numberProp(QStringLiteral("Timeline seconds"))},
                        {QStringLiteral("track"), numberProp(QStringLiteral("Track index"))}},
                       {QStringLiteral("asset")}) },
        { "update_asset_instances", "motiongraphics", "Update every use of a motion graphic",
          "Brings every Scene clip made from the asset up to its last saved revision. Each clip keeps the values set "
          "for controls that still exist. One undo step of the main timeline. Errors: not_found. Returns {updated, uses}.",
          objectSchema({{QStringLiteral("asset"), stringProp(QStringLiteral("Asset id"))}}, {QStringLiteral("asset")}) },
        { "add_motion_graphic_layer", "motiongraphics", "Add a text, shape or picture layer to the open graphic",
          "The Layers panel's + Add: kind text (a text layer reading `text`, default \"New text\"), shape (a "
          "rectangle) or image (the picture at the absolute `path`: PNG, JPEG or WebP, embedded in the graphic, at "
          "most 1920 px), centred, on top. For a null use add_null, for the camera add_scene_camera, on the workspace's "
          "clip. One undo step of the workspace. Errors: bad_args, refused (no graphic open). Returns {id}.",
          objectSchema({{QStringLiteral("kind"), enumProp(QStringLiteral("Layer kind"), {QStringLiteral("text"), QStringLiteral("shape"), QStringLiteral("image")})},
                        {QStringLiteral("text"), stringProp(QStringLiteral("The text of a text layer"))},
                        {QStringLiteral("path"), stringProp(QStringLiteral("An image layer's picture file (absolute path)"))}},
                       {QStringLiteral("kind")}) },
        { "describe_motion_graphic", "motiongraphics", "Read the Motion Graphics workspace back",
          "Read-only. Whether a graphic is open; its name, asset, length, canvas, pinned controls and every property "
          "that can be pinned; the starter presets, the aspect ratios and the Media list. Use describe_scene and "
          "render_frame on the workspace's clip to see the graphic itself.",
          objectSchema({}), true, false, true }
