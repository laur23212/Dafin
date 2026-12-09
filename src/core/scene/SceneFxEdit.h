#pragma once

// Dafin: the core edit operations of the Scene Title motion expressions (wiggle, loop, link, time offset,
// expressions, key feel), for the UI and MCP (docs/scene-titles.md M10, docs/scene-fx-ui.md). As in
// SceneMotionEdit.h each one takes a scene document and returns the edited document, checked by loadScene
// before it is returned, so a caller never stores a scene that does not load. The first edit raises a
// version 1 document to "version": 2; documents that are not edited stay byte-for-byte what they were.
//
// No undo here: the document lives in the clip and AppController wraps every call in one project edit.

#include "core/scene/SceneMotionEdit.h" // edit::Result

namespace drift::scene::edit {

// A property path as the file writes it: "title.transform.position", "camera.zoom", "bar.depthPx"; ".x/.y/.z" for one
// component of a vector. Wiggle, link and expression modifiers may target a component; loop and delay may not.

// Adds a wiggle: `amp` is a number (every component) or a list per component; `seed` < 0 picks the next free one.
Result addWiggle(const QJsonObject &doc, const QString &target, double freqHz, const QJsonValue &amp, int seed = -1,
                 const QJsonObject &params = {});
// Adds (or changes the mode of) the loop of a keyed property: "cycle", "pingpong" or "offset".
Result addLoop(const QJsonObject &doc, const QString &target, const QString &mode = QStringLiteral("cycle"),
               const QJsonObject &params = {});
// Adds a link: the property follows `source` (scaled and shifted); mode "replace" or "add" (on top of its own keys).
Result addLink(const QJsonObject &doc, const QString &target, const QString &source, double scale = 1.0, double offset = 0.0,
               const QString &mode = QStringLiteral("replace"), const QJsonObject &params = {});
// Adds an expression (the whitelist language, as a string or as the JSON AST).
Result addExpression(const QJsonObject &doc, const QString &target, const QJsonValue &expr, const QJsonObject &params = {});
// Sets (or replaces) the property's time offset in seconds; 0 removes it. The keys are read `seconds` ahead: negative starts the animation later (a delay), positive earlier.
Result setTimeOffset(const QJsonObject &doc, const QString &target, double seconds, const QJsonObject &params = {});
// Changes one field of a modifier: enabled, freqHz, amp, seed, mode, source, scale, offset, seconds, expr.
Result setMotion(const QJsonObject &doc, const QString &id, const QString &field, const QJsonValue &value,
                 const QJsonObject &params = {});
// A new wiggle seed (the next one), keeping everything else.
Result rerollWiggle(const QJsonObject &doc, const QString &id, const QJsonObject &params = {});
// Puts a modifier's numbers back to their defaults (keeps the modifier, its target and its on/off state). `ampDefault`
// is the wiggle amount the property's panel starts at (the UI layer knows it per property).
Result resetMotion(const QJsonObject &doc, const QString &id, const QJsonObject &params = {}, const QJsonValue &ampDefault = {});
// Removes one modifier (`id`), or every modifier of a property (`target`), or of an actor (`target` = its id).
Result removeMotion(const QJsonObject &doc, const QString &idOrTarget, const QJsonObject &params = {});
// Sets the feel of the segment that starts at the key at design time `t` of a keyed property: any ease name,
// including "overshoot" and "bounce".
Result setKeyEase(const QJsonObject &doc, const QString &target, double t, const QString &ease, const QJsonObject &params = {});

// The modifiers of a document, as written (empty list when there are none).
QJsonArray motionItems(const QJsonObject &doc);

} // namespace drift::scene::edit
