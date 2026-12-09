#pragma once

// Dafin: the Motion Graphics workspace's core (docs/motion-graphics-workspace.md). A motion graphic is
// a Scene Title v2 document made in the workspace, saved to Media > Motion Graphics and dropped on the
// main timeline as one Scene clip. Core only (QtCore, no Qt Quick, no controller): the UI and the MCP
// tools call these same functions, so they cannot disagree, and every function has a headless test
// (tests/tst_motiongraphics.cpp).
//
// What lives where
// - The *authoring* document is what the workspace edits: plain values everywhere, so the camera,
//   mask, motion and shape panels (K3-K7) see an ordinary scene. Its `dafinMg` block (ignored by the
//   loader, like every unknown top-level key) lists the pinned controls and, once saved, the asset.
// - The *clip* document is what a Scene clip on the main timeline holds: compile() turns each pinned
//   control into an ordinary scene param, so the existing Template inspector shows exactly those
//   controls and the existing params mechanism drives them. openForEditing() goes back, writing the
//   clip's param values in as plain values.
// - A project that never used this has no `dafinMg` anywhere: nothing about it changes.

#include "core/scene/SceneMotionUi.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace drift::scene::mg {

using ui::Outcome;

// ---- new graphic ---------------------------------------------------------------------------------
// The five starter presets (built only from features Dafin already has) and "blank". Rows: {id,
// label, summary, features: [..]}; the first row is the default.
QJsonArray starterPresets();
// Aspect ratio choices: {id, label, width, height}; "16:9" (1920x1080) first, the default.
QJsonArray aspectChoices();
// Width and height of an aspect id; false for an unknown one.
bool aspectSize(const QString &aspect, int *width, int *height);
// A new authoring document from a preset ("" = the default preset). Only the duration (0.5..60 s,
// default 6) and the aspect ratio are asked. Checked by loadScene before it is returned.
Outcome newGraphic(const QString &presetId = {}, double durationSec = 6.0, const QString &aspect = QStringLiteral("16:9"),
                   const QString &name = {});

// ---- layers ---------------------------------------------------------------------------------------
// The Layers panel's "+ Add": "text" (a text layer reading `text`, default "New text") or "shape" (a
// rectangle), centred on the canvas, on top. Null and Camera use the camera tools (add_null,
// add_scene_camera). info: {id}.
Outcome addLayer(const QJsonObject &doc, const QString &kind, const QString &text = {});
// "+ Add › Image": an image layer from an encoded picture (`dataUri` = data:image/png|jpeg|webp;base64,...) of
// width x height px, fitted inside 60 % of the canvas, centred, on top. info: {id}.
Outcome addImageLayer(const QJsonObject &doc, const QString &dataUri, int width, int height);

// ---- graph editor --------------------------------------------------------------------------------
// Every animated property the key-feel tool can reach (camera properties, top-level actors'
// transform.* and depthPx), for the Pro graph editor: {target, label, keys: [{t, v, ease}],
// segments: [{t0, t1, ease, bezier: [x1, y1, x2, y2] or null, curve: [[u, e(u)] x 25]}]}. A segment's
// ease is the one of its first key; set it with set_scene_key_feel (any name or "cubic-bezier(...)").
QJsonArray keyCurves(const QJsonObject &doc);
// The ease string of a handle drag: "cubic-bezier(x1, y1, x2, y2)" with x clamped to 0..1, y to -1..2.
QString bezierEase(double x1, double y1, double x2, double y2);

// ---- pinned controls ------------------------------------------------------------------------------
// A control path names one value of the document: "<actorId>.<key>[.<key>|.<index>]..." walked from
// the actor's JSON object (e.g. "title.text", "bar.color", "title.font", "camera.zoom.keys.1.v",
// "badge.transform.scale.keys.0.v"), or "scene.speed" (how fast every keyframed move plays, 0.5..2).
//
// Every property that can be pinned, for the Pin menu and for MCP: {path, label, group, type (text |
// color | font | number | speed), value, pinned}. Text with {param} slots and key times are not offered.
QJsonArray pinnableProperties(const QJsonObject &doc);
// The pinned controls in Controls-box order: {id, path, label, type}.
QJsonArray controls(const QJsonObject &doc);
// Pins `path` (label empty: the pinnable list's label). Refused in words for an unknown or unpinnable
// path, or one already pinned. info: {id}.
Outcome pinProperty(const QJsonObject &doc, const QString &path, const QString &label = {});
// Unpins (the value stays where it is).
Outcome unpinProperty(const QJsonObject &doc, const QString &path);
// Renames a control's label, or moves it to `index` in the Controls box (index < 0: keep).
Outcome editControl(const QJsonObject &doc, const QString &path, const QString &label, int index = -1);

// ---- authoring <-> clip ----------------------------------------------------------------------------
// The clip document: each control becomes a param (default = the current value) bound where its
// value was. A document without controls comes back unchanged apart from `dafinMg`.
Outcome compile(const QJsonObject &authoringDoc);
// Back to an authoring document, with the clip's param values (`params`, may be empty) written in as
// plain values. Works on a document compile() made; any other scene comes back unchanged.
Outcome openForEditing(const QJsonObject &clipDoc, const QJsonObject &params = {});

// ---- the asset link ------------------------------------------------------------------------------
// {assetId, revision, name} of a document (empty strings / 0 when it is not from Media).
QJsonObject assetInfo(const QJsonObject &doc);
QJsonObject withAsset(const QJsonObject &doc, const QString &assetId, int revision, const QString &name);
// True when a clip document was inserted from (or saved as) this asset.
bool isInstanceOf(const QJsonObject &clipDoc, const QString &assetId);
// One use of an asset brought up to the asset's new clip document: the clip keeps the values the
// person set for controls that still exist (same id and type, still valid), drops the others.
struct InstanceUpdate
{
    QJsonObject doc;
    QJsonObject params;
};
InstanceUpdate updateInstance(const QJsonObject &newClipDoc, const QJsonObject &oldParams);

// ---- the library (Media > Motion Graphics) --------------------------------------------------------
// One folder per asset under `root`: graphic.scene.json (the clip document), meta.json, thumb.png and
// preview.png (a strip of preview frames for the animated hover; may be empty).
struct AssetEntry
{
    QString id, name, folder;
    int revision = 0;
    double duration = 0.0;
    int width = 0, height = 0;
    qint64 savedMs = 0;
    QJsonObject toJson() const;
};

class AssetLibrary
{
public:
    explicit AssetLibrary(QString root);
    QString root() const { return m_root; }
    // Newest first.
    QList<AssetEntry> list() const;
    std::optional<AssetEntry> find(const QString &id) const;
    // The clip document stored for `id`.
    std::optional<QJsonObject> load(const QString &id, QString *error = nullptr) const;
    // Saves `authoringDoc` (compiled here) as a new asset, or as the next revision of `assetId` when it
    // exists. Returns the entry; the document written carries the asset link. thumbPng / previewPng are
    // written when not empty (the app renders them; tests leave them empty).
    std::optional<AssetEntry> save(const QJsonObject &authoringDoc, const QString &name, const QString &assetId = {},
                                   const QByteArray &thumbPng = {}, const QByteArray &previewPng = {},
                                   QString *error = nullptr);
    bool rename(const QString &id, const QString &name, QString *error = nullptr);
    bool remove(const QString &id);

private:
    QString m_root;
};

} // namespace drift::scene::mg
