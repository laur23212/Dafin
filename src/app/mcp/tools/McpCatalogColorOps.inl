        // --- color: colour grading, looks and finishing for agents (McpColor.cpp over ColorController,
        // the Color panel). The grade is one color.grade effect on the clip's effect host; ops that
        // name a clip select it, because the panel grades the selected clip. ---
        ,
        { "get_grade", "color", "See a clip's colour grade and every value it can take",
          "Selects the clip and returns its grade as the Color panel shows it: {clip, label, hasGrade, "
          "gradeEnabled, params (every value, at the playhead or `at`), animatedKeys, modifiedGroups, "
          "modifiedHslBands, lookLabel, lookMissing, timelineGradeId (a whole-timeline grade over this "
          "clip), finishing:[{id, label, present, enabled, params}]}. specs (default true) adds "
          "specs:[{key, label, type: float|vec2|curve|lut, group, min, max, default}] for grade_clip "
          "and finishingSpecs for set_finishing.",
          objectSchema(mergeProps({{QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds to read animated values at"))},
                                   {QStringLiteral("specs"), boolProp(QStringLiteral("Include the value lists (default true)"))}},
                                  clipRefProps())),
          true, false, true },
        { "grade_clip", "color", "Colour-grade a clip: exposure, contrast, white balance, curves",
          "Sets grade values on the clip in one undo step (the grade is created when the clip has none). "
          "params maps keys to values; only the keys given change. Light: exposure (-4..4 stops), "
          "contrast, highlights, shadows, whites, blacks. Color: temperature, tint, saturation, vibrance. "
          "Wheels: lift / gamma / gain as [x, y] colour offsets (-1..1) and liftLuma / gammaLuma / "
          "gainLuma. Curves: curveMaster, curveR, curveG, curveB and curveHueHue / curveHueSat / "
          "curveHueLum as [{x, y}, ...] in 0..1. HSL: hsl<Band><Hue|Sat|Lum>, bands Red Orange Yellow "
          "Green Aqua Blue Purple Magenta. look (id) and lookAmount 0..1. get_grade has every range. "
          "An animated value is keyed at the playhead (or `at`). Look at the result with capture.",
          objectSchema(mergeProps({{QStringLiteral("params"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                                           {QStringLiteral("description"), QStringLiteral("Grade values, e.g. {exposure:0.3, saturation:0.8, gain:[0.05,0]}")}}},
                                   {QStringLiteral("at"), numberProp(QStringLiteral("Timeline seconds for animated values"))}},
                                  clipRefProps()),
                       {QStringLiteral("params")}) },
        { "reset_grade", "color", "Put a clip's grade, or part of it, back to neutral",
          "No groups: the whole grade goes back to defaults and its keys are removed. groups: only those "
          "sections (Light, Color, Wheels, Curves, Hue Curves, HSL, Look). hsl_band: one HSL band. One "
          "undo step; nothing happens when it is already neutral.",
          objectSchema(mergeProps({{QStringLiteral("groups"), arrayProp(stringProp(QStringLiteral("Grade group")), QStringLiteral("Sections to reset"))},
                                   {QStringLiteral("hsl_band"), stringProp(QStringLiteral("Red, Orange, Yellow, Green, Aqua, Blue, Purple or Magenta"))}},
                                  clipRefProps())) },
        { "list_looks", "color", "Find a colour look (LUT) by name or style",
          "Returns {looks:[{id, label, category, description, userInstalled, usedBy (clips in this "
          "project)}], categories}. query matches the name, category, description and tags "
          "(\"teal orange\", \"kodak\", \"noir\").",
          objectSchema({{QStringLiteral("query"), stringProp(QStringLiteral("Words to match"))},
                        {QStringLiteral("category"), stringProp(QStringLiteral("Only this category"))}}),
          true, false, true },
        { "apply_look", "color", "Give a clip a colour look (LUT), or take it off",
          "look: an id from list_looks, or \"none\" to remove it. amount 0..1 is the look's intensity. "
          "One undo step; the rest of the grade stays.",
          objectSchema(mergeProps({{QStringLiteral("look"), stringProp(QStringLiteral("Look id, or \"none\""))},
                                   {QStringLiteral("amount"), numberProp(QStringLiteral("Intensity"), 0, 1)}},
                                  clipRefProps()),
                       {QStringLiteral("look")}) },
        { "import_look", "color", "Add a .cube LUT file to the looks",
          "path: the absolute path of a .cube file on this computer (find it with your own file tools). "
          "It is copied into the look library and listed under the user's looks. name renames it. With "
          "clip, it is applied to that clip too (amount 0..1). Returns {look: {id, ...}}. The library "
          "is outside the undo history.",
          objectSchema(mergeProps({{QStringLiteral("path"), stringProp(QStringLiteral("Absolute path of the .cube file"))},
                                   {QStringLiteral("name"), stringProp(QStringLiteral("Name to show"))},
                                   {QStringLiteral("amount"), numberProp(QStringLiteral("Intensity when applied"), 0, 1)}},
                                  clipRefProps()),
                       {QStringLiteral("path")}) },
        { "rename_look", "color", "Rename an imported look",
          "Only looks the user imported (userInstalled) can be renamed. Outside the undo history.",
          objectSchema({{QStringLiteral("look"), stringProp(QStringLiteral("Look id"))},
                        {QStringLiteral("name"), stringProp(QStringLiteral("New name"))}},
                       {QStringLiteral("look"), QStringLiteral("name")}) },
        { "remove_look", "color", "Delete an imported look from the library",
          "Only imported looks. Refused while clips use it unless force (they then show Missing look). "
          "Deletes the copy in the library, not the original file; cannot be undone, so Dafin may ask the "
          "user first.",
          objectSchema({{QStringLiteral("look"), stringProp(QStringLiteral("Look id"))},
                        {QStringLiteral("force"), boolProp(QStringLiteral("Remove even if clips use it"))}},
                       {QStringLiteral("look")}),
          false, true },
        { "set_finishing", "color", "Add or tune film grain, bloom, vignette, halation",
          "effect: film_grain, bloom_glow, chromatic_aberration, stylize.vignette or halation (or its "
          "label). on:true adds it, on:false removes it; enabled switches it without removing; params "
          "sets its values (numbers, or #rrggbb for colours; get_grade's finishingSpecs lists them) in "
          "one undo step. Returns {finishing: {id, present, enabled, params}}.",
          objectSchema(mergeProps({{QStringLiteral("effect"), stringProp(QStringLiteral("Finishing effect id"))},
                                   {QStringLiteral("on"), boolProp(QStringLiteral("Add (true) or remove (false)"))},
                                   {QStringLiteral("enabled"), boolProp(QStringLiteral("Switch on or off, kept on the clip"))},
                                   {QStringLiteral("params"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                                           {QStringLiteral("description"), QStringLiteral("Values, e.g. {amount:0.4}")}}}},
                                  clipRefProps()),
                       {QStringLiteral("effect")}) },
        { "grade_timeline", "color", "Grade the whole timeline at once",
          "Finds or adds the adjustment clip that spans the whole timeline with a grade, selects it, and "
          "sets params / look / amount on it like grade_clip. Returns its grade with clip (its id, usable "
          "with every color op) and created.",
          objectSchema({{QStringLiteral("params"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")},
                                                               {QStringLiteral("description"), QStringLiteral("Grade values, as grade_clip")}}},
                        {QStringLiteral("look"), stringProp(QStringLiteral("Look id"))},
                        {QStringLiteral("amount"), numberProp(QStringLiteral("Look intensity"), 0, 1)}}) },
        { "copy_grade_to_all", "color", "Copy a clip's grade to every other clip",
          "Copies the clip's grade (and, unless finishing:false, its finishing effects) to every other "
          "video, image, composite, 3D and PDF clip, replacing their grades. One undo step. Returns "
          "{applied}.",
          objectSchema(mergeProps({{QStringLiteral("finishing"), boolProp(QStringLiteral("Copy the finishing effects too (default true)"))}},
                                  clipRefProps())) },
        { "grade_bypass", "color", "Show a clip without its grade to compare",
          "Preview only, nothing is saved: on:true hides the selected clip's grade and finishing in the "
          "preview so capture shows the original; on:false shows it again. While on, it follows the "
          "selected clip, so always turn it off after comparing.",
          objectSchema(mergeProps({{QStringLiteral("on"), boolProp(QStringLiteral("Hide the grade (default true)"))}},
                                  clipRefProps())) }
