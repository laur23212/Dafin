# What an AI still can't do in Dafin through MCP or the CLI

Audit, 2026-12-18. Base: `origin/dafin-edition` dd072adc plus `claude/mcp-all-providers` (the
`library.*` sources and `import_url`). Read-only: nothing here is built yet.

## How this was checked
- **What agents can do:** every op in `McpCatalog*.{cpp,inl}`, which adds up to 425 ops in 26 toolboxes.
- **What the app can do:** the `Q_INVOKABLE` actions of the app's controllers. These are the functions
  the menus, panels and buttons call: 744 on `AppController` and about 900 more on 50 other controllers.
- **Matching them up:** each controller was searched for in `src/app/mcp`, and each feature in the
  catalog texts. A feature counts as covered when an op reaches it, even if the op takes a different route.
- **Downloadable tools:** the 30 add-ons in `resources/addons/default-catalog.json`, plus the market
  sources, were checked against the ops that use them.

## The short answer
Agents already reach most of the editor:
- the timeline, clips, effects and transitions
- keyframes, text, titles, 3D, the scene camera, Lottie and SVG
- audio analysis, subtitles and transcripts
- voices and sound effects, AI cutouts, depth, faces and denoise
- export, themes and shortcuts

Downloadable tools are covered too:
- `install_addon` installs models and packs.
- `market_install` installs community effects, looks and templates.
- `library.*` downloads from the panels' providers (once the patch is merged).

The gaps fall into three groups:

1. **Whole features with no op.** Motion tracking, colour looks, adjustment layers, the track mixer,
   restore/upscale, vocal separation, Short Clips, visual tagging, AI Fill, split screen, face props,
   title templates, fonts and Source Lab.
2. **The add-on lifecycle stops at install.** There is no uninstall, no install from a file, no
   update check, and no clear "the user must accept this licence" answer.
3. **No catch-all.** Anything without its own op is out of reach, even when it has a menu entry and
   shortcut id.

Some things should stay out of reach on purpose, and the app should send the user there instead:
- accepting a model's licence (OpenRAIL-M; the app already refuses unless the user accepted it in Extras)
- typing API keys or signing in to providers (`CloudProviders::setApiKey`, `OnlineAssets::connectProvider`)
- recording from the microphone

What to add for these is an op that opens the right page for the user and says why.

## Gaps, ranked
Ranked by how often an editing request needs the feature, and whether there is no workaround.
"Size" is a rough guess at the work.

### Tier 1: common requests that fail today
| # | Gap | Where it lives | What an agent can do now | Proposed ops | Size |
|---|---|---|---|---|---|
| 1 | **Catch-all action runner.** Every menu and shortcut action by id. | `AppController::triggerAction` (ids from `list_shortcuts`) | Only actions that have their own op | `run_action({id})`, plus `list_actions`, which flags ids that open a dialog and so cannot run headless | S |
| 2 | **Motion tracking.** Point and planar trackers, "follow this", motion follow, retrack, stabilize through a tracker, masks that follow a tracker. | `TrackingController` (~50 actions, no op) | Nothing. "Make the title follow the car" fails. | `add_tracker`, `track` (async + status), `list_trackers`, `set_tracker_point/region`, `attach_to_tracker` (clip, mask or effect), `follow_subject` (the motion-follow shortcut), `remove_tracker` | L |
| 3 | **Adjustment layers.** An effect over everything below it. | `AppController::addAdjustmentClip*`, `addAdjustmentTrack`, lanes | Effects only on single clips | `add_adjustment_clip({start, dur, track?, effect?})`, `move_adjustment` | S |
| 4 | **Colour grading and looks.** Grade the whole timeline, import or apply a look or LUT, the finishing stack. | `ColorController` (no op) | `add_effect color.grade` + `set_effect_param`, but only if the agent already knows the param names | `grade_clip({clip, params})`, `grade_timeline`, `list_looks`, `import_look({path})` (.cube), `apply_look`, `set_finishing` | M |
| 5 | **Track mixer.** Track volume, pan, solo, rename, height. | `AppController::setTrackVolume/Pan/Solo`, `renameTrack` | `set_track` has only muted and hidden | Add `volume`, `pan`, `solo`, `name` to `set_track` | S |
| 6 | **Add-on lifecycle.** | `AddonManager::uninstall`, `inspectAddonFile/installAddonFile`, `installUserPackage`, `updatableAddons`, `refresh` | Install and cancel only. A model whose licence was not accepted is dropped from the queue, and the agent only learns why from `list_addons`. | `uninstall_addon`, `install_addon_file({path})` (refuse unverified files unless the user allowed them in the app), `list_addon_updates`, and `install_addon` answering `{error:"terms_required", detail, open:"extras/<id>"}` | S–M |
| 7 | **Send the user to the right page.** API keys, provider sign-in, licences. | Settings > Asset Providers, Cloud providers, Extras | The agent can only describe where to go | `open_settings({page, id?})`, which focuses the page in the GUI and returns a hint when headless. The agent never types the key itself. | S |

### Tier 2: installed AI features with no op
Each of these needs an add-on that `install_addon` can already fetch. The feature behind it is
what's missing.

| # | Gap | Controller | Proposed ops | Size |
|---|---|---|---|---|
| 8 | Restore and upscale (`restore.models`) | `RestoreController` | `restore_clip({clip, model, …})` async + status/cancel, `list_restore_models` | M |
| 9 | Vocal and music separation | `VocalRemoverController` | `separate_stems({clip})` async, result placed as tracks | S–M |
| 10 | Short Clips (find highlights, make shorts) | `ShortClipsController` | `find_highlights`, `make_short_clips({picks})` | M |
| 11 | Visual media tagging (search the bin by what's in the picture) | `MediaTaggingController` | `tag_assets`, `list_assets` filter by tag | S–M |
| 12 | AI Fill (generated graphic over a region, with versions) | `AppController::commitAiFill`, `aiFillVersions` | `ai_fill({start, end, track?, source, prompt})`, `ai_fill_versions`, `switch_ai_fill_version` | M |
| 13 | Filler-word cleanup panel | `AiToolsController::findCleanup` | Mostly covered: `transcribe` keeps fillers and `cut_words` removes them. Optional `find_cleanup` / `remove_cleanup_hits` | S |

### Tier 3: creative features
| # | Gap | Where | Proposed ops | Size |
|---|---|---|---|---|
| 14 | Split screen | `AppController::applySplitScreen`, `fillSplitScreenCell`, etc. | `list_split_layouts`, `apply_split_screen`, `set_split_cell`, `set_split_border` | M |
| 15 | Face props (put on a face, import) | `addFaceProp`, `applyFaceProp`, `importFaceProps` | `list_face_props`, `add_face_prop({clip, prop})` (detect_faces already exists) | S–M |
| 16 | Title templates and `.mogrt` | `installTextTemplate`, `addTemplateTitle`, `setTemplateControl`, `MogrtTitleController` | `list_title_templates`, `add_title_template`, `set_template_control`, `install_title_template({path})` | M |
| 17 | Fonts | `googleFontInstall`, `googleFontMatch`, `importFontFile`, `removeUserFont` | `install_google_font({family})`, `import_font({path})` | S |
| 18 | Source Lab (ranges, markers, ratings, subclips, auto split) | `SourceLabController` (25 actions) | `add_range`, `add_marker`, `set_rating`, `make_subclips`, `auto_split` | M |
| 19 | Brush masks, converting a clip to a mask, mask path keys | `MaskingController` (54 actions; `set_mask` / `set_scene_mask` cover shapes only) | `add_mask({type: pen/polygon/brush, points})`, `convert_clip_to_mask`, `set_mask_path_key` | M |
| 20 | Speed-ramp presets | `applySpeedRampPreset`, `speedRampPresets` | `preset` parameter on `set_speed_curve` | S |
| 21 | Choosing a clip's audio stream | `setClipAudioStreamIndex`, `clipAudioStreams` | `audio_stream` on a clip setter | S |
| 22 | Export queue (several exports in a row) | `ExportQueue` | `queue_export`, `list_export_queue` | S |
| 23 | Style learner on/off, import/export | `StyleLearner` | `style_*` reads exist; add `style_learn({on})`, `style_import/export` | S |

Left out as not useful for an agent: audio recording, haptics, guides, asset favourites and groups,
filmstrip/waveform drawing helpers, inline text caret helpers, share sheets and gallery saves
(mobile), and diagnostics copy-to-clipboard.

## The CLI side
- **What exists.** `Dafin --headless --mcp-stdio` (or `--mcp-port`) runs the whole MCP toolset with
  no window. It builds `MarketServices` and `AddonManager`, so `library.*`, the market and add-ons
  work there too. `--mcp-stdio --mcp-instance` bridges to a running Dafin. `--render-scene` and the
  `--template-*` flags are single-purpose tools.
- **Gap: no one-shot call for scripts.** Today an MCP client is needed even for a single op.
  Proposal: `Dafin --call <op> '<json>'` and `Dafin --run ops.json`. Each would run headless (or
  through `--mcp-instance`), print the JSON reply and exit non-zero on `ok:false`. Size S–M.
- **Design rule for the new ops.** Several of the controllers above live in the GUI. Each new op must
  call core or engine code that headless also builds, or answer `{error:"needs_gui"}` rather than
  crash.
- **Not a Dafin issue.** On this PC `claude mcp add …` failed because the `claude` CLI is not on PATH.

## Suggested order (one branch and patch each, like `mcp-all-providers`)
1. **Batch A: quick and broad.** Items 1, 3, 5, 6, 7 and 20–21. This gives the most new reach per
   hour. Sonnet or Opus, Medium effort.
2. **Batch B: motion tracking.** Item 2. Opus, High: big controller, async, undo.
3. **Batch C: colour and looks.** Item 4. Opus, Medium–High.
4. **Batch D: AI add-on features.** Items 8–12. Opus, High: several async jobs.
5. **Batch E: creative.** Items 14–19, 22–23. Can be split across chats by file.
6. **Batch F: CLI.** `--call` / `--run`. Sonnet, Medium.

Every op added also needs a catalog entry, an undo flag, a `tst_mcp` test, a CHANGELOG line and a
DAFIN.md row.
