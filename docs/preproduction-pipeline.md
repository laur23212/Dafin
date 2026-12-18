# Idea to delivery: the pre-production pipeline (spec)

A way to make a video with an AI from the first idea: talk it through, collect references, agree a
storyboard, see it as a rough low-poly version, then produce and finish it in the same project.
Nothing made in an early phase is thrown away; it is refined in place.

| Part | Status |
|---|---|
| This spec | written (2026-12-18), not reviewed |
| Everything below | SPEC ONLY: nothing implemented |

Written against `origin/dafin-edition` at `dd072adc`. Where this spec reuses something, it names the
file or the MCP op; where it adds something, the section says so.

## 1. The idea in one paragraph

The user and an AI (Claude, ChatGPT, or Dafin's own AI Assist) work through four phases:
**Discovery**, **Previs**, **Production** and **Post**. Dafin keeps everything the phases produce
inside the project: a brief, references, a storyboard, and one **shot** per storyboard card. A shot
is an ordinary composite sequence, so the 3D world, scene camera, sun, sky, text, effects and audio
that Dafin already has all work in it. The AI edits shots through Dafin's MCP tools. The user sees
and can edit each shot as text in a **Shot Script** panel, with a live preview beside it. The AI's
*judgment* (which questions to ask, how to pitch ideas, when a phase is ready) lives in a skill,
not in the C++.

## 2. What Dafin already has (reused, not rebuilt)

| Need | Already there | Where |
|---|---|---|
| A C++ engine and editor | Qt/QML editor on the Drift engine; Skia 2D, OpenGL 3D | `src/engine/render2d`, `src/engine/render3d` |
| 3D scenes | glTF model clips, many objects per clip, rigging and animation, real size, sun and shadows, 360° sky | `docs/MCP.md` › 3D models, Building a 3D scene |
| A camera that moves | Scene camera clips with keyframes, presets, look-at, follow | `docs/MCP.md` › Scene camera |
| AI control | MCP server in the app: `catalog`, `search`, `apply` (one undo step, `atomic:true`), `inspect`, `capture`, `frames` | `src/app/mcp`, `docs/MCP.md` |
| Nested shots | Composite sequences (`make_composite`, `open_composite`) and workspaces (separate main timelines) | `Project.h` |
| Bins | Bin folders (`create_folder`, `move_asset_to_folder`) | `media` toolbox |
| Questions to the user | `ask_user` multiple choice (AI Assist only; outside agents ask in their chat); the irreversible-action dialog; protected ranges | `docs/assistant.md`, `docs/MCP.md` › Safety gates |
| Approval gates | Brief, Treatment, Style frames, Animatic, Rough cut, Fine cut, Sound, Color, Delivery | `assistant-skill/skills/production-director/SKILL.md` |
| Editing knowledge | Dafin's built-in skill with 14 owner Skills | `assistant-skill/SKILL.md` |
| A JSON format AIs write well | Scene Title format v2, with a headless renderer (`dafin --render-scene`) | `docs/scene-titles.md`, `src/app/SceneTool.h` |
| A text highlighter pattern | `QSyntaxHighlighter` subclass | `src/app/jobs/audio/SpeechScriptHighlighter.*` |

What is missing is the pre-production layer (brief, references, storyboard, phases), the link from
a storyboard card to a shot, the Shot Script panel, and the skill that runs the conversation.

## 3. Phases and gates

The gate names are the production-director's own (`glossary.md`). This spec adds one gate,
**Storyboard**, and groups the gates into four phases. The UI shows the project's phase and each
shot's phase.

| Phase | Gates (user approves) | What exists at the end |
|---|---|---|
| **Discovery** | Brief, Treatment, Style frames, **Storyboard** (new) | Brief filled in, references collected, 2–3 directions pitched and one chosen, style frames, storyboard cards with timing |
| **Previs** | Animatic | Each card is a shot with grey-box or low-poly content, camera moves and temp sound; the shots laid out on the main timeline |
| **Production** | Rough cut, Fine cut | Grey boxes swapped for real assets: textured models, footage, generated clips, recorded voice |
| **Post** | Sound, Color, Delivery | Mixed, graded, titled, captioned, exported and checked (`verify_export`) |

Rules:
- **Only the user approves a gate.** The AI asks with `request_gate_approval`, which shows a Dafin
  dialog (like the irreversible-action dialog). No MCP op can approve a gate, so a model cannot
  approve its own work.
- A gate can be reopened. Reopening Storyboard after Previs does not delete shots; it marks the
  changed cards so the user sees which shots no longer match.
- Shots move through phases on their own. One shot can be in Production while another is still in
  Previs.
- Phases are a guide, not a lock. Every normal editing tool works in every phase.

## 4. The production document

New: a `production` object saved inside the project file (a new top-level key, so older Dafin builds
ignore it and keep it unchanged: check that the loader keeps unknown keys; if it does not, that is
part of milestone M1). It is shared by every workspace.

```json
"production": {
  "version": 1,
  "phase": "discovery",
  "gates": {
    "brief":      { "state": "approved", "at": "2026-12-18T14:02:00Z", "note": "" },
    "treatment":  { "state": "open" },
    "storyboard": { "state": "pending" }
  },
  "brief": {
    "title": "Lighthouse keeper",
    "logline": "An old keeper hands the light to a girl on his last night.",
    "purpose": "short film for YouTube", "audience": "general",
    "lengthSec": 90, "aspect": "16:9", "fps": 25,
    "mustKeep": ["the storm", "the handover of the key"],
    "avoid": ["dialogue"],
    "look": "warm low-poly, cold blue night", "sound": "sea, wind, one piano theme",
    "openQuestions": ["Does the girl appear before the storm?"]
  },
  "directions": [
    { "id": "d1", "label": "Quiet", "summary": "…", "chosen": true },
    { "id": "d2", "label": "Storm-driven", "summary": "…", "chosen": false }
  ],
  "references": [
    { "id": "r1", "asset": "<asset uuid>", "role": "mood", "note": "the colour of the sky at 0:12" },
    { "id": "r2", "url": "https://…", "role": "camera", "note": "slow push-in like this" },
    { "id": "r3", "text": "The keeper never speaks.", "role": "story" }
  ],
  "storyboard": [
    { "id": "c1", "title": "Establishing", "durationSec": 6,
      "action": "Wide shot of the lighthouse at dusk, waves.",
      "camera": "slow push-in from the sea", "sound": "wind, distant gulls",
      "image": "<asset uuid>", "references": ["r1", "r2"],
      "shot": "<composite id>", "phase": "previs", "stale": false }
  ]
}
```

- `references[].role`: `mood`, `look`, `camera`, `story`, `sound`, `character`, `location`,
  `style-frame`, `other`.
- **Media references are ordinary assets.** An image or clip the user drops in goes into the bin
  folder `Production › References` and is listed here by asset id. That way packaging, relinking
  and zip projects (`docs/zip-projects.md`) already cover them. Links and plain notes are stored in
  the document only. Dafin never downloads a linked page or video (`MCP_COMPANION.md` › Limits).
- Card images are assets in `Production › Storyboard`. A card's image can be a sketch the user
  drew, a picture made by an outside tool, or, once the shot exists, a `capture` of the shot (the
  card offers "Use a frame from the shot").
- `stale` is set when a card changes after its shot was made (section 3, reopening).

## 5. Shots

A **shot** is a composite sequence made from a storyboard card. New: `card_to_shot` creates it with
the card's duration and the project's canvas, names it after the card, and puts the card's title,
action and camera notes on the composite as a note. The content is ordinary Dafin content, so
nothing new is needed to render it.

- **Previs content** comes first: primitives (boxes, planes, a figure), low-poly models from Poly
  Pizza or Meshy, a scene camera with moves, a placeholder voice from TTS, temp music. New: a
  **Clay** draw mode for model clips (one grey material, no textures, the sun's shadows kept) so a
  previs reads as previs and stays fast on small PCs. Clay is a per-shot switch, saved, off by
  default for new shots made outside this pipeline.
- **Production content** replaces previs content in the same composite, object by object
  (`set_model3d_source` already swaps a model and keeps its transform, keyframes and lights).
- **Versions.** Before a shot moves from Previs to Production, Dafin keeps a copy of the composite
  as `<shot> (previs)` so the user can compare or go back. Only one version is on the timeline.
- **Animatic.** New: `build_animatic` lays the shots on the main timeline in storyboard order (each
  shot as one composite clip). Cards without a shot are placed as their image (or a title card with
  the card's text) for the card's duration. Running it again updates the order and lengths and
  keeps edits made on the main timeline between shots (transitions, music, voice-over).

## 6. The Shot Script panel

The user asked for "the code in a window, so that people who know code can step in". This is it.

**Decision: the Shot Script is a text view of the shot, not a program.** The AI does not write C++
for each video, and v1 has no scripting language. Reasons: C++ needs a compile and can crash the
editor; a script language needs a sandbox and would duplicate the MCP tools; a declarative view can
be checked, diffed, undone and versioned, and it stays in step with the timeline and the preview
because it *is* the timeline. C++ stays the engine underneath.

### 6.1 What the user sees

A panel (dockable; part of the Pre-production workspace, section 7) with:
- the open shot's **Shot Script** as JSON, with syntax highlighting (a `QSyntaxHighlighter` like
  `SpeechScriptHighlighter`), line numbers and folding;
- the live preview beside it (the normal preview, or the 3D viewport);
- **Apply** (Ctrl+Enter) and **Revert**; errors underlined in place with the reason;
- when the AI changes the shot, the change appears as a **diff** in the panel (added lines green,
  removed red) with **Keep** and **Undo**. Undo is the normal undo of that `apply`.

Selecting a clip in the timeline or the preview scrolls the script to it, and the other way round.

### 6.2 The format

```json
{
  "format": "dafin.shot", "version": 1,
  "shot": "c1", "name": "Establishing", "durationSec": 6, "canvas": [1920, 1080], "fps": 25,
  "sun":  { "enabled": true, "azimuth": 210, "elevation": 12, "softness": 0.4 },
  "sky":  { "asset": "<uuid>" },
  "camera": { "id": "<clip uuid>",
              "keys": [ { "t": 0, "x": 960, "y": 520, "z": -2400 },
                        { "t": 6, "x": 960, "y": 540, "z": -1600, "ease": "ease" } ] },
  "clips": [
    { "id": "<clip uuid>", "name": "Lighthouse", "kind": "model3d", "track": 1,
      "start": 0, "duration": 6,
      "model": { "asset": "<uuid>", "realSize": true, "clay": true },
      "transform": { "x": 1100, "y": 700, "z": 400, "rotationY": -20 },
      "objects": [ { "name": "rock", "asset": "<uuid>", "x": -300, "y": 0, "z": 120 } ] },
    { "id": "<clip uuid>", "name": "Wind", "kind": "audio", "asset": "<uuid>",
      "start": 0, "duration": 6, "volumeDb": -12 }
  ],
  "_notShown": ["2 effects on Lighthouse", "masks on 1 clip"]
}
```

- **The script is made from the project.** C++ builds it from the composite (`ShotScript::fromSequence`)
  in a fixed key order with stable ids, so the same shot always gives the same text and a small
  change gives a small diff.
- **Editing turns into ops.** On Apply, the text is parsed and checked (schema plus the same checks
  as each op), compared with the current script, and the difference becomes a list of existing
  MCP ops (`add_model3d`, `set_transform`, `set_keyframe`, `set_sun`, `place_clip`, …) run
  as one `apply({atomic:true})`: one undo step, all or nothing.
- **v1 covers a defined set:** clip placement and timing, transforms and their keyframes, model
  clips and objects (including `clay`), the scene camera and its keys, sun, sky, text clips (text,
  style preset, In/Out animation), audio placement and volume, and effects by id and parameters.
  Anything else stays in the project untouched and is listed, read-only, in `_notShown`, so the user
  knows the script is not the whole shot. Coverage grows one area at a time.
- **Ids.** Existing clips are matched by `id`. A clip written without an `id` is new; a clip removed
  from the text is deleted (protected ranges and the irreversible-action dialog apply as usual).
- `t` values are seconds from the shot's start; `ease` uses the names the `keyframes` toolbox takes.

### 6.3 Same file for the AI

`get_shot_script({shot})` returns the same text, and `set_shot_script({shot, script, dryRun})`
applies it exactly as the panel's Apply does. With `dryRun:true` it returns the ops it would run and
the diff, without changing anything. An AI can use the Shot Script or the ordinary ops; both end in
the same `apply`.

## 7. The Pre-production workspace

New: a workspace layout (like the Motion Graphics workspace, `docs/motion-graphics-workspace.md`)
with:
- **Brief** (left): the brief fields as a form, the directions with the chosen one marked, the gate
  states with an Approve button on each.
- **References** (left, tab): a board of the reference assets, links and notes, filterable by role.
  Drag files in from the file manager or from Media.
- **Storyboard** (centre): cards in a grid or a strip, in order. Each card shows its image, title,
  duration and phase, and a mark when it is stale. Drag to reorder. Double-click opens its shot.
  Buttons: "Make shot" (`card_to_shot`), "Build animatic" (`build_animatic`).
- **Preview and Shot Script** (right).
- the normal timeline (bottom), so the animatic is edited where everything else is.

The AI chat (AI Assist) stays where it is, so the user can talk and watch the board fill in.

## 8. New MCP tools (toolbox `production`)

| Op | Effect |
|---|---|
| `get_production()` | Read-only. The whole production document |
| `set_brief({…fields})` | Only given fields change. One undo step |
| `add_direction({label, summary})`, `choose_direction({id})` | Pitched directions; choosing one does not approve the Treatment gate |
| `add_reference({asset? \| path? \| url? \| text?, role, note})` | A path is imported into `Production › References` first |
| `update_reference({id, …})`, `remove_reference({id})` | Removing a media reference does not delete the asset |
| `add_storyboard_card({title, durationSec, action, camera, sound, image?, references?, at?})` | `at` is the index; default the end |
| `update_storyboard_card({id, …})`, `move_storyboard_card({id, to})`, `remove_storyboard_card({id})` | Removing a card with a shot asks first and keeps the composite |
| `card_to_shot({card, clay?})` | Creates the shot composite (section 5). Returns its id |
| `set_shot_phase({card, phase})` | `previs` → `production` keeps the previs copy first |
| `build_animatic()` | Section 5 |
| `get_shot_script({shot})`, `set_shot_script({shot, script, dryRun?})` | Section 6.3 |
| `request_gate_approval({gate, summary})` | Shows the approval dialog. Returns `{state}` when the user answers; the AI cannot set it |
| `render_shot_preview({shot, frames?, quality?})` | A contact sheet of the shot at `draft` or `standard` quality (section 9), like `frames` |

All ops that change the document are undoable and work inside `apply`. They appear in `catalog`
and `search` like every other toolbox.

## 9. Render quality and ray tracing

The user asked whether scenes should use RTX ray tracing. **Yes, as an optional final-quality tier,
added after PBR materials, and never needed for previs.** Dafin also has to run on a 4 GB office PC
and on Linux, so ray tracing must be an extra, not a requirement.

Today model clips use Blinn-Phong on the base colour; normal, roughness and occlusion maps are
ignored (`docs/MCP.md` › 3D models). That, not the lack of ray tracing, is the biggest gap in how
models look.

| Tier | What | Runs on | Used for |
|---|---|---|---|
| **Draft** | Today's OpenGL renderer, Clay mode (section 5) | every PC | Previs, scrubbing |
| **Standard** (new, milestone M7) | glTF metallic-roughness PBR, normal and occlusion maps, image-based light from the sky panorama, the existing sun shadow map | every PC with OpenGL | Production, preview and export |
| **Ray traced** (new, milestone M8) | A path tracer: soft shadows, reflections, bounced light, area lights from the sun and sky; denoised | GPUs with hardware ray tracing (NVIDIA RTX 20 series and later, AMD RX 6000 and later, Intel Arc) | Export, and a progressive "final look" view of one frame |

Choices for the ray-traced tier, to confirm with a spike before building:
- **Vulkan ray tracing** (`VK_KHR_ray_tracing_pipeline` or `VK_KHR_ray_query`), not DXR (Windows
  only) or OptiX (NVIDIA only, and its licence has to be checked against Dafin's GPL-3.0). Vulkan
  works on all three GPU makers and on Windows and Linux. The frame is handed to the OpenGL
  compositor through external memory (`GL_EXT_memory_object`).
- **Denoiser:** Intel Open Image Denoise (Apache-2.0; CPU and GPU, NVIDIA included).
- The ray-traced tier reads the same scene as the other tiers. No shot or Shot Script field is
  specific to it; quality is an export and preview setting, plus an optional per-shot override.
- When the GPU has no ray tracing, the tier is hidden, and projects that ask for it export at
  Standard with a note in the export report.
- An interim option, if the spike shows the native tier is far off: hand a shot to Blender Cycles
  headless (glTF scene plus camera). By `MCP_COMPANION.md` that is an outside render: baked footage,
  source kept next to the project, and said plainly to the user.

## 10. What goes in Dafin and what goes in the skill

Rule: **if it must survive switching AIs, or the user must see or edit it, it goes in Dafin. If it is
about how to think, what to ask or what is good, it goes in the skill.**

| In Dafin (C++ / QML) | In the skill (markdown) |
|---|---|
| The production document and its storage | How to interview: one question at a time, multiple choice where possible, which questions in which order |
| Brief, References, Storyboard panels, the workspace | When the brief is "enough" to pitch, and when a phase is ready for its gate |
| Shots, `card_to_shot`, Clay mode, versions, `build_animatic` | How to pitch 2–3 directions (`decision-contract.md`) |
| The Shot Script format, its builder, parser and diff-to-ops | Storyboard writing: shot sizes, camera grammar, durations, coverage |
| The `production` MCP toolbox | How to block a previs fast (primitives first, which free models to look for) |
| Gate approval dialog (only the user approves) | Prompting outside image, video and 3D generators for style frames and assets, and the rules for using them (`MCP_COMPANION.md`) |
| Render tiers | Critique of each phase's result against the brief |

**The skill:** a new owner Skill, `assistant-skill/skills/pre-production-director/SKILL.md`, with
references for the interview question bank, storyboard conventions and previs blocking. Changes
around it: a row in the task table of `assistant-skill/SKILL.md` ("New video from an idea,
storyboard, previs → pre-production-director"), and the production-director's gate table points
to `request_gate_approval` and the new Storyboard gate.

**Works with every AI.** The skill is plain markdown and the tools are MCP, so:
- **Claude** (Claude Code, Claude Desktop): reads the skill; connects through Agent access.
- **ChatGPT**: the same text as project instructions; connects through MCP (`docs/MCP.md` ›
  ChatGPT).
- **AI Assist** in Dafin: uses the built-in skill as it does today.

## 11. Milestones

Each one is useful on its own. M1 and M6 can run in parallel.

| # | What | Done when |
|---|---|---|
| M1 | Production document in the project, `production` toolbox without the shot ops | An AI can run the whole Discovery phase over MCP; the document saves, reopens, packages, and survives an older build opening the project |
| M2 | Brief, References and Storyboard panels; the Pre-production workspace | The user can do Discovery by hand, and sees the AI's changes live |
| M3 | `card_to_shot`, Clay mode, versions, `build_animatic`, `render_shot_preview` | A storyboard becomes a playable animatic of grey-box shots |
| M4 | Shot Script, read-only | The panel shows any shot's script, in step with selection |
| M5 | Shot Script editing: parser, diff to ops, AI diff view, `set_shot_script` | Edits from the panel and from an AI give the same result, as one undo step, and a no-change Apply runs no ops |
| M6 | The `pre-production-director` skill and the router changes | A test conversation goes from idea to an approved storyboard without the AI skipping a gate |
| M7 | Standard tier: PBR materials, IBL from the sky | Models look like they do in a PBR glTF viewer |
| M8 | Spike, then the ray-traced tier | Spike: a decision on Vulkan RT vs the Blender interim, with numbers on an RTX card. Then: export at Ray traced, hidden on GPUs without it |

## 12. Testing

Following Dafin's status words (`NATIVE_TESTED`, `IMPLEMENTED_UNTESTED`, …):
- **Document:** round trip (save, reopen, package, unzip) keeps every field; an unknown future key is
  kept.
- **Shot Script:** for every shot in a fixture project, `fromSequence` → text → parse → diff gives no
  ops (stable text). A set of edits (move a clip, add a key, add a model, delete a clip, change the
  sun) each gives the expected op list. Bad text gives an error with a line and column, and changes
  nothing.
- **Gates:** no MCP op sets a gate to approved; `request_gate_approval` with no answer leaves it
  `pending`.
- **Animatic:** running `build_animatic` twice gives the same timeline; edits between shots survive.
- **Render tiers:** Standard compared with a reference glTF viewer on the Khronos sample models;
  Ray traced on tolerance against Standard for direct light only.

## 13. Open questions

1. Should the storyboard be per workspace (one per main timeline) or per project? This spec says per
   project.
2. Copy reference files into the project, or link them where they are? This spec imports them as
   assets, which links them like other media; zip projects copy them.
3. Card images from an outside image generator: does Dafin offer an image tool of its own later
   (the AI tab is local-only today), or always leave it to the user's AI and tools?
4. Do the four phases need their own names in the UI, or are the gate names enough?
5. OptiX licence against GPL-3.0, if the spike prefers OptiX over Vulkan.
