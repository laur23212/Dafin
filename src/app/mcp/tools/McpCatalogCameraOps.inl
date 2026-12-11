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
          "motion blur, the depth ruler, warnings and the frame matrices, plus `document`, the scene's own JSON "
          "(path nodes, stroke, fill, trim, operators): read it before editing a path with the scene_* tools. "
          "Errors: not_found, bad_args.",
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

        // --- masks and track mattes of a Scene Title (docs/scene-mask-ui.md). Each one is one undo step. ---
        ,
        { "add_scene_mask", "camera", "Add a mask to a layer of a Scene Title",
          "Cuts a layer to a shape. shape rect, ellipse or path. Where: `drag` [x0, y0, x1, y1] in design px (a "
          "rectangle or ellipse dragged out on the preview; from_center/square like Alt/Shift), `stroke` [[x, y], ...] "
          "(a freehand line, simplified to at most 512 points, closed automatically; shape path), `geometry` (the "
          "file's own fields: box | center + radii | points), or nothing for a default shape inset in the layer's box. "
          "mode add (default) | subtract | intersect (the first mask must be add); feather and expansion in px, "
          "opacity 0..1, invert, enabled. Masks combine top to bottom. Errors: not_found, bad_args (shape, numbers, "
          "a drag that is too small), refused (first mask not add). Returns {mask, points?}.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Top-level drawn actor id"))},
                                   {QStringLiteral("shape"), enumProp(QStringLiteral("Shape"), {QStringLiteral("rect"), QStringLiteral("ellipse"), QStringLiteral("path")})},
                                   {QStringLiteral("id"), stringProp(QStringLiteral("Name for the mask (mask1, mask2 ... by default)"))},
                                   {QStringLiteral("drag"), arrayProp({{QStringLiteral("type"), QStringLiteral("number")}}, QStringLiteral("[x0, y0, x1, y1] corner to corner, design px"))},
                                   {QStringLiteral("from_center"), boolProp(QStringLiteral("With drag: x0, y0 is the centre"))},
                                   {QStringLiteral("square"), boolProp(QStringLiteral("With drag: keep it square or round"))},
                                   {QStringLiteral("stroke"), arrayProp({{QStringLiteral("type"), QStringLiteral("array")}}, QStringLiteral("[[x, y], ...] a freehand line, design px"))},
                                   {QStringLiteral("tolerance_px"), propWithDefault(numberProp(QStringLiteral("How closely the path follows the stroke"), 0.0, 50.0), 1.5)},
                                   {QStringLiteral("geometry"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}, {QStringLiteral("description"), QStringLiteral("{box:[x0,y0,x1,y1]} | {center:[x,y], radii:[rx,ry]} | {points:[[x,y],...]}, optional rotationDeg; each may be {keys:[{t,v,ease}]}")}}},
                                   {QStringLiteral("mode"), propWithDefault(enumProp(QStringLiteral("How it combines with the masks above"), {QStringLiteral("add"), QStringLiteral("subtract"), QStringLiteral("intersect")}), QStringLiteral("add"))},
                                   {QStringLiteral("feather"), propWithDefault(numberProp(QStringLiteral("Soft edge in px"), 0.0, 1000.0), 0.0)},
                                   {QStringLiteral("expansion"), propWithDefault(numberProp(QStringLiteral("Grow (+) or shrink (-) the edge in px"), -2000.0, 2000.0), 0.0)},
                                   {QStringLiteral("opacity"), propWithDefault(numberProp(QStringLiteral("Strength of this mask"), 0.0, 1.0), 1.0)},
                                   {QStringLiteral("invert"), propWithDefault(boolProp(QStringLiteral("Show everything except the shape")), false)},
                                   {QStringLiteral("enabled"), propWithDefault(boolProp(QStringLiteral("The eye: off keeps the mask but does not cut")), true)}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("shape")}) },
        { "set_scene_mask", "camera", "Change one property of a mask, or key it at a time",
          "property: box, center, radii, points, rotationDeg, feather, expansion, opacity (animatable) or mode, "
          "enabled, invert (never animated). key:true records a keyframe at title second `t` (the first key keeps "
          "the old value at 0 s, so earlier frames do not change); key:false writes one constant, refused while the "
          "property is animated (remove its keys or use key:true). This is also what dragging the feather handle or "
          "the shape on the preview does. ease: linear, smoothstep (default), easeIn, easeOut. "
          "Errors: not_found (actor, mask), bad_args (value out of range), refused. Returns {mask}.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Actor id"))},
                                   {QStringLiteral("mask"), stringProp(QStringLiteral("Mask id"))},
                                   {QStringLiteral("property"), stringProp(QStringLiteral("box, center, radii, points, rotationDeg, feather, expansion, opacity, mode, enabled, invert"))},
                                   {QStringLiteral("value"), QJsonObject{{QStringLiteral("description"), QStringLiteral("A number, [x, y], [x0, y0, x1, y1], [[x, y], ...], a mode name or true/false")}}},
                                   {QStringLiteral("t"), propWithDefault(numberProp(QStringLiteral("Title second of the key")), 0.0)},
                                   {QStringLiteral("key"), propWithDefault(boolProp(QStringLiteral("Record a keyframe (true) or write a constant (false)")), false)},
                                   {QStringLiteral("ease"), propWithDefault(stringProp(QStringLiteral("Easing of the segment that starts here")), QStringLiteral("smoothstep"))}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("mask"), QStringLiteral("property"), QStringLiteral("value")}) },
        { "remove_scene_mask_key", "camera", "Delete one keyframe of a mask property",
          "Removes the key of `property` at title second `t`. One key left means a constant again. "
          "Errors: not_found, bad_args (no key there, not animatable).",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Actor id"))},
                                   {QStringLiteral("mask"), stringProp(QStringLiteral("Mask id"))},
                                   {QStringLiteral("property"), stringProp(QStringLiteral("An animatable mask property"))},
                                   {QStringLiteral("t"), numberProp(QStringLiteral("Title second of the key"))}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("mask"), QStringLiteral("property"), QStringLiteral("t")}) },
        { "edit_scene_mask_point", "camera", "Move, add or delete a point of a path mask",
          "op move: point `index` goes to x, y (at second `t`; key:true records a key, a path that is already "
          "animated always does). op insert: a new point after `index`, at x, y or in the middle of the edge when "
          "they are left out (every key gets it). op delete: point `index` goes, in every key; a path keeps at "
          "least 3 points. Errors: not_found, bad_args (index, numbers), refused (not a path).",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Actor id"))},
                                   {QStringLiteral("mask"), stringProp(QStringLiteral("Mask id"))},
                                   {QStringLiteral("op"), enumProp(QStringLiteral("What to do"), {QStringLiteral("move"), QStringLiteral("insert"), QStringLiteral("delete")})},
                                   {QStringLiteral("index"), integerProp(QStringLiteral("Point number, from 0"))},
                                   {QStringLiteral("x"), numberProp(QStringLiteral("New x, design px"))},
                                   {QStringLiteral("y"), numberProp(QStringLiteral("New y, design px"))},
                                   {QStringLiteral("t"), propWithDefault(numberProp(QStringLiteral("Title second")), 0.0)},
                                   {QStringLiteral("key"), propWithDefault(boolProp(QStringLiteral("Record a keyframe")), false)}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("mask"), QStringLiteral("op"), QStringLiteral("index")}) },
        { "remove_scene_mask", "camera", "Delete a mask",
          "The next mask becomes the first (and so add). Errors: not_found.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Actor id"))},
                                   {QStringLiteral("mask"), stringProp(QStringLiteral("Mask id"))}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("mask")}), false, true },
        { "duplicate_scene_mask", "camera", "Copy a mask right after itself",
          "The copy has the same shape, keys and settings and a new id. Errors: not_found, refused (32 masks). Returns {mask}.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Actor id"))},
                                   {QStringLiteral("mask"), stringProp(QStringLiteral("Mask id"))}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("mask")}) },
        { "reorder_scene_mask", "camera", "Move a mask up or down the list",
          "to_index 0 is the first (it seeds the others and must be add; a move that would put another mode first "
          "is refused with that reason). Errors: not_found, bad_args, refused.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Actor id"))},
                                   {QStringLiteral("mask"), stringProp(QStringLiteral("Mask id"))},
                                   {QStringLiteral("to_index"), integerProp(QStringLiteral("New position, from 0"))}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("mask"), QStringLiteral("to_index")}) },
        { "reset_scene_mask", "camera", "Reset one group of a mask to its defaults",
          "group edge (feather 0, expansion 0, their keys removed), blend (mode add, opacity 1, not inverted, on) or "
          "shape (a default shape in the layer's box again). The other groups stay. Errors: not_found, bad_args.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("Actor id"))},
                                   {QStringLiteral("mask"), stringProp(QStringLiteral("Mask id"))},
                                   {QStringLiteral("group"), enumProp(QStringLiteral("Which settings"), {QStringLiteral("edge"), QStringLiteral("blend"), QStringLiteral("shape")})}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("mask"), QStringLiteral("group")}) },
        { "set_scene_matte", "camera", "Cut a layer with another layer (a track matte)",
          "`source` is another top-level drawn actor (a group works too, and is rendered whole) or \"above\" for the "
          "layer drawn right above this one ('Use layer above as matte'). mode alpha (shown where the source is drawn) "
          "or luma (shown where it is bright); invert flips either. hide_source (default true) stops the source being "
          "drawn itself. The source is rendered at the same sub-frame time as the layer, so motion blur lines up. "
          "A loop, the camera or an actor inside a group is refused with the reason. "
          "Errors: not_found, bad_args, refused. Returns {source}.",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("The layer to cut"))},
                                   {QStringLiteral("source"), stringProp(QStringLiteral("Matte actor id, or \"above\""))},
                                   {QStringLiteral("mode"), propWithDefault(enumProp(QStringLiteral("What the source decides"), {QStringLiteral("alpha"), QStringLiteral("luma")}), QStringLiteral("alpha"))},
                                   {QStringLiteral("invert"), propWithDefault(boolProp(QStringLiteral("Show where the source is NOT")), false)},
                                   {QStringLiteral("hide_source"), propWithDefault(boolProp(QStringLiteral("Do not draw the source itself")), true)},
                                   {QStringLiteral("enabled"), propWithDefault(boolProp(QStringLiteral("Off keeps the matte but ignores it")), true)}},
                                  clipRefProps()),
                       {QStringLiteral("actor"), QStringLiteral("source")}) },
        { "clear_scene_matte", "camera", "Stop cutting a layer with a matte",
          "The layer shows as it is, and the source is drawn again unless another layer still uses it. Errors: not_found, bad_args (no matte).",
          objectSchema(mergeProps({{QStringLiteral("actor"), stringProp(QStringLiteral("The layer"))}}, clipRefProps()),
                       {QStringLiteral("actor")}), false, true }
        // --- motion expressions of a Scene Title (docs/scene-fx-ui.md): wiggle, loop, link, delay, formula. Each is one undo step. ---
        ,
        { "add_scene_wiggle", "camera", "Make a property of a Scene Title wiggle",
          "Right-click > Add Motion > Wiggle. `target` is a property path: <actor>.transform.position | rotationDeg | scale | "
          "opacity | anchor, <actor>.depthPx, or camera.position | anchorWorld | rotationDeg | focalLengthPx | zoom | "
          "principalPointPx; end with .x, .y or .z for one part. freq_hz is how many times a second it picks a new direction "
          "(0.1..20, default 2), `amount` how far it wanders, in the property's own unit: one number, or a list per part "
          "(default: 12 px for a position, 3 degrees for a rotation, 0.04 for a size, 0.1 for opacity ...), seed the pattern "
          "(default: the next free one; the same seed always wiggles the same way, so renders repeat). The wiggle uses the "
          "title's own time, so it keeps going while a clip is stretched. Errors: not_found, bad_args. Returns {id, target, kind}.",
          objectSchema(mergeProps({{QStringLiteral("target"), stringProp(QStringLiteral("Property path, e.g. title.transform.position"))},
                                   {QStringLiteral("freq_hz"), propWithDefault(numberProp(QStringLiteral("Speed: new directions per second"), 0.1, 20.0), 2.0)},
                                   {QStringLiteral("amount"), QJsonObject{{QStringLiteral("description"), QStringLiteral("How far it wanders: a number, or one number per part")}}},
                                   {QStringLiteral("seed"), integerProp(QStringLiteral("Which random pattern (1 and up)"))}},
                                  clipRefProps()),
                       {QStringLiteral("target")}) },
        { "add_scene_loop", "camera", "Repeat a property's animation forever",
          "Right-click > Add Motion > Loop. After its last key the property plays again: mode cycle (repeat from the first key, "
          "default), pingpong (forwards, then backwards, no jump) or offset (repeat and add each round's change, so it keeps "
          "travelling). Needs a property with two or more keys on the whole property (not .x/.y/.z). Adding a loop to a property "
          "that has one changes its mode. Errors: not_found, bad_args, refused (nothing to loop). Returns {id}.",
          objectSchema(mergeProps({{QStringLiteral("target"), stringProp(QStringLiteral("Keyed property path"))},
                                   {QStringLiteral("mode"), propWithDefault(enumProp(QStringLiteral("After the last key"), {QStringLiteral("cycle"), QStringLiteral("pingpong"), QStringLiteral("offset")}), QStringLiteral("cycle"))}},
                                  clipRefProps()),
                       {QStringLiteral("target")}) },
        { "add_scene_link", "camera", "Make one property follow another",
          "The pick whip: `target` follows `source` (another property path, or one part such as bar.transform.scale.x), times "
          "`scale` (default 1) plus `offset` (default 0). mode replace (default: its own keys are ignored) or add (its own keys "
          "still play and the source's movement is added on top). A loop (A follows B follows A) is refused with the chain. "
          "Errors: not_found, bad_args, refused (cycle). Returns {id}.",
          objectSchema(mergeProps({{QStringLiteral("target"), stringProp(QStringLiteral("The property that follows"))},
                                   {QStringLiteral("source"), stringProp(QStringLiteral("The property to follow"))},
                                   {QStringLiteral("scale"), propWithDefault(numberProp(QStringLiteral("How strongly it copies"), -1000000.0, 1000000.0), 1.0)},
                                   {QStringLiteral("offset"), propWithDefault(numberProp(QStringLiteral("Added after copying"), -1000000.0, 1000000.0), 0.0)},
                                   {QStringLiteral("mode"), propWithDefault(enumProp(QStringLiteral("With its own animation"), {QStringLiteral("replace"), QStringLiteral("add")}), QStringLiteral("replace"))}},
                                  clipRefProps()),
                       {QStringLiteral("target"), QStringLiteral("source")}) },
        { "set_scene_time_offset", "camera", "Play a property's animation earlier or later",
          "Add Motion > More > Delay. The keys are read `seconds` ahead (-3600..3600): negative starts the animation later (a delay, "
          "the UI default is -0.5), positive earlier; the keys stay where they are. 0 removes it. Whole property only. Errors: not_found, bad_args. Returns {id}.",
          objectSchema(mergeProps({{QStringLiteral("target"), stringProp(QStringLiteral("Keyed property path"))},
                                   {QStringLiteral("seconds"), numberProp(QStringLiteral("Time shift in seconds (negative = later); 0 removes it"), -3600.0, 3600.0)}},
                                  clipRefProps()),
                       {QStringLiteral("target"), QStringLiteral("seconds")}) },
        { "add_scene_expression", "camera", "Set a property with a small formula",
          "Add Motion > More > Formula, for what the presets cannot do. No scripting: `expr` is text such as "
          "\"value + 10 * sin(time * 2)\" or the same as a JSON tree {op:\"+\", args:[{var:\"value\"}, 10]} ({fn, args} for functions, "
          "{prop:\"actor.transform.prop\"} to read a property). Allowed: numbers, time (title seconds), value (the property "
          "before this formula), index (the part), + - * /, min, max, clamp, lerp, mapRange, sin, cos (radians), noise(time, "
          "rateHz, seed, channel) and prop(\"path\"). Anything else, a division by zero, a loop between properties or a result "
          "that is not a finite number is refused with the reason. Errors: not_found, bad_args, refused. Returns {id}.",
          objectSchema(mergeProps({{QStringLiteral("target"), stringProp(QStringLiteral("Property path"))},
                                   {QStringLiteral("expr"), QJsonObject{{QStringLiteral("description"), QStringLiteral("Formula text, or its JSON tree")}}}},
                                  clipRefProps()),
                       {QStringLiteral("target"), QStringLiteral("expr")}) },
        { "set_scene_motion", "camera", "Change one setting of a motion",
          "`id` is the motion (see list_scene_motion). field: enabled (the eye), freqHz, amp, seed (wiggle), mode (loop or link), "
          "source, scale, offset (link), seconds (delay), expr (formula). `value` is checked by the same loader as a file. "
          "Errors: not_found (id), bad_args (field or value). Returns {id}.",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Motion id"))},
                                   {QStringLiteral("field"), stringProp(QStringLiteral("enabled, freqHz, amp, seed, mode, source, scale, offset, seconds or expr"))},
                                   {QStringLiteral("value"), QJsonObject{{QStringLiteral("description"), QStringLiteral("The new value")}}}},
                                  clipRefProps()),
                       {QStringLiteral("id"), QStringLiteral("field"), QStringLiteral("value")}) },
        { "reroll_scene_wiggle", "camera", "Try another wiggle pattern",
          "The Shuffle button: the next seed, everything else stays. Errors: not_found, bad_args (not a wiggle). Returns {id}.",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Wiggle id"))}}, clipRefProps()), {QStringLiteral("id")}) },
        { "reset_scene_motion", "camera", "Put a motion's settings back to their defaults",
          "The panel's Reset: a wiggle goes back to 2 times a second, pattern 1 and the property's usual amount; a loop to repeat; "
          "a link to strength 1, shift 0, follow only; a delay to 0. The motion, its property and its eye stay. A formula has "
          "no defaults: remove it. Errors: not_found, bad_args. Returns {id}.",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Motion id"))}}, clipRefProps()), {QStringLiteral("id")}) },
        { "remove_scene_motion", "camera", "Remove a motion",
          "The one-click remove. `id` is a motion id, or a property path (every motion on it, its parts included), or an actor id "
          "(every motion on it). The property goes back to what its keys say. Errors: not_found (nothing to remove). Returns {id}.",
          objectSchema(mergeProps({{QStringLiteral("id"), stringProp(QStringLiteral("Motion id, property path or actor id"))}}, clipRefProps()), {QStringLiteral("id")}),
          false, true },
        { "set_scene_key_feel", "camera", "Choose how a move between two keys feels",
          "Sets the ease of the segment that starts at the key at title second `t` of a keyed property: linear, smoothstep, easeIn, "
          "easeOut, easeInOut, a cubic-bezier(...), or the springy overshoot (goes a little past, then settles) and bounce "
          "(lands and bounces). The last key has no segment after it. Errors: not_found, bad_args (no key there, unknown ease). "
          "Returns {target, ease}.",
          objectSchema(mergeProps({{QStringLiteral("target"), stringProp(QStringLiteral("Keyed property path"))},
                                   {QStringLiteral("t"), numberProp(QStringLiteral("Title second of the key"))},
                                   {QStringLiteral("ease"), stringProp(QStringLiteral("Ease name, e.g. overshoot or bounce"))}},
                                  clipRefProps()),
                       {QStringLiteral("target"), QStringLiteral("t"), QStringLiteral("ease")}) },
        { "list_scene_motion", "camera", "List the motion of a Scene Title",
          "Read-only. Every motion with its plain-sentence label, settings, the value the property gives at second `t` and without "
          "the motion, formulas as JSON trees, the badges per property and every property that can be animated. With `target` "
          "(a property path) also its Add Motion menu (which entries are off and why), the pick-whip candidates (which are "
          "refused and why) and, with `panel` (wiggle | loop | link | delay | formula), the slider panel with ranges, defaults "
          "and tooltips. Errors: not_found, bad_args.",
          objectSchema(mergeProps({{QStringLiteral("t"), propWithDefault(numberProp(QStringLiteral("Title second")), 0.0)},
                                   {QStringLiteral("target"), stringProp(QStringLiteral("Property path for the menu and pick whip"))},
                                   {QStringLiteral("panel"), enumProp(QStringLiteral("Slider panel to include"), {QStringLiteral("wiggle"), QStringLiteral("loop"), QStringLiteral("link"), QStringLiteral("delay"), QStringLiteral("formula")})},
                                   {QStringLiteral("id"), stringProp(QStringLiteral("With panel: show this motion's current settings"))}},
                                  clipRefProps())),
          true, false, true }
