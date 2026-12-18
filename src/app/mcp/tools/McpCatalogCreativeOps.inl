        // --- creative features (McpCreative.cpp): split screen and masks (canvas), face props
        // (effects), title templates and fonts (text), Source Lab marks (media). ---
        ,
        { "list_split_layouts", "canvas", "Split screen layouts (2-up, 3-up, grids, diagonals)",
          "Returns {layouts:[{id, label, cells}]} for add_split_screen.",
          objectSchema({}), true, false, true },
        { "add_split_screen", "canvas", "Show several videos or images side by side",
          "Two ways. clips: two or more picture clips already on the timeline go into the layout's "
          "cells in order, each cut to its cell (one undo step; returns {placed}). Otherwise a split "
          "screen clip is added at `at` on `track` (default the playhead, a free video track) with "
          "grey cells; assets fills them in order with bin media, duration sets its length. Returns "
          "the split screen {clip, layout, cells, cellViews, ...}; set_split_cell changes a cell.",
          objectSchema({{QStringLiteral("layout"), stringProp(QStringLiteral("Layout id from list_split_layouts"))},
                        {QStringLiteral("clips"), arrayProp(stringProp(QStringLiteral("Clip id")), QStringLiteral("Timeline clips to put in the cells"))},
                        {QStringLiteral("assets"), arrayProp(assetRefProp(), QStringLiteral("Bin media for the cells, in order"))},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds"), 0, 86400)},
                        {QStringLiteral("track"), integerProp(QStringLiteral("Track index"), 0, 999)},
                        {QStringLiteral("duration"), numberProp(QStringLiteral("Seconds"), 0.1, 86400)}},
                       {QStringLiteral("layout")}) },
        { "get_split_screen", "canvas", "See a split screen clip's layout and cells",
          "Returns {clip, layout, cells, borderWidth, borderColor, animation, cellViews:[{filled, kind, "
          "muted, zoom, panX, panY}]} (the exact keys are the Properties tab's).",
          objectSchema(clipRefProps()), true, false, true },
        { "set_split_screen", "canvas", "Change a split screen's layout, border or length",
          "layout: another layout (cell n keeps its media). border_width px (0 = none) and border_color "
          "#rrggbb; animation: the cells' entrance on or off; duration seconds. Each change is one undo "
          "step. Returns the split screen.",
          objectSchema(mergeProps({{QStringLiteral("layout"), stringProp(QStringLiteral("Layout id"))},
                                   {QStringLiteral("border_width"), numberProp(QStringLiteral("Border, px"), 0, 200)},
                                   {QStringLiteral("border_color"), stringProp(QStringLiteral("#rrggbb"))},
                                   {QStringLiteral("animation"), boolProp(QStringLiteral("Cells unfold in"))},
                                   {QStringLiteral("duration"), numberProp(QStringLiteral("Seconds"), 0.1, 86400)}},
                                  clipRefProps())) },
        { "set_split_cell", "canvas", "Put media in a split screen cell, or frame it",
          "cell (0-based): asset puts bin media in it, clear empties it, swap_with exchanges two cells, "
          "zoom 1..5 and pan_x / pan_y -1..1 frame the media inside the cell, muted silences a video's "
          "sound. Returns the split screen.",
          objectSchema(mergeProps({{QStringLiteral("cell"), integerProp(QStringLiteral("Cell index"), 0, 63)},
                                   {QStringLiteral("asset"), assetRefProp()},
                                   {QStringLiteral("clear"), boolProp(QStringLiteral("Empty the cell"))},
                                   {QStringLiteral("swap_with"), integerProp(QStringLiteral("Other cell"), 0, 63)},
                                   {QStringLiteral("zoom"), numberProp(QStringLiteral("1 = just covers the cell"), 1, 5)},
                                   {QStringLiteral("pan_x"), numberProp(QStringLiteral("-1..1, 0 = centred"), -1, 1)},
                                   {QStringLiteral("pan_y"), numberProp(QStringLiteral("-1..1, 0 = centred"), -1, 1)},
                                   {QStringLiteral("muted"), boolProp(QStringLiteral("Silence the cell's video"))}},
                                  clipRefProps()),
                       {QStringLiteral("cell")}) },
        { "list_masks", "canvas", "See the masks on a clip (Masking panel)",
          "Returns {clip, masks:[{id, name, shape, op, invert, enabled, feather, isMedia, pinned, "
          "pathAnimated, pathKeyCount}]} in stack order. A mask's id is what edit_mask, mask_path_key "
          "and mask_to_effect_layer take.",
          objectSchema(clipRefProps()), true, false, true },
        { "add_mask", "canvas", "Draw a rectangle, ellipse, polygon, pen or brush mask",
          "Adds a mask to the clip, like the Masking panel (set_mask edits the clip's own single "
          "shape instead). type rectangle / ellipse: x, y, w, h in frame fractions. polygon: points "
          "(3+ {x, y}). pen: points (2+) and handles (two {x, y} offsets per point, in then out; "
          "omitted = straight). brush: points is one stroke painted into a brush matte (erase:true "
          "removes); call again to paint more. One undo step. Returns {mask, masks}.",
          objectSchema(mergeProps({{QStringLiteral("type"), propWithDefault(enumProp(QStringLiteral("Mask kind"),
                                                                                     {QStringLiteral("rectangle"), QStringLiteral("ellipse"), QStringLiteral("polygon"),
                                                                                      QStringLiteral("pen"), QStringLiteral("brush")}),
                                                                            QStringLiteral("rectangle"))},
                                   {QStringLiteral("x"), numberProp(QStringLiteral("Left, frame fraction"), -1, 2)},
                                   {QStringLiteral("y"), numberProp(QStringLiteral("Top, frame fraction"), -1, 2)},
                                   {QStringLiteral("w"), numberProp(QStringLiteral("Width, frame fraction"), 0.01, 3)},
                                   {QStringLiteral("h"), numberProp(QStringLiteral("Height, frame fraction"), 0.01, 3)},
                                   {QStringLiteral("points"), arrayProp(objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("x"))},
                                                                                      {QStringLiteral("y"), numberProp(QStringLiteral("y"))}}),
                                                                        QStringLiteral("Vertices or the brush stroke, frame fractions"))},
                                   {QStringLiteral("handles"), arrayProp(objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("x"))},
                                                                                       {QStringLiteral("y"), numberProp(QStringLiteral("y"))}}),
                                                                         QStringLiteral("Pen: in/out offsets, two per point"))},
                                   {QStringLiteral("erase"), boolProp(QStringLiteral("Brush: remove instead of paint"))}},
                                  clipRefProps())) },
        { "edit_mask", "canvas", "Change or delete one mask: feather, invert, add/subtract",
          "mask: an id from list_masks. Only the fields given change: name, op (how it combines with the "
          "masks above), invert, enabled, feather, mediaChannel. remove:true deletes it. One undo step "
          "each.",
          objectSchema({{QStringLiteral("mask"), stringProp(QStringLiteral("Mask id"))},
                        {QStringLiteral("name"), stringProp(QStringLiteral("Name"))},
                        {QStringLiteral("op"), stringProp(QStringLiteral("Combine mode, as list_masks shows"))},
                        {QStringLiteral("invert"), boolProp(QStringLiteral("Invert"))},
                        {QStringLiteral("enabled"), boolProp(QStringLiteral("On / off"))},
                        {QStringLiteral("feather"), numberProp(QStringLiteral("Soft edge"))},
                        {QStringLiteral("mediaChannel"), stringProp(QStringLiteral("Media mask channel"))},
                        {QStringLiteral("remove"), boolProp(QStringLiteral("Delete the mask"))}},
                       {QStringLiteral("mask")}) },
        { "mask_path_key", "canvas", "Animate a polygon or pen mask's shape over time",
          "mask: a polygon / pen mask. animated:true starts shape animation with a key at the playhead, "
          "false stops it. at + points writes the shape at that timeline second (same point count); at "
          "+ remove:true deletes that key. Returns {keys} (timeline seconds). One undo step each.",
          objectSchema({{QStringLiteral("mask"), stringProp(QStringLiteral("Mask id"))},
                        {QStringLiteral("animated"), boolProp(QStringLiteral("Shape animation on / off"))},
                        {QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds"))},
                        {QStringLiteral("points"), arrayProp(objectSchema({{QStringLiteral("x"), numberProp(QStringLiteral("x"))},
                                                                           {QStringLiteral("y"), numberProp(QStringLiteral("y"))}}),
                                                             QStringLiteral("The shape at `at`"))},
                        {QStringLiteral("remove"), boolProp(QStringLiteral("Delete the key at `at`"))}},
                       {QStringLiteral("mask")}) },
        { "convert_clip_to_mask", "canvas", "Use a video or image clip as a mask for the clip below",
          "Turns the clip into a matte for what is under it (its brightness or alpha decides what shows). "
          "Refused with the reason when it cannot. One undo step.",
          objectSchema(clipRefProps()) },
        { "mask_to_effect_layer", "canvas", "Blur or pixelate just the masked area",
          "\"Blur this area\": moves a pinned mask onto its own effects layer over the clip carrying "
          "effect (a catalog id; default blur.gaussian — list_effects for pixelate and others), so only "
          "that area is blurred. Trackers that drove the mask drive the layer. One undo step. Returns "
          "{layer}.",
          objectSchema({{QStringLiteral("mask"), stringProp(QStringLiteral("Mask id"))},
                        {QStringLiteral("effect"), stringProp(QStringLiteral("Effect catalog id"))}},
                       {QStringLiteral("mask")}) },
        { "list_face_props", "effects", "Face props: glasses, hats, masks that follow a face",
          "Returns {props:[{id, name, description, license, removable}]} for add_face_prop.",
          objectSchema({}), true, false, true },
        { "add_face_prop", "effects", "Put glasses, a hat or a mask on a face in a clip",
          "Adds a Face Props effect with that prop, fitted to the face, as one undo step. The prop "
          "follows the face track, so run detect_faces first if the clip has none.",
          objectSchema(mergeProps({{QStringLiteral("prop"), stringProp(QStringLiteral("Prop id from list_face_props"))}},
                                  clipRefProps()),
                       {QStringLiteral("prop")}) },
        { "import_face_props", "effects", "Add face props from a .zip or folder",
          "path: absolute path of a .zip or a folder with one or more props (each a folder with a "
          "prop.json). Returns {installed, errors}.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute path"))}}, {QStringLiteral("path")}) },
        { "list_title_templates", "text", "Find a title template (lower thirds, intros, captions)",
          "The Titles panel's templates: bundled, built-in packs and installed files. q ranks by name "
          "and tags; category filters. Returns {templates:[{id, label, category, description}], "
          "categories}. Add one with add_text({text, preset:<id>}), then template_controls.",
          objectSchema({{QStringLiteral("q"), stringProp(QStringLiteral("Words to match"))},
                        {QStringLiteral("category"), stringProp(QStringLiteral("Category"))},
                        {QStringLiteral("limit"), propWithDefault(integerProp(QStringLiteral("Max rows"), 1, 500), 50)}}),
          true, false, true },
        { "template_controls", "text", "See a template title's quick controls",
          "Returns {template, controls:[{id, label, type, group, min, max, options, value, "
          "defaultValue, modified}]} for a clip made from a title template.",
          objectSchema(clipRefProps()), true, false, true },
        { "set_template_control", "text", "Change a template title's colour, size or option",
          "control: an id from template_controls; value: the new value (number, colour #rrggbb, option "
          "value, text); reset:true puts that control back; reset_all:true re-applies the template "
          "(the text stays). One undo step.",
          objectSchema(mergeProps({{QStringLiteral("control"), stringProp(QStringLiteral("Control id"))},
                                   {QStringLiteral("value"), QJsonObject{{QStringLiteral("description"), QStringLiteral("New value")}}},
                                   {QStringLiteral("reset"), boolProp(QStringLiteral("Reset this control"))},
                                   {QStringLiteral("reset_all"), boolProp(QStringLiteral("Re-apply the whole template"))}},
                                  clipRefProps())) },
        { "install_title_template", "text", "Install a title template .json file",
          "Checks the file, then installs it into the Titles panel (replacing an older file with the "
          "same id). check_only:true only checks. A bad file answers bad_package with the issues and a "
          "report to give the template's author. Returns {id, label, ...}.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute path of the .json"))},
                        {QStringLiteral("check_only"), boolProp(QStringLiteral("Check without installing"))}},
                       {QStringLiteral("path")}) },
        { "import_font", "text", "Add a font file so titles can use it",
          "path: absolute path of a .ttf / .otf / .ttc / .woff2 file. Returns {families}; use one as "
          "style.fontFamily in set_text.",
          objectSchema({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute path"))}}, {QStringLiteral("path")}) },
        { "install_google_font", "text", "Download a Google Fonts family for titles",
          "family: the name (close spellings match). Downloads it from Google Fonts and adds it like "
          "import_font. Blocks up to wait seconds (default 60). Returns {matched, families}.",
          objectSchema({{QStringLiteral("family"), stringProp(QStringLiteral("Font family, e.g. Playfair Display"))},
                        {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to block"), 5, 600), 60)}},
                       {QStringLiteral("family")}) },
        { "source_marks", "media", "Read a bin item's Source Lab ranges, markers and rating",
          "Returns {asset, rating (-1 reject, 0 none, 1 favorite), ranges:[{id, in, out, rating, name, "
          "note}], markers:[{id, time, name, note}]}, times in source seconds.",
          objectSchema({{QStringLiteral("asset"), assetRefProp()}}, {QStringLiteral("asset")}),
          true, false, true },
        { "set_source_ranges", "media", "Mark the good takes in a bin item (Source Lab ranges)",
          "Replaces the item's ranges in one undo step: [{in, out (source seconds), rating -1..1, name, "
          "note, id?}]; keep ids to update existing ones, [] clears them. Ranges become sub-clips with "
          "make_subclips.",
          objectSchema({{QStringLiteral("asset"), assetRefProp()},
                        {QStringLiteral("ranges"), arrayProp(objectSchema({{QStringLiteral("in"), numberProp(QStringLiteral("Source seconds"))},
                                                                           {QStringLiteral("out"), numberProp(QStringLiteral("Source seconds"))},
                                                                           {QStringLiteral("rating"), integerProp(QStringLiteral("-1, 0, 1"), -1, 1)},
                                                                           {QStringLiteral("name"), stringProp(QStringLiteral("Name"))},
                                                                           {QStringLiteral("note"), stringProp(QStringLiteral("Note"))},
                                                                           {QStringLiteral("id"), stringProp(QStringLiteral("Existing range id"))}}),
                                                             QStringLiteral("The whole range list"))}},
                       {QStringLiteral("asset"), QStringLiteral("ranges")}) },
        { "edit_source_markers", "media", "Add or remove markers on a bin item's source",
          "add: [{time (source seconds), name?, note?}]; remove: [marker ids]. Returns the marks.",
          objectSchema({{QStringLiteral("asset"), assetRefProp()},
                        {QStringLiteral("add"), arrayProp(objectSchema({{QStringLiteral("time"), numberProp(QStringLiteral("Source seconds"))},
                                                                        {QStringLiteral("name"), stringProp(QStringLiteral("Name"))},
                                                                        {QStringLiteral("note"), stringProp(QStringLiteral("Note"))}}),
                                                          QStringLiteral("Markers to add"))},
                        {QStringLiteral("remove"), arrayProp(stringProp(QStringLiteral("Marker id")), QStringLiteral("Markers to remove"))}},
                       {QStringLiteral("asset")}) },
        { "rate_asset", "media", "Mark a bin item as favorite or reject",
          "rating 1 favorite, 0 none, -1 reject. One undo step. Returns the marks.",
          objectSchema({{QStringLiteral("asset"), assetRefProp()},
                        {QStringLiteral("rating"), integerProp(QStringLiteral("-1, 0 or 1"), -1, 1)}},
                       {QStringLiteral("asset"), QStringLiteral("rating")}) },
        { "make_subclips", "media", "Turn a bin item's ranges into separate bin items",
          "One sub-clip per range (ranges: ids; default every range), in one undo step. Returns "
          "{assets} (the new bin items).",
          objectSchema({{QStringLiteral("asset"), assetRefProp()},
                        {QStringLiteral("ranges"), arrayProp(stringProp(QStringLiteral("Range id")), QStringLiteral("Ranges (default all)"))}},
                       {QStringLiteral("asset")}) },
        { "auto_split_source", "media", "Split a long recording into its shots as ranges",
          "Replaces the item's ranges with one \"Shot N\" per detected scene (threshold, min_scene "
          "seconds tune it), as one undo step. Blocks up to wait seconds (default 300). Returns the "
          "marks; make_subclips then cuts them.",
          objectSchema({{QStringLiteral("asset"), assetRefProp()},
                        {QStringLiteral("threshold"), numberProp(QStringLiteral("Scene change sensitivity"))},
                        {QStringLiteral("min_scene"), numberProp(QStringLiteral("Shortest shot, seconds"))},
                        {QStringLiteral("wait"), propWithDefault(integerProp(QStringLiteral("Seconds to block"), 0, 3600), 300)}},
                       {QStringLiteral("asset")}) }
