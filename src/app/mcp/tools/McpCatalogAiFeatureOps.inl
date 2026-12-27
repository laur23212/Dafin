        // --- ai: the installed AI features (McpAiFeatures.cpp): restore and upscale, vocal / music
        // separation, smart short clips, media auto-tagging and AI Fill. Each needs an add-on model;
        // a missing one answers model_missing with the add-on id for install_addon. ---
        ,
        { "list_restore_models", "ai", "Which restore and upscale models are installed",
          "Returns {models:[{id, name, task: decompress|upscale, scale, custom}], speed, addon}. Empty "
          "models: install_addon({id:\"restore.models\"}).",
          objectSchema({}), true, false, true },
        { "restore_clip", "ai", "Clean up or upscale old, blurry or blocky video",
          "Runs a clip (its used range) or a bin video (asset, the whole file) through a decompress "
          "model (removes compression blocks and noise) and/or an upscale model (2x / 4x), into a NEW "
          "bin item beside the media; the timeline is not changed (put the result in with "
          "replace_asset (every clip of that media) or add_clip). Model ids from list_restore_models. Slow: returns {job_id} "
          "at once (poll get_job, stop with cancel_job), or blocks up to wait seconds and returns "
          "{done, job, asset (the new bin item)}.",
          objectSchema(mergeProps({{QStringLiteral("asset"), assetRefProp()},
                                   {QStringLiteral("decompress"), stringProp(QStringLiteral("Decompress model id"))},
                                   {QStringLiteral("upscale"), stringProp(QStringLiteral("Upscale model id"))},
                                   {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to block; 0 returns the job id"), 0, 3600), 0)}},
                                  clipRefProps())) },
        { "separate_stems", "ai", "Split a clip's sound into voice and music",
          "Separates the clip's sound with HTDemucs on this computer. output vocals: the clip keeps "
          "only the voice; music: only the music (karaoke / remove the singer); both (default): the "
          "clip becomes the voice and a linked copy with the music goes on a new audio track under "
          "it. A video still playing its own sound gets its audio split onto a track first. One undo "
          "step when it finishes. Blocks up to wait seconds (default 600) and returns {done, newClips}; "
          "otherwise {started} (ai_feature_status, cancel_ai_feature). Needs the htdemucs.v4 add-on.",
          objectSchema(mergeProps({{QStringLiteral("output"), propWithDefault(enumProp(QStringLiteral("What to keep"),
                                                                                       {QStringLiteral("vocals"), QStringLiteral("music"), QStringLiteral("both")}),
                                                                              QStringLiteral("both"))},
                                   {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to block"), 0, 3600), 600)}},
                                  clipRefProps())) },
        { "list_accents", "ai", "Which accents a voice recording can be given",
          "Returns {accents:[{id, name, neutral, ready, fits, where, hint, intonations, addons}], "
          "intonation (the one in use)}. addons: what "
          "install_addons still needs for that accent; fits:false says why in where.",
          objectSchema({}), true, false, true },
        { "improve_accent", "ai", "Change the accent of a voice recording, keeping the voice",
          "Replaces the recording of a clip, or of every clip on a track ({track} without index), on "
          "this computer. Timing, volume, fades and effects stay; one undo step. accent: an id from "
          "list_accents (default the last one used). en-us, en-gb and the other named accents have the "
          "words read by a native voice and turned back into the speaker's; intonation says whose melody "
          "that has: mine (the speaker's pitch and emphasis, default), reader (the native voice's) or "
          "mine-ai (Vevo2, needs its add-on; non-commercial licence, never for monetised videos). neutral softens the accent "
          "and keeps the delivery (needs a graphics card). only_words:true just returns words:[{time, "
          "text}]; pass corrected lines back as words before converting. any_language:true skips the "
          "language check. restore:true puts the original recording back. Blocks up to wait seconds "
          "(default 900) and returns {done, message, words}; otherwise {started} (ai_feature_status, "
          "cancel_ai_feature). A missing model answers model_missing with addons.",
          objectSchema(mergeProps({{QStringLiteral("accent"), stringProp(QStringLiteral("Accent id from list_accents"))},
                                   {QStringLiteral("intonation"), enumProp(QStringLiteral("Whose melody a chosen accent has (default the last one used)"),
                                                                           {QStringLiteral("mine"), QStringLiteral("reader"), QStringLiteral("mine-ai")})},
                                   {QStringLiteral("only_words"), boolProp(QStringLiteral("Only write down what is said"))},
                                   {QStringLiteral("words"), arrayProp(stringProp(QStringLiteral("One line")),
                                                                       QStringLiteral("Corrected lines, one for each of the last only_words run"))},
                                   {QStringLiteral("any_language"), boolProp(QStringLiteral("The recording is in the accent's language even if it sounds like another"))},
                                   {QStringLiteral("restore"), boolProp(QStringLiteral("Put the original recording back"))},
                                   {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to block"), 0, 3600), 900)}},
                                  clipRefProps())) },
        { "find_highlights", "ai", "Find the best moments in a long video for shorts",
          "On a video clip of 15 s or more: transcribes it when needed (language, else detected), "
          "measures loudness and finds shots, then proposes highlights of about length seconds "
          "(15..60, default 30) made of whole sentences (or shots when nothing is said), scored on "
          "energy, scene changes, keywords and a hook. Returns segments:[{index, score 0..100, start, "
          "end (source s), length, firstWords, text, checked, why}]. Blocks up to wait seconds "
          "(default 900). Next: make_short_clips.",
          objectSchema(mergeProps({{QStringLiteral("length"), integerProp(QStringLiteral("Target short length, seconds"), 15, 60)},
                                   {QStringLiteral("keywords"), stringProp(QStringLiteral("Words that make a moment score higher"))},
                                   {QStringLiteral("language"), stringProp(QStringLiteral("Whisper language code; empty detects"))},
                                   {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to block"), 0, 3600), 900)}},
                                  clipRefProps())) },
        { "make_short_clips", "ai", "Turn found highlights into vertical short videos",
          "Writes each picked highlight (picks: indexes from find_highlights; default the checked "
          "ones) as its own 9:16 project file next to this one (\"<project> - Short N.drift\"), "
          "framed on faces, with captions unless captions:false. The open project is not changed; it "
          "must be saved first. Blocks up to wait seconds (default 900) and returns created:[{name, "
          "path}] (open one with load_project).",
          objectSchema({{QStringLiteral("picks"), arrayProp(integerProp(QStringLiteral("Highlight index"), 0, 999),
                                                            QStringLiteral("Highlights to make"))},
                        {QStringLiteral("captions"), boolProp(QStringLiteral("Add captions (default true)"))},
                        {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to block"), 0, 3600), 900)}}) },
        { "tag_media", "ai", "Tag bin media by what is seen and heard in it",
          "Looks at bin items (objects in pictures, sounds and music in audio) and stores tags on them, "
          "which the media bin search matches. assets: these items (again:true re-tags ones already "
          "done); none: every untagged item (again:true: everything). One undo step per run. Blocks up "
          "to wait seconds (default 300) and returns {done, media:[{assetId, name, kind, tags}]}. "
          "Needs object.yolox-tiny (pictures) and/or audio.clap (sound).",
          objectSchema({{QStringLiteral("assets"), arrayProp(assetRefProp(), QStringLiteral("Bin items (default: every untagged one)"))},
                        {QStringLiteral("again"), boolProp(QStringLiteral("Re-tag items already tagged"))},
                        {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to block"), 0, 3600), 300)}}) },
        { "list_media_tags", "ai", "Find bin media by what is in it (after tag_media)",
          "Returns {media:[{assetId, name, kind, tags}], untagged, canSee, canHear, running}. tag keeps "
          "only items with a tag containing it (\"dog\", \"car\", \"speech\").",
          objectSchema({{QStringLiteral("tag"), stringProp(QStringLiteral("Tag text to match"))}}),
          true, false, true },
        { "remove_media_tags", "ai", "Remove a wrong tag from a bin item",
          "tag: that tag only; omit it to clear every tag on the item. One undo step.",
          objectSchema({{QStringLiteral("asset"), assetRefProp()},
                        {QStringLiteral("tag"), stringProp(QStringLiteral("Tag to remove (default all)"))}},
                       {QStringLiteral("asset")}) },
        { "ai_fill", "ai", "Put a graphic you wrote (SVG or Lottie) over a stretch of the timeline",
          "The timeline's AI Fill: you are the generator. Write an SVG or a Lottie animation and pass "
          "it as svg / lottie (or a .svg / .json path); it lands as a graphic clip exactly on start..end "
          "(on track when that is a free graphic lane, else a new track above), with prompt kept as "
          "its version note. clip (an AI Fill clip) adds a new version to it instead, keeping its "
          "place; ai_fill_versions / switch_ai_fill_version go back. area {x, y, w, h} / point {x, y} "
          "in canvas pixels mark the target. One undo step. Check it with capture.",
          objectSchema({{QStringLiteral("start"), numberProp(QStringLiteral("Timeline seconds"), 0, 86400)},
                        {QStringLiteral("end"), numberProp(QStringLiteral("Timeline seconds"), 0, 86400)},
                        {QStringLiteral("track"), integerProp(QStringLiteral("Track drawn over (-1 any)"), -1, 999)},
                        {QStringLiteral("svg"), stringProp(QStringLiteral("SVG document text"))},
                        {QStringLiteral("lottie"), QJsonObject{{QStringLiteral("type"), QJsonArray{QStringLiteral("object"), QStringLiteral("string")}},
                                                              {QStringLiteral("description"), QStringLiteral("Lottie JSON (object or text)")}}},
                        {QStringLiteral("path"), stringProp(QStringLiteral("Absolute .svg / .json path"))},
                        {QStringLiteral("prompt"), stringProp(QStringLiteral("What was asked for (kept with the version)"))},
                        {QStringLiteral("title"), stringProp(QStringLiteral("Clip name"))},
                        {QStringLiteral("clip"), stringProp(QStringLiteral("AI Fill clip id to give a new version"))},
                        {QStringLiteral("area"), objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("x"))},
                                                               {QStringLiteral("y"), numberProp(QStringLiteral("y"))},
                                                               {QStringLiteral("w"), numberProp(QStringLiteral("w"))},
                                                               {QStringLiteral("h"), numberProp(QStringLiteral("h"))}})},
                        {QStringLiteral("point"), objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("x"))},
                                                                {QStringLiteral("y"), numberProp(QStringLiteral("y"))}})}}) },
        { "ai_fill_versions", "ai", "See the versions an AI Fill clip has had",
          "Returns {id, track, index, start, end, current, versions:[{prompt, created, area?, point?}]}.",
          objectSchema({{QStringLiteral("clip"), stringProp(QStringLiteral("AI Fill clip id"))}}, {QStringLiteral("clip")}),
          true, false, true },
        { "switch_ai_fill_version", "ai", "Go back to an earlier version of an AI Fill clip",
          "Puts version index (0 = first) back on the clip. One undo step.",
          objectSchema({{QStringLiteral("clip"), stringProp(QStringLiteral("AI Fill clip id"))},
                        {QStringLiteral("index"), integerProp(QStringLiteral("Version index"), 0, 9999)}},
                       {QStringLiteral("clip"), QStringLiteral("index")}) },
        { "ai_feature_status", "ai", "Progress of stem separation, accent, highlights or tagging",
          "Returns {stems:{running, progress, status, modelReady}, accent:{running, progress, status, "
          "message}, highlights:{busy, analyzing, "
          "creating, progress, status, count, created}, tagging:{running, progress, status, untagged, "
          "canSee, canHear}, restoreModels}. segments:true adds the highlight list. Restore runs are "
          "jobs: get_job.",
          objectSchema({{QStringLiteral("segments"), boolProp(QStringLiteral("Include the highlight list"))}}),
          true, false, true },
        { "cancel_ai_feature", "ai", "Stop a separation, highlight search or tagging run",
          "feature: stems, accent, highlights, tagging, or restore (with the clip or asset being restored). "
          "Tagging keeps what it finished. Returns {cancelled}.",
          objectSchema(mergeProps({{QStringLiteral("feature"), enumProp(QStringLiteral("Which run"),
                                                                        {QStringLiteral("stems"), QStringLiteral("accent"), QStringLiteral("highlights"),
                                                                         QStringLiteral("tagging"), QStringLiteral("restore")})},
                                   {QStringLiteral("asset"), assetRefProp()}},
                                  clipRefProps()),
                       {QStringLiteral("feature")}) }
