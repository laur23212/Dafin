# Scene Title motion expressions: engine, UI and MCP tools (K-series)

Branch `day14-mg-expressions`, on top of the K4 masks (`day14-mg-masks`), the K3 camera UI, K2 engine and K1 spec. The
format is `docs/scene-titles.md` M10. Authority order: "Dafin K1 out - scene-titles v2 (temp)" over
`Dafin_Scene_Title_Camera_Motion_Spec.md` (sections 4 and 5). Not pushed from here: the deliverable is a git bundle.

## Status (honest)
| Part | Status |
|---|---|
| Python reference `tools/scene-ref/scene_fx.py` (loader checks, dependency graph, evaluation, overshoot / bounce eases) | IMPLEMENTED, self-tested (`test_scene_fx.py`, 26 tests; the older suites still pass) |
| Golden scenes (6), values, matrices, frames 0, 13, 25, 49, `refusals.json` (64 sentences) | IMPLEMENTED (`compare.py fx check` passes on the reference, SSIM 1.0000) |
| Native evaluator and loader `core/scene/SceneFx.*` (+ `SceneMotion.*` hooks, `SceneTitle.*` eases) | NATIVE_TESTED: `tst_scenefx` checks every value (50 frames + a third of a frame) and every matrix of the 6 scenes to 1e-9 relative, and 64 refusal sentences equal to the reference's. Built with Qt 6.4.2 / GCC 13 from source here, `-ffp-contract=off` |
| Edit API `SceneFxEdit.*`, panel logic `SceneFxUi.*`, 10 edit tools + `list_scene_motion` in `SceneMotionTools.*` | NATIVE_TESTED: `tst_scenefx` (35 tests, one parity test per tool). `tst_scenemotion` (30), `tst_scenemask` (31), `tst_scenemotionui` (46) still pass |
| Painter: motion modifiers reach the pixels through `Track::at()` (no painter code changed) | IMPLEMENTED_UNTESTED: not compiled here (no Skia). Tier B native frames (`compare.py fx check --test-frames`) not run |
| `AppController` queries and undo texts, MCP catalog, dispatcher error classes | IMPLEMENTED_UNTESTED: needs the full app build; `tst_mcp` has no case for the new tools yet |
| QML `src/qml/components/scenefx/*`, the `SceneField` right-click hook, inspector section | IMPLEMENTED_UNTESTED: **never loaded**. No Qt Quick in the sandbox, so property names, icon names and bindings are unchecked |
| Screenshots `docs/screenshots/scene-fx-ui/` | **Drawn, not captured.** `tools/scene-ref/fx/ui_shots.py` draws the panels to the layout of the QML; every sentence, range and default in them is the core's real answer (`tests/tools/fxui_cli.cpp`) |
| Windows / full app build / compatibility mode | not built here. All new native code is CPU-only (no GL), so it works in compatibility mode (OpenGL < 3.3) like the rest of the scene engine |
| Creator approval | none |

## Step 0: what existed before
| Item | Verdict | Where |
|---|---|---|
| Expression system | PARTIAL: v1 files have `{"expr": "..."}` for numbers, colours and strings (a safe subset of Python syntax, evaluated once at load); the native loader has the same (`evalOrFail`). Nothing evaluates per frame, and v2 animated properties had no expressions | `tools/scene-ref/scene_core.py:137`, `src/core/scene/SceneTitle.cpp:736` |
| Property linking | MISSING for properties (only parenting of actors, M3) | none; added as `link` |
| Seeded noise (K1 / K2) | EXISTS (camera shake): `hash01`, `noise` with uint32 hash, `rateHz` knots per second | `tools/scene-ref/scene_motion.py:46`, `src/core/scene/SceneMotion.cpp:253` |
| Keyframe evaluation | EXISTS: `value(track, t)` / `Track::at(t)`, eases as Bezier segments; no eval hook, no loop or time offset | `scene_motion.py:90`, `SceneMotion.cpp:657` (now `SceneFx.cpp`) |
| Text-animator wiggle | EXISTS for **text fragments only** (a wave over absolute time, phase-shifted per fragment); not usable on actor properties | `src/core/text/animation/TextAnimator.h:64,101` |
| overshoot / bounce eases | MISSING | added in `scene_core.py` and `SceneTitle.cpp` |
| UI: "Add Motion", badges, pick whip | MISSING | added |
| MCP: `describe_scene`, `render_frame` | EXISTS (K3, K4) | kept; `describe_scene` gets a `motion` section |

## Decisions the creator should know about
1. **K1 grammar vs "JSON AST".** K1 is the authority and writes expression strings in the v1 grammar; the task text says
   "JSON-AST whitelist". Both are accepted and are the same expression: a string in a subset of the v1 grammar, or the JSON tree.
   The slider modifiers (wiggle, loop, link, time offset) are typed items, not expressions. There is **no code field** in the UI;
   formulas are written through MCP (`add_scene_expression`) and appear in the Motion section as a plain sentence.
2. **Design time.** Modifiers run in the title's design time, like keyframes. In a stretched hold a wiggle pauses.
3. **Radians.** `sin` and `cos` take radians (the expression language is a calculator; the file's own angles are degrees).
4. **Runtime non-finite fallback.** Frames and key times are checked at load and refuse the scene. A value that is not finite
   *between* those times falls back to the plain keyframe value and is counted (`FxChain::hits`), so a render never crashes.
5. **Time offset sign.** `seconds` is how far ahead the keys are read: negative = a delay. The UI says "Delay" and starts at -0.5.
6. Masks and the camera shake are not targets; actors inside a group are not targets.

## The UI (what a beginner sees)
- **Right-click a number** (camera Zoom, Pan, Dolly in the Camera section; any property from the Motion section's list) > **Add
  Motion**: Wiggle, Loop, Link to..., and under **More** Delay. Entries that cannot work are greyed out and say why
  ("Loop needs movement: key this property at two different times first."). One click adds the motion with sensible numbers
  for that property (12 px for a position, 3 degrees for a rotation, 0.04 for a size, 0.1 for opacity, 20 px for the camera).
- **Motion section** (inspector, Camera tab): a property picker, three buttons, the list of motions as plain sentences ("Position
  of title wiggles 2 times a second, up to 12 px."), each with an eye (switch off, keep) and a remove button. Picking one shows
  its **small slider panel** (wiggle: speed, amount, pattern + Shuffle; loop: repeat / back and forth / keep going; link:
  strength, shift, follow only / add to it; delay: time shift) with a plain-sentence tooltip on every control, defaults shown, and
  **Reset** (back to the defaults, the motion stays). The empty state says what to do.
- **Pick whip**: "Link to..." opens a list of every property (a vector offers its x, y, z parts). One that would make a loop or
  follow itself is greyed out and the tooltip is the loader's own reason.
- **Badge**: a field with motion shows `◆ wiggle, loop` next to its label.
- No modal dialogs. Every change is one undo step (Ctrl+Z / Ctrl+Y): the controller commits each tool's document as one project
  edit with its own undo text ("Scene wiggle added", ...). Refusals change nothing and show one sentence.

## MCP tools (every UI operation is one)
| UI | Tool | Parity test |
|---|---|---|
| Add Motion > Wiggle | `add_scene_wiggle` {target, freq_hz, amount, seed} | `toolAddSceneWiggle` |
| Add Motion > Loop | `add_scene_loop` {target, mode} | `toolAddSceneLoop` |
| Add Motion > Link / pick whip | `add_scene_link` {target, source, scale, offset, mode} | `toolAddSceneLink` |
| More > Delay | `set_scene_time_offset` {target, seconds} (0 removes) | `toolSetSceneTimeOffset` |
| (agents only) formula | `add_scene_expression` {target, expr: text or JSON tree} | `toolAddSceneExpression` |
| a slider, the eye | `set_scene_motion` {id, field, value} | `toolSetSceneMotion` |
| Shuffle | `reroll_scene_wiggle` {id} | `toolRerollSceneWiggle` |
| Reset | `reset_scene_motion` {id} | `toolResetSceneMotion` |
| the remove button, "Remove all motion" | `remove_scene_motion` {id: motion, property or actor} | `toolRemoveSceneMotion` |
| key feel (overshoot, bounce) | `set_scene_key_feel` {target, t, ease} | `toolSetSceneKeyFeel` |
| the menu, panels, badges, pick whip (read only) | `list_scene_motion` {t, target, panel, id}; `describe_scene` has the same `motion` section | `toolListSceneMotionAndDescribe` |

`describe_scene` and `render_frame` are kept. The tools extend the existing server (`McpCatalogCameraOps.inl`, `McpDispatcher.cpp`).

## Pictures
`docs/screenshots/scene-fx-ui/`: `01_add_motion_menu`, `02_loop_off_with_reason`, `03_wiggle_panel`, `04_loop_link_badges`,
`05_pickwhip`, `06_empty_state`, `07_refused_cycle`. Regenerate: build `tests/tools/fxui_cli.cpp` with the sources of `tst_scenefx`,
then `python3 -I tools/scene-ref/fx/ui_shots.py path/to/fxui_cli`. **They are drawn with PIL, not captured from the app.**

## What to do next
CI first, bring the first errors, do not guess: Skia compile (no painter change expected), QML load errors in `scenefx/*` (icon
and property names, `ThemedToolTip` inside `MenuItem`), `compare.py fx check --test-frames` on native frames, `tst_mcp` cases through the
real dispatcher for the 11 tools, real screenshots, creator approval.
