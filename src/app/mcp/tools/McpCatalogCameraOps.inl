        // --- camera (Scene Title camera, nulls, parents, depth, motion blur; docs/scene-camera-ui.md) ---
        // All of them act on a Scene Title clip (clip, or track+index) and are one undo step each.
        ,
        { "add_scene_camera", "camera", "Add a camera to a Scene Title",
          "Adds the one camera a Scene Title may have, with a move: preset static, zoomIn (a push in without "
          "parallax: the whole picture scales), dollyIn (the camera really moves closer: near things grow "
          "faster than far ones, parallax changes), panRight (the view slides sideways, no parallax) or "
          "handheld (a small shake). `start`/`duration` in the title's own seconds, `intensity` 0.1..3 scales the "
          "move. A camera at rest looks exactly like no camera. This is the camera INSIDE one title; add_camera "
          "is the timeline camera. Errors: not_found (clip), bad_args (preset, numbers), refused (already has one). "
          "Returns {camera, warnings:[...]}.",
          objectSchema(mergeProps({{QStringLiteral("preset"), propWithDefault(enumProp(QStringLiteral("The move"), {QStringLiteral("static"), QStringLiteral("zoomIn"), QStringLiteral("dollyIn"), QStringLiteral("panRight"), QStringLiteral("handheld")}), QStringLiteral("static"))},
                                   {QStringLiteral("start"), propWithDefault(numberProp(QStringLiteral("Move starts at this title second")), 0.0)},
                                   {QStringLiteral("duration"), propWithDefault(numberProp(QStringLiteral("Move lasts this many seconds")), 2.0)},
                                   {QStringLiteral("intensity"), propWithDefault(numberProp(QStringLiteral("How big the move is"), 0.1, 3.0), 1.0)}},
                                  clipRefProps())) },
        { "apply_camera_preset", "camera", "Give the camera another move",
          "Replaces the camera's move with a preset (same presets as add_scene_camera). The framing you set by hand "
          "(zoom, position) is the starting point, so a preset never throws it away; static clears the move and "
          "the shake. Warns (does not refuse) when the move is very short, runs past the title's end or shows "
          "empty space past the edge. Errors: not_found, bad_args, refused (no camera). Returns {warnings:[...]}.",
          objectSchema(mergeProps({{QStringLiteral("preset"), enumProp(QStringLiteral("The move"), {QStringLiteral("static"), QStringLiteral("zoomIn"), QStringLiteral("dollyIn"), QStringLiteral("panRight"), QStringLiteral("handheld")})},
                                   {QStringLiteral("start"), propWithDefault(numberProp(QStringLiteral("Move starts at this title second")), 0.0)},
                                   {QStringLiteral("duration"), propWithDefault(numberProp(QStringLiteral("Move lasts this many seconds")), 2.0)},
                                   {QStringLiteral("intensity"), propWithDefault(numberProp(QStringLiteral("How big the move is"), 0.1, 3.0), 1.0)}},
                                  clipRefProps()),
                       {QStringLiteral("preset")}) },
        { "set_camera_keyframe", "camera", "Set a camera value at a time",
          "Sets one camera property at title second `t`. property: zoom (number), position / anchorWorld / "
          "rotationDeg ([x, y, z]; rotationDeg z is the roll), focalLengthPx, principalPointPx, nearPlanePx. "
          "key:true (default) records a keyframe, and the first key keeps the old value at second 0 so earlier "
          "frames do not change; key:false writes one constant (refused while the property is animated: remove "
          "its keys or use key:true). ease: linear, smoothstep (default), easeIn, easeOut. "
          "Errors: not_found, bad_args. Returns {keys}.",
          objectSchema(mergeProps({{QStringLiteral("property"), stringProp(QStringLiteral("zoom, position, anchorWorld, rotationDeg, focalLengthPx, ..."))},
                                   {QStringLiteral("t"), numberProp(QStringLiteral("Title second"))},
                                   {QStringLiteral("value"), QJsonObject{{QStringLiteral("description"), QStringLiteral("A number, or [x, y, z]")}}},
                                   {QStringLiteral("ease"), propWithDefault(stringProp(QStringLiteral("Easing of the segment that starts here")), QStringLiteral("smoothstep"))},
                                   {QStringLiteral("key"), propWithDefault(boolProp(QStringLiteral("Record a keyframe (true) or write a constant (false)")), true)}},
                                  clipRefProps()),
                       {QStringLiteral("property"), QStringLiteral("t"), QStringLiteral("value")}) },
        { "reframe_camera", "camera", "Drag the camera so a subject follows the pointer",
          "What the Reframe tool does: move the camera so the subject whose rest centre is (center_x, center_y) "
          "shifts by (dx, dy) design px on screen, at its own depth, without changing the camera's turn. "
          "key:true records keys at `t` (the 'recording' state). Errors: not_found (clip or subject), refused "
          "(no camera). Returns {depth}.",
          objectSchema(mergeProps({{QStringLiteral("subject"), stringProp(QStringLiteral("Top-level actor id"))},
                                   {QStringLiteral("center_x"), numberProp(QStringLiteral("Subject centre x at rest, design px"))},
                                   {QStringLiteral("center_y"), numberProp(QStringLiteral("Subject centre y at rest, design px"))},
                                   {QStringLiteral("dx"), numberProp(QStringLiteral("Move the subject this far right on screen, design px"))},
                                   {QStringLiteral("dy"), numberProp(QStringLiteral("Move the subject this far down on screen, design px"))},
                                   {QStringLiteral("t"), propWithDefault(numberProp(QStringLiteral("Title second")), 0.0)},
                                   {QStringLiteral("key"), propWithDefault(boolProp(QStringLiteral("Record keyframes")), false)}},
                                  clipRefProps()),
                       {QStringLiteral("subject"), QStringLiteral("center_x"), QStringLiteral("center_y"), QStringLiteral("dx"), QStringLiteral("dy")}) },
        { "set_camera_shake", "camera", "Handheld shake for the camera",
          "A seeded wobble on top of the camera's move: amount_px 0 turns it off, about 2 is a gentle handheld, "
          "20 or more is rough. roll_deg adds a roll wobble (0..20), rate_hz how fast (0.1..30, default 7), seed "
          "which wobble — the same seed always shakes the same way, so renders repeat. Constant, no keys. "
          "Errors: not_found, bad_args, refused (no camera).",
          objectSchema(mergeProps({{QStringLiteral("amount_px"), numberProp(QStringLiteral("Sideways shake in design px"), 0.0, 200.0)},
                                   {QStringLiteral("roll_deg"), propWithDefault(numberProp(QStringLiteral("Roll shake in degrees"), 0.0, 20.0), 0.0)},
                                   {QStringLiteral("rate_hz"), propWithDefault(numberProp(QStringLiteral("Wobbles per second"), 0.1, 30.0), 7.0)},
                                   {QStringLiteral("seed"), propWithDefault(integerProp(QStringLiteral("Which wobble")), 1)}},
                                  clipRefProps()),
                       {QStringLiteral("amount_px")}) },
        { "retime_camera_keys", "camera", "Move the camera's keyframes in time",
          "Moves every camera key at title second `from` to `to` (all properties at once), keeping their values "
          "and order; what dragging a key on the timeline's camera lane does. Errors: not_found, bad_args "
          "(no key there, `to` already has one, out of range), refused (no camera).",
          objectSchema(mergeProps({{QStringLiteral("from"), numberProp(QStringLiteral("Title second of the keys to move"))},
                                   {QStringLiteral("to"), numberProp(QStringLiteral("Title second to move them to"))}},
                                  clipRefProps()),
                       {QStringLiteral("from"), QStringLiteral("to")}) },
        { "remove_scene_camera", "camera", "Take the camera out of a Scene Title",
          "Removes the title's camera and its keys. Everything else stays. Errors: not_found, refused (no camera).",
          objectSchema(clipRefProps()), false, true },
        { "add_null", "camera", "Add an empty parent layer",
          "A null draws nothing; parent actors to it to move or scale them together. x/y is where its pivot sits, in "
          "design px (default the canvas centre). id is optional ('null', 'null2', ...). Returns {id}.",
          objectSchema(mergeProps({{QStringLiteral("x"), propWithDefault(numberProp(QStringLiteral("Pivot x")), 960.0)},
                                   {QStringLiteral("y"), propWithDefault(numberProp(QStringLiteral("Pivot y")), 540.0)},
                                   {QStringLiteral("id"), stringProp(QStringLiteral("Name for the new null"))}},
                                  clipRefProps())) },
        { "set_parent", "camera", "Link an actor to a parent, unlink it, or bake it free",
          "mode link (default): child follows parent; offset_frames > 0 makes it follow that many frames LATE. "
          "unparent: cut the link, keeping the child's own transform (it may jump). bake: cut the link and write "
          "keys for every frame so it moves exactly as before (Unparent and bake). A loop, the camera as a parent, "
          "or an actor inside a group is refused with the reason (a group is suggested). "
          "Errors: not_found, bad_args, refused. Returns {frames, shear} for bake.",
          objectSchema(mergeProps({{QStringLiteral("child"), stringProp(QStringLiteral("Actor to link"))},
                                   {QStringLiteral("parent"), stringProp(QStringLiteral("Parent actor or null (link only)"))},
                                   {QStringLiteral("mode"), propWithDefault(enumProp(QStringLiteral("What to do"), {QStringLiteral("link"), QStringLiteral("unparent"), QStringLiteral("bake")}), QStringLiteral("link"))},
                                   {QStringLiteral("offset_frames"), propWithDefault(numberProp(QStringLiteral("Follow this many frames late (negative: early)")), 0.0)}},
                                  clipRefProps()),
                       {QStringLiteral("child")}) },
        { "delete_scene_actor", "camera", "Delete an actor of a Scene Title (parents become nulls)",
          "A leaf is removed. A parent with children is converted to a null by default (links and animation stay); "
          "children:\"unparent\" bakes the children free first, then removes it. A null that is already one is kept "
          "and the reply says how to release its children. The camera is removed. Errors: not_found, bad_args. "
          "Returns {converted | kept | baked}.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Actor id"))},
                                   {QStringLiteral("children"), propWithDefault(enumProp(QStringLiteral("What happens to its children"), {QStringLiteral("convert"), QStringLiteral("unparent")}), QStringLiteral("convert"))}},
                                  clipRefProps()),
                       {QStringLiteral("actor")}), false, true },
        { "set_motion_blur", "camera", "Motion blur for a Scene Title",
          "preset off, crisp (90°), natural (180°, the film look) or long (270°); quality preview (4 samples), "
          "normal (8) or high (16) — more samples cost more time per frame; phase_deg -180..180 shifts the blur "
          "in time. Or give actor + sharp:true to keep one actor sharp while the rest blurs. "
          "Errors: not_found, bad_args. Returns {samples}.",
          objectSchema(mergeProps({{QStringLiteral("preset"), enumProp(QStringLiteral("Shutter"), {QStringLiteral("off"), QStringLiteral("crisp"), QStringLiteral("natural"), QStringLiteral("long")})},
                                   {QStringLiteral("quality"), enumProp(QStringLiteral("Samples per frame"), {QStringLiteral("preview"), QStringLiteral("normal"), QStringLiteral("high")})},
                                   {QStringLiteral("phase_deg"), numberProp(QStringLiteral("Shutter phase"), -180.0, 180.0)},
                                   {QStringLiteral("actor"), stringProp(QStringLiteral("Per-actor opt-out (with sharp)"))},
                                   {QStringLiteral("sharp"), boolProp(QStringLiteral("Keep `actor` sharp"))}},
                                  clipRefProps())) },
        { "set_depth", "camera", "How far behind or in front of the picture an actor sits",
          "depth_px is the distance from the picture plane: positive is farther from the camera (moves less when "
          "the camera slides), negative is nearer. Give actor + depth_px, or stage:true to put the actors on "
          "foreground / subject / background in one go (roles {actorId: foreground|subject|background} and "
          "depths {role: px} are optional; by default the bottom actor is the background). "
          "Errors: not_found, bad_args. Returns {roles} for stage.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Actor id"))},
                                   {QStringLiteral("depth_px"), numberProp(QStringLiteral("Distance in design px"))},
                                   {QStringLiteral("stage"), boolProp(QStringLiteral("Stage all actors on three depths"))},
                                   {QStringLiteral("roles"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}, {QStringLiteral("description"), QStringLiteral("{actorId: role}")}}},
                                   {QStringLiteral("depths"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}, {QStringLiteral("description"), QStringLiteral("{role: px}")}}}},
                                  clipRefProps())) },
        { "describe_scene", "camera", "Read a Scene Title back as JSON",
          "Read-only. The title at second `t` (default 0): canvas, duration, fps, camera (values, which are keyed, "
          "the visible region), every actor as the layer list shows it (parent, indent, badges, warnings, hidden), "
          "motion blur, the depth ruler, warnings and the frame matrices. Errors: not_found, bad_args.",
          objectSchema(mergeProps({{QStringLiteral("t"), propWithDefault(numberProp(QStringLiteral("Title second")), 0.0)}},
                                  clipRefProps())),
          true, false, true },
        { "render_frame", "camera", "A picture of a Scene Title at a time",
          "Read-only. Renders the composition at title second `t` of the given Scene Title clip (the program view, "
          "so the title as it will be exported) and returns an inline JPEG, or full:true for a full-resolution PNG "
          "on disk. Needs the Skia renderer. Errors: not_found, bad_args, failed.",
          objectSchema(mergeProps({{QStringLiteral("t"), propWithDefault(numberProp(QStringLiteral("Title second")), 0.0)},
                                   {QStringLiteral("full"), boolProp(QStringLiteral("Full-res PNG on disk instead of inline JPEG"))}},
                                  clipRefProps())),
          true, false, true }
