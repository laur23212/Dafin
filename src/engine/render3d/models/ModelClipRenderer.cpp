#include "engine/render3d/models/ModelClipRenderer.h"

#include "engine/render3d/models/ModelAnimation.h"
#include "engine/render3d/models/ModelAsset.h"
#include "engine/render3d/models/ModelAutoRig.h"
#include "engine/render3d/models/ModelPoseSolver.h"
#include "engine/render3d/splats/SplatAsset.h"
#include "engine/render3d/scene/SunShadow.h"

#include <QDebug>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>

#include <list>

namespace drift::model3d {

namespace {

struct SplatCacheEntry
{
    QString path;
    qint64 mtime = 0;
    std::shared_ptr<const SplatData> data; // null: the load failed, remembered so it is not retried
    QString error;                         // why, when data is null
};

QMutex g_splatMutex;
std::list<SplatCacheEntry> g_splatCache; // most recent first

// A scene is up to ~100 MB of floats, so only a couple stay resident. Held under the lock while
// loading so concurrent workers asking for the same file parse it once. With classify set, a
// path that is not a splat returns false without being cached, and a cache hit skips the sniff
// (which can open a zip), so steady-state frames never read the file.
bool loadSplatCached(const QString &path, bool classify, std::shared_ptr<const SplatData> *out,
                     QString *error = nullptr)
{
    constexpr size_t kMaxScenes = 3;
    const QFileInfo info(path);
    const QString abs = info.absoluteFilePath();
    const qint64 mtime = info.lastModified().toMSecsSinceEpoch();

    QMutexLocker lock(&g_splatMutex);
    for (auto it = g_splatCache.begin(); it != g_splatCache.end(); ++it) {
        if (it->path == abs && it->mtime == mtime) {
            g_splatCache.splice(g_splatCache.begin(), g_splatCache, it);
            *out = it->data;
            if (error)
                *error = it->error;
            return true;
        }
    }
    if (classify && !isSplatPath(path))
        return false;
    SplatData loaded = loadSplatAsset(abs, kSplatBudget);
    const QString loadError = loaded.error;
    std::shared_ptr<const SplatData> data;
    if (loaded.error.isEmpty())
        data = std::make_shared<const SplatData>(std::move(loaded));
    else
        qWarning().noquote() << "splat load failed:" << abs << loaded.error;
    g_splatCache.push_front({abs, mtime, data, loadError});
    while (g_splatCache.size() > kMaxScenes)
        g_splatCache.pop_back();
    *out = data;
    if (error)
        *error = loadError;
    return true;
}

} // namespace

std::shared_ptr<const SplatData> loadSplatSceneCached(const QString &path, QString *error)
{
    std::shared_ptr<const SplatData> data;
    loadSplatCached(path, false, &data, error);
    return data;
}

namespace {

// The rig pose at the clip's source time `animUs`: offset first, then folded by the loop mode
// against the chosen animation's length. Null for a static file; *hidden when the loop mode hides
// the model outside its animation.
std::shared_ptr<const ModelPose> animatedPose(const ModelAsset &asset, int animation, VectorLoop loop,
                                              TimeUs startOffsetUs, TimeUs animUs, bool *hidden)
{
    *hidden = false;
    if (!asset.rig || asset.rig->animations.isEmpty())
        return nullptr;
    const int animIndex = qBound(0, animation, int(asset.rig->animations.size()) - 1);
    const TimeUs durationUs = modelAnimationDurationUs(asset, animIndex);
    TimeUs folded = 0;
    if (!foldVectorTime(animUs + startOffsetUs, durationUs, loop, &folded)) {
        *hidden = true;
        return nullptr;
    }
    return std::make_shared<ModelPose>(evaluateModelPose(*asset.rig, animIndex, usToSeconds(folded)));
}

struct RetargetEntry
{
    std::shared_ptr<const ModelAsset> from;
    std::shared_ptr<const ModelAsset> to;
    std::shared_ptr<const ModelRetarget> map;
};

QMutex g_retargetMutex;
std::list<RetargetEntry> g_retargets; // most recent first

// How an imported animation's rig maps onto this model's, worked out once per pair of assets.
std::shared_ptr<const ModelRetarget> retargetFor(const std::shared_ptr<const ModelAsset> &from,
                                                 const std::shared_ptr<const ModelAsset> &to)
{
    QMutexLocker lock(&g_retargetMutex);
    for (auto it = g_retargets.begin(); it != g_retargets.end(); ++it) {
        if (it->from == from && it->to == to) {
            g_retargets.splice(g_retargets.begin(), g_retargets, it);
            return it->map;
        }
    }
    auto map = std::make_shared<const ModelRetarget>(makeModelRetarget(*from->rig, *to->rig));
    g_retargets.push_front({from, to, map});
    while (g_retargets.size() > 8)
        g_retargets.pop_back();
    return map;
}

} // namespace

std::shared_ptr<const ModelAsset> modelClipAsset(const QString &path, const Model3dSource &source)
{
    auto asset = loadModelAssetCached(path);
    if (!asset || source.autoRig.isEmpty())
        return asset;
    auto rigged = autoRiggedAsset(asset, source.autoRig);
    return rigged ? rigged : asset;
}

bool modelClipBasePose(const std::shared_ptr<const ModelAsset> &asset, const Model3dSource &source, TimeUs animUs,
                       ModelLocalPose *base, bool *hidden)
{
    *hidden = false;
    if (!asset || !asset->rig)
        return false;
    const ModelRig &rig = *asset->rig;
    const Model3dAnimationRef *ref = source.animation >= 0 && source.animation < source.animations.size()
                                         ? &source.animations.at(source.animation)
                                         : nullptr;
    if (ref && ref->isImported()) {
        // The animation lives in another file, played on this rig by joint name.
        const auto from = loadModelAssetCached(ref->file);
        if (from && from->rig && ref->fileAnimation >= 0
            && ref->fileAnimation < from->rig->animations.size()) {
            TimeUs folded = 0;
            if (!foldVectorTime(animUs + source.startOffsetUs, ref->durationUs, source.loop, &folded)) {
                *hidden = true;
                return true;
            }
            const auto map = retargetFor(from, asset);
            const ModelAnimation &anim = from->rig->animations.at(ref->fileAnimation);
            *base = retargetModelPose(*from->rig, anim, usToSeconds(folded), rig, *map);
            // Dafin: the feet follow the source's footsteps at this rig's scale, so they plant.
            plantRetargetedFeet(*from->rig, anim, usToSeconds(folded), rig, *map, base);
            return true;
        }
        *base = sampleModelLocalPose(rig, nullptr, 0.0);
        return true;
    }
    if (rig.animations.isEmpty()) {
        *base = sampleModelLocalPose(rig, nullptr, 0.0);
        return true;
    }
    const int animIndex = qBound(0, source.animation, int(rig.animations.size()) - 1);
    TimeUs folded = 0;
    if (!foldVectorTime(animUs + source.startOffsetUs, modelAnimationDurationUs(*asset, animIndex), source.loop,
                        &folded)) {
        *hidden = true;
        return true;
    }
    *base = sampleModelLocalPose(rig, &rig.animations.at(animIndex), usToSeconds(folded));
    return true;
}

namespace {

// Dafin: the clip's own model: its animation (or rest) with the hand-made pose on top. Null when
// there is nothing to move, so a static file still draws its baked mesh.
std::shared_ptr<const ModelPose> clipPose(const std::shared_ptr<const ModelAsset> &asset, const Model3dSource &source,
                                          TimeUs animUs, bool *hidden)
{
    *hidden = false;
    if (!asset || !asset->rig)
        return nullptr;
    const ModelPoseOffsets offsets = modelPoseOffsets(*asset->rig, source.pose);
    const bool animates = !asset->rig->animations.isEmpty()
                          || (source.animation >= 0 && source.animation < source.animations.size()
                              && source.animations.at(source.animation).isImported());
    if (!animates && offsets.isEmpty())
        return nullptr;
    ModelLocalPose local;
    if (!modelClipBasePose(asset, source, animUs, &local, hidden) || *hidden)
        return nullptr;
    if (!offsets.isEmpty())
        applyModelPoseOffsets(*asset->rig, &local, offsets);
    return std::make_shared<ModelPose>(modelPoseFromLocal(*asset->rig, local));
}

} // namespace

std::shared_ptr<const ModelDrawRequest> makeDrawRequest(const RenderRequest &request)
{
    if (request.path.isEmpty())
        return nullptr;
    auto out = std::make_shared<ModelDrawRequest>();
    out->path = request.path;
    out->rect = request.rect;
    out->rotation = request.rotation;
    out->pose3d = request.pose;
    out->canvas = request.canvas;

    out->params = modelClipParamsFromSource(request.source);
    if (loadSplatCached(request.path, true, &out->splat)) {
        if (!out->splat)
            return nullptr;
        return out;
    }

    // Dafin: a model without a rig of its own draws through the one Auto-rig made for it.
    auto asset = modelClipAsset(request.path, request.source);
    if (!asset)
        return nullptr;
    out->asset = asset;

    bool hidden = false;
    out->pose = clipPose(asset, request.source, request.animUs, &hidden);
    if (hidden)
        return nullptr;

    // Dafin: a 3D scene clip's objects, each with its own file and animation on the clip's time.
    out->pxPerMetre = request.source.pxPerMetre;
    out->frame = modelClipFrame(request.rect, request.rotation, request.pose, out->params.scale,
                                out->params.scaleZ);
    for (const Model3dObject &object : request.source.objects) {
        if (object.hidden || object.path.isEmpty())
            continue;
        auto objectAsset = loadModelAssetCached(object.path);
        if (!objectAsset)
            continue;
        bool objectHidden = false;
        auto objectPose = animatedPose(*objectAsset, object.animation, object.loop, object.startOffsetUs,
                                       request.animUs, &objectHidden);
        if (objectHidden)
            continue;
        out->objects.append({object.path, std::move(objectAsset), std::move(objectPose), object});
    }
    return out;
}

int modelPieceCount(const ModelDrawRequest &request)
{
    if (!request.asset)
        return 0;
    return 1 + int(request.objects.size());
}

const ModelAsset *modelPieceAsset(const ModelDrawRequest &request, int piece)
{
    if (piece == 0)
        return request.asset.get();
    if (piece < 1 || piece > request.objects.size())
        return nullptr;
    return request.objects.at(piece - 1).asset.get();
}

const ModelPose *modelPiecePose(const ModelDrawRequest &request, int piece)
{
    if (piece == 0)
        return request.pose.get();
    if (piece < 1 || piece > request.objects.size())
        return nullptr;
    return request.objects.at(piece - 1).pose.get();
}

QString modelPiecePath(const ModelDrawRequest &request, int piece)
{
    if (piece == 0)
        return request.path;
    if (piece < 1 || piece > request.objects.size())
        return {};
    return request.objects.at(piece - 1).path;
}

QMatrix4x4 modelPieceWorld(const ModelDrawRequest &request, int piece, bool rigPath, QVector3D *aabbMinOut,
                           QVector3D *aabbMaxOut)
{
    const ModelAsset *asset = modelPieceAsset(request, piece);
    if (!asset)
        return {};
    const bool rig = rigPath && asset->rig;
    QVector3D aabbMin = rig ? asset->rig->restAabbMin : asset->aabbMin;
    QVector3D aabbMax = rig ? asset->rig->restAabbMax : asset->aabbMax;
    if (aabbMinOut)
        *aabbMinOut = aabbMin;
    if (aabbMaxOut)
        *aabbMaxOut = aabbMax;
    if (piece == 0) {
        return modelClipWorld(request.rect, request.rotation, request.pose3d, aabbMin, aabbMax, request.canvas,
                              request.params.scale, request.params.scaleZ);
    }
    return modelObjectWorld(request.frame, request.objects.at(piece - 1).object, request.pxPerMetre,
                            modelUnitsPerNormalised(*asset, rig), aabbMin, aabbMax);
}

QList<QVector3D> modelRequestCorners(const ModelDrawRequest &request, const QMatrix4x4 &prefix)
{
    QList<QVector3D> corners;
    for (int piece = 0; piece < modelPieceCount(request); ++piece) {
        const ModelAsset *asset = modelPieceAsset(request, piece);
        if (!asset)
            continue;
        QVector3D aabbMin;
        QVector3D aabbMax;
        const QMatrix4x4 world = modelPieceWorld(request, piece, asset->rig != nullptr, &aabbMin, &aabbMax);
        corners.append(worldBoxCorners(prefix * world, aabbMin, aabbMax));
    }
    return corners;
}

} // namespace drift::model3d
