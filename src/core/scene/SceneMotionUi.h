#pragma once

// Dafin: the logic behind the Scene Title camera UI and its MCP tools (docs/scene-camera-ui.md).
// Everything here is pure: a scene document goes in, an edited document or a JSON answer comes
// out. No Qt Quick, no Skia, no undo: AppController wraps each edit in one project edit, the MCP
// dispatcher calls the same functions, and tests/tst_scenemotionui.cpp runs them headless.
//
// It sits on core/scene/SceneMotionEdit (K2's edit API) and the SceneMotion evaluator, and adds
// what the panels need that those do not have: presets on an existing camera, the Reframe maths
// (spec section 6), recording keys, retiming, the layer rows with hierarchy and warnings, parent
// refusals with reasons, "Unparent and bake", depth staging, motion-blur presets, and a read-back
// of the whole scene for describe_scene.

#include "core/scene/SceneMotionEdit.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointF>
#include <QRectF>
#include <QString>

namespace drift::scene::ui {

struct Outcome
{
    bool ok = false;
    QJsonObject doc;   // the edited document (empty when !ok)
    QString error;     // plain sentence, for the person and for the MCP caller
    QJsonObject info;  // what the edit did: warnings, shifts, key counts ...
};

// ---- camera presets ----------------------------------------------------------------------------
// One row per preset of spec M4: id (as edit::cameraPresets), label, parallax ("parallax changes" or
// "no parallax"), summary (one plain sentence), loops (handheld has no end).
QJsonArray presetInfos();

// True when the scene has its camera.
bool hasCamera(const QJsonObject &doc);
QString cameraId(const QJsonObject &doc);

// Writes the preset's move on the existing camera, starting at `start` design seconds and lasting
// `duration`, from where the camera is at `start` (so a framing you dragged is kept). `intensity`
// scales the move (1 = the spec's values: zoom +12 %, dolly 1.1x closer, pan 100 px per 1920 px of
// canvas, handheld amplitudes). It replaces the keys of the property the preset moves and leaves
// the others alone; "static" puts the camera back to its defaults. info: preset, start, end,
// warnings[] (a move that ends after the title does).
Outcome applyCameraPreset(const QJsonObject &doc, const QString &preset, double start, double duration,
                          double intensity = 1.0, const QJsonObject &params = {});

// What applying the preset would show, before it is applied (beginner error 4): the start and end
// frames as the part of the z = 0 plane the camera sees (4 corners, design px), the path of the view
// centre, the direction, the parallax label, and warnings for a move that is too far, too fast or
// too short, or that shows past the title's canvas edge (safe margins). Never an error for a
// preset that applies; {ok:false, error} when it would not.
QJsonObject presetPreview(const QJsonObject &doc, const QString &preset, double start, double duration,
                          double intensity = 1.0, const QJsonObject &params = {});

// Removes the scene's camera (the scene then draws flat again).
Outcome removeCamera(const QJsonObject &doc, const QJsonObject &params = {});

// ---- camera values, keys and recording --------------------------------------------------------
// The camera at design time t: its values (position, anchorWorld, rotationDeg, focalLengthPx, zoom,
// principalPointPx, nearPlanePx, nearFadePx, shake), which properties are animated, `recording`
// (any move property has keys: an edit at another time then makes a key) and the track keys.
QJsonObject cameraSummary(const QJsonObject &doc, double t, const QJsonObject &params = {});

// Sets one camera property at time t. key = true writes a key at t; the first key of a property
// that was constant also keeps the old value at 0 s, so the frames before it do not change. key =
// false replaces the property with the constant. `ease` shapes the segment that starts at the key.
Outcome setCameraProperty(const QJsonObject &doc, const QString &property, double t, const QJsonValue &value,
                          bool key, const QString &ease = QStringLiteral("smoothstep"),
                          const QJsonObject &params = {});

// Moves a key to another time (drag on the lane). Keeps its value and ease. Refuses a time that has
// a key already or lies before 0.
// The camera's seeded shake (the Advanced fields): `positionPx` is the sideways shake in design px (0 turns the
// shake off), `rollDeg` the roll shake, `rateHz` how fast it wobbles, `seed` which wobble (the same seed
// always shakes the same way). Constant, so no key is made. Refuses a negative amplitude and a rate outside 0.1..30.
Outcome setCameraShake(const QJsonObject &doc, int seed, double positionPx, double rollDeg, double rateHz = 7.0,
                       const QJsonObject &params = {});

// Moves every camera key at `from` (title seconds) to `to`, all properties at once, which is what dragging
// a key on the camera lane or editing Start/End does. Fails when no camera key is at `from`.
Outcome retimeCameraKeys(const QJsonObject &doc, double from, double to, const QJsonObject &params = {});

Outcome retimeKeyframe(const QJsonObject &doc, const QString &actorId, const QString &property, double from,
                       double to, const QJsonObject &params = {});

// Reframe (spec section 6): the subject is dragged by (dx, dy) screen px; position and anchorWorld
// move together by -dx*Z/(f*zoom) along camera-right and -dy*Z/(f*zoom) along camera-down, Z being
// the camera-space depth of the subject's rest-box centre (`subjectCenter`, the actor's own design
// px). The orientation stays, and the subject's depth plane follows the pointer. info: shift[3],
// depth. Fails with a sentence when the subject is behind or too near the camera.
Outcome reframeCamera(const QJsonObject &doc, double t, const QString &subjectId, const QPointF &subjectCenter,
                      double dx, double dy, bool key, const QJsonObject &params = {});
// Mouse wheel: zoom * factor (clamped 0.1 .. 20).
Outcome zoomCameraBy(const QJsonObject &doc, double t, double factor, bool key, const QJsonObject &params = {});
// The roll ring: rotationDeg[2] = degrees.
Outcome setCameraRoll(const QJsonObject &doc, double t, double degrees, bool key, const QJsonObject &params = {});
// The camera-position handle: the lens moves `deltaPx` along the view axis (positive = towards the
// look-at point: a dolly in); the anchor stays. Never past the anchor.
Outcome dollyCameraBy(const QJsonObject &doc, double t, double deltaPx, bool key, const QJsonObject &params = {});

// ---- overlays ----------------------------------------------------------------------------------
// The part of the z = 0 plane the camera sees at t: 4 {x, y} corners in design px (the canvas
// rectangle when there is no camera). Ghost frames and the safe-margin check use it.
QJsonArray visibleRegion(const QJsonObject &doc, double t, const QJsonObject &params = {});
// The view centre over [t0, t1] on the z = 0 plane: {points:[{t,x,y}], direction, parallax,
// parallaxLabel, text}. direction: right/left/up/down/in/out/none; `text` says it plainly, including
// which way the subjects slide (beginner error 2).
QJsonObject cameraPath(const QJsonObject &doc, double t0, double t1, int samples = 24,
                       const QJsonObject &params = {});
// Every camera key for the timeline lane: keys[{property, t, ease}], segments[{property, t0, t1,
// ease}], times[] (distinct, sorted), duration.
QJsonObject cameraLane(const QJsonObject &doc, const QJsonObject &params = {});

// ---- layers, nulls and parents -----------------------------------------------------------------
// The layer list, front to back (the camera first), children right under their parent. Row: id,
// kind (camera | null | actor), actorType, index (in the document's actors), indent, parent,
// parentLabel, linkIcon, offsetFrames, followsText ("follows 3 frames early/late"), local {anchor,
// position, rotationDeg, scale, opacity, depthPx} at t, depthPx, motionBlur, badges[] ("inherits
// scale", "inherits opacity"), warnings[] (a null with opacity 0 or scale outside 0.05 .. 20),
// hidden (too close to the camera; only with `restBoxes`), hiddenText.
QJsonArray layerRows(const QJsonObject &doc, double t, const QHash<QString, QRectF> &restBoxes = {},
                     const QJsonObject &params = {});

// Every actor as a possible parent of `childId`: {id, ok, reason, suggest}. A refusal is the
// loader's own (a loop, the camera) or an actor inside a group, which offers the group instead.
QJsonArray parentChoices(const QJsonObject &doc, const QString &childId, const QJsonObject &params = {});
// Parents, or unparents with an empty parent, and says why not (a plain sentence) when refused.
Outcome setParentChecked(const QJsonObject &doc, const QString &childId, const QString &parentId,
                         double offsetFrames = 0.0, const QJsonObject &params = {});

// "Unparent and bake": each frame of the whole scene duration, the child's world pose (position,
// rotation, scale, opacity) becomes its own keys, then the link is removed. info: frames, shear
// (the largest part of the pose a position/rotation/scale cannot hold, unitless; 0 for similarity
// transforms), baked[] (the properties that moved).
Outcome unparentAndBake(const QJsonObject &doc, const QString &childId, const QJsonObject &params = {});

// "Delete": removes the actor. A parent with children is converted to a null instead (the default,
// keeps the animation and the links) unless `children` is "unparent", which bakes the children first.
// A camera is removed. info.converted tells which happened.
Outcome deleteActor(const QJsonObject &doc, const QString &actorId, const QString &children = QStringLiteral("convert"),
                    const QJsonObject &params = {});

// ---- depth -------------------------------------------------------------------------------------
// Staging depths (px, editable): foreground -300, subject 0, background +900.
QJsonObject defaultDepths();
// The ruler beside the layer list: {id, depthPx, role (foreground|subject|background|custom), pos 0..1}
// for each drawn top-level actor, sorted from near to far.
QJsonArray depthRuler(const QJsonObject &doc, const QJsonObject &params = {});
// One click: `roles` {actorId: "foreground"|"subject"|"background"} (empty: the bottom-most drawn
// actor is the background, the topmost the foreground when there are three or more, the rest the
// subject) and `depths` overrides {foreground, subject, background}. Sets depthPx of every named actor.
Outcome stageDepth(const QJsonObject &doc, const QJsonObject &roles = {}, const QJsonObject &depths = {},
                   const QJsonObject &params = {});

// ---- motion blur -------------------------------------------------------------------------------
// Presets: off, crisp (90 degrees), natural (180), long (270). Quality: preview (4 samples, half size
// while editing), normal (8), high (16). Never 2 samples.
QJsonArray blurPresets();
QJsonArray blurQualities();
// {enabled, preset (off|crisp|natural|long|custom), shutterAngleDeg, shutterPhaseDeg, samples,
// quality (preview|normal|high|custom), sharpActors[]}.
QJsonObject blurState(const QJsonObject &doc);
Outcome setBlurPreset(const QJsonObject &doc, const QString &preset, const QString &quality = {},
                      double phaseDeg = 0.0, const QJsonObject &params = {});
// The sentence under the quality control: what it costs, and the compatibility-mode warning for 8
// and 16 samples (empty when there is nothing to warn about).
QString blurCostText(int samples);
QString blurCompatibilityWarning(int samples, bool compatibilityMode);

// ---- the whole scene ---------------------------------------------------------------------------
// describe_scene: canvas, duration, fps, version, camera, actors (layerRows), blur, depth ruler,
// warnings[], the validation outcome of loadScene, and, with `restBoxes`, each actor's H and
// opacity at t (the matrices.json layout of the centre sample).
QJsonObject describeScene(const QJsonObject &doc, double t, const QHash<QString, QRectF> &restBoxes = {},
                          const QJsonObject &params = {});

} // namespace drift::scene::ui
