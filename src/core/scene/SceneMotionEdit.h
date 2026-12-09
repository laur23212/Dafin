#pragma once

// Dafin: the core edit operations of the Scene Title v2 motion layer, for the UI and MCP
// (docs/scene-titles.md, "Camera and motion (v2)"). Each one takes a scene document and returns
// the edited document, checked by loadScene before it is returned, so a caller never stores a
// scene that does not load. A v1 document is raised to "version": 2 by the first motion edit;
// documents that are not edited stay byte-for-byte what they were.
//
// No undo here: the document lives in the clip (SceneSource), and AppController wraps every call
// in one project edit (one undo step), as setSceneParam does.

#include <QJsonObject>
#include <QJsonValue>
#include <QPointF>
#include <QString>
#include <QStringList>

namespace drift::scene::edit {

struct Result
{
    bool ok = false;
    QJsonObject doc;
    QString error;
    QString id; // the actor an add operation created
};

// The camera presets of spec M4 (2 s by default, smoothstep): "static", "zoomIn", "dollyIn",
// "panRight", "handheld".
QStringList cameraPresets();

// Adds the scene's camera (one at most) with a preset, its moves starting at `start` design
// seconds and lasting `duration`. Fails when the scene already has a camera.
Result addCamera(const QJsonObject &doc, const QString &preset = QStringLiteral("static"), double start = 0.0,
                 double duration = 2.0, const QJsonObject &params = {});

// Adds a null (draws nothing; a parent for others) with its anchor at `anchor` design px. `id`
// empty: "null", "null2", ...
Result addNull(const QJsonObject &doc, const QPointF &anchor = QPointF(960, 540), const QString &id = {},
               const QJsonObject &params = {});

// Sets one key of an animated property of a top-level actor or the camera. `property`:
//  - camera: position, anchorWorld, rotationDeg, focalLengthPx, zoom, principalPointPx, nearPlanePx,
//    nearFadePx;
//  - others: transform.anchor, transform.position, transform.rotationDeg, transform.scale,
//    transform.opacity, depthPx.
// A constant becomes a track with this one key; a key at the same time (within 1 µs) is replaced,
// otherwise the key is inserted in time order. `ease` shapes the segment that starts at this key.
Result setKeyframe(const QJsonObject &doc, const QString &actorId, const QString &property, double t,
                   const QJsonValue &value, const QString &ease = QStringLiteral("smoothstep"),
                   const QJsonObject &params = {});
// Removes the key at `t`; the last key removed leaves its value as a constant.
Result removeKeyframe(const QJsonObject &doc, const QString &actorId, const QString &property, double t,
                      const QJsonObject &params = {});
// Sets (or, keyed or not, replaces with) a constant value.
Result setValue(const QJsonObject &doc, const QString &actorId, const QString &property, const QJsonValue &value,
                const QJsonObject &params = {});

// Parents a top-level actor or null to another (empty `parentId`: unparent, keeping its own
// transform). `offsetFrames` is parentTimeOffsetFrames.
Result setParent(const QJsonObject &doc, const QString &childId, const QString &parentId, double offsetFrames = 0.0,
                 const QJsonObject &params = {});

// The scene's shutter (motionBlur). samples 1..64, angle 0..360, phase -180..180.
Result setShutter(const QJsonObject &doc, bool enabled, double angleDeg = 180.0, double phaseDeg = 0.0,
                  int samples = 8, const QJsonObject &params = {});
// Per-actor opt-out (motionBlur false: stays sharp while the rest blurs).
Result setActorMotionBlur(const QJsonObject &doc, const QString &actorId, bool on, const QJsonObject &params = {});

// A top-level actor's depth (depthPx, constant). Positive is away from the camera.
Result setDepth(const QJsonObject &doc, const QString &actorId, double depthPx, const QJsonObject &params = {});

// "Convert to null" (spec M5): deleting a parent that has children keeps the links and the
// animation; the actor becomes a null with the same id, transform and parent.
Result convertToNull(const QJsonObject &doc, const QString &actorId, const QJsonObject &params = {});

} // namespace drift::scene::edit
