#include "engine/render3d/models/ModelClipRenderer.h"

#include "engine/render3d/models/ModelAnimation.h"
#include "engine/render3d/models/ModelAsset.h"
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

    auto asset = loadModelAssetCached(request.path);
    if (!asset)
        return nullptr;
    out->asset = asset;

    bool hidden = false;
    out->pose = animatedPose(*asset, request.source.animation, request.source.loop, request.source.startOffsetUs,
                             request.animUs, &hidden);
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
