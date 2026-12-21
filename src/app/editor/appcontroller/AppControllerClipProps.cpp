#include "engine/platform/AndroidUri.h"
#include "app/editor/appcontroller/AppControllerInternal.h"
#include "core/animation/SpeedRamp.h"
#include "app/jobs/vision/TrackingController.h"
#include "engine/packages/effects/EffectCatalog.h"
#include "app/mcp/McpController.h"

#include "core/text/TextPresetStore.h"
#include "engine/packages/assets/FontCatalog.h"
#include "app/online/fonts/GoogleFonts.h"
// Engine-internal by its own header comment, and included here only for releaseCaches(): the GPU
// caches have no other owner outside src/engine to ask. A one-line forwarder on GpuCompositor
// would restore the boundary.
#include "engine/encode/proxies/ProxyNaming.h"
#include "engine/encode/proxies/DafinProxyPolicy.h"
#include "engine/encode/proxies/ReverseProxyCache.h"
#include "engine/encode/proxies/ReverseRenderer.h"
#ifdef DRIFT_WITH_SKIA
#include "engine/render2d/text/SkiaTextPainter.h"
#endif


#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <QScopedValueRollback>

#include <cmath>
using namespace drift::appdetail;
using drift::mcpdetail::findClipById;
using drift::mcpdetail::runBeatAnalysis;
using namespace drift::appcontroller_detail;

namespace {

void applyLegacyTextAnimationPatch(drift::TextAnimationSet *set, const QString &which, const QVariantMap &m)
{
    if (m.isEmpty())
        return;
    drift::TextAnimationSlot *slot = which == QLatin1String("animIn") ? &set->in : &set->out;
    QVariantMap current = legacyTextAnimationMap(*slot);
    for (auto it = m.constBegin(); it != m.constEnd(); ++it)
        current.insert(it.key(), *it);
    const QString kind = current.value(QStringLiteral("kind")).toString();
    if (m.contains(QStringLiteral("kind")) || !slot->isActive()) {
        bool isLoop = false;
        drift::TextAnimationSlot rebuilt = drift::legacyTextAnimationSlot(
            kind, drift::secondsToUs(qBound(0.0, current.value(QStringLiteral("duration")).toDouble(), 10.0)),
            current.value(QStringLiteral("ease")).toString(), current.value(QStringLiteral("unit")).toString(),
            drift::secondsToUs(qBound(0.0, current.value(QStringLiteral("stagger")).toDouble(), 2.0)),
            current.value(QStringLiteral("order")).toString(), &isLoop);
        if (isLoop && which == QLatin1String("animIn")) {
            set->loop = rebuilt;
            *slot = drift::TextAnimationSlot{};
        } else {
            *slot = rebuilt;
        }
        return;
    }
    QVariantMap shortcuts;
    for (const char *key : {"duration", "stagger", "unit", "order", "ease"})
        if (m.contains(QLatin1String(key)))
            shortcuts.insert(QLatin1String(key), m.value(QLatin1String(key)));
    applyTextAnimationSlotPatch(slot, shortcuts);
}

// The well-known legacy layer, created with the legacy defaults when the style has none.
drift::TextShadingLayer *ensureLegacyLayer(drift::TextStyle &s, drift::TextLayerKind kind)
{
    if (drift::TextShadingLayer *existing = drift::firstTextLayerOfKind(s.layers, kind, false))
        return existing;
    drift::TextShadingLayer layer;
    switch (kind) {
    case drift::TextLayerKind::Fill:
        layer = drift::solidFillLayer(Qt::white);
        break;
    case drift::TextLayerKind::Stroke:
        layer = drift::strokeLayer(2.0, Qt::black);
        break;
    case drift::TextLayerKind::Shadow:
        layer = drift::shadowLayer(Qt::black, 0.0, 4.0, 8.0, 0.6);
        break;
    case drift::TextLayerKind::Glow:
        layer = drift::glowLayer(Qt::white, 18.0, 0.8);
        break;
    case drift::TextLayerKind::Extrude:
        layer = drift::solidFillLayer(QColor(40, 40, 40), QStringLiteral("extrude"));
        layer.kind = drift::TextLayerKind::Extrude;
        layer.width = 6.0;
        break;
    }
    layer.enabled = false;
    if (drift::findTextLayer(s.layers, layer.id))
        layer.id = drift::mintTextLayerId(s.layers);
    const int index = naturalLayerIndex(s.layers, kind);
    s.layers.insert(index, layer);
    return &s.layers[index];
}

void applyWordAccentPatch(drift::WordAccent *accent, const QVariantMap &m)
{
    if (m.contains(QStringLiteral("rule")))
        accent->rule = drift::wordAccentRuleFromString(m.value(QStringLiteral("rule")).toString());
    if (m.contains(QStringLiteral("n")))
        accent->n = qBound(1, m.value(QStringLiteral("n")).toInt(), 16);
    if (m.contains(QStringLiteral("phase")))
        accent->phase = qBound(0, m.value(QStringLiteral("phase")).toInt(), 16);
    if (m.contains(QStringLiteral("colorEnabled")))
        accent->colorEnabled = m.value(QStringLiteral("colorEnabled")).toBool();
    if (m.contains(QStringLiteral("color")))
        accent->color = QColor(m.value(QStringLiteral("color")).toString());
    if (m.contains(QStringLiteral("sizeScale")))
        accent->sizeScale = qBound(0.25, m.value(QStringLiteral("sizeScale")).toDouble(), 4.0);
    if (m.contains(QStringLiteral("outlineEnabled")))
        accent->outlineEnabled = m.value(QStringLiteral("outlineEnabled")).toBool();
    if (m.contains(QStringLiteral("outlineWidth")))
        accent->outlineWidth = qMax(0.0, m.value(QStringLiteral("outlineWidth")).toDouble());
    if (m.contains(QStringLiteral("outlineColor")))
        accent->outlineColor = QColor(m.value(QStringLiteral("outlineColor")).toString());
    applyTextHighlightPatch(&accent->highlight, m.value(QStringLiteral("highlight")).toMap());
}

QList<drift::SubtitleCue> subtitleCuesFromMap(const QVariantList &list)
{
    QList<drift::SubtitleCue> cues;
    cues.reserve(list.size());
    for (const QVariant &value : list) {
        const QVariantMap map = value.toMap();
        drift::SubtitleCue cue;
        cue.startUs = drift::secondsToUs(map.value(QStringLiteral("start")).toDouble());
        cue.endUs = drift::secondsToUs(map.value(QStringLiteral("end")).toDouble());
        cue.text = map.value(QStringLiteral("text")).toString();
        cue.source = map.value(QStringLiteral("source")).toString();
        cues.append(cue);
    }
    drift::sortSubtitleCues(cues);
    return cues;
}

constexpr drift::TimeUs kDefaultSubtitleCueDurationUs = 3 * drift::kUsPerSecond;
} // namespace

void AppController::beginPreviewDrag(const QString &undoText)
{
    // A press straight after keyboard nudges would otherwise take their result as its "before"
    // and the nudges would lose their undo step.
    if (m_previewDragAuto)
        commitPreviewDrag();
    m_previewDragBefore = m_project;
    m_previewDragActive = true;
    m_previewDragDirty = false;
    // The gesture's target and baseline, both of which another owner's edit can invalidate while
    // the press is held: the id survives a lane row being inserted under it, and the revision
    // says whether m_previewDragBefore is still this document's immediate past.
    m_previewDragClipId = m_mcpController->clipId(m_selectedTrack, m_selectedClip);
    m_previewDragRevision = m_mcpController->revision();
    m_previewDragText = undoText.isEmpty() ? tr("Edit clip") : undoText;
    emit previewDragActiveChanged();
}

int AppController::previewDragTrack() const
{
    if (!m_previewDragActive)
        return -1;
    if (m_previewDragClipId.isEmpty())
        return m_selectedTrack;
    return m_mcpController->locateClip(m_previewDragClipId).first;
}

int AppController::previewDragClip() const
{
    if (!m_previewDragActive)
        return -1;
    if (m_previewDragClipId.isEmpty())
        return m_selectedClip;
    return m_mcpController->locateClip(m_previewDragClipId).second;
}

void AppController::beginImplicitPreviewDrag(const QString &undoText)
{
    if (!m_previewDragActive) {
        beginPreviewDrag(undoText);
        m_previewDragAuto = true;
    }
    if (m_previewDragAuto)
        m_previewAutoCommit->start();
}

void AppController::emitPreviewFrame()
{
    // notifyTracksChanged() also notifies selectedClipDataChanged via connection, and the
    // tracksChanged handler already schedules the composite. No setPlayheadUs here: its
    // refreshFrame() raced the handler's and rendered every edit twice.
    notifyTracksChanged();
}

void AppController::emitPreviewEdit(int trackIndex, int clipIndex, const QStringList &keys)
{
    m_previewDragDirty = true;
    // Multicam refreshes its tiles off tracksChanged, and a batch owes one at its end anyway.
    if (m_multicamActive || m_tracksBatchDepth > 0) {
        emitPreviewFrame();
        return;
    }
    // Only the lazily rebuilt caches are dropped; the timeline models, selectedClipData and
    // every inspector catch up once in commitPreviewDrag. Per-move fan-out of tracksChanged was
    // what made these drags lag.
    m_tracksCacheValid = false; // kept for revision matching, see notifyTracksChanged()
    m_durationCacheValid = false;
    m_playback.notifyProjectEdited();
    emit clipPropertiesPreviewed(trackIndex, clipIndex, keys);
}

void AppController::previewSetClipPosition(int trackIndex, int clipIndex, double xPixels, double yPixels)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    beginImplicitPreviewDrag(tr("Move clip"));
    const drift::TimeUs relative = qMax<drift::TimeUs>(0, m_playheadUs - clip.timelineStart);
    const bool wroteX = writeKeyframeValue(clip.transformX, relative, xPixels, autoKeyFor(clip, QStringLiteral("x"), &clip.transformX), false);
    const bool wroteY = writeKeyframeValue(clip.transformY, relative, yPixels, autoKeyFor(clip, QStringLiteral("y"), &clip.transformY), false);
    if (!wroteX && !wroteY) {
        emit transformBlocked(tr("Turn on Auto keyframes to move this"));
        return;
    }

    emitPreviewEdit(trackIndex, clipIndex, {QStringLiteral("x"), QStringLiteral("y")});
}

void AppController::previewSetClipSize(int trackIndex, int clipIndex, double widthPixels, double heightPixels)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    beginImplicitPreviewDrag(tr("Resize clip"));
    const drift::TimeUs relative = qMax<drift::TimeUs>(0, m_playheadUs - clip.timelineStart);
    const bool wroteW =
        writeKeyframeValue(clip.transformW, relative, qMax(1.0, widthPixels), autoKeyFor(clip, QStringLiteral("width"), &clip.transformW), false);
    const bool wroteH =
        writeKeyframeValue(clip.transformH, relative, qMax(1.0, heightPixels), autoKeyFor(clip, QStringLiteral("height"), &clip.transformH), false);
    if (!wroteW && !wroteH) {
        emit transformBlocked(tr("Turn on Auto keyframes to resize this"));
        return;
    }

    emitPreviewEdit(trackIndex, clipIndex, {QStringLiteral("width"), QStringLiteral("height")});
}

void AppController::previewSetClipRect(int trackIndex, int clipIndex, double xPixels, double yPixels,
                                       double widthPixels, double heightPixels)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    beginImplicitPreviewDrag(tr("Transform clip"));
    const drift::TimeUs relative = qMax<drift::TimeUs>(0, m_playheadUs - clip.timelineStart);
    bool wrote = false;
    wrote = writeKeyframeValue(clip.transformX, relative, xPixels, autoKeyFor(clip, QStringLiteral("x"), &clip.transformX), false) || wrote;
    wrote = writeKeyframeValue(clip.transformY, relative, yPixels, autoKeyFor(clip, QStringLiteral("y"), &clip.transformY), false) || wrote;
    wrote = writeKeyframeValue(clip.transformW, relative, qMax(1.0, widthPixels), autoKeyFor(clip, QStringLiteral("width"), &clip.transformW), false)
            || wrote;
    wrote = writeKeyframeValue(clip.transformH, relative, qMax(1.0, heightPixels), autoKeyFor(clip, QStringLiteral("height"), &clip.transformH), false)
            || wrote;
    if (!wrote) {
        emit transformBlocked(tr("Turn on Auto keyframes to change this"));
        return;
    }

    emitPreviewEdit(trackIndex, clipIndex,
                    {QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("width"),
                     QStringLiteral("height")});
}

void AppController::previewSetClipRotation(int trackIndex, int clipIndex, double degrees)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    beginImplicitPreviewDrag(tr("Rotate clip"));
    const drift::TimeUs relative = qMax<drift::TimeUs>(0, m_playheadUs - clip.timelineStart);
    if (!writeKeyframeValue(clip.rotation, relative, degrees, autoKeyFor(clip, QStringLiteral("rotation"), &clip.rotation), false)) {
        emit transformBlocked(tr("Turn on Auto keyframes to rotate this"));
        return;
    }

    emitPreviewEdit(trackIndex, clipIndex, {QStringLiteral("rotation")});
}

void AppController::previewSetClipKeyframe(int trackIndex, int clipIndex, const QString &prop,
                                           double atSeconds, double value)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;
    // Announced under the caller's indices: listeners address the clip they are showing, not
    // the adjustment the write lands on.
    const int announceTrack = trackIndex;
    const int announceClip = clipIndex;
    // "fx.<i>.<param>" addresses the effect stack, which now lives on the adjustment
    // linked to this clip. Transform props are untouched by this.
    redirectToKeyframeHost(&trackIndex, &clipIndex, prop);

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    beginImplicitPreviewDrag(tr("Edit keyframe"));
    const drift::TimeUs rel = qMax<drift::TimeUs>(0, drift::secondsToUs(atSeconds) - clip.timelineStart);
    // Decided before the write: the write itself may make the property animated.
    const bool keyHere = autoKeyFor(clip, prop);
    if (!writeClipPropValue(clip, prop, rel, value, keyHere, /*force=*/false)) {
        emit transformBlocked(tr("Turn on Auto keyframes to edit this"));
        return;
    }

    QStringList affected = {prop};
    if (m_positionLinked && (prop == QLatin1String("x") || prop == QLatin1String("y"))) {
        const QString otherProp = (prop == QLatin1String("x")) ? QStringLiteral("y") : QStringLiteral("x");
        drift::KeyframeTrack<double> *otherKt = keyframeTrackForProp(clip, otherProp, false);
        if (otherKt && !otherKt->isEmpty()) {
            const drift::TimeUs otherNearest = otherKt->nearestKeyframe(rel, kKeyframeToleranceUs);
            // Dafin: the partner keys along whenever this write keyed the playhead — Auto
            // keyframes, or (Filmora) a property that already animates — so linked X/Y stay one
            // position. Drift did this with Auto keyframes only.
            if (otherNearest < 0 && keyHere) {
                const double otherVal = otherKt->evaluateAt(rel);
                if (writeClipPropValue(clip, otherProp, rel, otherVal, /*autoKey=*/true, /*force=*/false))
                    affected.append(otherProp);
            }
        }
    }

    emitPreviewEdit(announceTrack, announceClip, affected);
}

void AppController::previewSetEffectParam(int trackIndex, int clipIndex, int effectIndex,
                                          const QString &key, double value)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;
    const int announceTrack = trackIndex;
    const int announceClip = clipIndex;
    // The stack lives on the adjustment linked to this clip, not on the clip.
    if (!redirectToEffectHost(&trackIndex, &clipIndex, drift::AdjustmentKind::VideoEffects,
                              /*create=*/false)) {
        return;
    }

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (effectIndex < 0 || effectIndex >= clip.effects.size())
        return;
    if (key.isEmpty())
        return;

    beginImplicitPreviewDrag(tr("Edit effect"));

    const EffectPresetEntry *def = effectDefForId(clip.effects[effectIndex].catalogId);
    bool asBoolean = false;
    if (def) {
        for (const drift::EffectParamSpec &param : def->meta.parameters) {
            if (param.key == key) {
                asBoolean = param.isBoolean();
                break;
            }
        }
    }
    if (asBoolean)
        clip.effects[effectIndex].parameters.insert(key, value > 0.5);
    else
        clip.effects[effectIndex].parameters.insert(key, value);
    emitPreviewEdit(announceTrack, announceClip,
                    {QStringLiteral("fx.%1.%2").arg(effectIndex).arg(key)});
}

void AppController::previewSetEffectEnabled(int trackIndex, int clipIndex, int effectIndex,
                                            bool enabled)
{
    if (!m_previewDragActive || trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;
    const int announceTrack = trackIndex;
    const int announceClip = clipIndex;
    if (!redirectToEffectHost(&trackIndex, &clipIndex, drift::AdjustmentKind::VideoEffects,
                              /*create=*/false)) {
        return;
    }

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;
    drift::Clip &clip = track.clips[clipIndex];
    if (effectIndex < 0 || effectIndex >= clip.effects.size()
        || clip.effects[effectIndex].enabled == enabled) {
        return;
    }

    clip.effects[effectIndex].enabled = enabled;
    emitPreviewEdit(announceTrack, announceClip,
                    {QStringLiteral("fx.%1.enabled").arg(effectIndex)});
}

QColor AppController::imagePixel(const QImage &image, int x, int y) const
{
    if (!image.valid(x, y))
        return Qt::transparent;
    return image.pixelColor(x, y);
}

void AppController::previewSetClipSpeed(int trackIndex, int clipIndex, double speed)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type != drift::ClipType::Video && clip.type != drift::ClipType::Audio
        && clip.type != drift::ClipType::Composite)
        return;

    if (!m_previewDragActive)
        beginPreviewDrag(tr("Speed changed"));

    const drift::Project before = m_project;
    // Dafin: Filmora's 0.01×–100× (drift::kMinUniformSpeed..kMaxUniformSpeed).
    clip.speed = qBound(drift::kMinUniformSpeed, speed, drift::kMaxUniformSpeed);
    clip.syncSrcOutFromSpeed(sourceDurationForClip(clip));
    syncLinkedPartnersFrom(m_project, clip);
    drift::retimeLinkedSubtitles(before, m_project);
    emitPreviewFrame();
}

void AppController::previewSetClipFade(int trackIndex, int clipIndex, double fadeInSeconds, double fadeOutSeconds)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    if (!m_previewDragActive)
        beginPreviewDrag(tr("Adjust fade"));

    drift::Clip &clip = track.clips[clipIndex];
    drift::TimeUs fin = qMax<drift::TimeUs>(0, drift::secondsToUs(fadeInSeconds));
    drift::TimeUs fout = qMax<drift::TimeUs>(0, drift::secondsToUs(fadeOutSeconds));
    fin = qMin(fin, clip.timelineDuration);
    fout = qMin(fout, clip.timelineDuration - fin);
    clip.fadeInUs = fin;
    clip.fadeOutUs = fout;
    if (clip.type != drift::ClipType::Audio && clip.type != drift::ClipType::Subtitle) {
        setEdgeAnimationDuration(clip, true, fin);
        setEdgeAnimationDuration(clip, false, fout);
    }
    syncLinkedPartnersFrom(m_project, clip);
    emitPreviewFrame();
}

void AppController::previewSetClipMask(int trackIndex, int clipIndex, const QVariantMap &maskMap)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    beginImplicitPreviewDrag(tr("Mask changed"));

    writeClipMask(trackIndex, clipIndex, maskFromMap(maskMap));
    emitPreviewEdit(trackIndex, clipIndex, {QStringLiteral("mask.*")});
}

void AppController::commitPreviewDrag()
{
    if (!m_previewDragActive)
        return;

    m_previewAutoCommit->stop();
    m_previewDragAuto = false;
    m_previewDragActive = false;
    m_previewDragClipId.clear();
    m_previewDragRevision = -1;
    emit previewDragActiveChanged();
    // A press that never moved, or a drag whose every write was refused.
    if (!m_previewDragDirty)
        return;
    m_previewDragDirty = false;

    const QString text = m_previewDragText.isEmpty() ? tr("Edit clip") : m_previewDragText;
    // A drag edits the selected clip in place; when the clip under the selection is the one that
    // was there at the press, nothing about the selection needs announcing.
    const auto selectedId = [this](const drift::Project &project) {
        if (m_selectedTrack < 0 || m_selectedTrack >= project.tracks().size())
            return QString();
        const drift::Track &track = project.tracks().at(m_selectedTrack);
        return m_selectedClip >= 0 && m_selectedClip < track.clips.size() ? track.clips.at(m_selectedClip).id
                                                                          : QString();
    };
    const QString before = selectedId(m_previewDragBefore);
    const QScopedValueRollback quietSelection(m_quietSelection, !before.isEmpty() && before == selectedId(m_project));
    // As in pushProjectEdit: a dragged element that follows a tracked point keeps where it was
    // dropped as its offset from the point, in this same undo step.
    if (m_tracking)
        m_tracking->syncAutoFollow(m_previewDragBefore);
    // Dafin: a split screen whose edge was dragged longer carries its cells on, in this same step.
    syncSplitScreenLengths();
    if (!m_mcpController->undoSuspended()) {
        const QScopedValueRollback quietPush(m_quietUndoPush, true);
        auto *command = new drift::ProjectSnapshotCommand(&m_project, m_previewDragBefore, m_project, text,
                                                          lastHistoryState());
        // Dafin: as in pushProjectEdit, the project already holds the step's result.
        command->adoptApplied();
        m_undoStack.push(command);
    }
    finishEdit(text);
}

void AppController::beginEditGroup()
{
    if (m_editGroupRevision >= 0)
        return;
    m_editGroupRevision = m_mcpController->revision();
    m_mcpController->beginBatch();
}

bool AppController::endEditGroup(const QString &undoText)
{
    if (m_editGroupRevision < 0)
        return false;
    const bool changed = m_mcpController->revision() != m_editGroupRevision;
    m_editGroupRevision = -1;
    m_mcpController->endBatch(undoText.isEmpty() ? tr("Edit value") : undoText, changed);
    return changed;
}

void AppController::cancelPreviewDrag()
{
    if (!m_previewDragActive)
        return;

    m_previewAutoCommit->stop();
    m_previewDragAuto = false;
    m_previewDragDirty = false;
    // m_previewDragBefore is the whole project as it was at the press. Restoring it is only
    // dropping this gesture's preview while it is still this document's immediate past; once
    // another owner has settled an edit on top of it (a scene-split or caption job finishing,
    // say) the same assignment would also erase that work, which is never what cancelling a
    // slider means. Interference is rare, so the gesture keeps what is on the clip instead and
    // lets the caller's final setter write the intended value over it: nothing is lost either
    // way, and only the undo baseline is less tidy.
    if (m_previewDragRevision < 0 || m_mcpController->revision() == m_previewDragRevision) {
        const auto transcripts = m_project.transcripts();
        m_project = m_previewDragBefore;
        m_project.setTranscripts(transcripts);
    }
    m_previewDragClipId.clear();
    m_previewDragRevision = -1;
    m_previewDragActive = false;
    emit previewDragActiveChanged();
    emitPreviewFrame();
}

void AppController::setClipStart(int trackIndex, int clipIndex, double start)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    const drift::Project before = m_project;
    drift::Clip &clip = track.clips[clipIndex];
    const drift::TimeUs oldStart = clip.timelineStart;
    clip.timelineStart = drift::resolveClipStart(m_project, track, clipIndex, drift::secondsToUs(start),
                                                 clip.timelineDuration, m_snapEnabled, m_playheadUs,
                                                 extraSnapTargets());
    applyRippleShift(track, clipIndex, clip.timelineStart - oldStart);
    pushProjectEdit(before, tr("Start updated"));
    finishEdit(tr("Start updated"));
}

void AppController::setClipDuration(int trackIndex, int clipIndex, double duration)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    const drift::Project before = m_project;
    drift::Clip &clip = track.clips[clipIndex];
    const drift::TimeUs maxSource = sourceDurationForClip(clip);
    const bool syntheticVisual = isSyntheticTimelineClip(clip);
    const drift::TimeUs maxSourceSpan =
        syntheticVisual ? syntheticClipMaxDurationUs()
                        : (clip.reverse ? clip.srcOut : (maxSource > clip.srcIn ? maxSource - clip.srcIn : 0));
    // Dafin: a GIF repeats past its last frame, so its length is not capped by the file's.
    const drift::TimeUs maxDuration =
        (syntheticVisual || clip.loopsSource())
            ? (syntheticVisual ? maxSourceSpan : syntheticClipMaxDurationUs())
            : (clip.effectiveSpeed() > 0.0
                   ? static_cast<drift::TimeUs>(
                         llround(static_cast<double>(maxSourceSpan) / clip.effectiveSpeed()))
                   : maxSourceSpan);
    clip.timelineDuration = qBound(drift::minClipDurationUs(m_project.fps()), drift::secondsToUs(duration), maxDuration);
    if (syntheticVisual) {
        syncSyntheticSourceRange(clip);
    } else {
        const drift::TimeUs span = clip.sourceSpanUs();
        if (clip.reverse)
            clip.srcIn = qMax<drift::TimeUs>(0, clip.srcOut - span);
        else
            clip.srcOut = qMin(clip.srcIn + span, maxSource);
    }
    if (editCreatesCompleteOverlap(before, m_project)) {
        m_project = before;
        setLastMessage(tr("A clip can't completely cover another"), QStringLiteral("warning"));
        return;
    }
    pushProjectEdit(before, tr("Duration updated"));
    finishEdit(tr("Duration updated"));
}

namespace {

// Dafin: typing or pasting text refits the box around it (core/text/TextBoxFit.h). `ref` and
// `oldText` are the box and text from before the edit, so an edit made key by key does not drift.
// A box whose size is animated is left alone, since there is no single size to set, and a moving one
// only changes size. Returns whether the box changed.
drift::TextBox textBoxOf(const drift::Clip &clip, int projectWidth, int projectHeight)
{
    const auto value = [](const drift::KeyframeTrack<double> &track, double fallback) {
        return track.isEmpty() ? fallback : track.evaluateAt(track.keyframes().firstKey());
    };
    return {value(clip.transformX, 0.0), value(clip.transformY, 0.0), value(clip.transformW, projectWidth),
            value(clip.transformH, projectHeight)};
}

bool fitTextBoxToText(drift::Clip &clip, const drift::TextBox &ref, const QString &oldText, const QString &newText,
                      int projectWidth, int projectHeight)
{
#ifdef DRIFT_WITH_SKIA
    // A full-frame title is never fitted to its words: its box is the frame.
    if (clip.type != drift::ClipType::Text || clip.textStyle.frameInset > 0.0 || clip.transformW.keyframes().size() > 1
        || clip.transformH.keyframes().size() > 1)
        return false;
    const drift::TextStyle &style = clip.textStyle;
    const bool moves = clip.transformX.keyframes().size() > 1 || clip.transformY.keyframes().size() > 1;
    const bool turns = clip.rotation.keyframes().size() > 1;
    const double rotation =
        clip.rotation.isEmpty() ? 0.0 : clip.rotation.evaluateAt(clip.rotation.keyframes().firstKey());
    const auto measure = [&style](const QString &text, double width) {
        return drift::text::measureText(drift::applyTextCase(text, style.textCase), style, width, 1.0);
    };
    drift::TextBox box = drift::fitTextBox(ref, oldText, newText, projectWidth, projectHeight, turns ? 0.0 : rotation,
                                           style.align, style.valign, measure);
    // Bent text is drawn on an arc, so its line widths say nothing about the room it needs.
    if (drift::text::textBendRise(style) > 0.0) {
        box.w = ref.w;
        box.x = ref.x;
    }

    const drift::TextBox now = textBoxOf(clip, projectWidth, projectHeight);
    bool changed = false;
    const auto write = [&changed](drift::KeyframeTrack<double> &track, double from, double to) {
        if (qAbs(from - to) < 0.01)
            return;
        track.setKeyframe(track.isEmpty() ? 0 : track.keyframes().firstKey(), to);
        changed = true;
    };
    if (!moves) {
        write(clip.transformX, now.x, box.x);
        write(clip.transformY, now.y, box.y);
    }
    write(clip.transformW, now.w, box.w);
    write(clip.transformH, now.h, box.h);
    return changed;
#else
    Q_UNUSED(clip);
    Q_UNUSED(ref);
    Q_UNUSED(oldText);
    Q_UNUSED(newText);
    Q_UNUSED(projectWidth);
    Q_UNUSED(projectHeight);
    return false;
#endif
}

} // namespace

void AppController::setClipTextContent(int trackIndex, int clipIndex, const QString &text)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type != drift::ClipType::Text)
        return;

    const drift::Project before = m_project;
    const drift::TextBox box = textBoxOf(clip, m_project.width(), m_project.height());
    const QString oldText = clip.textContent;
    clip.textContent = text.trimmed();
    clip.name = clip.textContent.left(32);
    fitTextBoxToText(clip, box, oldText, clip.textContent, m_project.width(), m_project.height());
    pushProjectEdit(before, tr("Text updated"));
    finishEdit(tr("Text updated"));
}

void AppController::setClipName(int trackIndex, int clipIndex, const QString &name)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.name == trimmed)
        return;

    // Clip nests Qt-implicitly-shared maps (keyframes, effects). A plain Project
    // copy can still alias those payloads across undo snapshots; detach first.
    const drift::Project before = m_project.detachedCopy();
    clip.name = trimmed;
    // A composite is named after its sequence everywhere else (the bin, the timeline switcher),
    // so renaming its clip renames the composite itself.
    bool renamedComposite = false;
    if (clip.type == drift::ClipType::Composite && m_assetLibrary) {
        const int assetIndex = m_assetLibrary->indexOfId(clip.assetId);
        renamedComposite = assetIndex >= 0 && m_assetLibrary->setAssetName(assetIndex, trimmed);
    }
    pushProjectEdit(before, tr("Rename clip"));
    finishEdit(tr("Clip renamed"));
    if (renamedComposite)
        emit sequenceTabsChanged();
}

void AppController::commitTextEdit(int trackIndex, int clipIndex, const QString &text)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type != drift::ClipType::Text)
        return;

    const QString trimmed = text.trimmed();
    const drift::TextBox box = textBoxOf(clip, m_project.width(), m_project.height());
    const QString oldText = clip.textContent;
    if (m_previewDragActive) {
        clip.textContent = trimmed;
        clip.name = trimmed.left(32);
        fitTextBoxToText(clip, box, oldText, trimmed, m_project.width(), m_project.height());
        m_previewDragDirty = true;
        commitPreviewDrag();
        return;
    }

    if (clip.textContent == trimmed && clip.name == trimmed.left(32))
        return;

    const drift::Project before = m_project;
    clip.textContent = trimmed;
    clip.name = trimmed.left(32);
    fitTextBoxToText(clip, box, oldText, trimmed, m_project.width(), m_project.height());
    pushProjectEdit(before, tr("Text updated"));
    finishEdit(tr("Text updated"));
}

drift::Clip *AppController::inlineEditClip()
{
    return const_cast<drift::Clip *>(std::as_const(*this).inlineEditClip());
}

const drift::Clip *AppController::inlineEditClip() const
{
    if (!m_inlineEdit.active)
        return nullptr;
    const auto &tracks = m_project.tracks();
    if (m_inlineEdit.track >= 0 && m_inlineEdit.track < tracks.size()) {
        const drift::Track &track = tracks.at(m_inlineEdit.track);
        if (m_inlineEdit.clip >= 0 && m_inlineEdit.clip < track.clips.size()
            && track.clips.at(m_inlineEdit.clip).id == m_inlineEdit.clipId)
            return &track.clips.at(m_inlineEdit.clip);
    }
    return nullptr;
}

int AppController::inlineRenderedPos(int modelPos) const
{
    return modelPos >= m_inlineEdit.cursor ? modelPos + int(m_inlineEdit.preedit.size()) : modelPos;
}

int AppController::inlineModelPos(int renderedPos) const
{
    const int at = m_inlineEdit.cursor;
    const int length = int(m_inlineEdit.preedit.size());
    if (renderedPos <= at)
        return renderedPos;
    return renderedPos >= at + length ? renderedPos - length : at;
}

bool AppController::inlineEditLayout(FrameCompositor::TextEditGeometry *geometry, QTransform *toCanvas,
                                     double *scale) const
{
    const drift::Clip *clip = inlineEditClip();
    if (!clip)
        return false;
    // The preview's scale, so the layout is the one already cached for the render.
    *scale = m_playback.previewRenderScale();
    *geometry = FrameCompositor::textEditGeometry(*clip, clip->textContent, m_playheadUs, m_project.width(),
                                                  m_project.height(), *scale);
    if (!geometry->set)
        return false;
    // Block-local render px -> canvas project px: into the layout rect, turned about its centre
    // the way the layer is, then back from render scale.
    const QPointF centre = geometry->layoutRect.center();
    QTransform transform;
    transform.scale(1.0 / *scale, 1.0 / *scale);
    transform.translate(centre.x(), centre.y());
    transform.rotate(geometry->rotation);
    transform.translate(-centre.x(), -centre.y());
    transform.translate(geometry->layoutRect.x(), geometry->layoutRect.y());
    *toCanvas = transform;
    return true;
}

void AppController::beginInlineTextEdit(int trackIndex, int clipIndex)
{
    drift::Clip *clip = textClipAt(trackIndex, clipIndex);
    if (!clip || clip->type != drift::ClipType::Text)
        return;
    if (m_inlineEdit.active)
        endInlineTextEdit(true);

    if (!m_previewDragActive)
        beginPreviewDrag(tr("Edit text"));

    m_inlineEdit = InlineTextEdit{};
    m_inlineEdit.active = true;
    m_inlineEdit.track = trackIndex;
    m_inlineEdit.clip = clipIndex;
    m_inlineEdit.clipId = clip->id;
    m_inlineEdit.original = clip->textContent;
    m_inlineEdit.text = clip->textContent;
    m_inlineEdit.box = textBoxOf(*clip, m_project.width(), m_project.height());
    m_inlineEdit.cursor = int(clip->textContent.size());
    if (!m_inlineTextEditing) {
        m_inlineTextEditing = true;
        emit inlineTextEditingChanged();
    }

    FrameCompositor::RenderOptions::TextEditDecor decor;
    decor.clipId = clip->id;
    decor.cursor = m_inlineEdit.cursor;
    m_playback.setTextEditDecor(decor);
    emit inlineEditGeometryChanged();
}

void AppController::updateInlineTextEdit(int trackIndex, int clipIndex, const QString &text, int cursor,
                                         int selStart, int selEnd, const QString &preeditText)
{
    drift::Clip *clip = inlineEditClip();
    if (!clip || trackIndex != m_inlineEdit.track || clipIndex != m_inlineEdit.clip)
        return;

    const int size = int(text.size());
    cursor = qBound(0, cursor, size);
    const bool selected = selStart >= 0 && selEnd >= 0 && selStart != selEnd;
    const int low = selected ? qBound(0, qMin(selStart, selEnd), size) : -1;
    const int high = selected ? qBound(0, qMax(selStart, selEnd), size) : -1;
    selStart = low;
    selEnd = high;
    m_inlineEdit.text = text;
    m_inlineEdit.cursor = cursor;
    m_inlineEdit.selStart = selStart;
    m_inlineEdit.selEnd = selEnd;
    m_inlineEdit.preedit = preeditText;

    // The preedit goes into the rendered text only; the model text stays the editor's.
    const QString rendered = text.left(cursor) + preeditText + text.mid(cursor);
    const bool textChanged = clip->textContent != rendered;
    bool refitBox = false;
    if (textChanged) {
        clip->textContent = rendered;
        clip->name = rendered.left(32);
        // The box follows the text as you type or paste, measured from how it was when the edit
        // began (the preview drag started with the edit is the undo snapshot, and abandoning the
        // edit restores it).
        refitBox = fitTextBoxToText(*clip, m_inlineEdit.box, m_inlineEdit.original, rendered, m_project.width(),
                                    m_project.height());
    }

    FrameCompositor::RenderOptions::TextEditDecor decor;
    decor.clipId = clip->id;
    decor.cursor = inlineRenderedPos(cursor);
    if (selected) {
        decor.selStart = inlineRenderedPos(selStart);
        decor.selEnd = inlineRenderedPos(selEnd);
    }
    if (!preeditText.isEmpty()) {
        decor.preeditStart = cursor;
        decor.preeditLength = int(preeditText.size());
    }
    // One render: a text change goes out with the project edit, a caret move on its own.
    m_playback.setTextEditDecor(decor, !textChanged);
    // Dafin: a keystroke inside the edit's preview drag re-renders the clip only. emitPreviewFrame
    // (notifyTracksChanged) rebuilt the timeline models and every inspector per key, which on a
    // big project was a visible lag while typing; they catch up once when the edit commits
    // (commitPreviewDrag) or is cancelled, as for any other preview drag.
    if (refitBox)
        emitPreviewEdit(trackIndex, clipIndex,
                        {QStringLiteral("textContent"), QStringLiteral("x"), QStringLiteral("y"),
                         QStringLiteral("width"), QStringLiteral("height")});
    else if (textChanged && m_previewDragActive)
        emitPreviewEdit(trackIndex, clipIndex, {QStringLiteral("textContent")});
    else if (textChanged)
        emitPreviewFrame();
    emit inlineEditGeometryChanged();
}

void AppController::endInlineTextEdit(bool commit)
{
    if (!m_inlineEdit.active)
        return;

    drift::Clip *clip = inlineEditClip();
    const int track = m_inlineEdit.track;
    const int clipIndex = m_inlineEdit.clip;
    const QString text = m_inlineEdit.text;
    const QString original = m_inlineEdit.original;
    const drift::TextBox box = m_inlineEdit.box;
    m_inlineEdit = InlineTextEdit{};

    m_playback.setTextEditDecor({}, false);
    if (m_inlineTextEditing) {
        m_inlineTextEditing = false;
        emit inlineTextEditingChanged();
    }

    if (clip && commit && text != original) {
        // Hand the commit the clip as it was, so it fits the box from the same starting point.
        clip->textContent = original;
        const drift::TextBox typed = textBoxOf(*clip, m_project.width(), m_project.height());
        const auto restore = [](drift::KeyframeTrack<double> &t, double from, double to) {
            if (!t.isEmpty() && t.keyframes().size() == 1 && from != to)
                t.setKeyframe(t.keyframes().firstKey(), to);
        };
        restore(clip->transformX, typed.x, box.x);
        restore(clip->transformY, typed.y, box.y);
        restore(clip->transformW, typed.w, box.w);
        restore(clip->transformH, typed.h, box.h);
        commitTextEdit(track, clipIndex, text);
    } else if (m_previewDragActive) {
        // Nothing changed or the edit was abandoned: the snapshot taken at the start is the
        // original, and no undo step is pushed.
        cancelPreviewDrag();
    } else if (clip) {
        clip->textContent = original;
        clip->name = original.left(32);
        emitPreviewFrame();
    }
    emit inlineEditGeometryChanged();
}

QVariantList AppController::inlineCaretQuad() const
{
    FrameCompositor::TextEditGeometry geometry;
    QTransform toCanvas;
    double scale = 1.0;
    if (!inlineEditLayout(&geometry, &toCanvas, &scale))
        return {};
    const QRectF caret = drift::text::caretRect(*geometry.set, inlineRenderedPos(m_inlineEdit.cursor));
    if (caret.height() <= 0.0)
        return {};
    // The bar the painter draws: 2 project px or 0.06 em, whichever is wider.
    const double width = qMax(2.0 * scale, 0.06 * geometry.set->paragraph->emPx);
    const QRectF bar(caret.x() - width * 0.5, caret.y(), width, caret.height());
    QVariantList quad;
    for (const QPointF &corner : {bar.topLeft(), bar.topRight(), bar.bottomRight(), bar.bottomLeft()})
        quad.append(toCanvas.map(corner));
    return quad;
}

QVariantList AppController::inlineSelectionQuads() const
{
    FrameCompositor::TextEditGeometry geometry;
    QTransform toCanvas;
    double scale = 1.0;
    if (m_inlineEdit.selStart < 0 || !inlineEditLayout(&geometry, &toCanvas, &scale))
        return {};
    QVariantList quads;
    for (const QRectF &rect : drift::text::selectionRects(*geometry.set, inlineRenderedPos(m_inlineEdit.selStart),
                                                          inlineRenderedPos(m_inlineEdit.selEnd))) {
        QVariantList quad;
        for (const QPointF &corner : {rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()})
            quad.append(toCanvas.map(corner));
        quads.append(QVariant(quad));
    }
    return quads;
}

int AppController::inlineHitTest(const QPointF &canvasPoint) const
{
    FrameCompositor::TextEditGeometry geometry;
    QTransform toCanvas;
    double scale = 1.0;
    if (!inlineEditLayout(&geometry, &toCanvas, &scale))
        return m_inlineEdit.cursor;
    bool invertible = false;
    const QTransform toLocal = toCanvas.inverted(&invertible);
    if (!invertible)
        return m_inlineEdit.cursor;
    return inlineModelPos(drift::text::hitTest(*geometry.set, toLocal.map(canvasPoint)));
}

QVariantMap AppController::inlineWordAt(int pos) const
{
    FrameCompositor::TextEditGeometry geometry;
    QTransform toCanvas;
    double scale = 1.0;
    QVariantMap out{{QStringLiteral("start"), pos}, {QStringLiteral("end"), pos}};
    if (!inlineEditLayout(&geometry, &toCanvas, &scale))
        return out;
    const std::pair<int, int> word = drift::text::wordAt(*geometry.set, inlineRenderedPos(pos));
    out.insert(QStringLiteral("start"), inlineModelPos(word.first));
    out.insert(QStringLiteral("end"), inlineModelPos(word.second));
    return out;
}

int AppController::inlineMoveCaretLines(int pos, int deltaLines)
{
    FrameCompositor::TextEditGeometry geometry;
    QTransform toCanvas;
    double scale = 1.0;
    if (!inlineEditLayout(&geometry, &toCanvas, &scale))
        return pos;
    const int rendered = inlineRenderedPos(pos);
    // Consecutive moves keep the column they started from, as a text field does.
    if (pos != m_inlineEdit.preferredFor)
        m_inlineEdit.preferredX = drift::text::caretRect(*geometry.set, rendered).x();
    const int moved = inlineModelPos(drift::text::lineMoveCaret(*geometry.set, rendered, deltaLines,
                                                                m_inlineEdit.preferredX));
    m_inlineEdit.preferredFor = moved;
    return moved;
}

int AppController::inlineLineEdge(int pos, bool toEnd) const
{
    FrameCompositor::TextEditGeometry geometry;
    QTransform toCanvas;
    double scale = 1.0;
    if (!inlineEditLayout(&geometry, &toCanvas, &scale))
        return pos;
    return inlineModelPos(drift::text::lineEdge(*geometry.set, inlineRenderedPos(pos), toEnd));
}

QVariantMap AppController::inlineEditState() const
{
    return QVariantMap{
        {QStringLiteral("active"), m_inlineEdit.active},
        {QStringLiteral("track"), m_inlineEdit.track},
        {QStringLiteral("clip"), m_inlineEdit.clip},
        {QStringLiteral("text"), m_inlineEdit.text},
        {QStringLiteral("cursor"), m_inlineEdit.cursor},
        {QStringLiteral("selStart"), m_inlineEdit.selStart},
        {QStringLiteral("selEnd"), m_inlineEdit.selEnd},
        {QStringLiteral("composing"), !m_inlineEdit.preedit.isEmpty()},
    };
}

void AppController::setSubtitleCues(int trackIndex, int clipIndex, const QVariantList &cues)
{
    commitSubtitleCues(trackIndex, clipIndex, subtitleCuesFromMap(cues), tr("Subtitles updated"));
}

void AppController::commitSubtitleCues(int trackIndex, int clipIndex, QList<drift::SubtitleCue> cues,
                                       const QString &undoText)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type != drift::ClipType::Subtitle)
        return;

    const drift::Project before = m_project;
    clip.subtitleCues = std::move(cues);
    clip.name = drift::subtitleClipName(clip.subtitleCues);
    pushProjectEdit(before, undoText);
    finishEdit(undoText);
}

void AppController::previewSetSubtitleCues(int trackIndex, int clipIndex, const QVariantList &cues)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type != drift::ClipType::Subtitle)
        return;

    if (!m_previewDragActive)
        beginPreviewDrag(tr("Adjust subtitle timing"));

    clip.subtitleCues = subtitleCuesFromMap(cues);
    clip.name = drift::subtitleClipName(clip.subtitleCues);
    emitPreviewFrame();
}

double AppController::subtitleLocalPlayheadSeconds(int trackIndex, int clipIndex) const
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return -1.0;

    const drift::Track &track = m_project.tracks().at(trackIndex);
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return -1.0;

    const drift::Clip &clip = track.clips.at(clipIndex);
    if (clip.type != drift::ClipType::Subtitle || !clip.containsTime(m_playheadUs))
        return -1.0;

    return drift::usToSeconds(m_playheadUs - clip.timelineStart);
}

void AppController::upsertSubtitleCueAtPlayhead(int trackIndex, int clipIndex, const QString &text)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type != drift::ClipType::Subtitle)
        return;

    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return;

    const drift::TimeUs localUs =
        qBound(drift::TimeUs{0}, m_playheadUs - clip.timelineStart, clip.timelineDuration);
    const int existingIndex = drift::subtitleCueIndexAt(clip.subtitleCues, localUs);

    const drift::Project before = m_project;
    if (existingIndex >= 0) {
        clip.subtitleCues[existingIndex].text = trimmed;
    } else {
        drift::SubtitleCue cue;
        cue.startUs = localUs;

        drift::TimeUs nextStart = clip.timelineDuration;
        for (const drift::SubtitleCue &existing : clip.subtitleCues) {
            if (existing.startUs > localUs)
                nextStart = qMin(nextStart, existing.startUs);
        }
        cue.endUs = qMin(clip.timelineDuration, qMax(localUs + kDefaultSubtitleCueDurationUs, localUs + 1));
        cue.endUs = qMin(cue.endUs, nextStart);
        if (cue.endUs <= cue.startUs)
            cue.endUs = qMin(clip.timelineDuration, cue.startUs + 1);
        cue.text = trimmed;
        clip.subtitleCues.append(cue);
        drift::sortSubtitleCues(clip.subtitleCues);
    }

    clip.name = drift::subtitleClipName(clip.subtitleCues);
    pushProjectEdit(before, tr("Subtitle cue updated"));
    finishEdit(tr("Subtitle cue updated"));
}

void AppController::seekToSubtitleCue(int trackIndex, int clipIndex, int cueIndex)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    const drift::Track &track = m_project.tracks().at(trackIndex);
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    const drift::Clip &clip = track.clips.at(clipIndex);
    if (clip.type != drift::ClipType::Subtitle || cueIndex < 0 || cueIndex >= clip.subtitleCues.size())
        return;

    setPlayheadSeconds(drift::usToSeconds(clip.timelineStart + clip.subtitleCues.at(cueIndex).startUs));
}

void AppController::setTextStyle(int trackIndex, int clipIndex, const QVariantMap &m)
{
    drift::Clip *clip = textClipAt(trackIndex, clipIndex);
    if (!clip)
        return;

    const drift::Project before = m_project;
    drift::TextStyle &s = clip->textStyle;
    applyTextStylePatch(s, m);
    pushProjectEdit(before, tr("Edit text style"));
    finishEdit(tr("Text style updated"));
}

QVariantList AppController::textWarpShapes() const
{
    // A text-shaped grid: four rows (top, x-height, baseline, bottom) and seven columns, bent at a
    // clear strength, then fitted into a unit square keeping its proportions.
    const QRectF box(0.0, 0.0, 100.0, 34.0);
    const double amount = 70.0;
    QVariantList out;
    for (const drift::TextWarpShapeInfo &info : drift::textWarpShapes()) {
        QList<QList<QPointF>> lines;
        for (double fy : {0.0, 0.35, 0.75, 1.0}) {
            QList<QPointF> line;
            for (int i = 0; i <= 24; ++i)
                line << drift::warpTextPoint(info.shape, amount, box,
                                             QPointF(box.width() * i / 24.0, box.height() * fy));
            lines << line;
        }
        for (int c = 0; c <= 6; ++c) {
            QList<QPointF> line;
            for (int j = 0; j <= 8; ++j)
                line << drift::warpTextPoint(info.shape, amount, box,
                                             QPointF(box.width() * c / 6.0, box.height() * j / 8.0));
            lines << line;
        }
        QRectF bounds;
        for (const QList<QPointF> &line : lines)
            for (const QPointF &p : line)
                bounds = bounds.isNull() ? QRectF(p, QSizeF(0.001, 0.001)) : bounds.united(QRectF(p, QSizeF(0.001, 0.001)));
        const double scale = 1.0 / qMax(bounds.width(), bounds.height());
        const double ox = (1.0 - bounds.width() * scale) / 2.0;
        const double oy = (1.0 - bounds.height() * scale) / 2.0;
        QVariantList flatLines;
        for (const QList<QPointF> &line : lines) {
            QVariantList flat;
            for (const QPointF &p : line)
                flat << ox + (p.x() - bounds.left()) * scale << oy + (p.y() - bounds.top()) * scale;
            flatLines << QVariant(flat);
        }
        out << QVariantMap{{QStringLiteral("id"), QString::fromLatin1(info.id)},
                           {QStringLiteral("label"), drift::textWarpShapeLabel(info.shape)},
                           {QStringLiteral("lines"), flatLines}};
    }
    return out;
}

// The partial patch both the inspector and set_text send: the canonical keys (layers, layer,
// animation, lookId) and, for one release, the flat v6 keys routed onto the well-known layers.
void AppController::applyTextStylePatch(drift::TextStyle &s, const QVariantMap &m)
{
    if (m.contains(QStringLiteral("fontFamily")))
        s.fontFamily = m.value(QStringLiteral("fontFamily")).toString();
    if (m.contains(QStringLiteral("pixelSize")))
        s.pixelSize = qBound(8, m.value(QStringLiteral("pixelSize")).toInt(), 800);
    if (m.contains(QStringLiteral("fontWeight")))
        s.fontWeight = qBound(100, m.value(QStringLiteral("fontWeight")).toInt(), 900);
    if (m.contains(QStringLiteral("italic")))
        s.italic = m.value(QStringLiteral("italic")).toBool();
    if (m.contains(QStringLiteral("pathBend")))
        s.pathBend = qBound(-100.0, m.value(QStringLiteral("pathBend")).toDouble(), 100.0);
    // Dafin: text shape (TextWarp.h) and how strongly it bends.
    if (m.contains(QStringLiteral("warp")))
        s.warpShape = drift::textWarpShapeFromString(m.value(QStringLiteral("warp")).toString());
    if (m.contains(QStringLiteral("warpAmount")))
        s.warpAmount = qBound(-100.0, m.value(QStringLiteral("warpAmount")).toDouble(), 100.0);
    if (m.contains(QStringLiteral("align")))
        s.align = drift::textAlignFromString(m.value(QStringLiteral("align")).toString());
    if (m.contains(QStringLiteral("valign")))
        s.valign = drift::textVAlignFromString(m.value(QStringLiteral("valign")).toString());
    if (m.contains(QStringLiteral("wordWrap")))
        s.wordWrap = m.value(QStringLiteral("wordWrap")).toBool();
    if (m.contains(QStringLiteral("lineHeight")))
        s.lineHeight = qBound(0.5, m.value(QStringLiteral("lineHeight")).toDouble(), 4.0);
    if (m.contains(QStringLiteral("letterSpacing")))
        s.letterSpacing = m.value(QStringLiteral("letterSpacing")).toDouble();
    if (m.contains(QStringLiteral("textCase")))
        s.textCase = drift::textCaseFromString(m.value(QStringLiteral("textCase")).toString());
    if (m.contains(QStringLiteral("boxEnabled")))
        s.boxEnabled = m.value(QStringLiteral("boxEnabled")).toBool();
    if (m.contains(QStringLiteral("boxColor")))
        s.boxColor = QColor(m.value(QStringLiteral("boxColor")).toString());
    if (m.contains(QStringLiteral("boxPadding")))
        s.boxPadding = qMax(0.0, m.value(QStringLiteral("boxPadding")).toDouble());
    if (m.contains(QStringLiteral("boxRadius")))
        s.boxRadius = qMax(0.0, m.value(QStringLiteral("boxRadius")).toDouble());
    if (m.contains(QStringLiteral("underlineEnabled")))
        s.underlineEnabled = m.value(QStringLiteral("underlineEnabled")).toBool();
    if (m.contains(QStringLiteral("underlineColor")))
        s.underlineColor = QColor(m.value(QStringLiteral("underlineColor")).toString());
    if (m.contains(QStringLiteral("underlineWidth")))
        s.underlineWidth = qMax(0.0, m.value(QStringLiteral("underlineWidth")).toDouble());
    if (m.contains(QStringLiteral("underlineOffset")))
        s.underlineOffset = m.value(QStringLiteral("underlineOffset")).toDouble();
    if (m.contains(QStringLiteral("strikethroughEnabled")))
        s.strikethroughEnabled = m.value(QStringLiteral("strikethroughEnabled")).toBool();
    applyTextHighlightPatch(&s.wordHighlight, m.value(QStringLiteral("wordHighlight")).toMap());
    applyWordAccentPatch(&s.accent, m.value(QStringLiteral("accent")).toMap());

    // The look: canonical layers first, then the flat v6 keys onto their well-known layers.
    bool lookEdited = applyLayerStackPatch(s.layers, m, drift::solidFillLayer(Qt::white));
    if (m.contains(QStringLiteral("color"))) {
        s.setPrimaryColor(QColor(m.value(QStringLiteral("color")).toString()));
        lookEdited = true;
    }
    if (m.contains(QStringLiteral("fillKind")) || m.contains(QStringLiteral("colorSecondary"))
        || m.contains(QStringLiteral("gradientAngle"))) {
        drift::TextShadingLayer *fill = ensureLegacyLayer(s, drift::TextLayerKind::Fill);
        fill->enabled = true;
        const QString kind = m.value(QStringLiteral("fillKind")).toString();
        if (kind == QLatin1String("solid")) {
            fill->paint.color = s.primaryColor();
            fill->paint.kind = drift::TextPaintKind::Solid;
        } else if (kind == QLatin1String("linearGradient") || kind == QLatin1String("radialGradient")
                   || (kind.isEmpty() && fill->paint.kind == drift::TextPaintKind::Gradient)) {
            const QColor primary = s.primaryColor();
            if (fill->paint.kind != drift::TextPaintKind::Gradient) {
                fill->paint.kind = drift::TextPaintKind::Gradient;
                fill->paint.gradient.stops = {{0.0, primary}, {1.0, QColor(255, 120, 0)}};
            }
            if (!kind.isEmpty())
                fill->paint.gradient.kind = kind == QLatin1String("radialGradient") ? drift::TextGradientKind::Radial
                                                                                    : drift::TextGradientKind::Linear;
            if (m.contains(QStringLiteral("colorSecondary")) && fill->paint.gradient.stops.size() >= 2)
                fill->paint.gradient.stops.last().color = QColor(m.value(QStringLiteral("colorSecondary")).toString());
            if (m.contains(QStringLiteral("gradientAngle")))
                fill->paint.gradient.angle = m.value(QStringLiteral("gradientAngle")).toDouble();
        }
        lookEdited = true;
    }
    if (m.contains(QStringLiteral("outlineEnabled")) || m.contains(QStringLiteral("outlineWidth"))
        || m.contains(QStringLiteral("outlineColor"))) {
        drift::TextShadingLayer *stroke = ensureLegacyLayer(s, drift::TextLayerKind::Stroke);
        if (m.contains(QStringLiteral("outlineEnabled")))
            stroke->enabled = m.value(QStringLiteral("outlineEnabled")).toBool();
        if (m.contains(QStringLiteral("outlineWidth")))
            stroke->width = qMax(0.0, m.value(QStringLiteral("outlineWidth")).toDouble());
        if (m.contains(QStringLiteral("outlineColor")))
            stroke->paint.color = QColor(m.value(QStringLiteral("outlineColor")).toString());
        lookEdited = true;
    }
    if (m.contains(QStringLiteral("shadowEnabled")) || m.contains(QStringLiteral("shadowOffsetX"))
        || m.contains(QStringLiteral("shadowOffsetY")) || m.contains(QStringLiteral("shadowBlur"))
        || m.contains(QStringLiteral("shadowOpacity")) || m.contains(QStringLiteral("shadowColor"))) {
        drift::TextShadingLayer *shadow = ensureLegacyLayer(s, drift::TextLayerKind::Shadow);
        if (m.contains(QStringLiteral("shadowEnabled")))
            shadow->enabled = m.value(QStringLiteral("shadowEnabled")).toBool();
        if (m.contains(QStringLiteral("shadowOffsetX")))
            shadow->offsetX = m.value(QStringLiteral("shadowOffsetX")).toDouble();
        if (m.contains(QStringLiteral("shadowOffsetY")))
            shadow->offsetY = m.value(QStringLiteral("shadowOffsetY")).toDouble();
        if (m.contains(QStringLiteral("shadowBlur")))
            shadow->blur = qMax(0.0, m.value(QStringLiteral("shadowBlur")).toDouble());
        if (m.contains(QStringLiteral("shadowOpacity")))
            shadow->opacity = qBound(0.0, m.value(QStringLiteral("shadowOpacity")).toDouble(), 1.0);
        if (m.contains(QStringLiteral("shadowColor")))
            shadow->paint.color = QColor(m.value(QStringLiteral("shadowColor")).toString());
        lookEdited = true;
    }
    if (m.contains(QStringLiteral("glowEnabled")) || m.contains(QStringLiteral("glowColor"))
        || m.contains(QStringLiteral("glowRadius")) || m.contains(QStringLiteral("glowOpacity"))) {
        drift::TextShadingLayer *glow = ensureLegacyLayer(s, drift::TextLayerKind::Glow);
        if (m.contains(QStringLiteral("glowEnabled")))
            glow->enabled = m.value(QStringLiteral("glowEnabled")).toBool();
        if (m.contains(QStringLiteral("glowColor")))
            glow->paint.color = QColor(m.value(QStringLiteral("glowColor")).toString());
        if (m.contains(QStringLiteral("glowRadius")))
            glow->blur = qMax(0.0, m.value(QStringLiteral("glowRadius")).toDouble());
        if (m.contains(QStringLiteral("glowOpacity")))
            glow->opacity = qBound(0.0, m.value(QStringLiteral("glowOpacity")).toDouble(), 1.0);
        lookEdited = true;
    }
    if (m.contains(QStringLiteral("lookId")) && m.value(QStringLiteral("lookId")).toString().isEmpty()) {
        s.lookId.clear();
        s.lookParams.clear();
    } else if (lookEdited) {
        s.lookId.clear();
        s.lookParams.clear();
    }
    // Layer keyframes whose layer is gone.
    for (auto it = s.keyframes.begin(); it != s.keyframes.end();) {
        if (drift::textKeyframeCanonicalKey(it.key(), s).isEmpty())
            it = s.keyframes.erase(it);
        else
            ++it;
    }

    if (m.contains(QStringLiteral("animation")))
        applyTextAnimationSetPatch(&s.animation, m.value(QStringLiteral("animation")).toMap());
    applyLegacyTextAnimationPatch(&s.animation, QStringLiteral("animIn"), m.value(QStringLiteral("animIn")).toMap());
    applyLegacyTextAnimationPatch(&s.animation, QStringLiteral("animOut"), m.value(QStringLiteral("animOut")).toMap());

    // A hand-edited style is no longer the pack it came from, so the picker stops showing one as
    // selected. Alignment and wrapping are layout, not look, and leave the pack intact.
    static const QSet<QString> kLayoutOnlyKeys = {QStringLiteral("align"), QStringLiteral("valign"),
                                                  QStringLiteral("wordWrap")};
    for (auto it = m.constBegin(); it != m.constEnd(); ++it) {
        if (!kLayoutOnlyKeys.contains(it.key())) {
            s.packId.clear();
            break;
        }
    }
}

void AppController::applyTextPreset(int trackIndex, int clipIndex, const QString &presetId)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type != drift::ClipType::Text && clip.type != drift::ClipType::Subtitle)
        return;

    const std::optional<drift::TextPreset> preset = drift::textPresetForId(presetId);
    if (!preset)
        return;

    const drift::Project before = m_project;
    // Dafin: a title template brings its clip effects along (and takes the previous template's
    // away, from the clip's effects adjustment too).
    const int missing = applyTitleTemplate(m_project, trackIndex, clipIndex, *preset);
    pushProjectEdit(before, tr("Apply text preset"));
    finishEdit(missing > 0 ? tr("Template applied; %n of its effects are not installed", "", missing)
                           : tr("Text preset applied"));
}

QVariantList AppController::textPresets() const
{
    // Dafin: the bundled JSON title templates and installed ones join the built-in packs.
    return textTemplates();
}

QVariantList AppController::userTextPresets() const
{
    QVariantList out;
    for (const drift::TextPreset &preset : drift::TextPresetStore::instance().presets()) {
        out.append(QVariantMap{
            {QStringLiteral("id"), preset.id},
            {QStringLiteral("label"), preset.label},
            {QStringLiteral("style"), textStyleToMap(preset.style, 0)},
            {QStringLiteral("sampleText"), preset.sampleText},
            {QStringLiteral("description"), preset.description},
            {QStringLiteral("category"), preset.category},
            {QStringLiteral("kind"), preset.kind},
            {QStringLiteral("effectCount"), preset.effects.size()},
            {QStringLiteral("controlCount"), preset.controls.size()},
            {QStringLiteral("basedOn"), preset.basedOn},
        });
    }
    return out;
}

QString AppController::saveTextStyleAsPreset(int trackIndex, int clipIndex, const QString &label)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return {};

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return {};

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type != drift::ClipType::Text && clip.type != drift::ClipType::Subtitle)
        return {};

    // The card's thumbnail draws this, so the user's own words make the preset recognisable at a
    // glance. Long lines would render as a wall of tiny glyphs, hence the clamp.
    QString sample = clip.textContent.simplified();
    const QStringList words = sample.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.size() > 4)
        sample = words.mid(0, 4).join(QLatin1Char(' '));

    const QString presetId =
        drift::TextPresetStore::instance().add(label, clip.textStyle, sample);
    if (presetId.isEmpty()) {
        setLastMessage(tr("Could not save the text style"), QStringLiteral("error"));
        return {};
    }
    emit userTextPresetsChanged();

    // Point the clip at the style it just minted, so the inspector's picker shows the new name
    // instead of continuing to read "Custom".
    const drift::Project before = m_project;
    clip.textStyle.packId = presetId;
    pushProjectEdit(before, tr("Save text style"));
    finishEdit(tr("Text style saved"));
    return presetId;
}

bool AppController::renameUserTextPreset(const QString &presetId, const QString &label)
{
    if (!drift::TextPresetStore::instance().rename(presetId, label)) {
        setLastMessage(tr("Could not rename the text style"), QStringLiteral("error"));
        return false;
    }
    emit userTextPresetsChanged();
    setLastMessage(tr("Text style renamed"), QStringLiteral("success"));
    return true;
}

bool AppController::deleteUserTextPreset(const QString &presetId)
{
    // Clips keep their style; only the library entry goes, so a dangling packId just reads as
    // "Custom" in the picker.
    if (!drift::TextPresetStore::instance().remove(presetId)) {
        setLastMessage(tr("Could not delete the text style"), QStringLiteral("error"));
        return false;
    }
    emit userTextPresetsChanged();
    setLastMessage(tr("Text style deleted"), QStringLiteral("success"));
    return true;
}

bool AppController::exportUserTextPreset(const QString &presetId, const QUrl &fileUrl)
{
#ifdef Q_OS_ANDROID
    if (AndroidUri::isContentUri(fileUrl)) {
        const QString tmp = QDir::temp().filePath(QStringLiteral("drift-text-preset.json"));
        if (!drift::TextPresetStore::instance().exportToFile(presetId, tmp)) {
            setLastMessage(tr("Could not export the text style"), QStringLiteral("error"));
            return false;
        }
        QFile src(tmp);
        std::unique_ptr<QFile> sink = AndroidUri::openForWrite(fileUrl);
        if (!sink || !src.open(QIODevice::ReadOnly) || sink->write(src.readAll()) < 0) {
            setLastMessage(tr("Could not export the text style"), QStringLiteral("error"));
            return false;
        }
        QFile::remove(tmp);
        setLastMessage(tr("Text style exported"), QStringLiteral("success"));
        return true;
    }
#endif
    const QString path = fileUrl.isLocalFile() ? fileUrl.toLocalFile() : fileUrl.toString();
    if (path.isEmpty())
        return false;
    if (!drift::TextPresetStore::instance().exportToFile(presetId, path)) {
        setLastMessage(tr("Could not export the text style"), QStringLiteral("error"));
        return false;
    }
    setLastMessage(tr("Text style exported"), QStringLiteral("success"));
    return true;
}

bool AppController::importUserTextPreset(const QUrl &fileUrl)
{
#ifdef Q_OS_ANDROID
    if (AndroidUri::isContentUri(fileUrl)) {
        std::unique_ptr<QFile> src = AndroidUri::openForRead(fileUrl);
        if (!src) {
            setLastMessage(tr("Could not import the text style"), QStringLiteral("error"));
            return false;
        }
        const QString tmp = QDir::temp().filePath(QStringLiteral("drift-text-preset-import.json"));
        QFile dst(tmp);
        if (!dst.open(QIODevice::WriteOnly) || dst.write(src->readAll()) < 0) {
            setLastMessage(tr("Could not import the text style"), QStringLiteral("error"));
            return false;
        }
        dst.close();
        const QString id = drift::TextPresetStore::instance().importFromFile(tmp);
        QFile::remove(tmp);
        if (id.isEmpty()) {
            setLastMessage(tr("Could not import the text style"), QStringLiteral("error"));
            return false;
        }
        emit userTextPresetsChanged();
        setLastMessage(tr("Text style imported"), QStringLiteral("success"));
        return true;
    }
#endif
    const QString path = fileUrl.isLocalFile() ? fileUrl.toLocalFile() : fileUrl.toString();
    if (path.isEmpty())
        return false;
    if (drift::TextPresetStore::instance().importFromFile(path).isEmpty()) {
        setLastMessage(tr("Could not import the text style"), QStringLiteral("error"));
        return false;
    }
    emit userTextPresetsChanged();
    setLastMessage(tr("Text style imported"), QStringLiteral("success"));
    return true;
}

QVariantList AppController::fontCategories() const
{
    QVariantList out;
    for (const auto &category : ::fontCategories()) {
        out.append(QVariantMap{
            {QStringLiteral("id"), category.first},
            {QStringLiteral("label"), category.second},
        });
    }
    return out;
}

QVariantList AppController::fontCatalog() const
{
    QVariantList out;
    QMap<QString, QString> labels;
    for (const auto &category : ::fontCategories())
        labels.insert(category.first, category.second);

    for (const FontFamilyEntry &entry : ::fontCatalog()) {
        QVariantList weights;
        for (int weight : entry.weights())
            weights.append(weight);

        out.append(QVariantMap{
            {QStringLiteral("id"), entry.id},
            {QStringLiteral("family"), entry.family},
            {QStringLiteral("qtFamily"), entry.qtFamily},
            {QStringLiteral("category"), entry.category},
            {QStringLiteral("categoryLabel"), labels.value(entry.category, entry.category)},
            {QStringLiteral("weights"), weights},
            {QStringLiteral("hasItalic"), entry.hasItalic()},
        });
    }
    return out;
}

QStringList AppController::systemFontFamilies() const
{
    static QStringList cached;
    static bool ready = false;
    if (!ready) {
        for (const QString &family : ::systemFontFamilies()) {
            if (!::fontFamilyForName(family))
                cached.append(family);
        }
        ready = true;
    }
    return cached;
}

QStringList AppController::userFonts() const
{
    return ::userFontFamilies();
}

QStringList AppController::importFontFile(const QUrl &fileUrl)
{
    QString path;
    std::unique_ptr<QTemporaryDir> staging;
#ifdef Q_OS_ANDROID
    if (AndroidUri::isContentUri(fileUrl)) {
        std::unique_ptr<QFile> src = AndroidUri::openForRead(fileUrl);
        staging = std::make_unique<QTemporaryDir>();
        const QString name = QFileInfo(AndroidUri::displayName(fileUrl)).fileName();
        QFile dst(staging->filePath(name));
        if (!src || !staging->isValid() || name.isEmpty() || !dst.open(QIODevice::WriteOnly)
            || dst.write(src->readAll()) < 0) {
            setLastMessage(tr("Could not import the font"), QStringLiteral("error"));
            return {};
        }
        dst.close();
        path = dst.fileName();
    } else
#endif
    {
        path = fileUrl.isLocalFile() ? fileUrl.toLocalFile() : fileUrl.toString();
    }
    if (path.isEmpty())
        return {};

    QString error;
    const QStringList families = ::importUserFontFile(path, &error);
    if (families.isEmpty()) {
        setLastMessage(error.isEmpty() ? tr("Could not import the font") : error, QStringLiteral("error"));
        return {};
    }
    drift::text::clearLayoutCache();
#ifdef DRIFT_WITH_SKIA
    drift::skia::clearTextGeometryCache();
#endif
    emitPreviewFrame();
    emit userFontsChanged();
    setLastMessage(tr("Added %1").arg(families.join(QStringLiteral(", "))), QStringLiteral("success"));
    return families;
}

dafin::fonts::GoogleFonts *AppController::googleFonts()
{
    if (!m_googleFonts) {
        m_googleFonts = new dafin::fonts::GoogleFonts(this);
        connect(m_googleFonts, &dafin::fonts::GoogleFonts::listLoaded, this, &AppController::googleFontsReady);
        connect(m_googleFonts, &dafin::fonts::GoogleFonts::installed, this, &AppController::finishFontInstall);
        connect(m_googleFonts, &dafin::fonts::GoogleFonts::failed, this,
                [this](const QString &message) { setLastMessage(message, QStringLiteral("error")); });
    }
    return m_googleFonts;
}

void AppController::finishFontInstall(const QStringList &families)
{
    drift::text::clearLayoutCache();
#ifdef DRIFT_WITH_SKIA
    drift::skia::clearTextGeometryCache();
#endif
    emitPreviewFrame();
    emit userFontsChanged();
    setLastMessage(tr("Added %1").arg(families.join(QStringLiteral(", "))), QStringLiteral("success"));
    emit googleFontInstalled(families);
}

void AppController::googleFontsPrepare()
{
    googleFonts()->ensureLoaded();
}

QString AppController::googleFontMatch(const QString &typed) const
{
    return m_googleFonts ? m_googleFonts->match(typed).family : QString();
}

void AppController::googleFontInstall(const QString &typed)
{
    googleFonts()->install(typed);
}

bool AppController::removeUserFont(const QString &family)
{
    if (!::removeUserFont(family))
        return false;
    drift::text::clearLayoutCache();
#ifdef DRIFT_WITH_SKIA
    drift::skia::clearTextGeometryCache();
#endif
    emitPreviewFrame();
    emit userFontsChanged();
    setLastMessage(tr("Removed %1").arg(family), QStringLiteral("success"));
    return true;
}

void AppController::previewSetTextRect(int trackIndex, int clipIndex, double xPixels, double yPixels,
                                       double widthPixels, double heightPixels, int pixelSize)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type != drift::ClipType::Text && clip.type != drift::ClipType::Subtitle)
        return;

    // The rect follows the same auto-key rules as previewSetClipRect. The glyph size is a plain
    // style field rather than a keyframed track, so it is always applied — the two move together
    // under one undo entry, because resizing a text clip should scale what you see, not just the
    // invisible wrap container.
    beginImplicitPreviewDrag(tr("Resize text"));
    const drift::TimeUs relative = qMax<drift::TimeUs>(0, m_playheadUs - clip.timelineStart);
    bool wrote = false;
    wrote = writeKeyframeValue(clip.transformX, relative, xPixels, autoKeyFor(clip, QStringLiteral("x"), &clip.transformX), false) || wrote;
    wrote = writeKeyframeValue(clip.transformY, relative, yPixels, autoKeyFor(clip, QStringLiteral("y"), &clip.transformY), false) || wrote;
    wrote = writeKeyframeValue(clip.transformW, relative, qMax(1.0, widthPixels), autoKeyFor(clip, QStringLiteral("width"), &clip.transformW), false)
            || wrote;
    wrote = writeKeyframeValue(clip.transformH, relative, qMax(1.0, heightPixels), autoKeyFor(clip, QStringLiteral("height"), &clip.transformH), false)
            || wrote;

    const int clamped = qBound(8, pixelSize, 800);
    if (clip.textStyle.pixelSize != clamped) {
        clip.textStyle.pixelSize = clamped;
        wrote = true;
    }
    if (!wrote)
        return;

    emitPreviewEdit(trackIndex, clipIndex,
                    {QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("width"),
                     QStringLiteral("height"), QStringLiteral("text.pixelSize")});
}

int AppController::fitTextPixelSize(int trackIndex, int clipIndex, double widthPixels, double heightPixels,
                                    int maxPixelSize) const
{
    // Same limits as previewSetTextRect, which stores what this returns.
    constexpr int kMinSize = 8;
    const int cap = qBound(kMinSize, maxPixelSize, 800);
#ifdef DRIFT_WITH_SKIA
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size() || widthPixels <= 0.0 || heightPixels <= 0.0)
        return cap;
    const drift::Track &track = m_project.tracks().at(trackIndex);
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return cap;
    const drift::Clip &clip = track.clips.at(clipIndex);
    if (clip.type != drift::ClipType::Text)
        return cap;
    const QString shown = drift::applyTextCase(clip.textContent, clip.textStyle.textCase);
    if (shown.trimmed().isEmpty())
        return cap;

    // The wrapped height only grows with the glyph size, so the biggest size that still fits is
    // found by halving. Layouts are cached, and a drag asks about a handful of sizes per move.
    drift::TextStyle style = clip.textStyle;
    const auto fits = [&](int size) {
        style.pixelSize = size;
        const double needed = drift::text::contentHeightFor(shown, style, widthPixels, 1.0);
        return needed <= 0.0 || needed <= heightPixels + 0.5;
    };
    if (fits(cap))
        return cap;
    if (!fits(kMinSize))
        return kMinSize;
    int lo = kMinSize; // fits
    int hi = cap;      // does not fit
    while (hi - lo > 1) {
        const int mid = lo + (hi - lo) / 2;
        (fits(mid) ? lo : hi) = mid;
    }
    return lo;
#else
    Q_UNUSED(trackIndex);
    Q_UNUSED(clipIndex);
    Q_UNUSED(widthPixels);
    Q_UNUSED(heightPixels);
    return cap;
#endif
}

QVariantMap AppController::textBoxHuggingText(int trackIndex, int clipIndex, double wrapWidthPixels,
                                              int pixelSize) const
{
#ifdef DRIFT_WITH_SKIA
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size() || wrapWidthPixels <= 0.0)
        return {};
    const drift::Track &track = m_project.tracks().at(trackIndex);
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return {};
    const drift::Clip &clip = track.clips.at(clipIndex);
    if (clip.type != drift::ClipType::Text)
        return {};
    const QString shown = drift::applyTextCase(clip.textContent, clip.textStyle.textCase);
    if (shown.trimmed().isEmpty())
        return {};
    drift::TextStyle style = clip.textStyle;
    if (pixelSize > 0)
        style.pixelSize = qBound(8, pixelSize, 800);
    const drift::TextMeasure m = drift::text::measureText(shown, style, wrapWidthPixels, 1.0);
    if (m.height <= 0.0 || m.widest <= 0.0)
        return {};
    // Bent text is drawn on an arc, so its line widths say nothing about the room it needs.
    if (drift::text::textBendRise(style) > 0.0)
        return {};
    QVariantMap out;
    // A little over the longest line, so the box wraps at the same places the text did.
    out.insert(QStringLiteral("width"), qMin(wrapWidthPixels, std::ceil(m.widest) + 2.0));
    out.insert(QStringLiteral("height"), std::ceil(m.height));
    return out;
#else
    Q_UNUSED(trackIndex);
    Q_UNUSED(clipIndex);
    Q_UNUSED(wrapWidthPixels);
    Q_UNUSED(pixelSize);
    return {};
#endif
}

QVariantMap AppController::textBoxScaled(int trackIndex, int clipIndex, double startWidthPixels,
                                         int startPixelSize, double scale) const
{
#ifdef DRIFT_WITH_SKIA
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size() || startWidthPixels <= 0.0
        || startPixelSize <= 0 || scale <= 0.0)
        return {};
    const drift::Track &track = m_project.tracks().at(trackIndex);
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return {};
    const drift::Clip &clip = track.clips.at(clipIndex);
    if (clip.type != drift::ClipType::Text)
        return {};
    const QString shown = drift::applyTextCase(clip.textContent, clip.textStyle.textCase);
    drift::TextStyle style = clip.textStyle;
    const auto linesAt = [&](int pixelSize, double width) {
        style.pixelSize = pixelSize;
        return drift::text::measureText(shown, style, width, 1.0);
    };

    // Sizes are whole pixels and the pointer is not. Wrapping the rounded glyphs at the unrounded width
    // left a hugging box a pixel or two short at about every fifth size, so the last word dropped to
    // a new line and came back at the next one: the text flashed between two layouts.
    const int pixelSize = qBound(8, qRound(startPixelSize * scale), 800);
    const drift::TextMeasure start = linesAt(startPixelSize, startWidthPixels);
    double wrapAt = 1.0e6; // nothing wrapped at the start, so nothing wraps now
    if (start.softWrapped) {
        wrapAt = qMax(1.0, startWidthPixels * pixelSize / startPixelSize);
        // Letter spacing is a fixed number of pixels, so the glyphs do not scale quite in proportion.
        for (int i = 0; i < 40; ++i) {
            const int lines = linesAt(pixelSize, wrapAt).lines;
            if (lines == start.lines)
                break;
            wrapAt *= lines > start.lines ? 1.01 : 0.993;
        }
    }
    QVariantMap out = textBoxHuggingText(trackIndex, clipIndex, wrapAt, pixelSize);
    if (!out.isEmpty())
        out.insert(QStringLiteral("pixelSize"), pixelSize);
    return out;
#else
    Q_UNUSED(trackIndex);
    Q_UNUSED(clipIndex);
    Q_UNUSED(startWidthPixels);
    Q_UNUSED(startPixelSize);
    Q_UNUSED(scale);
    return {};
#endif
}

double AppController::textHeightForWidth(int trackIndex, int clipIndex, double widthPixels) const
{
#ifdef DRIFT_WITH_SKIA
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size() || widthPixels <= 0.0)
        return 0.0;
    const drift::Track &track = m_project.tracks().at(trackIndex);
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return 0.0;
    const drift::Clip &clip = track.clips.at(clipIndex);
    if (clip.type != drift::ClipType::Text)
        return 0.0;
    const QString shown = drift::applyTextCase(clip.textContent, clip.textStyle.textCase);
    if (shown.trimmed().isEmpty())
        return 0.0;
    return std::ceil(drift::text::contentHeightFor(shown, clip.textStyle, widthPixels, 1.0));
#else
    Q_UNUSED(trackIndex);
    Q_UNUSED(clipIndex);
    Q_UNUSED(widthPixels);
    return 0.0;
#endif
}

void AppController::setClipBlendMode(int trackIndex, int clipIndex, const QString &mode)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    const drift::Project before = m_project;
    track.clips[clipIndex].blendMode = drift::blendModeFromString(mode);
    pushProjectEdit(before, tr("Blend mode changed"));
    finishEdit(tr("Blend mode updated"));
}

bool AppController::setClipSpeed(int trackIndex, int clipIndex, double speed)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return false;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return false;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type != drift::ClipType::Video && clip.type != drift::ClipType::Audio
        && clip.type != drift::ClipType::Composite)
        return false;

    const drift::Project before = m_project;
    const drift::TimeUs oldEnd = clip.timelineEnd();
    // Dafin: Filmora's 0.01×–100× (drift::kMinUniformSpeed..kMaxUniformSpeed).
    clip.speed = qBound(drift::kMinUniformSpeed, speed, drift::kMaxUniformSpeed);
    clip.syncSrcOutFromSpeed(sourceDurationForClip(clip));
    const QString clipId = clip.id;
    syncLinkedPartnersFrom(m_project, clip);
    drift::retimeLinkedSubtitles(before, m_project);
    // Dafin: a slower clip moves what it would run into along (AppControllerSpeed.cpp).
    settleRetimedClip(clipId, oldEnd);
    pushProjectEdit(before, tr("Speed changed"));
    finishEdit(tr("Clip speed updated"));
    return true;
}

void AppController::setClipReverse(int trackIndex, int clipIndex, bool reverse)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type != drift::ClipType::Video && clip.type != drift::ClipType::Audio)
        return;
    if (clip.reverse == reverse)
        return;

    const drift::Project before = m_project;
    clip.reverse = reverse;
    drift::retimeLinkedSubtitles(before, m_project);
    pushProjectEdit(before, reverse ? tr("Reverse on") : tr("Reverse off"));
    finishEdit(reverse ? tr("Clip reversed") : tr("Clip forward"));
}

void AppController::setClipAudioMuted(int trackIndex, int clipIndex, bool muted)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    if (clip.type != drift::ClipType::Video && clip.type != drift::ClipType::Audio
        && clip.type != drift::ClipType::Composite)
        return;
    if (clip.audioMuted == muted)
        return;
    const drift::Project before = m_project;
    clip.audioMuted = muted;
    pushProjectEdit(before, muted ? tr("Mute clip") : tr("Unmute clip"));
    finishEdit(muted ? tr("Clip muted") : tr("Clip unmuted"));
}

QList<QPair<int, int>> AppController::audioMuteTargets(int trackIndex, int clipIndex) const
{
    QList<QPair<int, int>> candidates;
    if (m_selection.size() > 1 && m_selection.contains(qMakePair(trackIndex, clipIndex)))
        candidates = m_selection;
    else
        candidates = {qMakePair(trackIndex, clipIndex)};

    QList<QPair<int, int>> out;
    for (const QPair<int, int> &pair : std::as_const(candidates)) {
        if (!isValidClipIndex(pair.first, pair.second))
            continue;
        const drift::Clip &clip = m_project.tracks().at(pair.first).clips.at(pair.second);
        if (clip.type != drift::ClipType::Video && clip.type != drift::ClipType::Audio
            && clip.type != drift::ClipType::Composite)
            continue;
        if (!out.contains(pair))
            out.append(pair);
    }
    return out;
}

bool AppController::clipsAudioMuted(int trackIndex, int clipIndex) const
{
    const QList<QPair<int, int>> targets = audioMuteTargets(trackIndex, clipIndex);
    if (targets.isEmpty())
        return false;
    for (const QPair<int, int> &pair : targets) {
        if (!m_project.tracks().at(pair.first).clips.at(pair.second).audioMuted)
            return false;
    }
    return true;
}

void AppController::setClipsAudioMuted(int trackIndex, int clipIndex, bool muted)
{
    const QList<QPair<int, int>> targets = audioMuteTargets(trackIndex, clipIndex);
    if (targets.isEmpty())
        return;
    const drift::Project before = m_project;
    int changed = 0;
    for (const QPair<int, int> &pair : targets) {
        drift::Clip &clip = m_project.tracks()[pair.first].clips[pair.second];
        if (clip.audioMuted == muted)
            continue;
        clip.audioMuted = muted;
        ++changed;
    }
    if (changed == 0)
        return;
    if (changed == 1) {
        pushProjectEdit(before, muted ? tr("Mute clip") : tr("Unmute clip"));
        finishEdit(muted ? tr("Clip muted") : tr("Clip unmuted"));
        return;
    }
    pushProjectEdit(before, muted ? tr("Mute clips") : tr("Unmute clips"));
    finishEdit(muted ? tr("Clips muted") : tr("Clips unmuted"));
}

bool AppController::setClipFrameInterpolation(int trackIndex, int clipIndex, const QString &mode)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return false;
    // frameInterpModeFromString reads anything unknown as Sampling, which is right for a project
    // file and wrong here: a typo must not quietly turn smoothing off.
    if (mode != QLatin1String("sampling") && mode != QLatin1String("blending")
        && mode != QLatin1String("flow"))
        return false;

    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    // Audio has no frames to tween, and an image has one.
    if (clip.type != drift::ClipType::Video)
        return false;

    const drift::FrameInterpMode next = drift::frameInterpModeFromString(mode);
    if (clip.interpolation == next)
        return true;

    const drift::Project before = m_project;
    clip.interpolation = next;
    pushProjectEdit(before, tr("Frame interpolation changed"));
    switch (next) {
    case drift::FrameInterpMode::Blending:
        finishEdit(tr("Slow motion: frame blending"));
        break;
    case drift::FrameInterpMode::Flow:
        finishEdit(tr("Slow motion: optical flow"));
        break;
    case drift::FrameInterpMode::Sampling:
        finishEdit(tr("Slow motion: frame sampling"));
        break;
    }
    return true;
}

namespace {

// The range to render for a reversed clip.
std::pair<drift::TimeUs, drift::TimeUs> reverseRenderRange(const drift::Clip &clip,
                                                           drift::TimeUs sourceDuration)
{
    // Padding either side so ordinary trim-handle nudges stay inside the rendered range instead
    // of dropping the clip back onto the live path.
    constexpr drift::TimeUs kPadUs = 2 * drift::kUsPerSecond;
    drift::TimeUs coverIn = qMax<drift::TimeUs>(0, clip.srcIn - kPadUs);
    drift::TimeUs coverOut = clip.srcOut + kPadUs;
    if (sourceDuration > 0)
        coverOut = qMin(coverOut, sourceDuration);
    coverOut = qMax(coverOut, clip.srcOut);

    // Whole milliseconds, rounded outward, because the range is the rendered file's name and the
    // render must match it exactly for the file to be found again by name alone.
    coverIn = coverIn / 1000 * 1000;
    coverOut = (coverOut + 999) / 1000 * 1000;
    return {coverIn, coverOut};
}

// A render beside the source that covers the clip. Read from disk: the sidecar scan of a project
// that has just opened may not have finished.
bool hasReversedSidecar(const drift::Clip &clip)
{
    const QFileInfo source(clip.path);
    const QDateTime modified = source.lastModified();
    for (const QFileInfo &file :
         QDir(source.absolutePath()).entryInfoList({QStringLiteral("*_reversed_*.mp4")}, QDir::Files)) {
        const auto range = drift::parseReversedSidecarName(clip.path, file.fileName());
        if (range && file.lastModified() >= modified && range->inUs <= clip.srcIn
            && range->outUs >= clip.srcOut)
            return true;
    }
    return false;
}

} // namespace

int AppController::restoreReversedClips()
{
    m_reverseQueue.clear();
    for (const drift::Track &track : std::as_const(m_project).tracks()) {
        for (const drift::Clip &clip : track.clips) {
            if (!clip.reverse || clip.type != drift::ClipType::Video || clip.srcOut <= clip.srcIn
                || !QFileInfo(clip.path).isFile() || hasReversedSidecar(clip)
                || !drift::ReverseProxyCache::instance()
                        .lookup(clip.path, clip.srcIn, clip.srcOut, nullptr)
                        .isEmpty())
                continue;
            const auto [coverIn, coverOut] = reverseRenderRange(clip, sourceDurationForClip(clip));
            m_reverseQueue.append({clip.path, coverIn, coverOut});
        }
    }
    const int count = int(m_reverseQueue.size());
    if (!m_reverseRendering && !m_reverseQueue.isEmpty()) {
        const ReverseJob job = m_reverseQueue.takeFirst();
        startReverseRender(job.path, job.coverInUs, job.coverOutUs);
    }
    return count;
}

void AppController::requestClipReverse(int trackIndex, int clipIndex)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;
    const drift::Track &track = m_project.tracks().at(trackIndex);
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    const drift::Clip clip = track.clips.at(clipIndex);
    const bool needsRender =
        clip.type == drift::ClipType::Video && !clip.path.isEmpty() && clip.srcOut > clip.srcIn
        && drift::ReverseProxyCache::instance()
               .lookup(clip.path, clip.srcIn, clip.srcOut, nullptr)
               .isEmpty();
    if (!needsRender) {
        setClipReverse(trackIndex, clipIndex, true);
        return;
    }

    emit reverseConfirmRequested(trackIndex, clipIndex,
                                 drift::usToSeconds(clip.srcOut - clip.srcIn));
}

void AppController::applyClipReverse(int trackIndex, int clipIndex)
{
    if (m_reverseRendering) {
        setLastMessage(tr("A clip is already being reversed"), QStringLiteral("warning"));
        return;
    }
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;
    const drift::Track &track = m_project.tracks().at(trackIndex);
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    // By value: setClipReverse below runs a full edit cycle, and reading the clip back out of the
    // project afterwards would mean trusting indices across it.
    const drift::Clip clip = track.clips.at(clipIndex);
    const drift::TimeUs sourceDuration = sourceDurationForClip(clip);

    setClipReverse(trackIndex, clipIndex, true);

    // Audio reverses by flipping decoded blocks, which is already cheap. Only video pays the
    // per-frame keyframe seek a proxy exists to avoid.
    if (clip.type != drift::ClipType::Video || clip.path.isEmpty() || clip.srcOut <= clip.srcIn)
        return;
    if (!drift::ReverseProxyCache::instance()
             .lookup(clip.path, clip.srcIn, clip.srcOut, nullptr)
             .isEmpty())
        return;

    const auto [coverIn, coverOut] = reverseRenderRange(clip, sourceDuration);
    startReverseRender(clip.path, coverIn, coverOut);
}

void AppController::startReverseRender(const QString &sourcePath, drift::TimeUs coverInUs,
                                       drift::TimeUs coverOutUs)
{
    m_reverseCancel.storeRelaxed(0);
    m_reverseProgress = 0.0;
    emit reverseRenderProgressChanged();
    m_reverseStatus = QStringLiteral("Getting ready…");
    emit reverseRenderStatusChanged();
    m_reverseName = QFileInfo(sourcePath).fileName(); // Dafin
    m_reverseRendering = true;
    emit reverseRenderingChanged();

    // Playback deliberately keeps running: renderReversed opens its own demuxer rather than
    // driving the shared decode pool, so the clip stays watchable (on the slow path) meanwhile.
    (void)QtConcurrent::run([this, sourcePath, coverInUs, coverOutUs]() {
        auto setProgress = [this](double fraction, const QString &status) {
            QMetaObject::invokeMethod(
                this,
                [this, fraction, status]() {
                    m_reverseProgress = fraction;
                    emit reverseRenderProgressChanged();
                    if (!status.isEmpty() && status != m_reverseStatus) {
                        m_reverseStatus = status;
                        emit reverseRenderStatusChanged();
                    }
                },
                Qt::QueuedConnection);
        };

        auto finish = [this, sourcePath, coverInUs, coverOutUs](bool ok, const QString &message,
                                                                const QString &proxyPath,
                                                                bool beside) {
            QMetaObject::invokeMethod(
                this,
                [this, ok, message, proxyPath, beside, sourcePath, coverInUs, coverOutUs]() {
                    m_reverseRendering = false;
                    emit reverseRenderingChanged();
                    m_reverseProgress = ok ? 1.0 : 0.0;
                    emit reverseRenderProgressChanged();
                    m_reverseStatus = ok ? QStringLiteral("Done") : message;
                    emit reverseRenderStatusChanged();
                    if (ok && beside) {
                        drift::ReverseProxyCache::instance().addReversedSidecar(
                            sourcePath, coverInUs, coverOutUs, proxyPath);
                    } else if (ok) {
                        drift::ReverseProxyCache::instance().insert(sourcePath, coverInUs,
                                                                    coverOutUs, proxyPath);
                        if (m_assetLibrary && dafin::proxy::besideSource()
                            && drift::isLocalSourcePath(sourcePath))
                            m_assetLibrary->reportProxyFallback(sourcePath);
                    }
                    setLastMessage(message, ok ? QStringLiteral("info")
                                              : QStringLiteral("error"));
                    // No pushProjectEdit: the proxy is a cache, not project content, and it must
                    // not land in the undo stack. This only asks the compositor to re-read, which
                    // now resolves to the proxy.
                    emitPreviewFrame();
                    emit reverseRenderFinished(ok, message);
                    // Dafin: the next queued render (restoreReversedClips).
                    if (!m_reverseRendering && !m_reverseQueue.isEmpty()) {
                        const ReverseJob job = m_reverseQueue.takeFirst();
                        startReverseRender(job.path, job.coverInUs, job.coverOutUs);
                    }
                },
                Qt::QueuedConnection);
        };

        // Dafin: in the proxy cache folder, deleted when Dafin closes, unless
        // "dafin/proxyBesideSource" is set.
        QString proxyPath;
        bool beside = false;
        if (dafin::proxy::besideSource() && drift::isLocalSourcePath(sourcePath)) {
            const QString target = drift::reversedSidecarPath(sourcePath, coverInUs, coverOutUs);
            if (drift::canWriteBeside(target)) {
                proxyPath = target;
                beside = true;
            }
        }
        if (!beside)
            proxyPath = drift::newReversePath();
        if (proxyPath.isEmpty()) {
            finish(false, tr("Could not create a reversed file"), {}, false);
            return;
        }

        QString error;
        const bool ok = drift::renderReversed(
            sourcePath, coverInUs, coverOutUs, proxyPath, &error, [&](double fraction) {
                setProgress(fraction, tr("Reversing video…"));
                return m_reverseCancel.loadRelaxed() == 0;
            });
        finish(ok, ok ? QStringLiteral("Reversed clip ready") : error, proxyPath, beside);
    });
}

void AppController::cancelReverseRender()
{
    m_reverseQueue.clear(); // Dafin
    if (m_reverseRendering)
        m_reverseCancel.storeRelaxed(1);
}

bool AppController::clipHasReverseProxy(int trackIndex, int clipIndex) const
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return true;
    const drift::Track &track = m_project.tracks().at(trackIndex);
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return true;

    // Anything with nothing to render reports true, so the "not rendered" hint stays hidden for
    // clips a proxy would do nothing for.
    const drift::Clip &clip = track.clips.at(clipIndex);
    if (!clip.reverse || clip.type != drift::ClipType::Video || clip.path.isEmpty())
        return true;
    return !drift::ReverseProxyCache::instance()
                .lookup(clip.path, clip.srcIn, clip.srcOut, nullptr)
                .isEmpty();
}

void AppController::setClipLayer3d(int trackIndex, int clipIndex, bool enabled)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    if (clip.type == drift::ClipType::Audio || clip.type == drift::ClipType::Model3d
        || clip.layer3d == enabled)
        return;
    const drift::Project before = m_project;
    clip.layer3d = enabled;
    if (!enabled)
        clearClipPose3d(clip);
    pushProjectEdit(before, enabled ? tr("Enable 3D") : tr("Disable 3D"));
    finishEdit(enabled ? tr("Clip is a 3D layer") : tr("Clip is flat"));
}

void AppController::setClipDepthOcclude(int trackIndex, int clipIndex, bool enabled)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return;
    drift::Clip &clip = m_project.tracks()[trackIndex].clips[clipIndex];
    // Needs a pose to sort by, and the dest-reading blend modes copy the canvas aside before they
    // draw, which a depth test cannot see through — so those are refused rather than silently
    // ignored. The inspector greys the control for the same two reasons.
    if (!clip.layer3d || clip.blendMode != drift::BlendMode::Normal || clip.depthOcclude == enabled)
        return;
    const drift::Project before = m_project;
    clip.depthOcclude = enabled;
    pushProjectEdit(before, enabled ? tr("Enable depth occlusion") : tr("Disable depth occlusion"));
    finishEdit(enabled ? tr("Clip is occluded by depth") : tr("Clip uses track order"));
}

// Dafin: "Turn on for all 3D models" in the Transform tab. Every mesh model clip of the project
// (every timeline, composites and other workspaces included) that can take it, in one undo step.
// Splats and clips on a dest-reading blend mode are skipped for the reasons setClipDepthOcclude
// gives; other 3D layers (tilted video, text) are left to their own switch.
int AppController::setAllModelsDepthOcclude(bool enabled)
{
    const drift::Project before = m_project;
    int changed = 0;
    m_project.forEachTrackList([&](QList<drift::Track> &tracks) {
        for (drift::Track &track : tracks) {
            for (drift::Clip &clip : track.clips) {
                if (clip.type != drift::ClipType::Model3d || !clip.layer3d
                    || clip.blendMode != drift::BlendMode::Normal || clip.depthOcclude == enabled
                    || isSplatSourcePath(clip.model3d.path)) {
                    continue;
                }
                clip.depthOcclude = enabled;
                ++changed;
            }
        }
    });
    if (changed == 0)
        return 0;
    pushProjectEdit(before, enabled ? tr("Enable depth occlusion for all 3D models")
                                    : tr("Disable depth occlusion for all 3D models"));
    finishEdit(enabled ? tr("%n 3D model(s) now occluded by depth", nullptr, changed)
                       : tr("%n 3D model(s) now use track order", nullptr, changed));
    return changed;
}

void AppController::setClipFlip(int trackIndex, int clipIndex, bool flipH, bool flipV)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type == drift::ClipType::Audio)
        return;
    if (clip.flipH == flipH && clip.flipV == flipV)
        return;

    const drift::Project before = m_project;
    clip.flipH = flipH;
    clip.flipV = flipV;
    pushProjectEdit(before, tr("Flip changed"));
    finishEdit(tr("Clip flip updated"));
}

// Snapshot first, then index: Project's tracks deep-detach on copy (see drift::TrackList), so
// aliasing a snapshot is no longer possible either way, but taking the reference after the copy
// keeps that independent of the container's copy semantics.
void AppController::previewSetClipPan(int trackIndex, int clipIndex, double pan)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return;
    const drift::ClipType type = m_project.tracks().at(trackIndex).clips.at(clipIndex).type;
    if (type != drift::ClipType::Video && type != drift::ClipType::Audio)
        return;

    beginImplicitPreviewDrag(tr("Pan changed"));

    m_project.tracks()[trackIndex].clips[clipIndex].pan = qBound(-1.0, pan, 1.0);
    emitPreviewEdit(trackIndex, clipIndex, {QStringLiteral("pan")});
}

void AppController::setClipPan(int trackIndex, int clipIndex, double pan)
{
    if (!isValidClipIndex(trackIndex, clipIndex))
        return;

    const drift::Clip &existing = m_project.tracks().at(trackIndex).clips.at(clipIndex);
    if (existing.type != drift::ClipType::Video && existing.type != drift::ClipType::Audio)
        return;

    const double clamped = qBound(-1.0, pan, 1.0);
    if (qFuzzyCompare(existing.pan + 2.0, clamped + 2.0))
        return;

    const drift::Project before = m_project;
    m_project.tracks()[trackIndex].clips[clipIndex].pan = clamped;
    pushProjectEdit(before, tr("Pan changed"));
    finishEdit(tr("Clip pan updated"));
}

void AppController::setClipRotationSnap(int trackIndex, int clipIndex, double degrees)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    if (clip.type == drift::ClipType::Audio)
        return;

    // Normalize to (-180, 180]
    double snapped = degrees;
    while (snapped > 180.0)
        snapped -= 360.0;
    while (snapped <= -180.0)
        snapped += 360.0;

    const drift::Project before = m_project;
    // Snap replaces the rotation curve with a single constant key so inspector
    // chips and preview stay in lockstep (no leftover mid-curve keys).
    clip.rotation = {};
    clip.rotation.setKeyframe(0, snapped);
    pushProjectEdit(before, tr("Rotation snapped"));
    finishEdit(tr("Rotation set to %1°").arg(snapped, 0, 'f', 0));
}

int AppController::clipOrientation(const drift::Clip &clip) const
{
    const drift::MediaAsset *asset = m_project.asset(clip.assetId);
    const int probed = asset ? asset->rotationDegrees : 0;
    return ((probed + clip.rotationCorrection) % 360 + 360) % 360;
}

void AppController::setClipOrientationTo(drift::Clip &clip, int degrees)
{
    const drift::MediaAsset *asset = m_project.asset(clip.assetId);
    const int probed = asset ? asset->rotationDegrees : 0;
    const int correction = ((degrees - probed) % 360 + 360) % 360;
    // Depth is estimated on upright frames; turned, it would no longer line up with them.
    if (correction != clip.rotationCorrection)
        clip.depthPath.clear();
    clip.rotationCorrection = correction;
}

void AppController::setClipOrientation(int trackIndex, int clipIndex, int degrees)
{
    if (trackIndex < 0 || trackIndex >= m_project.tracks().size())
        return;

    drift::Track &track = m_project.tracks()[trackIndex];
    if (clipIndex < 0 || clipIndex >= track.clips.size())
        return;

    drift::Clip &clip = track.clips[clipIndex];
    // Images and text/shape clips do not carry a source display-matrix rotation to correct — only
    // a decoded video frame does.
    if (clip.type != drift::ClipType::Video)
        return;

    int normalized = ((degrees % 360) + 360) % 360;
    normalized = ((normalized + 45) / 90 * 90) % 360;

    const int oldRotation = clipOrientation(clip);
    if (oldRotation == normalized)
        return;

    const drift::Project before = m_project;

    // Only the aspect category (portrait-swapped vs not) needs the box to change — going from,
    // say, 90 to 270 spins the same content inside the same box. Transposing whatever box the
    // clip currently has (not re-deriving one from the source media) preserves any manual
    // resize/reposition the user already made, and needs no canvas or media-size lookup at all.
    const bool oldSwapped = (oldRotation == 90 || oldRotation == 270);
    const bool newSwapped = (normalized == 90 || normalized == 270);
    if (oldSwapped != newSwapped) {
        // setClipLayoutPixels would collapse every track to one key sampled at time 0, destroying
        // any existing position/size animation. Width and height instead trade places outright —
        // new width is exactly the old height track and vice versa, so swapping the two
        // KeyframeTrack objects wholesale carries every keyframe across untouched.
        const drift::KeyframeTrack<double> oldW = clip.transformW;
        const drift::KeyframeTrack<double> oldH = clip.transformH;
        std::swap(clip.transformW, clip.transformH);

        // X/Y shift so the box's centre stays put under the transposed size: by (w - h)/2 for X,
        // the mirror for Y. Each existing key moves by the offset at its own time, which keeps
        // its tangents, hold flag and the track's enabled state exactly as they were. When the
        // size itself animates the offset is a curve, so keys are also added at width/height's
        // key times to pin it there; between keys it is only approximated, which is the trade
        // for not resampling the user's curve into something they no longer recognise.
        const bool sizeIsAnimated = oldW.keyframes().size() > 1 || oldH.keyframes().size() > 1;
        auto offsetAt = [&](drift::TimeUs t, bool axisIsX) {
            const double w = oldW.isEmpty() ? double(m_project.width()) : oldW.evaluateAt(t);
            const double h = oldH.isEmpty() ? double(m_project.height()) : oldH.evaluateAt(t);
            return axisIsX ? (w - h) * 0.5 : (h - w) * 0.5;
        };
        auto shiftAxis = [&](drift::KeyframeTrack<double> &axis, bool axisIsX) {
            if (axis.isEmpty())
                return;
            const drift::KeyframeTrack<double> original = axis;
            if (sizeIsAnimated && axis.enabled()) {
                for (auto it = oldW.keyframes().constBegin(); it != oldW.keyframes().constEnd(); ++it)
                    if (!original.keyframes().contains(it.key()))
                        axis.setKeyframe(it.key(), original.evaluateAt(it.key()));
                for (auto it = oldH.keyframes().constBegin(); it != oldH.keyframes().constEnd(); ++it)
                    if (!original.keyframes().contains(it.key()))
                        axis.setKeyframe(it.key(), original.evaluateAt(it.key()));
            }
            for (const drift::TimeUs t : axis.keyframes().keys())
                axis.keyframeRef(t)->value += offsetAt(t, axisIsX);
        };
        shiftAxis(clip.transformX, true);
        shiftAxis(clip.transformY, false);
    }

    setClipOrientationTo(clip, normalized);
    pushProjectEdit(before, tr("Orientation changed"));
    finishEdit(tr("Clip orientation set to %1°").arg(normalized));
}
