#pragma once

// Dafin: every operation of the Motion Graphics workspace as one function over a small Host interface
// (docs/motion-graphics-workspace.md). The app's MotionGraphicsController implements Host over the
// project and its timeline workspaces and calls run() for its own buttons; the MCP dispatcher calls
// the same run() with the tool's arguments. tests/tst_motiongraphics.cpp drives it with a stand-in
// Host, one parity test per tool. describe_scene and render_frame stay where they are
// (SceneMotionTools): they work on any Scene clip, the workspace's included.

#include "core/scene/MotionGraphics.h"

#include <QStringList>
#include <QVariantMap>

#include <optional>

namespace drift::scene::mg::tools {

struct ClipDoc
{
    QJsonObject doc;
    QJsonObject params;
};

struct Thumbnails
{
    QByteArray thumbPng;   // one frame (the middle of the hold), ~320 px wide
    QByteArray previewPng; // a horizontal strip of preview frames for the animated hover
    int previewFrames = 0;
};

class Host
{
public:
    virtual ~Host() = default;
    virtual AssetLibrary &library() = 0;

    // The open workspace graphic (the authoring document), if any.
    virtual bool sessionOpen() const = 0;
    virtual QJsonObject sessionDocument() const = 0;
    // The Scene clip on the main timeline the session edits; empty for a new graphic.
    virtual QString sessionOriginClip() const = 0;
    // Replaces the open graphic, as one undo step of the workspace's own history.
    virtual bool setSessionDocument(const QJsonObject &doc, const QString &undoText) = 0;
    // Opens the workspace on `doc` (closing an open one first, its changes kept on its own timeline).
    virtual QString openSession(const QJsonObject &doc, const QString &originClipId) = 0;

    // Scene clips of the project, by clip id (every timeline the "update all uses" reaches).
    virtual std::optional<ClipDoc> clipDocument(const QString &clipId) const = 0;
    virtual QStringList sceneClipIds() const = 0;
    // A new Scene clip on the main timeline: at < 0 = the playhead, track < 0 = the first free graphic
    // track. Returns the clip id, or empty with `error`.
    virtual QString addSceneClip(const QJsonObject &doc, const QJsonObject &params, double at, int track, QString *error) = 0;
    // One undo step of the main timeline.
    virtual bool replaceSceneClip(const QString &clipId, const QJsonObject &doc, const QJsonObject &params, const QString &undoText) = 0;

    // Several clips at once (update_asset_instances). The app makes one undo step per timeline they are on;
    // this default replaces them one by one. Returns how many were replaced.
    struct ClipChange
    {
        QString clipId;
        QJsonObject doc, params;
    };
    virtual int replaceSceneClips(const QList<ClipChange> &changes, const QString &undoText)
    {
        int n = 0;
        for (const ClipChange &c : changes)
            n += replaceSceneClip(c.clipId, c.doc, c.params, undoText) ? 1 : 0;
        return n;
    }

    // A picture file for an image layer: a data:image/...;base64 address (scaled down to at most 1920 px and
    // about 8 MB by the app), its size in px, or an error sentence. The default reads nothing.
    struct EncodedImage
    {
        QString dataUri, error;
        int width = 0, height = 0;
    };
    virtual EncodedImage loadImage(const QString &) const { return {{}, QStringLiteral("Pictures cannot be read here."), 0, 0}; }

    // Thumbnail and hover strip of a clip document; empty without a renderer (tests, no Skia).
    virtual Thumbnails renderThumbnails(const QJsonObject &) const { return {}; }
};

// The tool names, in catalog order.
QStringList toolNames();
// Runs one tool. Always {ok, error?} plus the tool's own fields; a wrong or missing argument is refused
// with a sentence that names it, and nothing changes.
//  create_motion_graphic {preset?, duration?, aspect?, name?}  -> {name, preset}
//  open_in_workspace     {clip}                                 -> {clip}
//  pin_property          {path, label?, unpin?, index?}         -> {id, controls}
//  save_to_media         {name?, as_new?}                       -> {assetId, revision, name, uses, justSaved}
//  insert_motion_graphic {asset, time?, track?}                 -> {clip}
//  update_asset_instances{asset}                                -> {updated}
//  add_motion_graphic_layer {kind: text | shape | image, text?, path?} -> {id}
//  describe_motion_graphic {}                                   -> the open graphic, its controls, pinnable list
QVariantMap run(Host &host, const QString &tool, const QVariantMap &args);

// How many Scene clips use the asset (any revision).
int countUses(const Host &host, const QString &assetId);
// "Apply to this clip": the open graphic goes back into the clip it came from, one main-timeline undo
// step; the clip keeps its own (non-control) param values and its length.
QVariantMap applyToClip(Host &host);

} // namespace drift::scene::mg::tools
