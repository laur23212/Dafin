#include "engine/compositor/FrameCompositor.h"

#include <atomic>
#include "core/base/ResourceBudget.h"
#include "core/base/FileStamp.h"

#include "engine/audio/analysis/AudioFrameAnalysis.h"
#include "engine/decode/probe/StillImage.h"

#include "engine/decode/interp/FlowCache.h"
#include "engine/decode/interp/FlowEstimator.h"
#include "engine/decode/interp/FlowSynth.h"
#include "engine/decode/interp/FrameBlend.h"
#include "engine/decode/interp/FrameBracket.h"
#include "engine/decode/readers/ClipReaderPool.h"
#include "engine/render3d/DepthRelief.h"
#include "engine/packages/effects/EffectCatalog.h"
#include "engine/compositor/effects/EffectProcessor.h"
#include "engine/face/tracking/FaceTrack.h"
#include "engine/compositor/GpuCompositor.h"
#include "engine/gpu/effects/GpuEffectExecutor.h"
#include "engine/compositor/layers/MaskApplier.h"
#include "engine/decode/probe/MediaProbe.h"
#include "engine/encode/proxies/ReverseProxyCache.h"
#include "engine/render2d/text/TextLayout.h"
#include "engine/compositor/layers/TransformLayer.h"
#include "engine/compositor/SourceFrameCrop.h"
#include "core/text/animation/TextAnimationPreset.h"
#include "engine/packages/transitions/TransitionCatalog.h"
#include "engine/render3d/models/ModelAsset.h"
#include "engine/render3d/models/ModelClipRenderer.h"
#include "engine/render3d/splats/SplatAsset.h"
#include "engine/render2d/vector/VectorClipRenderer.h"
#include "engine/render2d/pdf/PdfClipRenderer.h"
#include "core/project/clip/Clip.h"
#include "core/scene/SceneMotion.h"
#include "core/animation/ClipAnimation.h"
#include "core/project/media/MediaAsset.h"
#include "core/shapes/ShapePath.h"
#include "core/project/SubtitleCue.h"
#include "core/base/Time.h"
#include "core/effects/BrushReveal.h"
#include "core/edit/TimelineOps.h"
#include "core/project/Transition.h"
#ifdef DRIFT_WITH_SKIA
#include "engine/render2d/scene/ScenePainter.h"
#include "engine/render2d/shapes/SkiaShapePainter.h"
#include "engine/render2d/text/SkiaTextPainter.h"
#include "engine/render2d/skia/SkiaRuntime.h"
#endif

#include <QBrush>
#include <QColor>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QImageReader>
#include <QMutex>
#include <QPainter>
#include <QVector3D>
#include <QPainterPath>
#include <QSet>
#include <cmath>
#include <QtMath>

#include <type_traits>
#include <unordered_map>

namespace {

// RenderOptions::allowProxies for the prepare() running on this thread. Preview and export can
// composite concurrently on different threads, and the flag is needed several helpers deep, so
// it rides a thread_local rather than every helper's signature.
thread_local bool t_allowProxies = false;

struct AllowProxiesScope
{
    explicit AllowProxiesScope(bool allow) : previous(t_allowProxies) { t_allowProxies = allow; }
    ~AllowProxiesScope() { t_allowProxies = previous; }
    bool previous;
};

// Dafin: RenderOptions::brushAtRest for the prepare() running on this thread, for the same reason.
thread_local bool t_brushAtRest = false;

struct BrushAtRestScope
{
    explicit BrushAtRestScope(bool atRest) : previous(t_brushAtRest) { t_brushAtRest = atRest; }
    ~BrushAtRestScope() { t_brushAtRest = previous; }
    bool previous;
};

// Mixed into every decode stream id while a composite's timeline is being read. The pool keeps
// one cursor per stream id, so without it two instances of one composite (or one instance and
// the composite's own tab) would share a cursor for each inner clip and seek it back and forth.
thread_local quint64 t_streamSalt = 0;
// Sequences being rendered on this thread, outermost first.
thread_local QStringList t_sequenceChain;
// Nested timelines already resolved for the frame prepare() is building.
thread_local QHash<QString, std::shared_ptr<const drift::Project>> *t_nestedViews = nullptr;

constexpr int kMaxCompositeDepth = 4;
// How far ahead of the first frame a clip needs its decoder opens: covers a cold 4K software
// seek or a MediaCodec open, a few hundred ms each.
constexpr drift::TimeUs kClipLookaheadUs = 1'000'000;

quint64 streamIdFor(const QString &clipId)
{
    return ClipReaderPool::streamIdForClip(clipId) ^ t_streamSalt;
}

struct NestedScope
{
    explicit NestedScope(const drift::Clip &instance) : previousSalt(t_streamSalt)
    {
        t_streamSalt = qHashMulti(t_streamSalt, instance.id);
        t_sequenceChain.append(instance.sequenceId);
    }
    ~NestedScope()
    {
        t_streamSalt = previousSalt;
        t_sequenceChain.removeLast();
    }
    quint64 previousSalt;
};

// A track input decodes its source clip under a stream id of its own. The source track draws that
// same clip at the same instant, and sharing its cursor would seek the decoder back and forth.
struct TrackInputScope
{
    TrackInputScope() : previousSalt(t_streamSalt)
    {
        t_streamSalt = qHashMulti(t_streamSalt, QStringLiteral("track-input"));
    }
    ~TrackInputScope() { t_streamSalt = previousSalt; }
    quint64 previousSalt;
};

// The timeline a composite clip plays, or null when there is none or reading it would recurse.
const drift::Project *nestedProject(const drift::Project &parent, const drift::Clip &clip)
{
    if (clip.sequenceId.isEmpty() || !parent.hasSequence(clip.sequenceId)
        || t_sequenceChain.contains(clip.sequenceId) || t_sequenceChain.size() >= kMaxCompositeDepth)
        return nullptr;
    if (!t_nestedViews)
        return nullptr;
    auto it = t_nestedViews->constFind(clip.sequenceId);
    if (it == t_nestedViews->constEnd()) {
        it = t_nestedViews->insert(
            clip.sequenceId,
            std::make_shared<const drift::Project>(parent.sequenceView(clip.sequenceId)));
    }
    return it->get();
}

struct NestedViewsScope
{
    explicit NestedViewsScope(QHash<QString, std::shared_ptr<const drift::Project>> &views)
        : previous(t_nestedViews)
    {
        t_nestedViews = &views;
    }
    ~NestedViewsScope() { t_nestedViews = previous; }
    QHash<QString, std::shared_ptr<const drift::Project>> *previous;
};

// The source time a mask's media is read at. Deliberately the *host clip's* source time, not the
// mask adjustment's own span: a segmentation matte is traced from one clip's source range, so a
// later head-trim (which moves srcIn but not mediaSrcOffsetUs) or a speed change would otherwise
// slide the coverage off the picture. Every reader of a media mask must agree on this number, or
// the warm request and the composite read land on different frames.
//
// MaskMediaTimeBase::Adjustment is for media that is not traced from the host (a hand-placed
// matte video): it plays from the adjustment's own start, immune to the host's trim and speed.
drift::TimeUs maskMediaSourceUs(const drift::Clip &host, const drift::Mask &mask,
                                drift::TimeUs adjustmentStartUs, drift::TimeUs adjustmentSrcInUs,
                                drift::TimeUs timelineUs)
{
    // srcIn rides along because a split or head-trim moves the adjustment's start without moving
    // its offset; without it the tail would replay the matte from frame 0.
    if (mask.mediaTimeBase == drift::MaskMediaTimeBase::Adjustment)
        return qMax<drift::TimeUs>(0, timelineUs - adjustmentStartUs + adjustmentSrcInUs + mask.mediaSrcOffsetUs);
    return qMax<drift::TimeUs>(0, host.timelineToSourceUs(timelineUs) - mask.mediaSrcOffsetUs);
}

// A mask's media can be a still as easily as a video, and the two decode through different paths.
// Suffix rather than header sniffing: this is consulted per clip per frame, and a stat plus a
// header read on every one of them would cost more than the answer is worth.
bool maskMediaIsStillImage(const QString &path)
{
    // Off the shared suffix list, not QImageReader::supportedImageFormats(). Deriving it from the
    // deployed plugins meant a build without qtimageformats classified a .webp mask as *video* and
    // handed it to FFmpeg — which decoded it, so masks quietly worked on exactly the builds where
    // image clips rendered as nothing. Same answer everywhere now; decodedStillImage has its own
    // FFmpeg fallback for the formats Qt cannot take.
    static const QSet<QString> suffixes = [] {
        QSet<QString> out;
        for (const QString &suffix : drift::imageExtensions())
            out.insert(suffix.toLower());
        return out;
    }();
    const int dot = path.lastIndexOf(QLatin1Char('.'));
    if (dot < 0)
        return false;
    return suffixes.contains(path.mid(dot + 1).toLower());
}

// Length of a looping mask video. Probing opens the file, which is far too expensive to repeat per
// frame, so the answer is cached per path — keyed on mtime and size like decodedStillImage, since
// the same path can hold different media over time.
drift::TimeUs maskMediaDurationUs(const QString &path)
{
    struct Entry
    {
        qint64 mtimeMs = 0;
        qint64 fileSize = 0;
        drift::TimeUs durationUs = 0;
    };
    static QMutex mutex;
    static std::unordered_map<QString, Entry> cache;

    // Dafin: the stat is cached for a second too (drift::filestamp); it ran on every frame.
    const drift::filestamp::Stamp info = drift::filestamp::of(path);
    if (!info.exists)
        return 0;

    const QMutexLocker lock(&mutex);
    const auto it = cache.find(path);
    if (it != cache.end() && it->second.mtimeMs == info.modifiedMs
        && it->second.fileSize == info.size) {
        return it->second.durationUs;
    }

    const MediaInfo probed = MediaProbe::probe(path);
    Entry entry;
    entry.mtimeMs = info.modifiedMs;
    entry.fileSize = info.size;
    entry.durationUs = drift::TimeUs(probed.durationUs);
    cache[path] = entry;
    return entry.durationUs;
}

// maskMediaSourceUs, folded into the media's length for a looping mask video. The coverage read,
// its sidecar and the warm-up all use this, so the warm lands on the frame the read asks for.
drift::TimeUs maskMediaTimeUs(const drift::Clip &host, const drift::Mask &mask,
                              drift::TimeUs adjustmentStartUs, drift::TimeUs adjustmentSrcInUs,
                              drift::TimeUs timelineUs)
{
    drift::TimeUs mediaUs = maskMediaSourceUs(host, mask, adjustmentStartUs, adjustmentSrcInUs, timelineUs);
    if (mask.mediaLoop && !maskMediaIsStillImage(mask.mediaPath)) {
        // Wrapping needs the media's length, which only a probe knows; asking for it per frame is
        // a cache hit after the first.
        const drift::TimeUs span = maskMediaDurationUs(mask.mediaPath);
        if (span > 0)
            mediaUs = ((mediaUs % span) + span) % span;
    }
    return mediaUs;
}

// The media masks one clip's lanes contribute at `timelineUs`, with the stream id each decodes under.
template <typename Visit>
void forEachLaneMediaMask(const drift::Project &project, int trackIndex, const drift::Clip &clip,
                          drift::TimeUs timelineUs, Visit &&visit)
{
    for (const drift::LaneMask &laneMask : drift::laneMasksAt(project, trackIndex, timelineUs, clip.id)) {
        if (laneMask.mask.isMedia())
            visit(clip, laneMask.mask, streamIdFor(laneMask.adjustmentId), laneMask.adjustmentStartUs,
                  laneMask.adjustmentSrcInUs);
    }
}

// Visit every (host clip, media mask) pair that contributes at `timelineUs`, with the stream id
// the mask's media decodes under. Shared by the two collectors below and mirrored by
// buildGpuLayer, so retention, warming and the composite cannot disagree about what is read.
//
// The stream id is the *adjustment's*, not the host's: the pool keys workers by path but the
// cursor by stream id, so reusing the host's id would make the coverage fight the host's own
// media read for one cursor.
template <typename Visit>
void forEachMediaMask(const drift::Project &project, drift::TimeUs timelineUs, Visit &&visit)
{
    const QList<drift::Track> &tracks = project.tracks();
    for (int t = 0; t < tracks.size(); ++t) {
        const drift::Track &track = tracks.at(t);
        if (track.hidden)
            continue;
        // A lane's masks are gathered through the track they are nested in, where the host clips
        // that give them a source time live.
        if (track.isAdjustmentLane())
            continue;

        if (track.isAdjustment()) {
            // Standalone: it masks the canvas snapshot, so it is its own host.
            for (const drift::Clip &clip : track.clips) {
                if (clip.adjustmentKind != drift::AdjustmentKind::Mask)
                    continue;
                if (!clip.containsTime(timelineUs) || !clip.mask.isMedia())
                    continue;
                visit(clip, clip.mask, streamIdFor(clip.id), clip.timelineStart, clip.srcIn);
            }
            continue;
        }

        for (const drift::Clip &clip : track.clips) {
            if (clip.containsTime(timelineUs))
                forEachLaneMediaMask(project, t, clip, timelineUs, visit);
        }
    }
}

// An adjacent-clip transition draws both clips across a window centred on the cut, so each is on
// screen for part of it outside its own range, where containsTime says it is not.
QSet<QString> activeTransitionClipIds(const drift::Track &track, drift::TimeUs timelineUs)
{
    drift::TimeUs startUs = 0;
    drift::TimeUs endUs = 0;
    const drift::Transition *transition = drift::activeTransitionAt(track, timelineUs, startUs, endUs);
    if (!transition)
        return {};
    return {transition->fromClipId, transition->toClipId};
}

// Where the timeline first draws `clip`: its start, or earlier when a transition leads into it.
drift::TimeUs firstDrawnUs(const drift::Track &track, const drift::Clip &clip)
{
    drift::TimeUs firstUs = clip.timelineStart;
    for (const drift::Transition &transition : track.transitions) {
        drift::TimeUs startUs = 0;
        drift::TimeUs endUs = 0;
        if (transition.toClipId == clip.id && drift::transitionWindow(track, transition, startUs, endUs))
            firstUs = qMin(firstUs, startUs);
    }
    return firstUs;
}

QList<drift::Effect> resolvedClipEffects(const drift::Clip &clip, drift::TimeUs clipTimeUs);
QList<drift::Effect> laneAdjustmentEffects(const drift::Project &project, int trackIndex,
                                           drift::TimeUs timelineUs, const QString &hostClipId);

// The clip a track or trackMask param reads at `timelineUs`: the one on the named track whose range
// holds that instant, hidden tracks included. Where a transition overlaps, the outgoing clip wins.
struct TrackInput
{
    const drift::Clip *clip = nullptr;
    int trackIndex = -1;
};

// Null for an empty or unknown id, an audio or adjustment track, and a gap.
TrackInput trackInputAt(const drift::Project &project, const QString &trackId, drift::TimeUs timelineUs)
{
    if (trackId.isEmpty())
        return {};
    const QList<drift::Track> &tracks = project.tracks();
    for (int t = 0; t < tracks.size(); ++t) {
        const drift::Track &track = tracks.at(t);
        if (track.id != trackId)
            continue;
        if (track.type == drift::TrackType::Audio || track.isAdjustment())
            return {};
        TrackInput found;
        for (const drift::Clip &clip : track.clips) {
            if (clip.type == drift::ClipType::Adjustment || !clip.containsTime(timelineUs))
                continue;
            if (!found.clip || clip.timelineStart < found.clip->timelineStart)
                found = {&clip, t};
        }
        return found;
    }
    return {};
}

// One track or trackMask param on a clip's effect chain.
struct TrackParamRead
{
    QString key; // GpuLayer::trackInputs key, "<effect index>/<param key>"
    TrackInput input;
    bool mask = false;
};

QList<TrackParamRead> trackParamReads(const drift::Project &project, const QList<drift::Effect> &chain,
                                      drift::TimeUs timelineUs)
{
    QList<TrackParamRead> reads;
    for (int i = 0; i < chain.size(); ++i) {
        const drift::Effect &effect = chain.at(i);
        const EffectPresetEntry *def = effect.catalogId.isEmpty() ? nullptr : effectDefForId(effect.catalogId);
        if (!def || !def->isGpu || !def->gpu.valid)
            continue;
        for (const drift::GpuSamplerParam &sampler : def->gpu.samplerParams) {
            if (sampler.type != drift::EffectParamType::Track
                && sampler.type != drift::EffectParamType::TrackMask)
                continue;
            const QMap<QString, QVariant> params = resolvedEffectParameters(effect, *def);
            reads.append(TrackParamRead{
                QStringLiteral("%1/%2").arg(i).arg(sampler.key),
                trackInputAt(project, params.value(sampler.key).toString(), timelineUs),
                sampler.type == drift::EffectParamType::TrackMask});
        }
    }
    return reads;
}

// Every track param a plain clip on a visible track reads at `timelineUs`, with the chain
// buildGpuScene draws for it. Transition sides and adjustments carry no track inputs, so they are
// skipped as hosts too.
template <typename Visit>
void forEachTrackParamRead(const drift::Project &project, drift::TimeUs timelineUs, Visit &&visit)
{
    const QList<drift::Track> &tracks = project.tracks();
    for (int t = 0; t < tracks.size(); ++t) {
        const drift::Track &track = tracks.at(t);
        if (track.hidden || track.isAdjustment() || track.type == drift::TrackType::Audio)
            continue;

        const QSet<QString> transitionClipIds = activeTransitionClipIds(track, timelineUs);
        for (const drift::Clip &clip : track.clips) {
            if (transitionClipIds.contains(clip.id) || !clip.containsTime(timelineUs)
                || clip.type == drift::ClipType::Adjustment) {
                continue;
            }
            const QList<drift::Effect> chain =
                resolvedClipEffects(clip, timelineUs - clip.timelineStart)
                + laneAdjustmentEffects(project, t, timelineUs, clip.id);
            for (const TrackParamRead &read : trackParamReads(project, chain, timelineUs)) {
                if (read.input.clip)
                    visit(read);
            }
        }
    }
}

void collectActivePaths(const drift::Project *project, drift::TimeUs timelineUs, QSet<QString> &videoPaths,
                        QSet<QString> &audioPaths)
{
    if (!project)
        return;

    // Retained separately from clip.path: mask media has its own reader, and dropping it here
    // would tear the worker down and re-open the file every frame.
    const auto retainMask = [&](const drift::Clip &, const drift::Mask &mask, quint64, drift::TimeUs,
                                  drift::TimeUs) {
        videoPaths.insert(mask.mediaPath);
        if (!mask.mediaFgrPath.isEmpty() && !mask.invert)
            videoPaths.insert(mask.mediaFgrPath);
    };
    forEachMediaMask(*project, timelineUs, retainMask);

    forEachTrackParamRead(*project, timelineUs, [&](const TrackParamRead &read) {
        const drift::Clip &source = *read.input.clip;
        if (source.type == drift::ClipType::Video && !source.path.isEmpty())
            videoPaths.insert(drift::videoReadPath(source, t_allowProxies));
        if (read.mask)
            forEachLaneMediaMask(*project, read.input.trackIndex, source, timelineUs, retainMask);
    });

    for (const drift::Track &track : project->tracks()) {
        if (track.hidden)
            continue;

        const QSet<QString> transitionClipIds = activeTransitionClipIds(track, timelineUs);
        for (const drift::Clip &clip : track.clips) {
            if (!clip.containsTime(timelineUs) && !transitionClipIds.contains(clip.id))
                continue;

            // A composite and its separated audio both read the nested timeline.
            if (!clip.sequenceId.isEmpty()) {
                if (const drift::Project *nested = nestedProject(*project, clip)) {
                    const NestedScope scope(clip);
                    collectActivePaths(nested, clip.timelineToSourceUs(timelineUs), videoPaths,
                                       audioPaths);
                }
                continue;
            }

            if (clip.path.isEmpty())
                continue;
            // A vector clip's path is a .json/.svg, a model clip's a .glb and a PDF clip's a .pdf
            // the decoders must never open.
            if (clip.type == drift::ClipType::Shape || clip.type == drift::ClipType::Vector
                || clip.type == drift::ClipType::Model3d || clip.type == drift::ClipType::Pdf)
                continue;

            if ((track.type == drift::TrackType::Video || track.type == drift::TrackType::Shape)
                && clip.type != drift::ClipType::Text) {
                // The reversed proxy, when there is one, is what the composite actually reads —
                // retaining clip.path instead would tear down the proxy's worker every frame.
                videoPaths.insert(drift::videoReadPath(clip, t_allowProxies));
            }
            if (track.type == drift::TrackType::Audio
                || (track.type == drift::TrackType::Video && clip.type == drift::ClipType::Video)) {
                audioPaths.insert(clip.path);
            }
        }
    }
}

double maxTrackValue(const drift::KeyframeTrack<double> &track, double defaultValue)
{
    if (track.isEmpty())
        return defaultValue;
    double value = 0.0;
    for (const drift::Keyframe<double> &key : track.keyframes())
        value = qMax(value, key.value);
    return value;
}

// Media bounded by the canvas alone goes soft once a scale key zooms past it (#384). Bound it by
// the largest rect the clip ever reaches instead: a function of the keys, not the time, so the
// still cache and the decoder's frame cache keep one size across the zoom. The edge cap keeps the
// upload under the texture limits that are common on each platform.
QSize decodeBoundForClip(const drift::Clip &clip, int projectWidth, int projectHeight, double renderScale,
                       int canvasWidth, int canvasHeight)
{
#ifdef Q_OS_ANDROID
    constexpr int kMaxEdge = 4096;
#else
    constexpr int kMaxEdge = 16384;
#endif
    const int w = qCeil(maxTrackValue(clip.transformW, projectWidth) * renderScale);
    const int h = qCeil(maxTrackValue(clip.transformH, projectHeight) * renderScale);
    return QSize(qMax(canvasWidth, qMin(w, kMaxEdge)), qMax(canvasHeight, qMin(h, kMaxEdge)));
}

// Every video frame this composite will need, so the readers can decode them
// concurrently on their own threads instead of one clip at a time on ours.
//
// With `lookaheadUs` set, a video clip first drawn within that much of `timelineUs` is warmed at
// its first frame too. Otherwise its decoder only opens on the frame that needs it, and a cold open
// and seek of a 4K file stalls playback for a few hundred ms at every cut and transition.
QList<ClipReaderPool::VideoRequest> collectVideoRequests(const drift::Project *project,
                                                         drift::TimeUs timelineUs, int maxWidth,
                                                         int maxHeight, double renderScale,
                                                         drift::TimeUs lookaheadUs)
{
    QList<ClipReaderPool::VideoRequest> requests;
    if (!project)
        return requests;
    // Same bound buildGpuLayer decodes at, or the warmed frame would be the wrong size.
    const auto boundFor = [&](const drift::Clip &clip) {
        return decodeBoundForClip(clip, project->width(), project->height(), renderScale, maxWidth,
                                  maxHeight);
    };

    // Mask media decodes like any other video, so warm it alongside the sources rather than
    // stalling the composite on a serial read later.
    const auto warmMask = [&](const drift::Clip &host, const drift::Mask &mask, quint64 streamId,
                              drift::TimeUs adjustmentStartUs, drift::TimeUs adjustmentSrcInUs) {
        const drift::TimeUs mediaUs =
            maskMediaTimeUs(host, mask, adjustmentStartUs, adjustmentSrcInUs, timelineUs);
        if (!maskMediaIsStillImage(mask.mediaPath)) {
            requests.append(ClipReaderPool::VideoRequest{
                mask.mediaPath, streamId, mediaUs, maxWidth, maxHeight});
        }
        // The pool keys workers by path, so the sidecar reusing the mask's stream
        // id gets its own reader rather than fighting the coverage for one.
        if (!mask.mediaFgrPath.isEmpty() && !mask.invert
            && !maskMediaIsStillImage(mask.mediaFgrPath)) {
            requests.append(ClipReaderPool::VideoRequest{
                mask.mediaFgrPath, streamId, mediaUs, maxWidth, maxHeight});
        }
    };
    forEachMediaMask(*project, timelineUs, warmMask);

    // A track param decodes its source clip at this instant, and a trackMask its lanes' media too.
    // Hidden tracks count: a matte usually sits on one.
    forEachTrackParamRead(*project, timelineUs, [&](const TrackParamRead &read) {
        const TrackInputScope scope;
        const drift::Clip &source = *read.input.clip;
        if (source.type == drift::ClipType::Video && !source.path.isEmpty()) {
            const drift::VideoRead video = drift::resolveVideoRead(source, timelineUs, t_allowProxies);
            const QSize bound = boundFor(source);
            requests.append(ClipReaderPool::VideoRequest{video.path, streamIdFor(source.id), video.sourceUs,
                                                         qCeil(bound.width() / source.sourceFrame.width()),
                                                         qCeil(bound.height() / source.sourceFrame.height()),
                                                         source.rotationCorrection});
        }
        if (read.mask)
            forEachLaneMediaMask(*project, read.input.trackIndex, source, timelineUs, warmMask);
    });

    for (const drift::Track &track : project->tracks()) {
        if (track.hidden || track.type == drift::TrackType::Audio)
            continue;

        const QSet<QString> transitionClipIds = activeTransitionClipIds(track, timelineUs);
        for (const drift::Clip &clip : track.clips) {
            drift::TimeUs readUs = timelineUs;
            bool upcoming = false;
            if (!clip.containsTime(timelineUs) && !transitionClipIds.contains(clip.id)) {
                if (lookaheadUs <= 0 || clip.type != drift::ClipType::Video || clip.path.isEmpty())
                    continue;
                readUs = firstDrawnUs(track, clip);
                if (readUs <= timelineUs || readUs - timelineUs > lookaheadUs)
                    continue;
                upcoming = true;
            }

            if (clip.type == drift::ClipType::Composite) {
                if (const drift::Project *nested = nestedProject(*project, clip)) {
                    const NestedScope scope(clip);
                    requests.append(collectVideoRequests(nested, clip.timelineToSourceUs(timelineUs),
                                                         maxWidth, maxHeight, renderScale, lookaheadUs));
                }
                continue;
            }

            if (clip.type != drift::ClipType::Video || clip.path.isEmpty())
                continue;

            const drift::VideoRead read = drift::resolveVideoRead(clip, readUs, t_allowProxies);
            const QSize bound = boundFor(clip);
            requests.append(ClipReaderPool::VideoRequest{read.path,
                                                        streamIdFor(clip.id),
                                                        read.sourceUs,
                                                        qCeil(bound.width() / clip.sourceFrame.width()),
                                                        qCeil(bound.height() / clip.sourceFrame.height()),
                                                        clip.rotationCorrection, upcoming});
        }
    }
    return requests;
}

// Only worth touching the face track when something in the chain actually consumes it, so a clip
// that has been detected but is running ordinary effects pays nothing.
bool chainNeedsFace(const QList<drift::Effect> &effects)
{
    for (const drift::Effect &effect : effects) {
        if (!effect.enabled)
            continue;
        const EffectPresetEntry *def =
            effect.catalogId.isEmpty() ? nullptr : effectDefForId(effect.catalogId);
        if (def && def->needsFace)
            return true;
    }
    return false;
}

// This frame's anchors for a clip, or an empty list when nothing in the chain wants them. Shared by
// the CPU and GPU compositing paths so a face warp cannot come out differently between preview and
// export depending on which one ran.
QList<drift::FaceAnchors> faceSlotsForClip(const drift::Clip &clip,
                                           const QList<drift::Effect> &effects,
                                           drift::TimeUs timelineUs)
{
    if (clip.faceTrackPath.isEmpty() || !chainNeedsFace(effects))
        return {};
    const auto track = drift::loadFaceTrackCached(clip.faceTrackPath);
    if (!track)
        return {};
    return track->sampleAll(clip.timelineToSourceUs(timelineUs) - clip.faceTrackSrcOffsetUs);
}

bool chainNeedsDepth(const QList<drift::Effect> &effects)
{
    for (const drift::Effect &effect : effects) {
        if (!effect.enabled)
            continue;
        const EffectPresetEntry *def =
            effect.catalogId.isEmpty() ? nullptr : effectDefForId(effect.catalogId);
        if (def && def->needsDepth)
            return true;
    }
    return false;
}

// This frame's depth map for a clip, or null when nothing in the chain wants it or the clip has
// none. Like faceSlotsForClip, shared by the CPU and GPU paths.
std::shared_ptr<const drift::DepthFrame> depthFrameForClip(const drift::Clip &clip,
                                                           const QList<drift::Effect> &effects,
                                                           drift::TimeUs timelineUs)
{
    if (clip.depthPath.isEmpty() || !chainNeedsDepth(effects))
        return nullptr;
    const auto sidecar = drift::loadDepthSidecarCached(clip.depthPath);
    if (!sidecar)
        return nullptr;
    return sidecar->frameAt(clip.timelineToSourceUs(timelineUs));
}

// A video or image clip drawn so far, as a candidate for layers above it to sit inside. The frame
// is only decoded once a layer actually asks for it; sidecar is null until the clip's depth has
// been estimated.
struct DepthOccluder
{
    int item = -1;
    std::shared_ptr<const drift::DepthSidecar> sidecar;
    drift::TimeUs sourceUs = 0;
};

bool projectHasClip(const drift::Project &project, const QString &id)
{
    bool found = false;
    project.forEachTrackList([&](const QList<drift::Track> &tracks) {
        for (const drift::Track &track : tracks) {
            for (const drift::Clip &clip : track.clips) {
                if (clip.id == id)
                    found = true;
            }
        }
    });
    return found;
}

// "depth.occlude" places a layer at a distance inside a clip below it, so whatever in that clip is
// nearer passes in front. Its "target" param names the clip; empty — or naming a clip that no
// longer exists — means the nearest video or image clip beneath. A chosen clip that is not on
// screen at this instant occludes nothing. The effect has no pixels of its own: it only tells the
// compositor to lay the clip's depth out on the canvas and test this layer against it. Clips are
// looked for in the same scene, so inside a composite clip they stay inside it.
void applyDepthOcclusion(const drift::Project &project, GpuScene &scene, GpuLayer &layer,
                         const DepthOccluder &nearest,
                         const QHash<QString, DepthOccluder> &occluders)
{
    const drift::Effect *occlude = nullptr;
    for (const drift::Effect &effect : std::as_const(layer.effects)) {
        if (effect.enabled && effect.catalogId == QLatin1String("depth.occlude"))
            occlude = &effect;
    }
    if (!occlude)
        return;
    const EffectPresetEntry *def = effectDefForId(occlude->catalogId);
    if (!def)
        return;
    const QMap<QString, QVariant> params = resolvedEffectParameters(*occlude, *def);

    const QString target = params.value(QStringLiteral("target")).toString();
    DepthOccluder occluder = nearest;
    if (!target.isEmpty() && projectHasClip(project, target))
        occluder = occluders.value(target);
    if (occluder.item < 0 || !occluder.sidecar)
        return;

    GpuLayer &host = scene.items[occluder.item].layer;
    if (!host.emitDepthCanvas) {
        if (!host.depth)
            host.depth = occluder.sidecar->frameAt(occluder.sourceUs);
        if (!host.depth)
            return;
        host.emitDepthCanvas = true;
    }
    layer.occluderItem = occluder.item;
    layer.occludeDepth = float(params.value(QStringLiteral("depth")).toDouble());
    layer.occludeSoftness = float(params.value(QStringLiteral("softness")).toDouble());
    layer.occludeCutout = params.value(QStringLiteral("cutoutEdges")).toBool();
}

// The clip's chain as it should render *this* frame: every keyframed parameter baked down to its
// value at clipTimeUs.
// Both the CPU and GPU paths go through here, so an animated parameter cannot come out different
// between preview and export.
QList<drift::Effect> resolvedClipEffects(const drift::Clip &clip, drift::TimeUs clipTimeUs)
{
    QList<drift::Effect> filtered;
    filtered.reserve(clip.effects.size());
    for (const drift::Effect &effect : clip.effects) {
        if (!effect.enabled)
            continue;
        filtered.append(effect.resolvedAt(clipTimeUs));
    }
    return filtered;
}

// The chain the nested adjustment lanes on `trackIndex` contribute at this instant.
//
// A lane is scoped to one track, so its effects fold into each of that track's clips inside the
// clip's own layer pass — the same place Clip::effects used to run, which is what keeps the
// clip's transform, opacity and blend carrying them. A standalone adjustment track is the other
// thing entirely: it emits its own item and snapshots the canvas.
//
// An unpinned adjustment applies by time alone: a clip is emitted only when it contains
// `timelineUs`, so a lane adjustment containing that instant overlaps it. A pinned one applies to
// `hostClipId` only — a transition draws its neighbour across the same instant.
//
// Keyframes resolve against the adjustment's own start, so an unlinked lane adjustment spanning
// several clips animates over its own span rather than restarting on each one. For a linked
// adjustment the two coincide, which is why migrated effects keyframe exactly as before.
QList<drift::Effect> laneAdjustmentEffects(const drift::Project &project, int trackIndex,
                                           drift::TimeUs timelineUs, const QString &hostClipId)
{
    QList<drift::Effect> result;
    for (const int laneIndex : drift::adjustmentLaneIndexes(project, trackIndex)) {
        const drift::Track &lane = project.tracks().at(laneIndex);
        if (lane.hidden)
            continue;
        for (const drift::Clip &adjustment : lane.clips) {
            if (adjustment.adjustmentKind != drift::AdjustmentKind::VideoEffects)
                continue;
            if (!adjustment.containsTime(timelineUs))
                continue;
            if (!adjustment.linkedClipId.isEmpty() && adjustment.linkedClipId != hostClipId)
                continue;
            // Resolved here, against the adjustment's own start.
            for (const drift::Effect &effect : adjustment.effects) {
                if (effect.enabled)
                    result.append(effect.resolvedAt(timelineUs - adjustment.timelineStart));
            }
        }
    }
    return result;
}

QList<drift::Mask> plainMasks(const QList<drift::LaneMask> &laneMasks)
{
    QList<drift::Mask> out;
    out.reserve(laneMasks.size());
    for (const drift::LaneMask &laneMask : laneMasks)
        out.append(laneMask.mask);
    return out;
}

// Keyed on mtime and size as well as path: the same path can hold different
// pixels over time, and serving a stale decode would silently render the old
// image.
struct StillKey
{
    QString path;
    qint64 mtimeMs = 0;
    qint64 fileSize = 0;
    int w = 0;
    int h = 0;
    bool operator==(const StillKey &other) const
    {
        return path == other.path && mtimeMs == other.mtimeMs && fileSize == other.fileSize
               && w == other.w && h == other.h;
    }
};
struct StillKeyHash
{
    size_t operator()(const StillKey &k) const
    {
        return qHash(k.path) ^ size_t(k.mtimeMs) ^ (size_t(k.fileSize) << 7)
               ^ (size_t(k.w) << 1) ^ (size_t(k.h) << 17);
    }
};

QMutex g_stillMutex;
std::unordered_map<StillKey, QImage, StillKeyHash> g_stillCache;
// Least-recently-used first. Entries are only ever scaled down (to the render canvas), but a
// photo at 4K is still ~33 MB of RGBA8888, so the count cap alone never noticed what they cost.
QList<StillKey> g_stillLru;
qint64 g_stillBytes = 0;
// Dafin: how many stills are kept, and how many bytes they may add up to, come from
// drift::resources (32 and 384 MB on a 16 GB machine, 8 and 128 MB on a 4 GB one), the bytes
// scaled down further while memory is tight (resources::cacheBytes). Sized so a timeline's stills
// at preview size all fit; a 4K export of many large photos decodes some again per frame rather
// than taking the memory of a small machine.
#ifdef Q_OS_ANDROID
// Phones keep their fixed cap.
constexpr qint64 kMaxStillBytes = 48LL * 1024 * 1024;
#endif

qint64 stillCacheByteLimit()
{
#ifdef Q_OS_ANDROID
    return kMaxStillBytes;
#else
    return drift::resources::cacheBytes(drift::resources::current().stillImageBytes);
#endif
}

// Still images never change frame to frame, but decodeClipMediaFrame used to
// re-read and re-decode the file on every composited frame. Cache the scaled
// result per (path, size).
QImage decodedStillImage(const QString &path, int maxWidth, int maxHeight)
{
    // Dafin: the stat is cached for a second (drift::filestamp); it ran for every still on every
    // frame, a wait on the file system each time on a hard disk, USB stick or network folder.
    const drift::filestamp::Stamp info = drift::filestamp::of(path);
    const StillKey key{path, info.modifiedMs, info.size, maxWidth, maxHeight};
    {
        QMutexLocker lock(&g_stillMutex);
        const auto it = g_stillCache.find(key);
        if (it != g_stillCache.end()) {
            g_stillLru.removeOne(key);
            g_stillLru.append(key);
            return it->second;
        }
    }

    QImage image = drift::decodeStillImage(path);
    if (image.isNull())
        return {};
    image = image.convertToFormat(QImage::Format_RGBA8888);
    // Downscale only: a cropped clip asks for a bound enlarged by 1/crop, which would otherwise
    // upscale a small photo many times over just to cut most of it away again.
    if (image.width() > maxWidth || image.height() > maxHeight)
        image = image.scaled(maxWidth, maxHeight, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    const qint64 imageBytes = qint64(image.sizeInBytes());
    QMutexLocker lock(&g_stillMutex);
    // Two compositors (preview and export) can decode the same key at once; drop the older copy
    // rather than letting its bytes stay on the total forever.
    if (g_stillLru.removeOne(key)) {
        g_stillBytes -= qint64(g_stillCache[key].sizeInBytes());
        g_stillCache.erase(key);
    }
    const qint64 byteLimit = stillCacheByteLimit();
    while (!g_stillLru.isEmpty()
           && (g_stillCache.size() >= size_t(drift::resources::current().stillImageEntries)
               || g_stillBytes + imageBytes > byteLimit)) {
        const StillKey oldest = g_stillLru.takeFirst();
        g_stillBytes -= qint64(g_stillCache[oldest].sizeInBytes());
        g_stillCache.erase(oldest);
    }
    g_stillCache.emplace(key, image);
    g_stillLru.append(key);
    g_stillBytes += imageBytes;
    return image;
}

// How near a real timestamp counts as landing on it, so a clip running at normal speed against
// a matching output rate takes the cheap path instead of mixing every frame with its neighbour
// at alpha 0.001. A millisecond is a couple of per cent of a frame at ordinary rates, and
// comfortably more than the rounding timelineToSourceUs can introduce.
constexpr drift::TimeUs kInterpOnFrameToleranceUs = 1'000;

// One frame of a video clip at an already-resolved read position, mixing the two real frames
// either side of it when the clip asks for that.
//
// Both frames come from the decoder at explicit source timestamps. Nothing here reaches for a
// previously presented frame or a render target to stand in for "the one before": history taken
// out of a reused buffer is whatever the last composite happened to leave in it, which makes
// the picture depend on the order the preview wandered through the timeline — so a scrub
// backwards, a pause and a re-render disagree with each other, and the export disagrees with
// whatever was approved on screen.
QImage decodeVideoFrameForRead(const drift::Clip &clip, const drift::VideoRead &read, int boundW,
                               int boundH)
{
    ClipReaderPool &pool = ClipReaderPool::instance();
    const quint64 streamId = streamIdFor(clip.id);

    const auto readSingle = [&] {
        return pool.readVideoFrame(read.path, streamId, read.sourceUs, boundW, boundH,
                                   clip.rotationCorrection);
    };

    if (clip.interpolation == drift::FrameInterpMode::Sampling)
        return readSingle();

    const VideoFramePair pair =
        pool.readVideoFramePair(read.path, streamId, read.sourceUs, boundW, boundH,
                                clip.rotationCorrection);
    if (!pair.hasA)
        return readSingle();

    drift::interp::Query query;
    query.readUs = read.sourceUs;
    query.trimLoUs = read.trimLoUs;
    query.trimHiUs = read.trimHiUs;
    query.haveTrim = read.trimHiUs > read.trimLoUs;
    query.maxGapUs = drift::interp::kDefaultMaxGapUs;
    query.onFrameToleranceUs = kInterpOnFrameToleranceUs;

    const drift::interp::Decision decision =
        drift::interp::decide(clip.interpolation,
                              {pair.ptsA, pair.ptsB, pair.hasA, pair.hasB}, query);

    if (decision.route == drift::interp::Route::Flow) {
        // Flow is offered, so it is tried -- and it is allowed to decline. It declines on a
        // featureless wall, on motion too large to be a tween of these two frames, and wherever
        // too much of the frame is being uncovered; on this footage, measured, it also loses to
        // the blend on heavy occlusion. A decline falls through to the blend below, which is the
        // working picture and stays the fallback until flow is shown to beat it on real footage
        // and the rendered motion is approved.
        //
        // The analysis depends only on the two frames, not on alpha, and slow motion asks for
        // several output frames between the same two -- eight at 0.125x. Solving once per pair
        // rather than once per output frame is what makes Optical Flow playable at all. One cache
        // per compositor thread: the preview and an export never share or wait on one.
        static thread_local drift::interp::FlowAnalysisCache flowCache;
        const drift::interp::FlowOptions flowOptions;
        const drift::interp::FlowCacheKey flowKey{read.path,
                                                  pair.ptsA,
                                                  pair.ptsB,
                                                  pair.a.width(),
                                                  pair.a.height(),
                                                  clip.rotationCorrection,
                                                  flowOptions.settingsFingerprint()};
        const std::shared_ptr<const drift::interp::FlowPairAnalysis> analysis =
            flowCache.analysisFor(flowKey, [&] {
                return drift::interp::estimateFlow(pair.a, pair.b, flowOptions);
            });
        QImage synthesized = drift::interp::synthesizeFlowFrame(
            pair.a, pair.b, decision.alpha, *analysis, drift::interp::FlowSynthOptions{});
        if (!synthesized.isNull())
            return synthesized;
    }

    if (decision.route == drift::interp::Route::Blend
        || decision.route == drift::interp::Route::Flow) {
        QImage mixed = drift::interp::blendFrames(pair.a, pair.b, decision.alpha);
        if (!mixed.isNull())
            return mixed;
    }

    // Every other route, and a mix that could not be made: the frame at or before the time,
    // which is exactly what readVideoFrame would have returned.
    return pair.a;
}

// maxWidth/maxHeight bound the decode buffer. They are deliberately *not* the
// clip's layout rect: the layout rect moves every frame under a scale keyframe,
// and a changing decode size invalidates the decoder's frame cache and forces a
// keyframe seek per frame. Decoding to a stable, canvas-bounded size and letting
// the draw step scale is both stable and cheaper.
QImage decodeClipMediaFrame(const drift::Clip &clip, drift::TimeUs timelineUs, int maxWidth, int maxHeight)
{
    if (clip.path.isEmpty())
        return {};

    if (clip.type != drift::ClipType::Image && clip.type != drift::ClipType::Video)
        return {};

    const QRectF crop = clip.sourceFrame;
    const bool framed = crop != QRectF(0, 0, 1, 1) || clip.sourceFrameAngle != 0.0;
    const int boundW = framed ? qCeil(maxWidth / crop.width()) : maxWidth;
    const int boundH = framed ? qCeil(maxHeight / crop.height()) : maxHeight;
    QImage image;
    if (clip.type == drift::ClipType::Image) {
        image = decodedStillImage(clip.path, boundW, boundH);
    } else {
        const drift::VideoRead read = drift::resolveVideoRead(clip, timelineUs, t_allowProxies);
        image = decodeVideoFrameForRead(clip, read, boundW, boundH);
    }
    if (framed)
        image = drift::cropSourceFrame(image, crop, clip.sourceFrameAngle);
    return image;
}

// maxWidth/maxHeight bound the decoded frame; the returned image may be smaller
// (source-limited) and is scaled to the clip's layout rect at draw time.
// `laneMasks` is the mask stack the clip's track contributes at this instant; only the parametric
// entries apply here, since this path has no decoded media coverage to fold in.
// `laneEffects` is what the clip's lanes add (laneAdjustmentEffects), after its own chain.
QImage imageForClip(const drift::Clip &clip, const QList<drift::Mask> &laneMasks,
                    drift::TimeUs timelineUs, int maxWidth, int maxHeight,
                    int projectFps, const QList<drift::Effect> &laneEffects = {})
{
    if (clip.path.isEmpty())
        return {};

    const drift::TimeUs clipTimeUs = timelineUs - clip.timelineStart;
    QList<drift::Effect> otherEffects = resolvedClipEffects(clip, clipTimeUs);
    otherEffects.append(laneEffects);

    QImage image = decodeClipMediaFrame(clip, timelineUs, maxWidth, maxHeight);
    if (image.isNull())
        return image;

    // Mask geometry is normalized, so it applies at whatever size the decode
    // actually produced.
    if (!otherEffects.isEmpty()) {
        // Baked anchors, so this is a lookup rather than an inference: no ONNX ever runs on the
        // compositor thread, and preview and export read the same numbers.
        image = EffectProcessor::applyEffects(image, otherEffects, clipTimeUs,
                                              faceSlotsForClip(clip, otherEffects, timelineUs),
                                              depthFrameForClip(clip, otherEffects, timelineUs), projectFps);
    }
    if (!drift::masksAreInert(laneMasks))
        image = drift::applyMask(image, laneMasks, image.width(), image.height());
    return image;
}


double opacityForClip(const drift::Clip &clip, drift::TimeUs timelineUs)
{
    double value = 1.0;
    if (!clip.opacity.isEmpty()) {
        const drift::TimeUs relative = timelineUs - clip.timelineStart;
        value = qBound(0.0, clip.opacity.evaluateAt(relative), 1.0);
    }
    // Edge-relative fades ride on top of any opacity keyframes.
    return value * clip.fadeMultiplier(timelineUs);
}

double transformValue(const drift::KeyframeTrack<double> &track, drift::TimeUs relative, double defaultValue)
{
    if (track.isEmpty())
        return defaultValue;
    return track.evaluateAt(relative);
}

// Layout is stored in project pixels. Preview/export canvases may be scaled
// via renderScale — always map project → canvas here so WYSIWYG handles match.
void layoutRectForClip(const drift::Clip &clip, drift::TimeUs timelineUs, int projectWidth, int projectHeight,
                       double renderScale, double extraScale, double *xOut, double *yOut, double *wOut, double *hOut,
                       double *rotationOut = nullptr)
{
    const drift::TimeUs relative = timelineUs - clip.timelineStart;
    const double scale = renderScale * extraScale;
    *xOut = transformValue(clip.transformX, relative, 0.0) * renderScale;
    *yOut = transformValue(clip.transformY, relative, 0.0) * renderScale;
    *wOut = transformValue(clip.transformW, relative, static_cast<double>(projectWidth)) * scale;
    *hOut = transformValue(clip.transformH, relative, static_cast<double>(projectHeight)) * scale;
    // Dafin: a library title's box is the frame it is edited by; it is drawn, with its animation and
    // effects, in the band inside the box's inset (TextStyle::frameInset). Same centre either way.
    if (clip.type == drift::ClipType::Text && clip.textStyle.frameInset > 0.0) {
        *yOut += *hOut * clip.textStyle.frameInset;
        *hOut *= 1.0 - 2.0 * clip.textStyle.frameInset;
    }
    if (rotationOut)
        *rotationOut = transformValue(clip.rotation, relative, 0.0);
}

// The bottommost active video/image frame at this time, used to derive a blur fill.
// Track 0 is topmost, so walk tracks back-to-front and take the first hit.
QImage bottommostVisualFrame(const drift::Project &project, drift::TimeUs timelineUs, int width, int height)
{
    const QList<drift::Track> &tracks = project.tracks();
    for (int ti = tracks.size() - 1; ti >= 0; --ti) {
        const drift::Track &track = tracks.at(ti);
        if (track.hidden || track.type == drift::TrackType::Audio)
            continue;
        for (const drift::Clip &clip : track.clips) {
            if (!clip.containsTime(timelineUs))
                continue;
            if (clip.type != drift::ClipType::Video && clip.type != drift::ClipType::Image)
                continue;
            // The fill blurs the clip as it looks, lane grade included.
            QImage frame = imageForClip(clip, plainMasks(drift::laneMasksAt(project, ti, timelineUs, clip.id)),
                                        timelineUs, width, height, project.fps(),
                                        laneAdjustmentEffects(project, ti, timelineUs, clip.id));
            if (!frame.isNull())
                return frame;
        }
    }
    return {};
}

// ---------------------------------------------------------------------------
// GPU scene building

// Prefer the preview AVFrame path for plain video; fall back to an RGBA QImage for stills and
// when preview decode fails.
void fillGpuLayerPixels(GpuLayer &layer, const drift::Clip &clip, drift::TimeUs timelineUs, int maxWidth,
                        int maxHeight)
{
    if (clip.path.isEmpty())
        return;

    // Frame Blending and Optical Flow build the in-between frame on the CPU from two decoded
    // frames (decodeVideoFrameForRead), so those clips skip the single-frame fast path below:
    // it hands the GPU exactly one decoded frame, possibly a hardware surface, and a slowed clip
    // taking it would step from frame to frame however its interpolation was set. Clips left on
    // Frame Sampling, the default, keep the fast path untouched.
    if (clip.type == drift::ClipType::Video
        && clip.interpolation == drift::FrameInterpMode::Sampling) {
        const drift::VideoRead read = drift::resolveVideoRead(clip, timelineUs, t_allowProxies);
        // Same enlarged bound as collectVideoRequests and decodeClipMediaFrame, so a framed clip
        // hits the frame warmVideoFrames decoded and keeps its resolution once cropped.
        const PreviewVideoFrame video = ClipReaderPool::instance().readPreviewVideoFrame(
            read.path, streamIdFor(clip.id), read.sourceUs,
            qCeil(maxWidth / clip.sourceFrame.width()), qCeil(maxHeight / clip.sourceFrame.height()),
            clip.rotationCorrection);
        if (video.isValid()) {
            layer.video = video;
            layer.videoCrop = clip.sourceFrame;
            layer.videoCropAngle = clip.sourceFrameAngle;
            return;
        }
    }

    layer.source = decodeClipMediaFrame(clip, timelineUs, maxWidth, maxHeight);
}

// The word the playhead sits on, for styles whose accent rule follows the speech. -1 for every
// other rule, which keeps their raster time-independent and therefore cached across the clip.
int karaokeWordIndex(const drift::Clip &clip, drift::TimeUs timelineUs)
{
    if (clip.textStyle.accent.rule != drift::WordAccentRule::Karaoke)
        return -1;
    const QString text = clip.textContent.isEmpty() ? clip.name : clip.textContent;
    return drift::activeWordIndexAt(text, clip.timelineStart,
                                    clip.timelineStart + clip.timelineDuration, timelineUs);
}

int karaokeWordIndex(const drift::Clip &clip, const drift::SubtitleCue &cue, drift::TimeUs localUs)
{
    if (clip.textStyle.accent.rule != drift::WordAccentRule::Karaoke)
        return -1;
    return drift::activeWordIndexAt(cue.text, cue.startUs, cue.endUs, localUs);
}

// CapCut-style body intro/outro: opacity/offset/scale/rotation on top of fades and text anims.
// Dafin: String blur and Typewriter cannot be a pose, so they come back as `blurPx` (render-scaled
// pixels) and `reveal` (the share of the clip, from its left edge, that shows) for the caller to put
// on the layer.
void applyClipBodyAnimation(const drift::Clip &clip, drift::TimeUs timelineUs, double layoutW,
                            double layoutH, QRectF *destRect, double *opacity, double *rotation,
                            double *blurPx, double *reveal)
{
    if (!destRect || !opacity || !rotation)
        return;
    if (clip.type == drift::ClipType::Audio || clip.type == drift::ClipType::Subtitle)
        return;
    if (!drift::hasClipBodyAnimation(clip.animIn, clip.animOut, clip.animLoop))
        return;

    const drift::ClipAnimSample body =
        drift::evaluateClipAnimation(clip.timelineStart, clip.timelineDuration, clip.animIn,
                                     clip.animOut, clip.animLoop, timelineUs, layoutW, layoutH);
    *opacity *= body.opacity;
    destRect->translate(body.dx, body.dy);
    const double sx = body.scale * body.scaleX;
    const double sy = body.scale * body.scaleY;
    if (!qFuzzyCompare(sx, 1.0) || !qFuzzyCompare(sy, 1.0)) {
        const QPointF centre = destRect->center();
        destRect->setSize(QSizeF(destRect->width() * sx, destRect->height() * sy));
        destRect->moveCenter(centre);
    }
    *rotation += body.rotationDeg;
    *blurPx = body.blur * layoutH;
    *reveal = body.reveal;
}

// Dafin: the Typewriter animation's reveal as a mask on the layer: a rectangle from the clip's left
// edge, intersected with whatever masks the lane already stacked. Call it after fillGpuLayerMasks,
// which assumes the layer's mask list is only its own.
void applyBodyReveal(GpuLayer &layer, double reveal)
{
    if (reveal >= 0.999)
        return;
    drift::Mask mask;
    mask.shape = drift::MaskShape::Rectangle;
    mask.op = layer.masks.isEmpty() ? drift::MaskOp::Add : drift::MaskOp::Intersect;
    mask.w = qMax(reveal, 0.0005);
    mask.x = mask.w / 2.0;
    mask.y = 0.5;
    mask.h = 1.0;
    layer.masks.append(mask);
    layer.maskMedia.resize(layer.masks.size());
    layer.maskPatch.resize(layer.masks.size());
}

// One media file's pixels at `mediaUs`. Video goes through the preview read, the same path
// collectVideoRequests warms: reading it as a QImage instead made the warm-up a second decode that
// moved the stream's cursor past the frame the image read then asked for, and every mask frame
// paid a CPU RGBA conversion plus a full RGBA upload.
MaskMediaFrame decodeMaskMedia(const QString &path, quint64 streamId, drift::TimeUs mediaUs,
                               int canvasWidth, int canvasHeight)
{
    MaskMediaFrame out;
    if (maskMediaIsStillImage(path))
        out.image = decodedStillImage(path, canvasWidth, canvasHeight);
    else
        out.video = ClipReaderPool::instance().readPreviewVideoFrame(path, streamId, mediaUs,
                                                                      canvasWidth, canvasHeight);
    return out;
}

// Dafin: a brush mask's recorded stroke order, read once per file and size. 16-bit, so it does not go
// through decodedStillImage, which hands out 8-bit RGBA.
struct BrushOrder
{
    QImage order; // Grayscale16, at the size the finished matte was decoded at
    double length = 0.0;
};

BrushOrder brushOrderAt(const QString &path, const QSize &size)
{
    struct Entry
    {
        QString path;
        qint64 mtimeMs = 0;
        qint64 fileSize = 0;
        QSize size;
        BrushOrder order;
    };
    static QMutex mutex;
    static QList<Entry> cache; // most recent first
    constexpr int kEntries = 6;

    const drift::filestamp::Stamp info = drift::filestamp::of(path);
    if (!info.exists)
        return {};
    {
        const QMutexLocker lock(&mutex);
        for (int i = 0; i < cache.size(); ++i) {
            const Entry &entry = cache.at(i);
            if (entry.path == path && entry.size == size && entry.mtimeMs == info.modifiedMs
                && entry.fileSize == info.size) {
                cache.move(i, 0);
                return cache.first().order;
            }
        }
    }

    const QImage read(path);
    if (read.isNull())
        return {};
    BrushOrder order;
    order.order = drift::brushreveal::resizedOrder(read, size);
    // The length is in the matte's own pixels; the edge below is a share of it, so a matte decoded
    // smaller for the preview keeps the same soft edge.
    order.length = read.text(drift::brushreveal::lengthKey()).toDouble();

    const QMutexLocker lock(&mutex);
    cache.prepend(Entry{path, info.modifiedMs, info.size, size, order});
    while (cache.size() > kEntries)
        cache.removeLast();
    return order;
}

// Dafin: a brush mask playing its strokes (Mask::playsBrushStrokes), `maskTimeUs` after the mask's
// own start: the finished matte where the brush has been, the matte before the strokes where it has
// not been yet. The same decodedStillImage reads as the static mask, so preview and export agree,
// and before the painting starts and after it ends these are those very images (no per-frame copy).
// The last few frames are kept, so a paused preview re-uploading the same moment hits the
// texture cache.
QImage brushRevealFrame(const drift::Mask &mask, drift::TimeUs maskTimeUs, int canvasWidth, int canvasHeight)
{
    const QImage finished = decodedStillImage(mask.mediaPath, canvasWidth, canvasHeight);
    if (finished.isNull())
        return {};
    const double progress = drift::brushreveal::progressAt(mask, maskTimeUs);
    if (progress >= 1.0)
        return finished;
    const QImage base = decodedStillImage(mask.brushBasePath, canvasWidth, canvasHeight);
    // A recording that does not fit the matte (a file lost, or a size that drifted) shows the
    // finished matte rather than nothing.
    if (base.isNull() || base.size() != finished.size())
        return finished;
    if (progress <= 0.0)
        return base;

    const BrushOrder order = brushOrderAt(mask.brushOrderPath, finished.size());
    if (order.order.isNull())
        return finished;
    // The brush's leading edge: a few matte pixels of the strokes' length.
    constexpr double kEdgePx = 6.0;
    const double edge = order.length > 0.0 ? std::clamp(kEdgePx / order.length, 1e-5, 0.05) : 0.01;

    struct Frame
    {
        QString key;
        QImage image;
    };
    static QMutex mutex;
    static QList<Frame> frames;
    constexpr int kFrames = 4;
    const QString key = QStringLiteral("%1|%2|%3|%4|%5|%6x%7")
                            .arg(mask.mediaPath, mask.brushBasePath, mask.brushOrderPath)
                            .arg(qint64(std::lround(progress * 1e6)))
                            .arg(mask.brushAnimReverse ? 1 : 0)
                            .arg(finished.width())
                            .arg(finished.height());
    {
        const QMutexLocker lock(&mutex);
        for (int i = 0; i < frames.size(); ++i) {
            if (frames.at(i).key == key) {
                frames.move(i, 0);
                return frames.first().image;
            }
        }
    }
    const QImage image =
        drift::brushreveal::frameAt(finished, base, order.order, progress, mask.brushAnimReverse, edge);
    if (image.isNull())
        return finished;
    const QMutexLocker lock(&mutex);
    frames.prepend(Frame{key, image});
    while (frames.size() > kFrames)
        frames.removeLast();
    return image;
}

// The stack, plus this frame's decoded coverage for each media entry. Media is decoded here
// because this is the only place that knows the frame time; the GPU fold consumes the pair.
void fillGpuLayerMasks(GpuLayer &layer, const drift::Clip &host,
                       const QList<drift::LaneMask> &laneMasks, drift::TimeUs timelineUs,
                       int canvasWidth, int canvasHeight, int fps)
{
    if (laneMasks.isEmpty())
        return;

    layer.masks.reserve(laneMasks.size());
    for (const drift::LaneMask &laneMask : laneMasks)
        layer.masks.append(laneMask.mask);

    layer.maskMedia.resize(layer.masks.size());
    layer.maskPatch.resize(layer.masks.size());
    for (int i = 0; i < laneMasks.size(); ++i) {
        const drift::Mask &mask = laneMasks.at(i).mask;
        if (!mask.isMedia())
            continue;

        const quint64 streamId = streamIdFor(laneMasks.at(i).adjustmentId);
        const drift::TimeUs mediaUs =
            maskMediaTimeUs(host, mask, laneMasks.at(i).adjustmentStartUs,
                            laneMasks.at(i).adjustmentSrcInUs, timelineUs);
        // Media that failed to decode must not silently blank the clip — a null entry
        // contributes nothing rather than covering nothing.
        //
        // Dafin: a brush mask playing its strokes is rebuilt for this moment, from the mask's own
        // start (srcIn rides along, as for MaskMediaTimeBase::Adjustment, so a split's tail goes on
        // where the head stopped). While the brush is in hand the preview shows it finished, so a
        // new stroke is seen where it was painted rather than at its turn in the painting.
        if (mask.playsBrushStrokes() && !t_brushAtRest && maskMediaIsStillImage(mask.mediaPath)) {
            const drift::TimeUs maskTimeUs =
                timelineUs - laneMasks.at(i).adjustmentStartUs + laneMasks.at(i).adjustmentSrcInUs;
            layer.maskMedia[i].image = brushRevealFrame(mask, maskTimeUs, canvasWidth, canvasHeight);
        } else {
            layer.maskMedia[i] =
                decodeMaskMedia(mask.mediaPath, streamId, mediaUs, canvasWidth, canvasHeight);
        }

        // A brush fix of this frame. It is drawn over the decoded coverage by the GPU fold, so the
        // matte video keeps decoding as usual.
        if (!mask.mediaPatches.isEmpty()) {
            const QString patch = mask.patchAt(mediaUs, drift::frameDurationUs(fps) / 2);
            if (!patch.isEmpty())
                layer.maskPatch[i] = decodedStillImage(patch, canvasWidth, canvasHeight);
        }

        // The decontaminated foreground, when the cutout produced one. Bound only for a lone
        // media mask, which is what a segmentation makes: with a stack there is no single entry
        // whose colours the layer should take. Skipped when inverted — inverting a cutout keeps
        // the background, and giving that the subject's colours would be plainly wrong.
        if (laneMasks.size() == 1 && !mask.mediaFgrPath.isEmpty() && !mask.invert) {
            layer.fgr = decodeMaskMedia(mask.mediaFgrPath, streamId, mediaUs, canvasWidth,
                                        canvasHeight);
        }
    }
}

// `laneMasks` is the whole mask stack the clip's track contributes at this instant. Masks live on
// the track's lanes rather than on the clip, so one spanning a cut reaches both clips and each
// rasterizes it in its own frame space.
#ifdef DRIFT_WITH_SKIA
std::shared_ptr<const drift::text::FragmentSet> textFragments(const drift::TextStyle &style, const QString &text,
                                                              const QRectF &layoutRect, double renderScale,
                                                              int activeWordIndex)
{
    const drift::ResolvedTextAnimation anim = drift::resolveTextAnimation(style.animation);
    return drift::text::fragmentsFor(text, style, layoutRect.width(), layoutRect.height(), renderScale,
                                     activeWordIndex, drift::text::splitFor(anim.resolved, style));
}
#endif

// The pixels of a text block at this instant: the layout's fragments, the animator engine's
// frame for them and the Skia painter. Returns the destination rect (layout rect grown by the
// bleed) and the whole-block motion that rides on the layer; the layer is left without pixels
// when there is nothing to draw. `windowStart/Duration` is the clip, or the cue for subtitles.
QRectF fillTextLayer(GpuLayer &layer, const drift::TextStyle &style, const QString &text,
                     const QRectF &layoutRect, double renderScale, int activeWordIndex,
                     drift::TimeUs windowStartUs, drift::TimeUs windowDurationUs, drift::TimeUs timelineUs,
                     int projectFps, drift::textanim::BlockProps *block, bool atRest = false)
{
    *block = drift::textanim::BlockProps{};
#ifdef DRIFT_WITH_SKIA
    const drift::ResolvedTextAnimation anim = drift::resolveTextAnimation(style.animation);
    drift::skia::TextPaintRequest request;
    request.style = style;
    request.set = textFragments(style, text, layoutRect, renderScale, activeWordIndex);
    if (!request.set || request.set->frags.isEmpty())
        return {};
    // The inline editor shows the text as it will rest: the default frame is the identity, with
    // nothing hidden, wiped or typed out. Keyframed style properties were resolved by the caller.
    if (!atRest) {
        drift::textanim::EvalContext ctx = drift::text::evalContextFor(
            style, layoutRect, renderScale, windowStartUs, windowDurationUs, timelineUs, activeWordIndex);
        ctx.fps = projectFps; // fitted In/Out durations snap to whole frames
        request.frame = drift::textanim::evaluateTextAnimation(anim.set, anim.resolved, request.set->infos,
                                                               request.set->domains, ctx);
        request.envelope = drift::textanim::animationBounds(anim.resolved, ctx);
    }
    request.layoutRect = layoutRect;
    request.renderScale = renderScale;
    request.timeSec = drift::usToSeconds(qMax<drift::TimeUs>(0, timelineUs - windowStartUs));
    request.frameRate = projectFps;
    request.anchorGrouping = anim.set.anchorGrouping;
    request.anchorAlignment = anim.set.anchorAlignment;
    *block = request.frame.block;
    const drift::skia::TextPainterResult painted = drift::skia::makeTextPainter(request);
    layer.vector = painted.painter;
    return painted.rect;
#else
    Q_UNUSED(layer); Q_UNUSED(style); Q_UNUSED(text); Q_UNUSED(layoutRect); Q_UNUSED(renderScale);
    Q_UNUSED(activeWordIndex); Q_UNUSED(windowStartUs); Q_UNUSED(windowDurationUs); Q_UNUSED(timelineUs);
    static bool warned = false;
    if (!warned) {
        warned = true;
        qWarning("text clips need DRIFT_WITH_SKIA; nothing drawn");
    }
    return {};
#endif
}

// Whole-block motion (opacity, offset, scale, rotation, blur) rides on the GPU layer, never on
// the pixels, so the painter's image stays the same size for every frame.
void applyTextBlockMotion(GpuLayer &layer, const drift::textanim::BlockProps &block, QRectF *destRect,
                          double *opacity, double *rotation)
{
    destRect->translate(block.dx, block.dy);
    if (!qFuzzyCompare(block.scale, 1.0)) {
        const QPointF centre = destRect->center();
        destRect->setSize(destRect->size() * block.scale);
        destRect->moveCenter(centre);
    }
    *opacity *= block.opacity;
    *rotation += block.rotation;
    if (block.blurPx > 0.5) {
        drift::Effect blur;
        blur.catalogId = QStringLiteral("builtin.effects.gaussian_blur");
        blur.parameters.insert(QStringLiteral("u_blurRadius"), block.blurPx);
        layer.effects.append(blur);
    }
}

// A layer that draws nothing, holding a place for the editor's decorations on empty text.
class BlankPainter final : public drift::skia::VectorPainter
{
public:
    explicit BlankPainter(QSize size) : m_size(size) {}
    QSize size() const override { return m_size; }
    quint64 cacheKey() const override { return 1; }
    void paint(SkCanvas &) const override {}

private:
    QSize m_size;
};

#ifdef DRIFT_WITH_SKIA
// A vector layer is rasterized at its layout size, but the GPU may draw it larger: block and clip
// animation scale, a transform-layer parent, the scene camera or editor view, a 3D tilt. Redo the
// raster at the size the quad lands on so it is not a magnified bitmap, never past the canvas's own
// resolution and never smaller (shrinking is the mip chain's job). The scale is bucketed in quarter
// octaves so an animated zoom reuses cached rasters instead of repainting at every frame's size.
// Effects work in layer pixels, which would then mean something else, so those layers stay at 1.
void rasterAtDrawnSize(GpuLayer &layer, const QSize &canvas)
{
    if (!layer.vector || layer.screenSpace || !layer.effects.isEmpty())
        return;
    const QSize base = layer.vector->size();
    if (base.isEmpty())
        return;
    const QSizeF drawn = GpuCompositor::drawnSize(layer, canvas);
    const double wanted = qMax(drawn.width() / base.width(), drawn.height() / base.height());
    if (!(wanted > 1.0))
        return;
    double k = std::exp2(std::round(4.0 * std::log2(wanted)) / 4.0);
    k = qMin(k, qMin(double(canvas.width()) / base.width(), double(canvas.height()) / base.height()));
    if (k > 1.0)
        layer.vector = drift::skia::scaledPainter(layer.vector, k);
}
#endif

GpuScene buildGpuScene(const drift::Project &project, drift::TimeUs timelineUs, int width, int height,
                       double renderScale, const FrameCompositor::RenderOptions &options,
                       bool nested = false);

// Dafin: the Scene Title v2 motion-blur mode of the frame being built (buildGpuLayer has no
// RenderOptions). Export and every caller that is not the preview get the scene's own samples;
// the paused preview gets preview blur (>= 4 samples at half size, or the scene's own count when
// it has fewer); live playback and scrubbing get none (docs/scene-titles.md, decision 5).
thread_local drift::scene::motion::BlurMode t_sceneBlur = drift::scene::motion::BlurMode::Final;

std::atomic_bool g_scenePreviewBlur{false};

drift::scene::motion::BlurMode sceneBlurFor(const FrameCompositor::RenderOptions &o)
{
    if (!o.deferAudioAnalysis) // only the preview sets it
        return drift::scene::motion::BlurMode::Final;
    if (o.allowProxies || o.approximateSeek || !g_scenePreviewBlur.load(std::memory_order_relaxed)) // live playback, scrubbing, preview blur off
        return drift::scene::motion::BlurMode::Off;
    return drift::scene::motion::BlurMode::Preview;
}

struct SceneBlurScope
{
    drift::scene::motion::BlurMode previous;
    explicit SceneBlurScope(drift::scene::motion::BlurMode mode) : previous(t_sceneBlur) { t_sceneBlur = mode; }
    ~SceneBlurScope() { t_sceneBlur = previous; }
    SceneBlurScope(const SceneBlurScope &) = delete;
    SceneBlurScope &operator=(const SceneBlurScope &) = delete;
};

GpuLayer buildGpuLayer(const drift::Project &project, const drift::Clip &clip,
                       drift::TimeUs timelineUs, int projectWidth,
                       int projectHeight, double renderScale, int canvasWidth, int canvasHeight,
                       int projectFps, const QList<drift::Effect> &laneEffects = {},
                       const QList<drift::LaneMask> &laneMasks = {},
                       bool editingText = false)
{
    GpuLayer layer;

    const drift::TimeUs clipTimeUs = timelineUs - clip.timelineStart;

    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
    double rotation = 0.0;
    layoutRectForClip(clip, timelineUs, projectWidth, projectHeight, renderScale, 1.0, &x, &y, &w, &h,
                      &rotation);
    if (w <= 0.5 || h <= 0.5)
        return layer;

    const int layoutW = qMax(1, qRound(w));
    const int layoutH = qMax(1, qRound(h));

    const QRectF layoutRect(x, y, w, h);
    QRectF destRect = layoutRect;
    double opacity = opacityForClip(clip, timelineUs);

    // Keyframed style scalars are baked for this instant; the renderers only see numbers.
    drift::Clip resolvedText;
    const drift::Clip *textClip = &clip;
    if ((clip.type == drift::ClipType::Text || clip.type == drift::ClipType::Subtitle)
        && clip.textStyle.isAnimated()) {
        resolvedText = clip;
        resolvedText.textStyle = clip.textStyle.resolvedAt(clipTimeUs);
        textClip = &resolvedText;
    }

    if (clip.type == drift::ClipType::Text) {
        // The painter's image carries a bleed margin for the strokes, shadows, box and the
        // animation envelope, so its destination rect is wider than the layout rect.
        drift::textanim::BlockProps block;
        // Being edited, the text is what the editor holds, empty or not: the clip name is only
        // the stand-in for a clip that has never had text.
        QRectF rasterRect =
            fillTextLayer(layer, textClip->textStyle,
                          editingText || !clip.textContent.isEmpty() ? clip.textContent : clip.name, layoutRect,
                          renderScale, karaokeWordIndex(clip, timelineUs), clip.timelineStart,
                          clip.timelineDuration, timelineUs, projectFps, &block, editingText);
        if (editingText && !layer.hasPixels()) {
            // Empty or blank text paints nothing, but the layer must exist for the caret's.
            layer.vector = std::make_shared<BlankPainter>(QSize(layoutW, layoutH));
            rasterRect = layoutRect;
        }
        layer.effects = resolvedClipEffects(clip, clipTimeUs);
        destRect = rasterRect;
        applyTextBlockMotion(layer, block, &destRect, &opacity, &rotation);
    } else if (clip.type == drift::ClipType::Subtitle) {
        const drift::TimeUs localUs = timelineUs - clip.timelineStart;
        const drift::SubtitleCue *cue = activeSubtitleCueAt(clip.subtitleCues, localUs);
        if (!cue || cue->text.trimmed().isEmpty())
            return layer;

        // Each cue animates in and out on its own window, so cues play one after another.
        drift::textanim::BlockProps block;
        const QRectF rasterRect =
            fillTextLayer(layer, textClip->textStyle, cue->text, layoutRect, renderScale,
                          karaokeWordIndex(clip, *cue, localUs), clip.timelineStart + cue->startUs,
                          cue->endUs - cue->startUs, timelineUs, projectFps, &block);
        if (!layer.hasPixels())
            return layer;
        layer.effects = resolvedClipEffects(clip, clipTimeUs);
        destRect = rasterRect;
        applyTextBlockMotion(layer, block, &destRect, &opacity, &rotation);
    } else if (clip.type == drift::ClipType::Shape) {
#ifdef DRIFT_WITH_SKIA
        // The painter's image carries a bleed margin for strokes, shadows and glows, so its
        // destination rect is wider than the layout rect.
        drift::skia::ShapePaintRequest request;
        request.style = clip.shapeStyle.isAnimated() ? clip.shapeStyle.resolvedAt(clipTimeUs) : clip.shapeStyle;
        request.layoutRect = layoutRect;
        request.renderScale = renderScale;
        request.timeSec = drift::usToSeconds(qMax<drift::TimeUs>(0, clipTimeUs));
        request.frameRate = projectFps;
        const drift::skia::ShapePainterResult painted = drift::skia::makeShapePainter(request);
        layer.vector = painted.painter;
        destRect = painted.rect;
#else
        static bool warned = false;
        if (!warned) {
            warned = true;
            qWarning("shape clips need DRIFT_WITH_SKIA; nothing drawn");
        }
#endif
        layer.effects = resolvedClipEffects(clip, clipTimeUs);
    } else if (clip.type == drift::ClipType::Vector) {
        drift::vec::RenderRequest request;
        // Keyframed SVG overrides are baked for this instant; the renderer only sees values.
        request.keyframed = clip.vector.isAnimated();
        request.source = request.keyframed ? clip.vector.resolvedAt(clipTimeUs) : clip.vector;
        request.size = QSize(layoutW, layoutH);
        // Speed, curves and reverse are the ordinary source remap; the renderer adds the
        // start offset and folds by the loop mode.
        request.animUs = clip.timelineToSourceUs(timelineUs) - clip.srcIn;
        layer.vector = drift::vec::makePainter(request);
        layer.effects = resolvedClipEffects(clip, clipTimeUs);
    } else if (clip.type == drift::ClipType::Scene) {
#ifdef DRIFT_WITH_SKIA
        // Dafin: a Scene Title is one Skia pass per frame (engine/render2d/scene). Entrances keep to
        // the clip start and exits to its end; the hold stretches (scene::timeMap), and a scene that
        // steps at 25/30 fps samples its motion at that rate inside a faster project.
        // A v2 scene (camera, parenting, motion blur) samples around the frame on clip time; its
        // blur follows the render: full on export, preview blur when paused, none while playing.
        const drift::skia::SceneBuild build = drift::skia::sceneRenderer(clip.scene.document, clip.scene.params);
        if (build.renderer) {
            drift::skia::SceneFrameTime frameTime;
            frameTime.clipT = drift::usToSeconds(qMax<drift::TimeUs>(0, clipTimeUs));
            frameTime.clipDuration = drift::usToSeconds(clip.timelineDuration);
            frameTime.fps = projectFps;
            frameTime.blur = t_sceneBlur;
            layer.vector = drift::skia::makeScenePainter(build.renderer, frameTime, QSize(layoutW, layoutH));
        } else {
            static QMutex warnedMutex;
            static QSet<QString> warned;
            const QMutexLocker lock(&warnedMutex);
            if (!warned.contains(build.error)) {
                warned.insert(build.error);
                qWarning("scene title %s: %s", qPrintable(clip.scene.sceneId()), qPrintable(build.error));
            }
        }
#endif
        layer.effects = resolvedClipEffects(clip, clipTimeUs);
    } else if (clip.type == drift::ClipType::Pdf) {
        layer.source = drift::renderPdfViewport(
            clip.pdf.resolvedAt(clip.timelineToSourceUs(timelineUs) - clip.srcIn),
            QSize(layoutW, layoutH));
        layer.effects = resolvedClipEffects(clip, clipTimeUs);
    } else if (clip.type == drift::ClipType::Model3d) {
        drift::model3d::RenderRequest request;
        request.path = clip.path;
        request.source = clip.model3d.isAnimated() ? clip.model3d.resolvedAt(clipTimeUs) : clip.model3d;
        request.animUs = clip.timelineToSourceUs(timelineUs) - clip.srcIn;
        // The model sits in the world like any 3D layer, its bounding box fitted to the clip rect.
        request.rect = layoutRect;
        request.rotation = rotation;
        request.pose = drift::clipPoseAt(clip, clipTimeUs, renderScale, projectHeight);
        request.canvas = QSizeF(canvasWidth, canvasHeight);
        layer.model3d = drift::model3d::makeDrawRequest(request);
        // Dafin: shadows from the project sun; a splat has no geometry to cast or receive with.
        const bool mesh = layer.model3d && !layer.model3d->splat;
        layer.castShadow = mesh && clip.castShadow;
        layer.receiveShadow = mesh && clip.receiveShadow;
        layer.effects = resolvedClipEffects(clip, clipTimeUs);
        // The model is drawn already in place, through the viewpoint, into a canvas-sized layer:
        // nothing can be clipped at a rect edge, and the layer itself is not moved again.
        destRect = QRectF(0, 0, canvasWidth, canvasHeight);
        rotation = 0.0;
        layer.screenSpace = true;
    } else if (clip.type == drift::ClipType::Composite) {
        if (const drift::Project *nested = nestedProject(project, clip)) {
            const NestedScope scope(clip);
            FrameCompositor::RenderOptions nestedOptions;
            auto scene = std::make_shared<GpuScene>(
                buildGpuScene(*nested, clip.timelineToSourceUs(timelineUs), canvasWidth,
                              canvasHeight, renderScale, nestedOptions, true));
            if (!scene->items.isEmpty())
                layer.nested = std::move(scene);
        }
        layer.effects = resolvedClipEffects(clip, clipTimeUs);
    } else {
        // Bounded by the canvas, not the layout rect — see decodeClipMediaFrame.
        const QSize bound =
            decodeBoundForClip(clip, projectWidth, projectHeight, renderScale, canvasWidth, canvasHeight);
        fillGpuLayerPixels(layer, clip, timelineUs, bound.width(), bound.height());
        layer.effects = resolvedClipEffects(clip, clipTimeUs);
        // Dafin: a 360° sky is drawn around the world through the viewpoint, covering the canvas;
        // its rotation turns it. Position, size and the 3D pose do not apply.
        if (clip.sky && (clip.type == drift::ClipType::Video || clip.type == drift::ClipType::Image)) {
            layer.sky = true;
            layer.skyHeading = rotation;
            // Dafin: 360° or 180°, mono or VR, and which eye or eyes (SkyFormat.h).
            layer.skyProjection = clip.skyProjection;
            layer.skyStereo = clip.skyStereo;
            layer.skyStereoSwap = clip.skyStereoSwap;
            layer.skyView = clip.skyView;
            destRect = QRectF(0, 0, canvasWidth, canvasHeight);
            rotation = 0.0;
            layer.screenSpace = true;
        }
    }

    if (!layer.hasPixels())
        return layer;

    double bodyBlurPx = 0.0;
    double bodyReveal = 1.0;
    if (!editingText && !layer.sky)
        applyClipBodyAnimation(clip, timelineUs, w, h, &destRect, &opacity, &rotation, &bodyBlurPx, &bodyReveal);
    if (bodyBlurPx > 0.5) {
        drift::Effect blur;
        blur.catalogId = QStringLiteral("builtin.effects.gaussian_blur");
        blur.parameters.insert(QStringLiteral("u_blurRadius"), qMin(bodyBlurPx, 100.0));
        layer.effects.append(blur);
    }

    fillGpuLayerMasks(layer, clip, laneMasks, timelineUs, canvasWidth, canvasHeight, projectFps);
    applyBodyReveal(layer, bodyReveal);
    layer.rect = destRect;
    layer.rotation = rotation;
    // Depth sorting needs a pose to sort by, and the dest-reading blend modes copy the canvas
    // aside before they draw, which a depth test cannot see through. Enforced here as well as in
    // the setter, so an imported or hand-edited project cannot ask for something undrawable.
    layer.depthOcclude = clip.depthOcclude && clip.layer3d
                         && clip.blendMode == drift::BlendMode::Normal && !layer.sky;
    if (clip.type != drift::ClipType::Model3d) {
        layer.pose3d = drift::clipPoseAt(clip, clipTimeUs, renderScale, projectHeight);
        // Dafin: the card bend (CardBend.h). A sky covers the canvas, so it has none.
        if (!layer.sky) {
            layer.bend = drift::clipBendAt(clip, clipTimeUs);
            if (!clip.thickness.isEmpty())
                layer.thickness = std::clamp(clip.thickness.evaluateAt(clipTimeUs), 0.0, 4000.0) * renderScale;
        }
    }
    layer.flipH = clip.flipH;
    layer.flipV = clip.flipV;
    layer.opacity = opacity;
    layer.clipTimeUs = timelineUs - clip.timelineStart;
    layer.frameRate = projectFps;
    // After the clip's own chain: a lane sits above the clip in the timeline, so it reads as the
    // later treatment. Derived face slots come after, so a lane's face effect binds too.
    layer.effects.append(laneEffects);
    layer.faceSlots = faceSlotsForClip(clip, layer.effects, timelineUs);
    layer.depth = depthFrameForClip(clip, layer.effects, timelineUs);
    layer.valid = true;
    return layer;
}

// The editor's caret, selection and preedit underline as a layer of their own, placed exactly
// where the text layer is but with none of its effects, masks or fades: a blurred or glowing clip
// still gets a crisp caret. It follows the text layer's transform, parent and camera by copying
// them; only the rect differs, because the decorations have their own bleed.
void appendTextEditDecor(GpuScene &scene, const GpuItem &textItem, const drift::Clip &clip,
                         const FrameCompositor::RenderOptions::TextEditDecor &edit, drift::TimeUs timelineUs,
                         int projectWidth, int projectHeight, double renderScale)
{
#ifdef DRIFT_WITH_SKIA
    const FrameCompositor::TextEditGeometry geometry = FrameCompositor::textEditGeometry(
        clip, clip.textContent, timelineUs, projectWidth, projectHeight, renderScale);
    drift::skia::TextEditPaintRequest request;
    request.set = geometry.set;
    request.layoutRect = geometry.layoutRect;
    request.renderScale = renderScale;
    request.cursor = edit.cursor;
    request.selStart = edit.selStart;
    request.selEnd = edit.selEnd;
    request.preeditStart = edit.preeditStart;
    request.preeditLength = edit.preeditLength;
    request.caretColor = edit.caretColor;
    request.selectionColor = edit.selectionColor;
    const drift::skia::TextPainterResult painted = drift::skia::makeTextEditPainter(request);
    if (!painted.painter)
        return;

    GpuItem item = textItem;
    GpuLayer &layer = item.layer;
    layer.vector = painted.painter;
    layer.source = QImage();
    layer.effects.clear();
    layer.masks.clear();
    layer.maskMedia.clear();
    layer.maskPatch.clear();
    layer.fgr = {};
    layer.faceSlots.clear();
    layer.depth.reset();
    layer.depthOcclude = false;
    layer.emitDepthCanvas = false;
    layer.occluderItem = -1;
    layer.opacity = 1.0;
    item.blend = drift::BlendMode::Normal;
    QRectF rect = painted.rect;
    rect.moveCenter(textItem.layer.rect.center());
    layer.rect = rect;
    scene.items.append(item);
#else
    Q_UNUSED(scene); Q_UNUSED(textItem); Q_UNUSED(clip); Q_UNUSED(edit); Q_UNUSED(timelineUs);
    Q_UNUSED(projectWidth); Q_UNUSED(projectHeight); Q_UNUSED(renderScale);
#endif
}

// A composite's models leave its flat picture and join this scene right after it, placed through
// the composite's pose. They are then seen by this scene's camera (or the 3D view) in depth and
// occlude against the clips around them, instead of being baked flat into one card. Everything
// else in the composite stays on that card.
//
// A model stays baked when something laid out on the composite's card would have to follow it:
// masks on the composite, a tilted transform layer over either, a nested adjustment above it, or
// a depth occluder indexed into the nested scene.
void liftNestedModels(GpuScene &scene, int compositeIndex, const QSizeF &canvas)
{
    GpuItem &composite = scene.items[compositeIndex];
    const GpuLayer &host = composite.layer;
    if (!host.nested || !host.masks.isEmpty() || (host.hasParent && !host.parent.isAffine()))
        return;

    // Nested world (canvas px from the top-left) -> the composite's unit quad -> outer world. Depth
    // scales with the card, so a shrunken composite keeps its models' proportions.
    const double zScale = std::sqrt(std::abs(host.rect.width() * host.rect.height())
                                    / (canvas.width() * canvas.height()));
    QMatrix4x4 toQuad;
    toQuad.scale(float(2.0 / canvas.width()), float(2.0 / canvas.height()), float(zScale));
    toQuad.translate(float(-canvas.width() * 0.5), float(-canvas.height() * 0.5));
    const QMatrix4x4 hostWorld =
        drift::clipQuadToWorld(host.rect, host.rotation, host.flipH, host.flipV, host.pose3d, canvas) * toQuad;

    const auto rekeyed = [](const auto &inputs, int base) {
        std::remove_cvref_t<decltype(inputs)> out;
        for (auto it = inputs.cbegin(); it != inputs.cend(); ++it) {
            const qsizetype slash = it.key().indexOf(QLatin1Char('/'));
            out.insert(QStringLiteral("%1/%2").arg(it.key().left(slash).toInt() + base).arg(it.key().mid(slash + 1)),
                       it.value());
        }
        return out;
    };

    auto nested = std::make_shared<GpuScene>(*host.nested);
    QList<GpuItem> lifted;
    bool underAdjustment = false;
    // Top-down, so an adjustment is seen before the layers it grades.
    for (qsizetype i = nested->items.size() - 1; i >= 0; --i) {
        const GpuItem &candidate = nested->items.at(i);
        if (candidate.isAdjustment) {
            underAdjustment = true;
            continue;
        }
        const GpuLayer &source = candidate.layer;
        if (candidate.isTransition || underAdjustment || !source.model3d || source.occluderItem >= 0
            || (source.hasParent && !source.parent.isAffine())) {
            continue;
        }
        GpuItem item = nested->items.takeAt(i);
        for (GpuItem &remaining : nested->items) {
            if (remaining.layer.occluderItem > i)
                --remaining.layer.occluderItem;
        }
        GpuLayer &layer = item.layer;
        const QMatrix4x4 nestedParent =
            layer.hasParent ? drift::worldParentFromAffine(layer.parent, canvas) : QMatrix4x4();
        layer.liftWorld = hostWorld * nestedParent * layer.liftWorld;
        layer.parent = host.parent;
        layer.hasParent = host.hasParent;
        layer.viewProj = host.viewProj;
        layer.viewActive = host.viewActive;
        layer.layoutCanvas = host.layoutCanvas;
        layer.opacity *= host.opacity;
        if (item.blend == drift::BlendMode::Normal)
            item.blend = composite.blend;
        layer.depthOcclude = layer.depthOcclude && item.blend == drift::BlendMode::Normal;
        // The composite's own chain grades its models too, after theirs, the way a lane's does.
        const int base = int(layer.effects.size());
        layer.effects.append(host.effects);
        layer.trackInputs.insert(rekeyed(host.trackInputs, base));
        layer.audioInputs.insert(rekeyed(host.audioInputs, base));
        if (!layer.globalAudio)
            layer.globalAudio = host.globalAudio;
        lifted.prepend(std::move(item));
    }
    if (lifted.isEmpty())
        return;
    composite.layer.nested = std::move(nested);
    scene.items.append(lifted);
}

// `nested` builds a composite's timeline: its layer sits on the parent's canvas, so the project
// background belongs to the outermost scene alone.
// Dafin: the Pilot keyframe camera's pose (project px) at this render's scale, the way
// sceneCameraFromClip scales a camera clip's lengths: angles stay, lengths and the lens scale.
drift::SceneCamera3d pilotCameraAtScale(const drift::SceneCamera3d &camera, double renderScale)
{
    drift::SceneCamera3d c = camera;
    c.positionX *= renderScale;
    c.positionY *= renderScale;
    c.positionZ *= renderScale;
    c.targetX *= renderScale;
    c.targetY *= renderScale;
    c.targetZ *= renderScale;
    c.zoom = std::max(1.0, camera.zoom * renderScale);
    return c;
}

// Dafin: the clip the pilot moves, with its pose held at the pilot's numbers for this one frame:
// every track it moves becomes a single key, so the frame draws it exactly where the pilot has it.
// Size only when the pilot scaled it, so a clip whose size follows its media keeps doing so.
drift::Clip pilotedClip(const drift::Clip &clip, const drift::pilot::ObjectPose &pose, bool sized)
{
    drift::Clip out = clip;
    const auto hold = [](drift::KeyframeTrack<double> &track, double value) {
        track = drift::KeyframeTrack<double>();
        track.setKeyframe(0, value);
    };
    hold(out.transformX, pose.x);
    hold(out.transformY, pose.y);
    if (sized) {
        hold(out.transformW, std::max(1.0, pose.width));
        hold(out.transformH, std::max(1.0, pose.height));
    }
    hold(out.positionZ, pose.z);
    hold(out.rotationX, pose.rotationX);
    hold(out.rotationY, pose.rotationY);
    hold(out.rotation, pose.rotation);
    hold(out.bendH, pose.bendH);
    hold(out.bendV, pose.bendV);
    hold(out.twist, pose.twist);
    hold(out.thickness, pose.thickness);
    hold(out.skewX, pose.skewX);
    hold(out.skewY, pose.skewY);
    out.layer3d = true;
    return out;
}

// Dafin: a panorama face's view: from `eye` (render px), turned yaw then pitch from the world's
// front (+z), lens `zoom` px, into a `size` px square. The same form as cameraViewProjection.
QMatrix4x4 panoramaFaceView(const QVector3D &eye, double yawDeg, double pitchDeg, double zoom, int size)
{
    const double d = std::max(1.0, zoom);
    QMatrix4x4 view = drift::eyeProjection(d, QSizeF(size, size));
    view.translate(0.f, 0.f, float(d));
    view.scale(1.f, 1.f, -1.f);
    QMatrix4x4 turn;
    turn.rotate(float(yawDeg), 0.f, 1.f, 0.f);
    turn.rotate(float(pitchDeg), 1.f, 0.f, 0.f);
    view *= turn.transposed();
    view.translate(-eye);
    return view;
}

// Dafin: a 360° / 180° frame (Project::panorama; docs/pilot-keyframe-camera.md, "360° output"): six
// world-aligned 90° views from the scene camera's eye, each an ordinary scene, stitched by
// GpuCompositor. `width` x `height` is the world's canvas (the project's, at this scale) and
// outWidth x outHeight the panorama's own frame. Faces are drawn 4 px wider than 90° so the
// stitch never reads a clamped edge.
GpuScene buildPanoramaScene(const drift::Project &project, drift::TimeUs timelineUs, int width, int height,
                            int outWidth, int outHeight, double renderScale,
                            const FrameCompositor::RenderOptions &options)
{
    GpuScene scene;
    scene.canvasSize = QSize(outWidth, outHeight);
    scene.previewStream = options.stream;
    scene.scopeReadbackWidth = options.scopeReadbackWidth;
    const bool half = project.panorama() == 2;
    scene.panoramaProjection = half ? 1 : 0;
    constexpr double kPi = 3.14159265358979323846;
    const double pxPerRadian = double(std::max(1, outWidth)) / (half ? kPi : 2.0 * kPi);
    const int maxFace = GpuCompositor::maxCanvasDimension() > 0 ? std::min(8192, GpuCompositor::maxCanvasDimension())
                                                                : 4096;
    const int faceSize = std::clamp(int(std::ceil(2.0 * pxPerRadian)) + 4, 16, std::max(16, maxFace));
    const double zoom = (faceSize - 4) * 0.5;
    scene.panoramaFaceZoom = zoom / double(faceSize);
    struct Turn
    {
        double yaw;
        double pitch;
    };
    // front, right, back, left, up, down
    const Turn turns[6] = {{0, 0}, {90, 0}, {180, 0}, {-90, 0}, {0, 90}, {0, -90}};
    for (int i = 0; i < 6; ++i) {
        GpuScene::PanoramaFace face;
        face.yaw = turns[i].yaw;
        face.pitch = turns[i].pitch;
        if (!(half && i == 2)) { // a 180° frame never looks behind
            FrameCompositor::RenderOptions faceOptions = options;
            faceOptions.panoramaFace.active = true;
            faceOptions.panoramaFace.cameraTurn = false;
            faceOptions.panoramaFace.yaw = face.yaw;
            faceOptions.panoramaFace.pitch = face.pitch;
            faceOptions.panoramaFace.size = faceSize;
            faceOptions.panoramaFace.height = 0;
            faceOptions.panoramaFace.zoom = zoom;
            faceOptions.scopeReadbackWidth = 0;
            faceOptions.stereoPreview = 0;
            face.scene = std::make_shared<GpuScene>(
                buildGpuScene(project, timelineUs, width, height, renderScale, faceOptions));
        }
        scene.panoramaFaces.append(face);
    }
    return scene;
}

// Dafin: a stereo frame. With `panoramaStereo` (Project::panoramaStereo) each eye is a whole panorama
// in its half of the frame (1 top-bottom, left on top; 2 side-by-side, left on the left): a VR
// export. Without it, the preview's stereo check (options.stereoPreview): each eye is the camera's
// own view, side by side at half width (3) or mixed red / cyan (4).
GpuScene buildStereoScene(const drift::Project &project, drift::TimeUs timelineUs, int width, int height,
                          double renderScale, const FrameCompositor::RenderOptions &options, int panoramaStereo)
{
    GpuScene scene;
    scene.canvasSize = QSize(width, height);
    scene.previewStream = options.stream;
    scene.scopeReadbackWidth = options.scopeReadbackWidth;
    const double shift = project.eyeDistance() * 0.5;
    const bool anaglyph = panoramaStereo == 0 && options.stereoPreview == 4;
    scene.eyeAnaglyph = anaglyph;
    for (int eye = 0; eye < 2; ++eye) {
        FrameCompositor::RenderOptions eyeOptions = options;
        eyeOptions.eye = eye;
        eyeOptions.eyeShift = eye == 0 ? -shift : shift;
        eyeOptions.scopeReadbackWidth = 0;
        eyeOptions.stereoPreview = 0;
        GpuScene::EyeView view;
        if (panoramaStereo != 0) {
            const bool topBottom = panoramaStereo == 1;
            const int eyeW = topBottom ? width : std::max(1, width / 2);
            const int eyeH = topBottom ? std::max(1, height / 2) : height;
            view.scene = std::make_shared<GpuScene>(
                buildPanoramaScene(project, timelineUs, width, height, eyeW, eyeH, renderScale, eyeOptions));
            view.rect = topBottom ? QRectF(0, eye * 0.5, 1, 0.5) : QRectF(eye * 0.5, 0, 0.5, 1);
        } else {
            const int eyeW = anaglyph ? width : std::max(1, width / 2);
            eyeOptions.panoramaFace.active = true;
            eyeOptions.panoramaFace.cameraTurn = true;
            eyeOptions.panoramaFace.size = eyeW;
            eyeOptions.panoramaFace.height = height;
            view.scene = std::make_shared<GpuScene>(
                buildGpuScene(project, timelineUs, width, height, renderScale, eyeOptions));
            view.rect = anaglyph ? QRectF(0, 0, 1, 1) : QRectF(eye * 0.5, 0, 0.5, 1);
        }
        scene.eyeViews.append(view);
    }
    return scene;
}

GpuScene buildGpuScene(const drift::Project &project, drift::TimeUs timelineUs, int width, int height,
                       double renderScale, const FrameCompositor::RenderOptions &options, bool nested)
{
    const SceneBlurScope sceneBlur(sceneBlurFor(options));
    // Dafin: stereo and 360° / 180° frames are made of whole scenes of their own (one per eye, one
    // per face), each built by this function again (docs/pilot-keyframe-camera.md).
    if (!nested && !options.panoramaFace.active && !options.editor.active) {
        const bool panoramaOut = project.panorama() != 0 && !options.cameraView;
        if (options.eye < 0) {
            const int stereo = panoramaOut ? project.panoramaStereo() : 0;
            if (stereo != 0 || (!panoramaOut && options.stereoPreview != 0))
                return buildStereoScene(project, timelineUs, width, height, renderScale, options, stereo);
        }
        if (panoramaOut)
            return buildPanoramaScene(project, timelineUs, width, height, width, height, renderScale, options);
    }
    GpuScene scene;
    scene.canvasSize = QSize(width, height);
    // Dafin: the project sun, in this render's px. Inactive (and then free) unless it is on.
    scene.sun = drift::sunShadowFrame(project.sun(), renderScale);
    scene.previewStream = options.stream;
    scene.cacheVideoSources = options.cacheVideoSources;
    scene.scopeReadbackWidth = options.scopeReadbackWidth;

    const int projectWidth = project.width();
    const int projectHeight = project.height();
    const int fps = project.fps();

    const drift::Background &bg = project.background();
    if (nested) {
        scene.backgroundColor = QColor(0, 0, 0, 0);
    } else if (options.editor.active) {
        // The 3D view looks at the world, not the camera's frame: the project background is what
        // the camera sees behind everything, so it has no place here.
        scene.backgroundColor = QColor(0x30, 0x30, 0x33);
    } else if (bg.kind == drift::BackgroundKind::Blur) {
        scene.backgroundColor = Qt::black;
        scene.backgroundBlur = true;
        scene.blurStrengthPx = bg.blurStrength;
        // The bottommost visual frame, decoded once — the CPU path decoded it a
        // second time here, effects and all.
        scene.blurSource = bottommostVisualFrame(project, timelineUs, width, height);
    } else if (bg.kind == drift::BackgroundKind::Transparent) {
        scene.backgroundColor = QColor(0, 0, 0, 0);
    } else {
        scene.backgroundColor = bg.color.isValid() ? bg.color : QColor(Qt::black);
    }

    DepthOccluder nearestOccluder;
    QHash<QString, DepthOccluder> occluders;

    // Transform layers parent the clips they cover; standalone adjustments stay canvas-wide.
    const QList<drift::TransformParent> parents =
        drift::transformParentsAt(project, timelineUs, renderScale);
    const auto applyParent = [&parents](GpuLayer &layer, int trackIndex) {
        if (parents.isEmpty())
            return;
        const drift::TransformParent &parent = parents.at(trackIndex);
        layer.opacity *= parent.opacity;
        layer.parent = parent.matrix;
        layer.hasParent = parent.hasParent;
    };

    // The scene camera: one viewpoint for every clip on this timeline at this instant. Resolved
    // once per frame, then stamped onto each layer the way a transform parent is. With no camera
    // clip `cameraActive` stays false everywhere and every layer takes the per-clip path it always
    // has, which is what makes a project without a camera render identically.
    drift::SceneCamera3d sceneCamera = drift::defaultSceneCamera(QSizeF(width, height));
    bool sceneCameraActive = false;
    if (const drift::Clip *cameraClip = drift::cameraClipAt(project.tracks(), timelineUs)) {
        sceneCamera = drift::sceneCameraFromClip(*cameraClip, timelineUs, renderScale,
                                                 QSizeF(projectWidth, projectHeight), project.tracks());
        sceneCameraActive = true;
    }
    // Dafin: the Pilot keyframe camera's pose before it is keyed (preview only).
    if (!nested && options.pilot.cameraActive) {
        if (options.pilot.lookOnly) {
            // The 360° view: the scene camera (or the camera at rest) looking where the view looks.
            sceneCamera.rotationX = options.pilot.camera.rotationX;
            sceneCamera.rotationY = options.pilot.camera.rotationY;
            sceneCamera.aimAtTarget = false;
            sceneCamera.zoom = std::max(1.0, options.pilot.camera.zoom * renderScale);
        } else {
            sceneCamera = pilotCameraAtScale(options.pilot.camera, renderScale);
        }
        sceneCameraActive = true;
    }
    QMatrix4x4 sceneView = drift::cameraViewProjection(sceneCamera, QSizeF(width, height));
    bool sceneViewActive = sceneCameraActive;
    // Dafin: one face of a 360° / 180° frame: the camera's eye looking along the face, world-aligned,
    // into a square frame of its own. The clips stay laid out on the project canvas.
    const bool faceView = options.panoramaFace.active && !nested && !options.editor.active;
    // Dafin: one eye of a stereo render stands beside the camera, along the view's right (a panorama
    // face's own right; for the faces looking straight up or down, the world's), so near cards get
    // the parallax real eyes would see.
    if (!nested && options.eye >= 0 && options.eyeShift != 0.0) {
        QVector3D right;
        if (faceView && !options.panoramaFace.cameraTurn) {
            const double a = qDegreesToRadians(options.panoramaFace.yaw);
            right = QVector3D(float(std::cos(a)), 0.f, float(-std::sin(a)));
        } else {
            right = drift::sceneCameraRotation(sceneCamera).mapVector(QVector3D(1.f, 0.f, 0.f)).normalized();
        }
        const QVector3D shift = right * float(options.eyeShift * renderScale);
        sceneCamera.positionX += shift.x();
        sceneCamera.positionY += shift.y();
        sceneCamera.positionZ += shift.z();
        // Parallel eyes: the point of interest moves with the eye, so they never toe in.
        sceneCamera.targetX += shift.x();
        sceneCamera.targetY += shift.y();
        sceneCamera.targetZ += shift.z();
        sceneCameraActive = true;
        sceneView = drift::cameraViewProjection(sceneCamera, QSizeF(width, height));
        sceneViewActive = true;
    }
    if (faceView) {
        const int faceW = std::max(1, options.panoramaFace.size);
        const int faceH = options.panoramaFace.height > 0 ? options.panoramaFace.height : faceW;
        sceneView = options.panoramaFace.cameraTurn
                        ? drift::cameraViewProjection(sceneCamera, QSizeF(faceW, faceH))
                        : panoramaFaceView(drift::sceneCameraEye(sceneCamera), options.panoramaFace.yaw,
                                           options.panoramaFace.pitch, options.panoramaFace.zoom, faceW);
        sceneViewActive = true;
        scene.canvasSize = QSize(faceW, faceH);
    }
    const bool editorView = options.editor.active && !nested;
    if (editorView) {
        // The editor's view is kept in project px; the render may be scaled down, so the world is
        // read at project scale and the result scaled back onto this canvas.
        //
        // It also renders its own frame, the panel's: the project's frame centred in it.
        const QSizeF projectCanvas(projectWidth, projectHeight);
        const QSize target = options.editor.target.isEmpty() ? QSize(width, height) : options.editor.target;
        const drift::EditorFrame frame = drift::editorFrame(projectCanvas, QSizeF(target));
        drift::SceneCamera3d projectCamera = drift::defaultSceneCamera(projectCanvas);
        if (const drift::Clip *cameraClip = drift::cameraClipAt(project.tracks(), timelineUs))
            projectCamera = drift::sceneCameraFromClip(*cameraClip, timelineUs, 1.0, projectCanvas, project.tracks());
        QMatrix4x4 toTarget;
        toTarget.scale(float(target.width() / frame.size.width()), float(target.height() / frame.size.height()),
                       1.f);
        QMatrix4x4 fromRender;
        fromRender.scale(1.f / float(renderScale));
        sceneView = toTarget * drift::editorViewProjection(options.editor.view, frame, projectCanvas, projectCamera)
                    * fromRender;
        scene.canvasSize = target;
        sceneViewActive = true;
        scene.editorView = true;
        scene.editorViewProj = sceneView;
    }
    drift::EditorOverlayInput guides;
    guides.canvas = QSizeF(width, height);
    guides.showGrid = options.editor.showGrid;
    guides.gridSize = options.editor.gridSize;
    guides.cameraActive = sceneCameraActive;
    guides.camera = sceneCamera;
    if (editorView && !options.editor.selectedClipId.isEmpty()) {
        const drift::Clip *cameraClip = drift::cameraClipAt(project.tracks(), timelineUs);
        guides.cameraSelected = cameraClip && cameraClip->id == options.editor.selectedClipId;
    }
    // The selected clip's placement in the world, for its box and the camera's frame on its plane.
    const auto noteSelection = [&](const drift::Clip &clip, const GpuLayer &layer) {
        if (!editorView || clip.id != options.editor.selectedClipId)
            return;
        if (layer.hasParent && !layer.parent.isAffine())
            return;
        const QSizeF canvas(width, height);
        const QMatrix4x4 parent = layer.hasParent ? drift::worldParentFromAffine(layer.parent, canvas)
                                                  : QMatrix4x4();
        if (layer.model3d) {
            const drift::model3d::ModelDrawRequest &model = *layer.model3d;
            guides.hasSelectedQuad = true;
            guides.selectedQuad = parent * drift::clipQuadToWorld(model.rect, model.rotation, false, false,
                                                                  model.pose3d, canvas);
            if (model.asset) {
                guides.hasSelectedModel = true;
                guides.selectedModelMin = model.asset->aabbMin;
                guides.selectedModelMax = model.asset->aabbMax;
                guides.selectedModel = parent * drift::modelClipWorld(model.rect, model.rotation, model.pose3d,
                                                                      model.asset->aabbMin,
                                                                      model.asset->aabbMax, canvas,
                                                                      model.params.scale, model.params.scaleZ);
            } else if (model.splat) {
                guides.hasSelectedModel = true;
                guides.selectedModelMin = model.splat->fitMin;
                guides.selectedModelMax = model.splat->fitMax;
                guides.selectedModel = parent * drift::modelClipWorld(model.rect, model.rotation, model.pose3d,
                                                                      model.splat->fitMin,
                                                                      model.splat->fitMax, canvas,
                                                                      model.params.scale, model.params.scaleZ);
            }
            return;
        }
        guides.hasSelectedQuad = true;
        guides.selectedQuad = parent * drift::clipQuadToWorld(layer.rect, layer.rotation, false, false,
                                                              layer.pose3d, canvas);
    };
    // A clip with a depth effect stands in the 3D view as a relief, its lights placed over it.
    QList<drift::EditorLine> reliefGuides;
    QVector3D editorEye;
    if (editorView) {
        editorEye = options.editor.view.lookThrough ? drift::sceneCameraEye(sceneCamera)
                                                    : drift::editorViewEye(options.editor.view) * float(renderScale);
    }
    const auto placeRelief = [&](const drift::Clip &clip, GpuLayer &layer) {
        if (!editorView || !layer.depth || layer.model3d || layer.nested
            || (layer.hasParent && !layer.parent.isAffine()) || layer.rect.height() < 1.0) {
            return;
        }
        const QSizeF canvas(width, height);
        const double depthRange = drift::reliefDepthRange(layer.effects);
        drift::ReliefPlacement placement;
        placement.quadToWorld = drift::clipQuadToWorld(layer.rect, layer.rotation, layer.flipH, layer.flipV,
                                                       layer.pose3d, canvas);
        if (layer.hasParent)
            placement.quadToWorld = drift::worldParentFromAffine(layer.parent, canvas) * placement.quadToWorld;
        placement.aspect = layer.rect.width() / layer.rect.height();
        placement.heightPx = layer.rect.height();
        layer.reliefDepth = float(depthRange * placement.heightPx);
        drift::addReliefLightGuides(reliefGuides,
                                    drift::reliefLights(layer.effects, layer.depth.get(), placement.aspect),
                                    placement, layer.depth.get(), depthRange, editorEye,
                                    clip.id == options.editor.selectedClipId);
    };
    // A model clip's own lights, over the model.
    const auto placeModelLights = [&](const drift::Clip &clip, const GpuLayer &layer) {
        if (!editorView || !layer.model3d || (layer.hasParent && !layer.parent.isAffine()))
            return;
        const drift::model3d::ModelDrawRequest &model = *layer.model3d;
        const QSizeF canvas(width, height);
        const drift::ModelLightFrame frame =
            drift::modelLightFrame(model.rect, model.pose3d, model.canvas.isEmpty() ? canvas : model.canvas);
        const QMatrix4x4 parent = layer.hasParent ? drift::worldParentFromAffine(layer.parent, canvas) : QMatrix4x4();
        QList<drift::LightGuide> lights;
        for (const drift::ModelLight &light : model.params.lights) {
            if (!light.enabled)
                continue;
            drift::LightGuide guide;
            guide.position = parent.map(frame.toWorld(QVector3D(float(light.x), float(light.y), float(light.z))));
            guide.color = light.color;
            guide.spot = light.cone < 179.5;
            guide.cone = light.cone;
            guide.aim = parent.map(frame.aimWorld(light.aimX, light.aimY));
            // Back to the plane through the model's centre.
            guide.hasDrop = true;
            guide.drop = parent.map(frame.toWorld(QVector3D(float(light.x), float(light.y), 0.f)));
            guide.dropNormal = parent.mapVector(QVector3D(0.f, 0.f, -1.f)).normalized();
            lights.append(guide);
        }
        drift::addLightGuides(reliefGuides, lights, editorEye, clip.id == options.editor.selectedClipId);
    };
    const QSizeF layoutCanvas = editorView || faceView ? QSizeF(width, height) : QSizeF();
    const auto applyCamera = [&sceneView, sceneViewActive, layoutCanvas](GpuLayer &layer) {
        layer.viewProj = sceneView;
        layer.viewActive = sceneViewActive;
        layer.layoutCanvas = layoutCanvas;
    };
    // The pictures and masks a layer's track params read, built as a transition side is: on its own
    // track's transform and camera, with its lanes. They carry no track inputs of their own.
    const auto attachTrackInputs = [&](GpuLayer &layer) {
        for (const TrackParamRead &read : trackParamReads(project, layer.effects, timelineUs)) {
            if (!read.input.clip)
                continue;
            const TrackInputScope scope;
            const drift::Clip &source = *read.input.clip;
            GpuLayer input = buildGpuLayer(project, source, timelineUs, projectWidth, projectHeight, renderScale,
                                           width, height, fps,
                                           laneAdjustmentEffects(project, read.input.trackIndex, timelineUs, source.id),
                                           drift::laneMasksAt(project, read.input.trackIndex, timelineUs, source.id));
            if (!input.valid)
                continue;
            applyParent(input, read.input.trackIndex);
            applyCamera(input);
            layer.trackInputs.insert(read.key, std::make_shared<const GpuLayer>(std::move(input)));
        }
    };
    // One analysis per source for the whole scene, so two effects reading one source share it.
    // The Timeline mix is only analysed when an effect reads its globals.
    QHash<QString, std::shared_ptr<const AudioFrame>> audioFrames;
    const auto audioFrameFor = [&](const QString &trackId) {
        std::shared_ptr<const AudioFrame> &frame = audioFrames[trackId];
        if (!frame) {
            frame = std::make_shared<const AudioFrame>(
                analyzeAt(project, trackId, timelineUs, !options.deferAudioAnalysis));
        }
        return frame;
    };
    const auto attachAudioInputs = [&](GpuLayer &layer) {
        for (int i = 0; i < layer.effects.size(); ++i) {
            const drift::Effect &effect = layer.effects.at(i);
            const EffectPresetEntry *def = effect.catalogId.isEmpty() ? nullptr : effectDefForId(effect.catalogId);
            if (!def || !def->isGpu || !def->gpu.valid)
                continue;
            if (def->gpu.usesGlobalAudio && !layer.globalAudio)
                layer.globalAudio = audioFrameFor(QString());
            const QMap<QString, QVariant> params = resolvedEffectParameters(effect, *def);
            for (const drift::GpuSamplerParam &sampler : def->gpu.samplerParams) {
                if (sampler.type != drift::EffectParamType::Audio)
                    continue;
                layer.audioInputs.insert(QStringLiteral("%1/%2").arg(i).arg(sampler.key),
                                         audioFrameFor(params.value(sampler.key).toString()));
            }
        }
    };

    // Track 0 is topmost and composites in front, so emit back-to-front.
    const QList<drift::Track> &tracks = project.tracks();
    for (int ti = tracks.size() - 1; ti >= 0; --ti) {
        const drift::Track &track = tracks.at(ti);
        if (track.hidden || track.type == drift::TrackType::Audio)
            continue;
        // A transform layer draws nothing itself; transformParentsAt carries it to its tracks.
        if (track.isTransformLayer())
            continue;
        // Nor does the camera track: it contributes the viewpoint above and no pixels.
        if (track.isCameraLayer())
            continue;
        // A nested lane has no z-position of its own — it is drawn inside its parent's clips,
        // gathered below as laneEffects. Emitting it here would apply it to the whole canvas.
        if (track.isAdjustmentLane())
            continue;


        QSet<QString> transitionClipIds;
        drift::TimeUs transitionStart = 0;
        drift::TimeUs transitionEnd = 0;
        const drift::Transition *activeTransition =
            drift::activeTransitionAt(track, timelineUs, transitionStart, transitionEnd);
        if (activeTransition) {
            const drift::Clip *fromClip = drift::clipById(track, activeTransition->fromClipId);
            const drift::Clip *toClip = drift::clipById(track, activeTransition->toClipId);
            if (fromClip && toClip) {
                GpuItem item;
                item.isTransition = true;
                item.from = buildGpuLayer(project, *fromClip, timelineUs, projectWidth, projectHeight, renderScale,
                                          width, height, fps,
                                          laneAdjustmentEffects(project, ti, timelineUs, fromClip->id),
                                          drift::laneMasksAt(project, ti, timelineUs, fromClip->id));
                item.to = buildGpuLayer(project, *toClip, timelineUs, projectWidth, projectHeight, renderScale,
                                        width, height, fps,
                                        laneAdjustmentEffects(project, ti, timelineUs, toClip->id),
                                        drift::laneMasksAt(project, ti, timelineUs, toClip->id));
                applyParent(item.from, ti);
                applyParent(item.to, ti);
                // Both sides of a transition are placed before the shader mixes them, so each one
                // is framed by the camera just as a plain layer would be.
                applyCamera(item.from);
                applyCamera(item.to);
                item.progress =
                    drift::transitionProgress(*activeTransition, timelineUs, transitionStart, transitionEnd);
                // Time is measured from the start of the transition window so a
                // shader's u_time is a pure function of window position, like
                // u_progress.
                item.transitionTimeUs = timelineUs - transitionStart;
                if (const TransitionPresetEntry *def = transitionDefForId(activeTransition->kindId);
                    def && def->gpu.valid) {
                    item.transitionKey = QLatin1String(kTransitionCacheKeyPrefix) + activeTransition->kindId;
                    item.transitionGpu = &def->gpu;
                    item.transitionParams = resolvedTransitionParameters(*activeTransition, *def);
                }
                scene.items.append(item);

                transitionClipIds.insert(fromClip->id);
                transitionClipIds.insert(toClip->id);
            }
        }

        for (const drift::Clip &clip : track.clips) {
            if (transitionClipIds.contains(clip.id) || !clip.containsTime(timelineUs))
                continue;

            if (clip.type == drift::ClipType::Adjustment) {
                // An audio adjustment shares the timeline with the visual ones but belongs to the
                // mixer; rendering it here would blit the canvas for an empty effect chain.
                if (clip.adjustmentKind != drift::AdjustmentKind::VideoEffects
                    && clip.adjustmentKind != drift::AdjustmentKind::Mask) {
                    continue;
                }
                // A canvas-wide adjustment grades the camera's picture, which the 3D view is not.
                if (editorView)
                    continue;

                GpuItem item;
                item.isAdjustment = true;
                item.blend = clip.blendMode;
                item.layer.valid = true;
                item.layer.effects = resolvedClipEffects(clip, timelineUs - clip.timelineStart);
                // Standalone, so it masks the canvas composited so far and is its own host for the
                // media time base — there is no clip underneath it that the coverage belongs to.
                //
                // Not gated on the kind: a video-effects adjustment carries a mask to scope where
                // its chain lands, which is independent of a Mask adjustment carrying one as its
                // whole payload.
                if (clip.mask.contributes()) {
                    const drift::TimeUs maskTimeUs = timelineUs - clip.timelineStart;
                    const drift::Mask resolved = clip.mask.isAnimated()
                                                     ? clip.mask.resolvedAt(maskTimeUs)
                                                     : clip.mask;
                    fillGpuLayerMasks(item.layer, clip, {drift::LaneMask{resolved, clip.id, clip.timelineStart, clip.srcIn}},
                                      timelineUs, width, height, fps);
                }
                // Dafin: the whole frame being drawn, which is a face's own square in a panorama.
                item.layer.rect = QRectF(QPointF(0, 0), QSizeF(scene.canvasSize));
                item.layer.opacity = opacityForClip(clip, timelineUs);
                item.layer.clipTimeUs = timelineUs - clip.timelineStart;
                item.layer.frameRate = fps;
                item.layer.faceSlots = faceSlotsForClip(clip, item.layer.effects, timelineUs);
                scene.items.append(item);
                continue;
            }

            const bool editingText = !nested && clip.type == drift::ClipType::Text && options.textEdit.active()
                                     && options.textEdit.clipId == clip.id;
            GpuItem item;
            item.blend = clip.blendMode;
            // Dafin: the clip the pilot is moving, drawn where the pilot has it before it is keyed.
            drift::Clip piloted;
            const bool isPiloted = !nested && !options.pilot.clipId.isEmpty() && options.pilot.clipId == clip.id;
            if (isPiloted)
                piloted = pilotedClip(clip, options.pilot.clipPose, options.pilot.clipSized);
            item.layer = buildGpuLayer(project, isPiloted ? piloted : clip, timelineUs, projectWidth, projectHeight,
                                       renderScale, width, height, fps,
                                       laneAdjustmentEffects(project, ti, timelineUs, clip.id),
                                       drift::laneMasksAt(project, ti, timelineUs, clip.id), editingText);
            if (!item.layer.valid)
                continue;
            // Dafin: one eye of a stereo render shows that eye's half of a VR sky.
            if (options.eye >= 0 && item.layer.sky)
                item.layer.skyView = options.eye == 0 ? 1 : 2;
            applyParent(item.layer, ti);
            applyCamera(item.layer);
#ifdef DRIFT_WITH_SKIA
            rasterAtDrawnSize(item.layer, QSize(width, height));
#endif
            attachTrackInputs(item.layer);
            attachAudioInputs(item.layer);
            noteSelection(clip, item.layer);
            placeRelief(clip, item.layer);
            placeModelLights(clip, item.layer);
            applyDepthOcclusion(project, scene, item.layer, nearestOccluder, occluders);
            if (!nested && options.maskView.mode != MaskViewMode::Off && options.maskView.clipId == clip.id) {
                item.layer.maskView = options.maskView.mode;
                item.layer.maskViewTint = options.maskView.tint.isValid() ? options.maskView.tint
                                                                          : options.maskViewTint;
            }
            scene.items.append(item);
            liftNestedModels(scene, int(scene.items.size()) - 1, QSizeF(width, height));
            if (editingText)
                appendTextEditDecor(scene, item, clip, options.textEdit, timelineUs, projectWidth, projectHeight,
                                    renderScale);
            if (clip.type == drift::ClipType::Video || clip.type == drift::ClipType::Image) {
                nearestOccluder = {int(scene.items.size()) - 1,
                                   drift::loadDepthSidecarCached(clip.depthPath),
                                   clip.timelineToSourceUs(timelineUs)};
                occluders.insert(clip.id, nearestOccluder);
            }
        }
    }

    if (editorView)
        scene.editorLines = drift::buildEditorOverlay(guides) + reliefGuides;
    return scene;
}

} // namespace

drift::TimeUs FrameCompositor::maskMediaSourceTimeUs(const drift::Clip &host, const drift::Mask &mask,
                                                     drift::TimeUs adjustmentStartUs,
                                                     drift::TimeUs adjustmentSrcInUs, drift::TimeUs timelineUs)
{
    return maskMediaSourceUs(host, mask, adjustmentStartUs, adjustmentSrcInUs, timelineUs);
}

FrameCompositor::TextEditGeometry FrameCompositor::textEditGeometry(const drift::Clip &clip,
                                                                    const QString &renderedText,
                                                                    drift::TimeUs timelineUs, int projectWidth,
                                                                    int projectHeight, double renderScale)
{
    TextEditGeometry out;
    double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
    layoutRectForClip(clip, timelineUs, projectWidth, projectHeight, renderScale, 1.0, &x, &y, &w, &h,
                      &out.rotation);
    out.layoutRect = QRectF(x, y, w, h);
#ifdef DRIFT_WITH_SKIA
    if (w <= 0.5 || h <= 0.5)
        return out;
    const drift::TextStyle style = clip.textStyle.isAnimated()
                                       ? clip.textStyle.resolvedAt(timelineUs - clip.timelineStart)
                                       : clip.textStyle;
    out.set = textFragments(style, renderedText, out.layoutRect, renderScale, karaokeWordIndex(clip, timelineUs));
#else
    Q_UNUSED(renderedText);
#endif
    return out;
}

double FrameCompositor::clipCoverageAt(const drift::Project &project, const drift::Clip &clip,
                                       drift::TimeUs timelineUs, const QPointF &canvasPoint, double radiusPx)
{
    switch (clip.type) {
    case drift::ClipType::Text:
    case drift::ClipType::Shape:
    case drift::ClipType::Vector:
    case drift::ClipType::Scene:
    case drift::ClipType::Image:
        break;
    default:
        return -1.0;
    }
    const int projectW = project.width();
    const int projectH = project.height();
    if (projectW <= 0 || projectH <= 0)
        return -1.0;
    // A coarse render is plenty to tell ink from air, and keeps a click cheap.
    const double scale = qMin(1.0, 720.0 / double(projectH));
    const int canvasW = qMax(1, qRound(projectW * scale));
    const int canvasH = qMax(1, qRound(projectH * scale));
    const GpuLayer layer = buildGpuLayer(project, clip, timelineUs, projectW, projectH, scale, canvasW, canvasH,
                                         project.fps());
    if (!layer.valid || !layer.hasPixels())
        return clip.type == drift::ClipType::Image ? -1.0 : 0.0; // an unreadable image stays clickable
    if (layer.opacity < 0.02)
        return 0.0;
    if (layer.screenSpace || layer.hasParent || layer.pose3d.isActive() || layer.rect.width() < 0.5
        || layer.rect.height() < 0.5)
        return -1.0;

    QImage image;
    QRectF crop(0, 0, 1, 1);
    if (layer.vector) {
#ifdef DRIFT_WITH_SKIA
        image = drift::skia::SkiaRuntime::rasterize(*layer.vector);
#endif
    } else if (!layer.source.isNull()) {
        image = layer.source;
        crop = layer.videoCrop;
    }
    if (image.isNull())
        return -1.0;

    // Canvas point -> the layer's own unit square: undo its turn about the centre, then its flips.
    const QPointF p = canvasPoint * scale;
    const QPointF c = layer.rect.center();
    const double r = qDegreesToRadians(-layer.rotation);
    const double dx = p.x() - c.x();
    const double dy = p.y() - c.y();
    double u = (dx * std::cos(r) - dy * std::sin(r)) / layer.rect.width() + 0.5;
    double v = (dx * std::sin(r) + dy * std::cos(r)) / layer.rect.height() + 0.5;
    if (layer.flipH)
        u = 1.0 - u;
    if (layer.flipV)
        v = 1.0 - v;

    const double imgX = (crop.x() + u * crop.width()) * image.width();
    const double imgY = (crop.y() + v * crop.height()) * image.height();
    const double pxPerCanvasX = image.width() * crop.width() / layer.rect.width() * scale;
    const double pxPerCanvasY = image.height() * crop.height() / layer.rect.height() * scale;
    const int rx = qBound(0, qCeil(radiusPx * pxPerCanvasX), 24);
    const int ry = qBound(0, qCeil(radiusPx * pxPerCanvasY), 24);
    const int cx = qFloor(imgX);
    const int cy = qFloor(imgY);
    // A cut-away crop edge counts as empty, like the area outside the picture.
    const int minX = qMax(0, qFloor(crop.left() * image.width()));
    const int maxX = qMin(image.width() - 1, qCeil(crop.right() * image.width()) - 1);
    const int minY = qMax(0, qFloor(crop.top() * image.height()));
    const int maxY = qMin(image.height() - 1, qCeil(crop.bottom() * image.height()) - 1);
    if (!image.hasAlphaChannel()) {
        const bool inside = cx + rx >= minX && cx - rx <= maxX && cy + ry >= minY && cy - ry <= maxY;
        return inside ? layer.opacity : 0.0;
    }
    int best = 0;
    for (int y = qMax(minY, cy - ry); y <= qMin(maxY, cy + ry) && best < 255; ++y) {
        for (int x = qMax(minX, cx - rx); x <= qMin(maxX, cx + rx); ++x) {
            if (rx > 0 && ry > 0) {
                const double ex = double(x - cx) / rx;
                const double ey = double(y - cy) / ry;
                if (ex * ex + ey * ey > 1.0)
                    continue;
            }
            best = qMax(best, qAlpha(image.pixel(x, y)));
        }
    }
    return layer.opacity * best / 255.0;
}

void FrameCompositor::clearStillImageCache()
{
    QMutexLocker lock(&g_stillMutex);
    g_stillCache.clear();
    g_stillLru.clear();
    g_stillBytes = 0;
}

QImage FrameCompositor::compositeAt(drift::TimeUs timelineUs) const
{
    return compositeAt(timelineUs, RenderOptions{});
}

bool FrameCompositor::prepare(drift::TimeUs timelineUs, const RenderOptions &options, GpuScene *sceneOut,
                              int *widthOut, int *heightOut, double *renderScaleOut) const
{
    if (!m_project)
        return false;

    const int projectWidth = m_project->width();
    const int projectHeight = m_project->height();
    const double renderScale = qBound(kMinPreviewScale, options.previewScale, qMax(1.0, options.maxScale));
    const int width = qMax(1, static_cast<int>(std::lround(projectWidth * renderScale)));
    const int height = qMax(1, static_cast<int>(std::lround(projectHeight * renderScale)));
    if (width <= 0 || height <= 0)
        return false;

    const AllowProxiesScope proxies(options.allowProxies);
    const BrushAtRestScope brushAtRest(options.brushAtRest);
    // Covers the warm below and every read buildGpuScene makes, nested timelines included.
    const ClipReaderPool::ApproximateSeekScope approximate(options.approximateSeek);
    const NestedViewsScope nestedViews(m_nestedViews);
    QSet<QString> videoPaths;
    QSet<QString> audioPaths;
    collectActivePaths(m_project, timelineUs, videoPaths, audioPaths);
    // Dafin: while frames have a deadline (playback, export), the audio of clips starting within
    // the lookahead is retained too, so its worker opens the file now. Otherwise the audio thread's
    // first read of a new file waited behind avformat_find_stream_info: a gap on slow disks.
    // Sampled twice so a clip shorter than the lookahead is not stepped over.
    if (options.readAheadUs > 0) {
        QSet<QString> upcomingVideo;
        collectActivePaths(m_project, timelineUs + kClipLookaheadUs / 2, upcomingVideo, audioPaths);
        collectActivePaths(m_project, timelineUs + kClipLookaheadUs, upcomingVideo, audioPaths);
    }
    ClipReaderPool::instance().retainActivePaths(videoPaths, audioPaths);
    ClipReaderPool::instance().setReadAheadUs(options.readAheadUs);

    // Start every clip's decode before compositing anything, so they run in
    // parallel across the per-path worker threads rather than serially below.
    // Only while frames have a deadline: playback and export set read-ahead, a paused seek does not.
    const drift::TimeUs lookaheadUs = options.readAheadUs > 0 ? kClipLookaheadUs : 0;
    const auto videoRequests = collectVideoRequests(m_project, timelineUs, width, height, renderScale, lookaheadUs);
    ClipReader::setActiveVideoStreams(int(videoRequests.size()));
    ClipReaderPool::instance().warmVideoFrames(videoRequests);

    *widthOut = width;
    *heightOut = height;
    *renderScaleOut = renderScale;
    if (sceneOut)
        *sceneOut = buildGpuScene(*m_project, timelineUs, width, height, renderScale, options);
    return true;
}

QImage FrameCompositor::compositeAt(drift::TimeUs timelineUs, const RenderOptions &options) const
{
    GpuScene scene;
    int width = 0;
    int height = 0;
    double renderScale = 1.0;
    if (!prepare(timelineUs, options, &scene, &width, &height, &renderScale))
        return {};

    return GpuCompositor::render(scene);
}

GpuFrameTexture FrameCompositor::compositeToTextureAt(drift::TimeUs timelineUs,
                                                      const RenderOptions &options) const
{
    if (!GpuCompositor::isAvailable())
        return {};

    GpuScene scene;
    int width = 0;
    int height = 0;
    double renderScale = 1.0;
    if (!prepare(timelineUs, options, &scene, &width, &height, &renderScale))
        return {};

    return GpuCompositor::renderToTexture(scene);
}

bool FrameCompositor::buildSceneAt(drift::TimeUs timelineUs, const RenderOptions &options,
                                   GpuScene *sceneOut) const
{
    int width = 0;
    int height = 0;
    double renderScale = 1.0;
    return prepare(timelineUs, options, sceneOut, &width, &height, &renderScale);
}

void setScenePreviewBlur(bool on)
{
    g_scenePreviewBlur.store(on, std::memory_order_relaxed);
}

bool scenePreviewBlur()
{
    return g_scenePreviewBlur.load(std::memory_order_relaxed);
}
