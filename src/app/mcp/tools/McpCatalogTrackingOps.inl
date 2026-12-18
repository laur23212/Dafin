        // --- tracking: motion tracking for agents (McpTracking.cpp over TrackingController, the
        // Tracking panel and the timeline toolbar's Motion tracking button). `clip` is the tracked
        // VIDEO clip, except in follow_object / stop_follow where it is the element that follows.
        // Positions are normalized to the video frame: 0..1, top-left origin. ---
        ,
        { "follow_object", "tracking", "Make a title, sticker or overlay follow something in the video",
          "The one-click way, like the toolbar's Motion tracking button: clip is the element that should "
          "follow (title, sticker, image, Lottie, picture-in-picture); x, y is the point to follow in the "
          "video under it at time at (default: the playhead inside the clip). The element's centre goes "
          "onto the point, and only the stretch the element covers is tracked, in the background; "
          "trimming or moving it later tracks just the new frames. Where the point is lost the element "
          "holds still. host: the video clip's id when the one under the element is not the right one. "
          "box: the tracked patch width (0..1, default small). center:false keeps the element's offset "
          "from the point instead. Blocks up to wait seconds (default 60) for the tracking and returns "
          "{following, hostClipId, trackerId, startSeconds, endSeconds, lost, complete}. Look at the "
          "result with frames or capture. Calling it again replaces the point. One undo step.",
          objectSchema(mergeProps({{QStringLiteral("x"), numberProp(QStringLiteral("Point to follow, fraction of the video width"), 0, 1)},
                                   {QStringLiteral("y"), numberProp(QStringLiteral("Point to follow, fraction of the video height"), 0, 1)},
                                   {QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds where x, y is right (inside the element)"))},
                                   {QStringLiteral("host"), stringProp(QStringLiteral("Video clip id to track (default: the video under the element)"))},
                                   {QStringLiteral("box"), numberProp(QStringLiteral("Tracked patch width, fraction of the frame"), 0.015, 0.4)},
                                   {QStringLiteral("center"), boolProp(QStringLiteral("false = keep the element's offset from the point"))},
                                   {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to wait for tracking; 0 returns at once"), 0, 600), 60)}},
                                  clipRefProps()),
                       {QStringLiteral("x"), QStringLiteral("y")}) },
        { "stop_follow", "tracking", "Stop an element following a point and put it back",
          "Removes the automatic tracker that follow_object gave the element (clip) and the position keys "
          "it wrote; the element goes back to where it was. One undo step.",
          objectSchema(clipRefProps()) },
        { "list_trackers", "tracking", "See a video clip's trackers and what they drive",
          "Returns {trackers:[{id, name, kind: point|planar, solve, minConfidence, pointCount, "
          "referenceSeconds, targets:[{clipId, mode: followClip|mask|stabilize, name, center, via, zoom}], "
          "sampleRange:[start, end] timeline seconds (empty = nothing tracked yet)}], candidates:[{clipId, "
          "name, kind: mask|clip}] (what attach_to_tracker can drive), driven_by (trackers moving THIS "
          "clip), follow (follow_object state when this clip is a follower), busy}.",
          objectSchema(clipRefProps()),
          true, false, true },
        { "add_tracker", "tracking", "Put a point or planar tracker on a video clip",
          "Point tracker: x, y on the feature to follow (a high-contrast corner or mark works best) at "
          "time at (default: the playhead inside the clip); points adds up to 3 more for rotation and "
          "scale solves. Planar tracker: region, 4+ corners {x, y} of a flat surface (screen, sign, "
          "wall) instead of x, y. The frame at `at` is the reference. Nothing is tracked yet: run "
          "track_motion next. Returns the tracker {tracker, id, kind, referenceSeconds, …}. One undo step.",
          objectSchema(mergeProps({{QStringLiteral("x"), numberProp(QStringLiteral("Point tracker: x, fraction of width"), 0, 1)},
                                   {QStringLiteral("y"), numberProp(QStringLiteral("Point tracker: y, fraction of height"), 0, 1)},
                                   {QStringLiteral("points"), arrayProp(objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("x"), 0, 1)},
                                                                                      {QStringLiteral("y"), numberProp(QStringLiteral("y"), 0, 1)}}),
                                                                        QStringLiteral("Extra points (up to 3) for rotation/scale"))},
                                   {QStringLiteral("region"), arrayProp(objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("x"), 0, 1)},
                                                                                      {QStringLiteral("y"), numberProp(QStringLiteral("y"), 0, 1)}}),
                                                                        QStringLiteral("Planar tracker: 4+ corners of a flat surface, in order"))},
                                   {QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds of the reference frame"))},
                                   {QStringLiteral("name"), stringProp(QStringLiteral("Tracker name"))}},
                                  clipRefProps())) },
        { "track_motion", "tracking", "Run a tracker through the clip",
          "Tracks from `from` (default: the tracker's reference frame) to the clip's end (forward), start "
          "(backward) or both (default). Stops where every point is lost or below min_confidence. "
          "Blocks up to wait seconds (default 120; 0 starts one direction and returns {started}). Each "
          "finished run is one undo step and re-applies the tracker's targets. Returns the tracker with "
          "sampleRange, clipRange and passes:[{direction, ran, done, message}]; a pass that stopped early "
          "says why in message. Fix a drifting point with set_tracker({point, at}) and track again.",
          objectSchema(mergeProps({{QStringLiteral("tracker"), stringProp(QStringLiteral("Tracker id"))},
                                   {QStringLiteral("direction"), propWithDefault(enumProp(QStringLiteral("Which way to track"),
                                                                                          {QStringLiteral("forward"), QStringLiteral("backward"), QStringLiteral("both")}),
                                                                                 QStringLiteral("both"))},
                                   {QStringLiteral("from"), numberProp(QStringLiteral("Timeline seconds to start from"))},
                                   {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to block"), 0, 600), 120)}},
                                  clipRefProps()),
                       {QStringLiteral("tracker")}) },
        { "tracking_status", "tracking", "Is a tracking run going, and how far",
          "Returns {busy, progress 0..1, tracker, auto (background follow_object tracking), follower}.",
          objectSchema({}),
          true, false, true },
        { "cancel_tracking", "tracking", "Stop the tracking run in progress",
          "Stops the running track_motion; what was tracked so far is kept (one undo step). Returns "
          "{cancelled} (false when nothing ran).",
          objectSchema({}) },
        { "set_tracker", "tracking", "Correct or tune a tracker",
          "Only the fields given change. name; solve (point: translate, translateRotate, "
          "translateRotateScale; planar: perspective); min_confidence 0..1 (tracking stops below it); "
          "pattern_size / search_size (fractions of the width: the patch matched, and how far it may "
          "move per frame). point {index, x, y} moves that point at time at: a hand-placed key that "
          "tracking restarts from and never overwrites. region (planar) re-places the corners at at. "
          "Re-track after a correction.",
          objectSchema(mergeProps({{QStringLiteral("tracker"), stringProp(QStringLiteral("Tracker id"))},
                                   {QStringLiteral("name"), stringProp(QStringLiteral("New name"))},
                                   {QStringLiteral("solve"), enumProp(QStringLiteral("What the tracked points drive"),
                                                                      {QStringLiteral("translate"), QStringLiteral("translateRotate"),
                                                                       QStringLiteral("translateRotateScale"), QStringLiteral("perspective")})},
                                   {QStringLiteral("min_confidence"), numberProp(QStringLiteral("Stop below this match confidence"), 0, 1)},
                                   {QStringLiteral("pattern_size"), numberProp(QStringLiteral("Patch width, fraction of the frame"), 0.01, 0.9)},
                                   {QStringLiteral("search_size"), numberProp(QStringLiteral("Search width, fraction of the frame"), 0.01, 0.9)},
                                   {QStringLiteral("point"), objectSchema({{QStringLiteral("index"), integerProp(QStringLiteral("Point index (0 = first)"), 0, 3)},
                                                                           {QStringLiteral("x"), numberProp(QStringLiteral("x"), 0, 1)},
                                                                           {QStringLiteral("y"), numberProp(QStringLiteral("y"), 0, 1)}})},
                                   {QStringLiteral("region"), arrayProp(objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("x"), 0, 1)},
                                                                                      {QStringLiteral("y"), numberProp(QStringLiteral("y"), 0, 1)}}),
                                                                        QStringLiteral("Planar: the corners at `at`"))},
                                   {QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds for point / region"))}},
                                  clipRefProps()),
                       {QStringLiteral("tracker")}) },
        { "attach_to_tracker", "tracking", "Make a clip or mask move with a tracker, or lock the shot",
          "mode follow: target (a clip from list_trackers candidates: title, sticker, image, video "
          "above) moves with the tracked point (center:false keeps its offset). mode mask: target is a "
          "mask on this clip, which then moves with the track. mode stabilize: the tracked object is "
          "held still on screen by moving this clip (via clip) or the scene camera (via camera); zoom "
          "1..4 or \"fill\" scales in so no edge shows (fillZoom says how much that is). Keys are written "
          "straight away and rewritten after each track_motion. One undo step.",
          objectSchema(mergeProps({{QStringLiteral("tracker"), stringProp(QStringLiteral("Tracker id"))},
                                   {QStringLiteral("mode"), propWithDefault(enumProp(QStringLiteral("What the track drives"),
                                                                                     {QStringLiteral("follow"), QStringLiteral("mask"), QStringLiteral("stabilize")}),
                                                                            QStringLiteral("follow"))},
                                   {QStringLiteral("target"), stringProp(QStringLiteral("follow / mask: the clip id to drive"))},
                                   {QStringLiteral("center"), boolProp(QStringLiteral("follow: put the clip's centre on the point"))},
                                   {QStringLiteral("via"), enumProp(QStringLiteral("stabilize: move the clip or the scene camera"),
                                                                    {QStringLiteral("clip"), QStringLiteral("camera")})},
                                   {QStringLiteral("zoom"), QJsonObject{{QStringLiteral("type"), QJsonArray{QStringLiteral("number"), QStringLiteral("string")}},
                                                                         {QStringLiteral("description"), QStringLiteral("stabilize: 1..4, or \"fill\"")}}}},
                                  clipRefProps()),
                       {QStringLiteral("tracker")}) },
        { "detach_from_tracker", "tracking", "Stop a clip or mask moving with a tracker",
          "Removes target from the tracker's targets and strips the keys it wrote there. Omit target to "
          "drop this clip's own stabilize. One undo step.",
          objectSchema(mergeProps({{QStringLiteral("tracker"), stringProp(QStringLiteral("Tracker id"))},
                                   {QStringLiteral("target"), stringProp(QStringLiteral("Clip id to release (default: this clip's stabilize)"))}},
                                  clipRefProps()),
                       {QStringLiteral("tracker")}) },
        { "add_tracker_mask", "tracking", "Draw a mask from a tracker that moves with it",
          "Draws a mask on the tracked clip from the tracker's shape at its reference frame (the planar "
          "outline, or a rectangle around a point), makes it follow the track and applies. Returns "
          "{mask} (the mask clip id, usable with set_mask / effects on it) and the tracker. One undo step.",
          objectSchema(mergeProps({{QStringLiteral("tracker"), stringProp(QStringLiteral("Tracker id"))}}, clipRefProps()),
                       {QStringLiteral("tracker")}) },
        { "remove_tracker", "tracking", "Delete a tracker",
          "Deletes the tracker and, unless keep_keys, the keys it wrote on its targets. One undo step.",
          objectSchema(mergeProps({{QStringLiteral("tracker"), stringProp(QStringLiteral("Tracker id"))},
                                   {QStringLiteral("keep_keys"), boolProp(QStringLiteral("Leave the written keys on the targets"))}},
                                  clipRefProps()),
                       {QStringLiteral("tracker")}),
          false, true },
        { "tracker_frame", "tracking", "Where a tracker's points are at one moment",
          "Returns {at, points:[{x, y, confidence, userKey, has, ghost, patternW, patternH}], region "
          "(planar outline there), confidence:[20 buckets over the clip: -1 untracked, else the lowest "
          "confidence]}. has:false = no sample at that time.",
          objectSchema(mergeProps({{QStringLiteral("tracker"), stringProp(QStringLiteral("Tracker id"))},
                                   {QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds (default: playhead)"))}},
                                  clipRefProps()),
                       {QStringLiteral("tracker")}),
          true, false, true }
