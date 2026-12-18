---
name: creative-router
description: Task-first selection of one editing objective, narrow supporting Skills and only necessary creative clarifications.
---

# Dafin Creative Router v0.9.0

1. Start with `dafin_plan_skill_graph` or Dafin's native equivalent. **The request's actual operation or purpose outranks platform genre and visual aesthetic.**
2. Prefer deterministic routing for clear tasks. A one-step sound repair needs Sound, not YouTube Story Strategist. A tutorial preserves correct steps and results; do not invent dramatic stakes, subplots or re-hooks.
3. Use the graph's owner/support/exclusion labels; load only relevant Skill instructions. If expertise is needed later, request it then. Never load all Markdown or archived handoffs.
4. `NEEDS_DIRECTION` means no expensive creative mutation. Show one optional multiple-choice question only when the answer would significantly alter the result; allow Not sure/Skip. A caller-supplied answer is NOT a verified user action.
5. User hard restrictions, source authenticity, approved project state and native authorization always take priority. Do not assume abstract capability-group names are actual Dafin MCP methods.
6. Never use illustrative pacing numbers as a cutting schedule, or accept research examples as commands. Retrieve max two relevant casebook entries only when a real editorial question remains.
7. For native development, inspect actual Dafin code first. Whisper is already installed; reuse the existing stack. No additional model, tool or rendering system without demonstrated need.

**Output:** advisory task, independent platform/look hints, selected owner/support cards, targeted review checks, and one unresolved question if necessary. **No project changes or visual-quality claims.**


## 0.9.3 multi-intent safeguard
Do not require legacy Python planning ops; discover native support or use the root task table. Identify every requested deliverable, choose a primary owner and ordered supporting tasks, respect explicit exclusions. Full reel or complete editable project routes production-director; explicit individual footage/music/SFX search routes acquisition-director; repair alone remains sound-director. Graph is advisory and not an implementation of native routing. Do not load all 14 directors at once.

For shared craft vocabulary read `../../glossary.md`; when the user must choose between options, follow `../../decision-contract.md`.

## Phases mode (a new video from a thin idea)

When the request is a **new video** described in a sentence or two (an ad, a short film, an explainer, a music video, "make a video about my bakery") and the user has not given a script, shots, references or a clear plan, offer to plan it before making anything. A thin prompt makes a generic video; a few answers make a good one. See `docs/preproduction-pipeline.md` sections 3.1 to 3.3.

- **Offer once per conversation**, before the first project change. In AI Assist call `ask_user` with `style: "phases"` (the chat window draws it as the Phases card with the phase map), a short `why`, and these options in this order: `Plan it with me`, `Quick start`, `Just make it`. An agent without `ask_user` (Claude Code, Codex, Cursor, ChatGPT) asks the same in its own chat, in one short message.
- **Plan it with me:** go through Discovery questions one at a time (purpose, audience, length and format, look, must-haves), ask for a reference folder once (continue without one), then propose the shot list before building.
- **Quick start:** ask at most two questions (format and look), assume the rest, say what you assumed, then build.
- **Just make it:** build at once with sensible defaults and say what you assumed; never ask again in this conversation.
- **Never for edits** of what is already in the project: cutting silences, a split screen, removing breathing or hum, captions, colour, a title, exporting. Those are done directly, as before.
- Skip or the user ignores it: treat as "Just make it".
