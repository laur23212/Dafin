#pragma once

#include "core/project/sources/Model3dSource.h"
#include "engine/render3d/models/ModelClipTransform.h"

#include <QRectF>

#include <memory>

// Resolves a Model3d clip for one instant into a value the GL thread can draw without touching
// the project: the parsed asset (so pose and vertex buffers come from one parse), the sampled
// animation pose, where the clip places the model and the light knobs. Built on the compositor
// worker; no GL here.

namespace drift {
struct ModelAsset;
struct SplatData;
struct ModelPose;
struct ModelLocalPose;
}

namespace drift::model3d {

struct RenderRequest
{
    QString path;
    Model3dSource source; // keyframes already resolved for this instant
    // The clip's source time. startOffsetUs is added here, then the result is folded by the
    // source's loop mode against the chosen animation's duration.
    TimeUs animUs = 0;
    // The clip's placement at this instant, in render-scale canvas px: see modelClipWorld.
    QRectF rect;
    double rotation = 0.0;
    ClipPose3d pose;
    QSizeF canvas; // the canvas `rect` is laid out on
};

struct ModelDrawRequest
{
    QString path;
    std::shared_ptr<const ModelAsset> asset;
    // A Gaussian splat scene instead of a mesh: exactly one of asset and splat is set. It has no
    // animation or lights, so only the params' scale applies.
    std::shared_ptr<const SplatData> splat;
    std::shared_ptr<const ModelPose> pose; // null → static (baked) draw
    ModelClipParams params;
    QRectF rect;
    double rotation = 0.0;
    ClipPose3d pose3d;
    QSizeF canvas;

    // Dafin: a 3D scene clip's other models (Model3dObject), drawn into the same target with the
    // same depth buffer and lights. `frame` is modelClipFrame for this instant.
    struct ObjectDraw
    {
        QString path;
        std::shared_ptr<const ModelAsset> asset;
        std::shared_ptr<const ModelPose> pose; // null → static
        Model3dObject object;
    };
    QList<ObjectDraw> objects;
    QMatrix4x4 frame;
    double pxPerMetre = kDefaultModelPxPerMetre;
};

// The splat scene at `path` through the renderer's cache, so the import probe and the first frame
// parse it once. Null on failure, with the reason in *error.
std::shared_ptr<const SplatData> loadSplatSceneCached(const QString &path, QString *error = nullptr);

// Dafin: the asset a model clip draws: its file, or the copy bound to the rig Auto-rig made for
// it (Model3dSource::autoRig). Null when the file cannot be loaded.
std::shared_ptr<const ModelAsset> modelClipAsset(const QString &path, const Model3dSource &source);

// Dafin: the clip's rig pose before its hand-made pose, at the clip's source time `animUs`: the
// chosen animation (the file's own, or one imported from another file and played by joint name),
// folded by the loop mode, else the rest pose. False when the asset has no rig; *hidden when the
// loop mode hides the model at this time. `source` is resolved for the instant (resolvedAt).
bool modelClipBasePose(const std::shared_ptr<const ModelAsset> &asset, const Model3dSource &source, TimeUs animUs,
                       ModelLocalPose *base, bool *hidden);

// Null when nothing should be drawn: an unloadable file, or Hide outside the animation.
std::shared_ptr<const ModelDrawRequest> makeDrawRequest(const RenderRequest &request);

// Dafin: the models a request draws, the clip's own first (0) and then its scene objects; 0 for a
// splat.
int modelPieceCount(const ModelDrawRequest &request);
// Dafin: where piece `piece` sits in the world (before any transform-layer parent or composite
// lift), drawn through the rig (`rigPath`, when its asset has one) or the baked mesh. The rest
// bounds that go with that path come back in aabbMin/aabbMax.
QMatrix4x4 modelPieceWorld(const ModelDrawRequest &request, int piece, bool rigPath,
                           QVector3D *aabbMin = nullptr, QVector3D *aabbMax = nullptr);
const ModelAsset *modelPieceAsset(const ModelDrawRequest &request, int piece);
const ModelPose *modelPiecePose(const ModelDrawRequest &request, int piece);
QString modelPiecePath(const ModelDrawRequest &request, int piece);
// Dafin: the world corners of every piece's rest box, carried through `prefix` (the layer's parent
// and lift): what the sun's shadow map is fitted around.
QList<QVector3D> modelRequestCorners(const ModelDrawRequest &request, const QMatrix4x4 &prefix);

} // namespace drift::model3d
