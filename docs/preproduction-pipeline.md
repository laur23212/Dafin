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
- **Assumed, not approved.** When the user skips a gate ("just make it"), the AI fills it with its
  own defaults and the gate is marked `assumed`, not `approved`. Assumed gates and brief fields show
  in amber, so the user can see what was guessed and fix it later.

### 3.1 The phase map

A strip across the top of the Plan layout (section 7), and a compact copy in the editor header
while a project has a production document:

```
 Discovery ─────────────── Previs ──── Production ───── Post
 ● Brief  ● Treatment      ○ Animatic   ○ Rough  ○ Fine   ○ Sound ○ Color ○ Delivery
 ◐ Style frames  ○ Storyboard
```

- ● approved, ◐ waiting for the user (`pending`), ○ not reached, amber ● assumed.
- The current phase is highlighted. Clicking a gate shows what was approved (the brief at that
  moment, the chosen direction, the storyboard) and a **Reopen** button.
- Each storyboard card carries its own small phase dot, so a mixed project (some shots in Production,
  some still in Previs) reads at a glance.
- Under the strip, one line says what happens next, in words: "Next: approve the storyboard (8
  cards, 58 s)". The same line is what the AI reads from `get_production` to know where to pick up.

### 3.2 How it unfolds for the user

An example. The user types into AI Assist (or Claude, or ChatGPT): *"make a cool video about my
bakery"*.

1. **The AI pauses before making anything** (3.3) and shows the **Phases card** in the chat:
   "A one-line idea gives a generic video. A few questions make it yours." with three buttons:
   **Plan it with me** (marked recommended; about five minutes), **Quick start** (three questions,
   then a draft), **Just make it**. The card shows a small picture of the phase map.
2. **Plan it with me** opens the Plan layout (section 7) beside the chat. The AI asks **one
   question at a time**, mostly multiple choice with a free-text option: what the video is for, who
   watches it, where it will be posted (this sets length and aspect), what must be in it, the
   feeling, the sound. Each answer appears in the **Brief** panel as it is given, so the user sees
   the brief build up and can edit any field directly.
3. **Reference folder.** Early, after the first two or three questions, the AI asks: "Do you have a
   folder with references: photos of the bakery, the logo, videos you like, sketches?" The user
   picks it (**Choose folder…**), or presses **Make one for me** and Dafin creates a folder next to
   the project with a subfolder per kind and opens it in the file manager (section 4.1). Everything
   in it appears on the References board. The AI writes a note on each ("warm morning light, flour
   in the air"), and files the user adds later appear by themselves. Links and loose files can
   still be dropped on the board. If the user has no folder and wants none (**Skip**), the AI goes
   on from what was said; the folder is asked for, never required. Approve **Brief**.
4. **Directions.** The AI pitches two or three directions as cards, each with a title, three lines and
   a style frame: "Morning ritual", "From grain to bread", "Customers' faces". The user picks one, or
   mixes ("the first, with the faces at the end"). Approve **Treatment**, then **Style frames**.
5. **Storyboard.** Cards appear one by one on the board as the AI writes them, with durations adding
   up to the target length. The user drags to reorder, edits text, deletes, asks for more ("one more
   shot of the oven"). Approve **Storyboard**.
6. **Previs.** The AI turns each card into a grey-box shot and builds the animatic. The user presses
   play and sees the whole video, rough, with temp voice and music, within minutes. Comments go on a
   card or a moment: "this one is too long", "start on the bread, not the door". Approve **Animatic**.
7. **Production.** Card by card, grey boxes become the user's footage, stock media, textured models
   or generated clips. Each card's dot turns as it is done. For a hero shot the AI may offer a
   Blender render (section 10).
8. **Post.** The normal Dafin finish: sound, colour, captions, export, `verify_export`.

At any point the user can say **"just make the rest"**: the AI finishes with its defaults and marks
the remaining gates assumed. Closing Dafin is safe: the project reopens on the phase map where it
stopped, and the AI picks up from the "Next:" line.

**Quick start** is the middle road: three questions (what for, who watches, what must be in it), then
the AI goes straight to a storyboard and an animatic, with every skipped field marked assumed. The
user can still open any phase later and do it properly.

### 3.3 When the AI steps in (Phases mode)

The AI decides, from the request, whether to offer phases. **It offers; it never blocks.** The user
always has **Just make it**.

| Request | What the AI does |
|---|---|
| An edit on existing material ("cut the pauses", "add captions", "fix the hum") | Does it. Never offers phases |
| A small creation ("a title for this clip", "a lower third") | Does it. Never offers phases |
| A new video from an idea, with most of the brief given (purpose, audience, length or platform, content, look) | Offers **Quick start** for the gaps, or starts the storyboard if nothing important is missing |
| A new video from an idea, with little given ("a cool video about my bakery", "make something epic") | Shows the Phases card before making anything |
| The user already chose **Just make it** for this project | Does not ask again. It may say once, at the end, which fields it assumed |

What counts as "little given": three or more of the brief's core fields missing (purpose, audience,
length or platform, what must be in it, look, sound), no media from the user, and mostly generic
words ("cool", "nice", "epic", "about X"). The skill holds this rule and the examples; Dafin only
supplies the card, the setting and the assumed state.

Rules:
- At most **one** Phases card per project. After **Just make it** or **Not now**, the AI does not
  ask again unless the user opens the phase map or asks to plan.
- The card says *why* in one line, in plain words, and never lectures.
- A setting in **Settings › AI & Cloud**: "Plan new videos with me first": **Only when the idea is
  vague** (default), **Always**, **Never**. The AI respects it; `offer_phases` returns `disabled` when
  it is **Never**.
- An outside AI that has no card UI (Claude Code, ChatGPT) asks the same question in its own chat.
  The skill gives it the same wording and the same three choices.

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

### 4.1 The reference folder

One folder on disk that holds the project's references. The AI asks for it early (section 3.2), so it
has one place to look instead of collecting files one by one, and the user can keep adding to it
from the file manager, a phone sync folder or a download folder without opening Dafin.

```json
"referenceFolder": { "path": "D:/Bakery ad/References", "createdByDafin": true, "watch": true }
```

- **The user chooses it.** **Choose folder…** opens the system folder picker; dragging a folder
  onto the References board does the same. The AI can ask for a folder (`request_reference_folder`,
  which opens the picker) but can never set a path itself, so it cannot point Dafin at a folder the
  user did not pick.
- **Make one for me.** Dafin creates `<project folder>/<project name> References/` with the
  subfolders `mood`, `look`, `camera`, `characters`, `locations`, `sound`, `style-frames` and `other`,
  and opens it in the file manager. A subfolder's name sets the role of the files in it (section 4,
  `role`); files at the top level, or in a folder with another name, get `other`, and the AI suggests
  a role.
- **What is read:** images, video, audio, PDF (as PDF clips do), `.glb` / `.gltf` models, and `.txt` /
  `.md` notes (read as text references). Other files are listed as "not used" and left alone.
- **Linked, not copied.** Each file is imported as an asset into `Production › References`, linked
  where it is, so packaging, relinking and zip projects cover it like other media. Dafin never moves,
  renames or deletes a file in the folder.
- **Watched.** While the project is open, Dafin watches the folder (`QFileSystemWatcher`, plus a
  rescan when the project opens). A new file appears on the board marked **New** until the AI or the
  user has noted it. A file that disappears is marked **Missing**; its reference and notes stay.
- **What the AI can see.** Names, roles, sizes, durations and the user's notes always. The pictures
  themselves only when **Allow the assistant to see frames** is on (`docs/assistant.md`); otherwise
  the AI says it worked from names and notes only.
- **The one folder an agent may list.** Dafin's MCP has no directory listing on purpose
  (`docs/MCP.md` › Conventions, Media import). `list_reference_folder` is a scoped exception: it lists
  only the folder the user chose, never a parent or a sibling.
- **Asked for, never required.** The AI always asks for a folder, and says why in one line ("References
  help me understand your idea: your place, your logo, videos you like"). If the user skips, the AI
  carries on from the conversation alone, and the brief shows *References: none yet*. It may remind
  once more, at the moment references help most (just before pitching directions), and then not
  again. References can still be dropped on the board, linked or written as notes at any time.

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

A panel (dockable; part of the Plan layout, section 7) with:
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

## 7. The Plan layout

New: a panel layout, switched with a **Plan / Edit** switch in the editor header next to the compact
phase map (like the Motion Graphics workspace, `docs/motion-graphics-workspace.md`). It is a layout,
not a separate timeline: the header's **Workspace** menu still switches the project's timelines, and
Plan and Edit always show the same project and the same timeline, so the user can go back and forth
at any time. Choosing **Plan it with me** on the Phases card switches to Plan. The layout has:
- **Phase map** (top): the full strip of section 3.1, with the "Next:" line and its one button.
- **Brief** (left): the brief fields as a form, the directions with the chosen one marked, the gate
  states with an Approve button on each.
- **References** (left, tab): a board of the reference folder's files (section 4.1), links and notes,
  filterable by role, with New and Missing marks. **Choose folder…**, **Make one for me** and **Open
  folder** at the top. Drag files in from the file manager or from Media.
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
| `request_reference_folder({reason})` | Shows a card in AI Assist with **Choose folder…** and **Make one for me**. Returns `{path, created}` once the user picks or makes one, or `declined`. The AI cannot pass a path |
| `list_reference_folder({new?})` | Read-only. The chosen folder's files: `{path, role, kind, status}` with `status` `new`, `noted`, `missing` or `not_used`. `new:true` lists only new files. Never lists outside the folder |
| `add_reference({asset? \| path? \| url? \| text?, role, note})` | A path is imported into `Production › References` first |
| `update_reference({id, …})`, `remove_reference({id})` | Removing a media reference does not delete the asset |
| `add_storyboard_card({title, durationSec, action, camera, sound, image?, references?, at?})` | `at` is the index; default the end |
| `update_storyboard_card({id, …})`, `move_storyboard_card({id, to})`, `remove_storyboard_card({id})` | Removing a card with a shot asks first and keeps the composite |
| `card_to_shot({card, clay?})` | Creates the shot composite (section 5). Returns its id |
| `set_shot_phase({card, phase})` | `previs` → `production` keeps the previs copy first |
| `build_animatic()` | Section 5 |
| `get_shot_script({shot})`, `set_shot_script({shot, script, dryRun?})` | Section 6.3 |
| `request_gate_approval({gate, summary})` | Shows the approval dialog. Returns `{state}` when the user answers; the AI cannot set it |
| `offer_phases({reason, choices?})` | Shows the Phases card (section 3.3) in AI Assist. Returns `{choice}` (`plan`, `quick`, `just_make_it` or `not_now`), or `disabled` when the setting is Never, or `already_answered` when this project was asked before |
| `assume_gate({gate, note})` | Marks a gate `assumed` after the user chose Just make it or Quick start. It can never set `approved` |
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
- Until the native tier exists, the **Blender bridge** (section 10) gives ray-traced shots through
  Blender's Cycles renderer. Those are baked footage, so the native tier stays the goal: it keeps
  shots editable and needs no second program.

## 10. Blender bridge (optional)

Blender is free (GPL), runs on Windows and Linux, and does what Dafin's 3D cannot do yet. The bridge
lets Dafin find or install Blender when the user agrees, check that it works, and give the AI a few
fixed Blender operations. Dafin works fully without it.

| Blender adds | Why it matters here |
|---|---|
| Cycles, a ray tracer that uses the GPU (OptiX on RTX, HIP on AMD, oneAPI on Intel Arc) | Ray-traced hero shots now, before section 9's native tier |
| Import of `.blend`, `.fbx`, `.obj`, `.stl`, `.usd` and more | Models Dafin cannot open become `.glb` it can |
| Mesh clean-up: decimate, fix normals, bake textures | Heavy downloaded or generated models get light enough for the timeline |
| Full modelling, sculpting and rigging | A user who knows Blender can hand-edit a shot's 3D and send it back |

### 10.1 Finding Blender

Dafin looks for an existing Blender before it offers to install one: the folder Dafin installed it
in, `Program Files\Blender Foundation\*`, a Steam library (`steamapps/common/Blender`), `PATH`, and on
Linux `/usr/bin`, Flatpak (`org.blender.Blender`) and Snap. **Locate…** lets the user pick
`blender.exe` (or `blender`) by hand. Dafin runs `blender --version` to read the version and refuses
one older than the oldest version its scripts are tested on (kept in the manifest, 10.2).

**Already installed means no install.** Dafin checks before it offers anything, so the user is never
asked to install a Blender they already have:

| What Dafin finds | What it shows |
|---|---|
| A Blender new enough | **Use this Blender** (path and version). No Install button |
| Several | The newest one new enough, chosen for them; the others listed, and the user can switch |
| Only one that is too old | Its version and why it is too old, then **Install Dafin's copy alongside**: a separate portable copy in its own folder. The user's Blender is not touched, updated or removed |
| None | **Install Blender** (10.2) and **Locate…** |

- A copy Dafin installed has a marker file (`dafin-blender.json`: version, hash, date) in its folder,
  so Dafin recognises its own copy and never downloads it again.
- The search runs again right before a download starts, so a Blender installed in the meantime is
  used instead.
- Because Dafin uses the portable archive and never runs Blender's installer, there is no "already
  installed" conflict with a system Blender: the two live in different folders.
- A download that stops part-way (closed app, lost network) is resumed or cleaned up the next time,
  never left half-unpacked and treated as installed.
- The search is cheap (paths and one `--version` call) and runs when the Blender entry or the AI's
  card opens, not at every start-up.

The bridge lives in a new **Blender** entry under the AI tab's **Extras** (next to Local AI), with
the state: not found, found (version, path), installing, ready.

### 10.2 Installing it (only when the user clicks)

The user asked for Dafin to install and set up Blender itself. It does, the way it installs local AI
models (`docs/local-ai.md`):

1. **Install Blender** shows what will happen before anything is downloaded: the source
   (`download.blender.org`), the version, the download size (about 350 MB), the space it needs and
   the licence (GPL-3.0).
2. **Where should Blender be installed?**, the same dialog as Local AI
   (`LocalAiInstallLocationDialog.qml`): Dafin's folder, or a folder the user picks. Free space is
   checked first.
3. Dafin downloads Blender's **portable archive** (Windows `.zip`, Linux `.tar.xz`), not the system
   installer, so it needs no administrator rights and writes nothing to the registry or system
   folders.
4. The file is checked against the **SHA-256 in Dafin's manifest** (`resources/blender/manifest.json`:
   version, URL and hash for each platform), and must also match the `.sha256` Blender publishes for
   the release. A mismatch deletes the file and installs nothing. Dafin installs only the version
   in its manifest, which is updated with Dafin releases after the bridge's scripts pass on it.
5. **Remove** deletes a Blender that Dafin installed. A Blender the user installed is never removed
   or changed.

The AI cannot start an install. It can only show the suggestion card (10.4, `suggest_blender`); the
user presses Install. This matches `MCP_COMPANION.md` ("do not install packages or skills for the
user"): the agent says what is missing and what it would add, and the user decides.

### 10.3 Setting it up

After an install or a Locate, Dafin runs a **self-test** in the background: Blender starts headless,
renders a small test frame with Cycles, and reports which GPU it can use (OptiX, CUDA, HIP, oneAPI, or
CPU only). The Extras entry then shows, for example, "Blender ready · Cycles on NVIDIA OptiX", or
what failed and what to try.

Dafin never changes the user's own Blender preferences. Every run starts Blender with
`--factory-startup` (so the user's add-ons and startup file do not run) and sets the Cycles device
inside Dafin's own script for that run.

A **guided tour** (`TourOverlay.qml`, like the existing ones) walks through it the first time: where
the Blender entry is, Install or Locate, the self-test result, and where the AI's Blender suggestions
appear. A **Set up Blender** item in the tutorial list starts it again.

### 10.4 What the AI can do with it (toolbox `blender`)

The AI gets **fixed operations, each a Python script shipped with Dafin**, run as
`blender -b --factory-startup -P <dafin script> -- <json args>` in a background job (`{job_id}`,
polled with `get_job` like `transcribe`). The AI never sends Python of its own to Blender: that
would be code running on the user's PC with their rights. An agent that has a shell can run Blender
itself under `MCP_COMPANION.md`'s rules, where the user approves each command in that agent.

| Op | Effect |
|---|---|
| `blender_status()` | Read-only. `{state, version, path, device, installedByDafin}` |
| `suggest_blender({reason})` | Shows a card in the AI tab: the reason in one line (for example "Blender would let me render this shot ray-traced"), with **Install** / **Locate** / **Not now**. After **Not now** the op returns `declined` for the rest of the session without showing the card again |
| `blender_convert_to_glb({path})` | Converts a model file to `.glb` under the app data `models/` folder and returns its path, ready for `add_model3d`. The original is never changed |
| `blender_cleanup_model({path, targetFaces?, fixNormals?, bakeTextures?})` | Writes a new, lighter `.glb`; the original is never changed |
| `blender_render_shot({shot, samples?, from?, to?})` | Exports the shot's 3D content (model clips and objects, scene camera and its keys, sun, sky) to Blender, renders it with Cycles to an image sequence with alpha, and imports it as a clip above the shot's 3D clips. The 3D clips are hidden, not deleted. The clip is marked **Baked in Blender**, with **Re-render** and **Back to live 3D** |
| `blender_open({shot})` | Opens the shot's 3D content in Blender's own window for the user to edit by hand. **Bring back** in Dafin re-imports the saved models and camera into the shot (one undo step) |

Rules:
- Only 3D content goes to Blender. Text, 2D layers, effects and audio stay in Dafin and are
  composited over or under the render as usual.
- Each render keeps its source (`.blend` and the exported scene) in `<project> Blender/<shot>/`
  next to the project, so it can be redone. The AI says plainly that the result is baked footage
  (`MCP_COMPANION.md` › Order of preference, item 3).
- Cycles shades with full PBR materials and Dafin's preview does not (section 9), so a baked shot
  looks different from the live one. That difference is the point of rendering in Blender, and the
  render's first frame is shown for approval before the full sequence runs.
- Everything runs on the user's PC. Dafin's scripts make no network calls, and nothing is uploaded.
- Community "Blender MCP" add-ons let an outside AI drive Blender's window with free Python. Dafin
  does not install or set them up. The skill mentions them only as the user's own choice, with that
  warning.

### 10.5 The skill side

- `MCP_COMPANION.md` gets a **Blender** section: when Blender is worth it (a ray-traced final shot, a
  model format Dafin cannot open, a model too heavy for the timeline, hand modelling) and when it is
  not (previs, 2D work, anything Dafin already does natively). Call `suggest_blender` at most once,
  when a real task needs it, and accept **Not now**.
- The `pre-production-director` skill offers a Blender render for hero shots in the Production phase,
  only when `blender_status` says ready, or by one `suggest_blender` card when it is not.

## 11. What goes in Dafin and what goes in the skill

Rule: **if it must survive switching AIs, or the user must see or edit it, it goes in Dafin. If it is
about how to think, what to ask or what is good, it goes in the skill.**

| In Dafin (C++ / QML) | In the skill (markdown) |
|---|---|
| The production document, the reference folder (picking, making, watching, roles from subfolders) | Asking for the reference folder early (with one reminder before directions if skipped), going on without one, noting each file, and saying when it worked from names only |
| The production document and its storage | How to interview: one question at a time, multiple choice where possible, which questions in which order |
| The Phases card, the "Plan new videos with me first" setting, the phase map, the `assumed` state | When a request is vague enough to offer phases (section 3.3), and the wording of the offer |
| Brief, References, Storyboard panels, the Plan layout | When the brief is "enough" to pitch, and when a phase is ready for its gate |
| Shots, `card_to_shot`, Clay mode, versions, `build_animatic` | How to pitch 2–3 directions (`decision-contract.md`) |
| The Shot Script format, its builder, parser and diff-to-ops | Storyboard writing: shot sizes, camera grammar, durations, coverage |
| The `production` MCP toolbox | How to block a previs fast (primitives first, which free models to look for) |
| Gate approval dialog (only the user approves) | Prompting outside image, video and 3D generators for style frames and assets, and the rules for using them (`MCP_COMPANION.md`) |
| Render tiers | Critique of each phase's result against the brief |
| Blender bridge: finding, installing, self-test, tour, the `blender` toolbox and its scripts | When Blender is worth it, and suggesting it once (`MCP_COMPANION.md` › Blender) |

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

## 12. Milestones

Each one is useful on its own. M1 and M6 can run in parallel, and so can M9 with any of M1–M5.

| # | What | Done when |
|---|---|---|
| M1 | Production document in the project, `production` toolbox without the shot ops | An AI can run the whole Discovery phase over MCP; the document saves, reopens, packages, and survives an older build opening the project |
| M2 | Brief, References and Storyboard panels; the Plan layout and its Plan / Edit switch; the reference folder (choose, make, watch); the phase map, the Phases card (`offer_phases`, `assume_gate`) and its setting | The user can do Discovery by hand, and sees the AI's changes live |
| M3 | `card_to_shot`, Clay mode, versions, `build_animatic`, `render_shot_preview` | A storyboard becomes a playable animatic of grey-box shots |
| M4 | Shot Script, read-only | The panel shows any shot's script, in step with selection |
| M5 | Shot Script editing: parser, diff to ops, AI diff view, `set_shot_script` | Edits from the panel and from an AI give the same result, as one undo step, and a no-change Apply runs no ops |
| M6 | The `pre-production-director` skill and the router changes | A test conversation goes from idea to an approved storyboard without the AI skipping a gate; a vague one-line prompt gets the Phases card, an edit request never does, and Just make it is respected |
| M7 | Standard tier: PBR materials, IBL from the sky | Models look like they do in a PBR glTF viewer |
| M8 | Spike, then the ray-traced tier | Spike: a decision on Vulkan RT vs relying on the Blender bridge, with numbers on an RTX card. Then: export at Ray traced, hidden on GPUs without it |
| M9 | Blender bridge, part 1: finding, installing, self-test, tour, `blender_status`, `suggest_blender`, `blender_convert_to_glb`, `blender_cleanup_model`, the `MCP_COMPANION.md` section | On a PC with Blender, Dafin uses it and offers no install; on one without, Install gets a working, self-tested Blender; a `.fbx` becomes a model clip |
| M10 | Blender bridge, part 2: `blender_render_shot`, Re-render / Back to live 3D, `blender_open` and Bring back | A previs shot renders ray-traced in Cycles, lands on the timeline as baked footage with its source kept, and goes back to live 3D in one click |

## 13. Testing

Following Dafin's status words (`NATIVE_TESTED`, `IMPLEMENTED_UNTESTED`, …):
- **Reference folder:** a picked folder imports its files with roles from subfolder names; a file added while the project is open shows as New; a deleted file shows as Missing and keeps its notes; Make one for me creates the subfolders; `list_reference_folder` never returns a path outside the folder; no op sets the folder without the user's pick.
- **Document:** round trip (save, reopen, package, unzip) keeps every field; an unknown future key is
  kept.
- **Shot Script:** for every shot in a fixture project, `fromSequence` → text → parse → diff gives no
  ops (stable text). A set of edits (move a clip, add a key, add a model, delete a clip, change the
  sun) each gives the expected op list. Bad text gives an error with a line and column, and changes
  nothing.
- **Phases card:** a second `offer_phases` in the same project returns `already_answered`; with the setting on Never it returns `disabled` and shows nothing; `assume_gate` on an approved gate leaves it approved.
- **Gates:** no MCP op sets a gate to approved; `request_gate_approval` with no answer leaves it
  `pending`.
- **Animatic:** running `build_animatic` twice gives the same timeline; edits between shots survive.
- **Render tiers:** Standard compared with a reference glTF viewer on the Khronos sample models;
  Ray traced on tolerance against Standard for direct light only.
- **Blender detection:** fixture folders for each case in 10.1 (none, one new enough, several, only
  one too old, Dafin's own copy with its marker, a half-finished download) give the expected state
  and buttons. With a Blender found, no code path starts a download.
- **Blender install:** a wrong hash deletes the file and installs nothing; a download stopped part-way
  is resumed or cleaned up; Remove never touches a Blender Dafin did not install.
- **Blender ops:** each shipped script runs headless on the manifest's version against fixture files
  (convert, clean up, render a two-second shot); no MCP op accepts Python text.

## 14. Open questions

1. Should the storyboard be per workspace (one per main timeline) or per project? This spec says per
   project.
2. Copy reference files into the project, or link them where they are? This spec imports them as
   assets, which links them like other media; zip projects copy them.
3. Card images from an outside image generator: does Dafin offer an image tool of its own later
   (the AI tab is local-only today), or always leave it to the user's AI and tools?
4. Do the four phases need their own names in the UI, or are the gate names enough?
5. OptiX licence against GPL-3.0, if the spike prefers OptiX over Vulkan.
6. Flatpak Dafin is sandboxed: can it start a Blender outside the sandbox (or the Blender Flatpak)
   without extra permissions, or does Linux Flatpak get Locate only?
7. Which Blender version goes in the first manifest, and how often is it moved to a newer one?
