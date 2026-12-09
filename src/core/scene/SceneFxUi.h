#pragma once

// Dafin: the logic behind the "Add Motion" UI of the Scene Title and its MCP tools (docs/scene-fx-ui.md).
// Pure like SceneMotionUi: a scene document goes in, an edited document or a JSON answer comes out; no Qt Quick,
// no undo (AppController wraps each edit in one project edit). It sits on SceneFxEdit (the edit API) and the
// SceneFx evaluator and adds what the panels need: the menu entries and why one is off, the slider panels with
// their ranges, defaults and plain tooltips, per-property defaults, the badges, the pickwhip candidates, and a
// read-back of every modifier with the value it gives at a time.

#include "core/scene/SceneMotionUi.h" // ui::Outcome

namespace drift::scene::ui {

// ---- what a property is ------------------------------------------------------------------------
// {path, label ("Position"), unit ("px"), dims, ampDefault, ampMax, keyed, keys, value (now), plain}: what the panel
// needs to word and range its sliders for one property. {ok:false, error} for a path the scene cannot animate.
QJsonObject propertyInfo(const QJsonObject &doc, const QString &target, double t = 0.0, const QJsonObject &params = {});

// ---- the Add Motion menu -----------------------------------------------------------------------
// The menu of one property (right-click on it): entries[{kind, label, summary, enabled, reason, more}] for wiggle,
// loop and link, and under "More" delay (time offset), formula (expression) and the key feel. `reason` is a
// plain sentence when an entry is off ("Loop needs movement: key this property at two times first").
QJsonObject addMotionMenu(const QJsonObject &doc, const QString &target, const QJsonObject &params = {});

// The small slider panel of one kind for one property: {kind, title, sliders[{field, label, unit, min, max, step,
// default, value, tooltip}], choices[{field, label, options[{id, label, tooltip}], default}], reset}. `value` is the
// current setting when `id` names an existing modifier, the default otherwise.
QJsonObject motionPanel(const QJsonObject &doc, const QString &kind, const QString &target, const QString &id = {},
                        const QJsonObject &params = {});

// ---- editing -----------------------------------------------------------------------------------
// Adds a modifier with the property's sensible defaults, then applies `values` (freq_hz, amount, seed, mode, source,
// scale, offset, seconds, expr) on top. `kind`: wiggle, loop, link, delay, formula. info: id, target, kind.
Outcome addMotion(const QJsonObject &doc, const QString &kind, const QString &target, const QJsonObject &values = {},
                  const QJsonObject &params = {});
// Changes one setting of a modifier.
Outcome setMotion(const QJsonObject &doc, const QString &id, const QString &field, const QJsonValue &value,
                  const QJsonObject &params = {});
// "Reset" of a panel: the settings go back to the property's defaults, the modifier stays.
Outcome resetMotion(const QJsonObject &doc, const QString &id, const QJsonObject &params = {});
// A new pattern for a wiggle.
Outcome rerollMotion(const QJsonObject &doc, const QString &id, const QJsonObject &params = {});
// One-click remove: a modifier id, or a property / an actor (all of its modifiers).
Outcome removeMotion(const QJsonObject &doc, const QString &idOrTarget, const QJsonObject &params = {});
// How a move that starts at the key at `t` feels: any ease name, "overshoot" and "bounce" included.
Outcome setKeyFeel(const QJsonObject &doc, const QString &target, double t, const QString &ease, const QJsonObject &params = {});

// ---- reading -----------------------------------------------------------------------------------
// The modifiers as the panel lists them: [{id, kind, target, label (one plain sentence), enabled, settings{...},
// value (what the property gives at t), keyframeValue (without the motion), expression (JSON AST, formula
// only), warnings[]}].
QJsonArray motionRows(const QJsonObject &doc, double t = 0.0, const QJsonObject &params = {});
// {path: ["wiggle", "loop", "linked", "delay", "formula"]}: the badge next to each animated property.
QJsonObject motionBadges(const QJsonObject &doc);
// The pickwhip: every property that can be dragged onto `target` as a link source, {path, label, dims, ok, reason}.
QJsonArray pickwhipTargets(const QJsonObject &doc, const QString &target, const QJsonObject &params = {});
// Everything the panels need in one answer (also describe_scene's `motion` field): {items, badges, properties,
// feel[{path, key times, ease}]}.
QJsonObject motionState(const QJsonObject &doc, double t = 0.0, const QJsonObject &params = {});

} // namespace drift::scene::ui
