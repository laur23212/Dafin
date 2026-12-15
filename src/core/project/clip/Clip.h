#pragma once

#include "core/effects/BlendMode.h"
#include "core/animation/ClipAnimation.h"
#include "core/effects/Effect.h"
#include "core/animation/FadeShape.h"
#include "core/animation/FrameInterpolation.h"
#include "core/animation/Keyframe.h"
#include "core/effects/Mask.h"
#include "core/project/media/MediaAsset.h"
#include "core/shapes/ShapeStyle.h"
#include "core/animation/SpeedCurve.h"
#include "core/project/SubtitleCue.h"
#include "core/text/TextStyle.h"
#include "core/base/Time.h"
#include "core/tracking/MotionTracker.h"
#include "core/project/sources/Model3dSource.h"
#include "core/project/sources/MogrtSource.h"
#include "core/project/sources/PdfSource.h"
#include "core/project/sources/SceneSource.h"
#include "core/project/sources/VectorSource.h"

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

namespace drift {

// Vector is a Lottie animation or SVG document, Model3d a glTF binary and Pdf a PDF; like Image and Shape
// they have no media file behind their source range, so they are synthetic and unbounded.
// Composite plays a nested timeline (Project::sequenceTracks(sequenceId)) as its source.
// Scene (Dafin) is a Scene Title: one clip with several actors (docs/scene-titles.md), synthetic too.
enum class ClipType { Video, Audio, Image, Text, Subtitle, Shape, Adjustment, Vector, Model3d, Pdf, Composite, Scene };

QString clipTypeToString(ClipType type);
ClipType clipTypeFromString(const QString &type);

// Which of an adjustment clip's payload members is the meaningful one. An adjustment carries
// the same `effects` / `audioEffects` / `mask` members every clip has; the kind says which one
// it is for, and drives the inspector tab and timeline tint. Transform is the odd one out: its
// payload is the clip's own transform, applied as a parent to every track its Range track covers.
// Camera is the other odd one: its payload is the clip's transform read as the sequence's shared
// viewpoint (see engine/render3d/scene/SceneCamera3d.h), so it has no pixels of its own and covers no range —
// one camera serves the whole sequence for as long as the clip lasts.
enum class AdjustmentKind { VideoEffects, AudioEffects, Mask, Transform, Camera };

QString adjustmentKindToString(AdjustmentKind kind);
AdjustmentKind adjustmentKindFromString(const QString &kind);

enum class StabilizeMode { Bake, Keyframes };

// Dafin: set on a Composite clip made from a split screen template (Templates › Split Screen,
// AppControllerSplitScreen.cpp). The composite's tracks named in cellTrackIds are the layout's
// cells, in cell order, each holding one clip (a placeholder Shape until media goes in) cut to its
// cell by a pinned mask; borderTrackId is the bottom track's fill that shows between the cells.
struct SplitScreenInfo
{
    QString layout;                // core/edit/SplitScreen.h id, e.g. "split22"; empty = not a split screen
    bool animate = true;           // cells unfold in at the start
    double borderPx = 6.0;         // gap between cells in canvas px; 0 = no border
    QString borderColor = QStringLiteral("#ffffff");
    QStringList cellTrackIds;
    QString borderTrackId;

    bool isEmpty() const { return layout.isEmpty(); }
    bool operator==(const SplitScreenInfo &) const = default; // Dafin: lets undo history share unchanged clips
};

QString stabilizeModeToString(StabilizeMode mode);
StabilizeMode stabilizeModeFromString(const QString &mode);

struct Clip
{
    QString id;
    QString assetId;
    // Shared by linked video/audio companions; empty when unlinked.
    QString linkId;
    // Source video used only for positioning extracted audio tracks in the timeline.
    // Unlike linkId, it does not bind selection, editing or deletion.
    QString sourceVideoClipId;
    // A loose link (created by Link on unrelated clips) moves, splits, selects and deletes
    // together with its partners, and a trim moves their matching edge by the same amount, but
    // it keeps its own duration, speed and fades.
    bool linkLoose = false;
    ClipType type = ClipType::Video;

    // Adjustment clips only.
    AdjustmentKind adjustmentKind = AdjustmentKind::VideoEffects;
    // Id of the media clip this adjustment is pinned to; empty when unlinked. While set, the
    // adjustment's timeline extent mirrors that clip's and its edges are not draggable — the
    // mirroring is enforced centrally so every move/trim/split path keeps it true.
    // Directional, unlike `linkId`, which symmetrically pairs A/V companions.
    QString linkedClipId;

    // When true, AudioMixer skips this video clip's embedded audio (companion audio track plays it).
    bool suppressEmbeddedAudio = false;
    // Dafin: "Mute" on the clip's right-click menu. The clip plays no sound while it is set, and its volume
    // line, fades and effects stay as they are, so unmuting brings back exactly what was there.
    bool audioMuted = false;
    // 0-based index among the audio streams in `path` (for multi-track video/audio files from OBS, etc.)
    int audioStreamIndex = 0;
    // Stereo balance: -1 hard left, 0 centre, +1 hard right. A balance law rather than a
    // constant-power pan — it attenuates one side and is unity at centre, so the default
    // leaves the mix bit-identical to a project that never set it.
    double pan = 0.0;

    TimeUs timelineStart = 0;
    TimeUs timelineDuration = 0;
    TimeUs srcIn = 0;
    TimeUs srcOut = 0;

    QString name;
    QString textContent;
    TextStyle textStyle; // meaningful when type == Text or Subtitle
    QList<SubtitleCue> subtitleCues; // only meaningful when type == Subtitle
    ShapeStyle shapeStyle; // only meaningful when type == Shape
    VectorSource vector;   // only meaningful when type == Vector
    Model3dSource model3d; // only meaningful when type == Model3d
    PdfSource pdf;         // only meaningful when type == Pdf
    SceneSource scene;     // Dafin: only meaningful when type == Scene
    // Dafin: set on a video clip that plays a rendered Motion Graphics Template; the template and
    // its editable values. Empty on every other clip.
    MogrtSource mogrt;
    // Dafin: the layout and look of a split screen (Composite clips only); empty on every other clip.
    SplitScreenInfo splitScreen;
    // Dafin auto ducking (timeline toolbar): the stretches, in clip-relative time, whose volume dots
    // the button wrote, and which ends of the line it pinned (1: start, 2: end). Empty when the clip
    // is not ducked; switching ducking off removes the dots inside these and the pins.
    QList<QPair<TimeUs, TimeUs>> duckWindows;
    int duckPins = 0;
    // Nested timeline this clip plays: set on a Composite clip and on the Audio companion that
    // "Separate audio" splits off it.
    QString sequenceId;

    QRectF sourceFrame{0, 0, 1, 1};
    // Straighten: degrees the source is turned clockwise about its centre before sourceFrame is cut
    // from it (drift::normalizedSourceAngle). The frame stays in the same normalised space, so a
    // turned picture can leave its corners empty; those render transparent.
    double sourceFrameAngle = 0.0;

    QString path;
    QString thumbnailPath;
    QString filmstripPath;

    // Set on image clips added from the emoji picker. `path` points at a rasterised glyph in the
    // app data cache, which another machine will not have — keeping the sequence lets the load
    // re-render it instead of leaving a broken clip.
    QString emoji;

    BlendMode blendMode = BlendMode::Normal;
    double speed = 1.0; // 1.0 = realtime; >1 faster, <1 slower
    // Variable rate across the clip. When set it supersedes `speed` outright rather than
    // multiplying with it, so there is only ever one number describing the rate at a given
    // moment. The source range stays fixed and the timeline duration is what the ramp derives.
    SpeedCurve speedCurve;
    bool reverse = false; // play source range backward; speed still applies as magnitude
    // Dafin: where in its source range a looping clip (loopsSource) is when it starts, in source
    // µs. 0 until the clip is split or trimmed inside a repeat, so the second half carries on from
    // where the first stopped.
    TimeUs loopPhaseUs = 0;
    // What to show between two frames the media holds, which is what a slowed clip spends its
    // length doing. Sampling — hold the frame at or before the time — is the default and was
    // the only behaviour before this existed, so an older project opens unchanged.
    FrameInterpMode interpolation = FrameInterpMode::Sampling;
    bool flipH = false;
    bool flipV = false;
    // Meaningful on a Mask-kind adjustment clip and nowhere else — a media clip's masks live on
    // the adjustments pinned to it, which is what makes them timed, stackable and visible on the
    // timeline. Reach them through drift::laneMasksAt / setLinkedMask, never through this.
    Mask mask;

    // Baked face landmarks driving the face warp effects, written once by the detect job and read
    // back per frame at composite time. Like a matte it covers the detected source range, so it is
    // indexed at (sourceUs - faceTrackSrcOffsetUs).
    QString faceTrackPath;
    TimeUs faceTrackSrcOffsetUs = 0;

    // Estimated depth (DepthSidecar) driving the depth effects. Timestamped in source time, so
    // unlike a matte it needs no offset to be looked up; it only has to be dropped whenever the
    // pixels it was estimated from change.
    QString depthPath;
    // Point/planar trackers analysed on this clip's source. Their samples are in source time.
    QList<MotionTracker> motionTrackers;

    // Stabilize settings, and the ones the last run used. Bake mode renders a new
    // "(stabilized)" bin asset and points the clip at it; keyframe mode writes sparse
    // transformX/Y keys instead. `stabilizing` is transient UI state and is not saved.
    //
    // legacyStabilizePath is only ever read: projects from before stabilized videos were bin
    // assets kept a whole-source render here, and StabilizeController::migrateLegacyClips
    // turns it into an asset on load.
    QString legacyStabilizePath;
    bool stabilizing = false;
    StabilizeMode stabilizeMode = StabilizeMode::Bake;
    int stabilizeSmoothing = 15;
    bool stabilizeTripod = false;
    int stabilizeAppliedSmoothing = -1;
    bool stabilizeAppliedTripod = false;
    StabilizeMode stabilizeAppliedMode = StabilizeMode::Bake;
    // Layout snapshot taken before keyframe stabilize, so Update/Remove can
    // rebuild or restore without stacking offsets on an already-shifted pose.
    bool stabilizeHasRestPose = false;
    double stabilizeRestX = 0.0;
    double stabilizeRestY = 0.0;
    double stabilizeRestW = 0.0;
    double stabilizeRestH = 0.0;
    double stabilizeRestRot = 0.0;

    // Fades are edge-relative ramps applied multiplicatively on top of opacity
    // (visual clips) or volume (audio). They auto-follow trims and speed changes.
    TimeUs fadeInUs = 0;
    TimeUs fadeOutUs = 0;
    FadeCurve fadeCurve = FadeCurve::Smooth;
    // Used when fadeCurve == Custom; shared by fade-in and fade-out.
    FadeShape fadeShape;
    // Audio-only edge ramps: the de-click at cut points made by remove_silence, cut_words and
    // keep_ranges. Unlike fadeInUs/fadeOutUs they never touch opacity, so a cut in a talking-head
    // clip doesn't flash the picture.
    TimeUs audioFadeInUs = 0;
    TimeUs audioFadeOutUs = 0;

    // CapCut-style body intro/outro (whole-clip opacity/transform motion).
    ClipAnimation animIn;
    ClipAnimation animOut;
    // Dafin: a Loop kind (float, pulse, swing…) over the whole clip; durationUs is one period.
    ClipAnimation animLoop{ClipAnimKind::None, 1000000};

    // Layout on the project canvas in pixels: top-left origin, size in px.
    // Empty tracks use defaults (0,0,projectW,projectH) at evaluate time.
    KeyframeTrack<double> opacity;
    KeyframeTrack<double> transformX;
    KeyframeTrack<double> transformY;
    KeyframeTrack<double> transformW;
    KeyframeTrack<double> transformH;
    KeyframeTrack<double> rotation;
    // 3D pose on top of the layout (see engine/render3d/scene/ClipTransform3d.h for the world:
    // After Effects style, origin at the canvas top-left, y down, +z away from the viewer).
    // layer3d is the inspector's "3D layer" switch: on whenever any of the pose tracks has data, and
    // switching it off clears them, so a flat clip never carries a pose. It can also be on with all
    // of them empty. Empty tracks mean 0 for the rotations and depth, and the default for the
    // project height (defaultClipPerspective) for the eye distance. transformX/Y stay the layout
    // rect's top-left corner; positionZ is the layer's depth, + away from the viewer.
    //
    // The anchor point is where rotations pivot, in px from the layout rect's top-left corner
    // (anchorZ out of its plane, + away). An empty anchorX/anchorY means that axis sits at the rect
    // centre, so the default pivot follows width/height changes; setting a key pins it to a fixed
    // offset from the corner.
    bool layer3d = false;
    KeyframeTrack<double> rotationX;
    KeyframeTrack<double> rotationY;
    KeyframeTrack<double> positionZ;
    KeyframeTrack<double> perspective;
    KeyframeTrack<double> anchorX;
    KeyframeTrack<double> anchorY;
    KeyframeTrack<double> anchorZ;
    // Let depth decide what covers what, for this clip, instead of the track order that normally
    // does. Off by default, and ignored unless layer3d is on: without a 3D pose there is no depth
    // to sort by. Only clips that opt in take part — one at a depth behind an opted-in clip still
    // draws over it if its track is higher, which is what keeps the usual compositing rules
    // intact for everything else on the timeline.
    bool depthOcclude = false;
    // Camera clips only (see engine/render3d/scene/SceneCamera3d.h): the camera turns to face its
    // point of interest, which is stored in anchorX/Y/Z. The rotation tracks then offset that aim.
    bool aimAtTarget = false;
    // Dafin, camera clips only: ride along with another clip of the same timeline. The camera's
    // own position tracks still pose it, and on top of them the eye moves by however far the
    // followed clip's centre has moved since the camera clip began (SceneCamera3d.h,
    // applyCameraFollow). With cameraFollowAim the camera also faces that centre, in place of the
    // point of interest in anchorX/Y/Z. Empty: no follow. A missing clip reads as no follow.
    QString cameraFollowId;
    bool cameraFollowAim = false;
    // Dafin, 3D model clips: whether the model casts a shadow from the project's sun and whether
    // shadows fall on it (SceneSun). Both on by default; saved only when off. Without a sun
    // they do nothing.
    bool castShadow = true;
    bool receiveShadow = true;
    // Dafin, image and video clips: the picture is a 360° equirectangular sky drawn around the
    // whole world, seen through the scene camera (or the 3D view), instead of a flat card. Its
    // rotation track turns it about the vertical axis. Position, size and the 3D pose play no
    // part. Saved only when on.
    bool sky = false;
    // Dafin: what kind of panorama a sky is (engine/render3d/scene/SkyFormat.h; docs/pilot-keyframe-camera.md):
    // skyProjection 0 = 360° (2:1 per eye), 1 = 180° (VR180, the front half). skyStereo 0 = mono,
    // 1 = top-bottom (left eye on top), 2 = side-by-side (left eye on the left); skyStereoSwap when
    // the file stores the right eye first. skyView picks what a stereo sky shows: 0 merged (one
    // normal picture), 1 left eye, 2 right eye, 3 both eyes side by side, 4 red/cyan. Each saved
    // only when not 0/false, so every project saved before reads as a plain 360° mono sky.
    int skyProjection = 0;
    int skyStereo = 0;
    bool skyStereoSwap = false;
    int skyView = 0;
    // Dafin: the card bent in 3D (engine/render3d/scene/CardBend.h), degrees: bendH wraps the width
    // round a vertical axis (+ curls the side edges toward the viewer), bendV the height round a
    // horizontal one, twist turns the bottom row against the top. Empty is flat. Any visual clip
    // but a 3D model, a sky or a camera; drawn through the 3D path, so a bent flat clip has depth
    // without being a 3D layer.
    KeyframeTrack<double> bendH;
    KeyframeTrack<double> bendV;
    KeyframeTrack<double> twist;
    // Dafin: the card's thickness in px, + behind its face: the picture is extruded into a solid
    // slab with shaded sides, so a flat title reads as a 3D object, in VR stereo too. Empty is flat.
    KeyframeTrack<double> thickness;
    // Dafin: skew in the clip's own plane, degrees (ClipTransform3d.h ClipPose3d::skewX / skewY):
    // skewX leans the side edges (+ slides the bottom edge right), skewY the top and bottom ones (+
    // slides the right edge down). Empty is square. Drawn through the 3D path, like a bend.
    KeyframeTrack<double> skewX;
    KeyframeTrack<double> skewY;
    // Discrete pixel-orientation correction (0/90/180/270), applied losslessly at decode time —
    // distinct from `rotation` above, which is a free decorative spin effect. Relative, not
    // absolute: added on top of whatever display-matrix rotation the file actually being decoded
    // carries. That is what lets one value stay right across every file a clip can read from —
    // the original, a reverse proxy (tag preserved) or a stabilized render (autorotated pixels,
    // tag dropped). 0 = show the file as its own tag says.
    int rotationCorrection = 0;
    KeyframeTrack<double> volume;
    QList<Effect> effects;
    QList<Effect> audioEffects; // libavfilter chains applied to this clip's audio in the mixer

    TimeUs timelineEnd() const { return timelineStart + timelineDuration; }

    double effectiveSpeed() const { return speed <= 0.0 ? 1.0 : speed; }

    TimeUs sourceSpanUs() const
    {
        return static_cast<TimeUs>(llround(static_cast<double>(timelineDuration) * effectiveSpeed()));
    }

    TimeUs sourceDeltaForTimelineDelta(TimeUs timelineDelta) const
    {
        return static_cast<TimeUs>(llround(static_cast<double>(timelineDelta) * effectiveSpeed()));
    }

    bool hasSpeedCurve() const { return !speedCurve.isEmpty(); }

    // Dafin: an animated GIF is a short video clip that repeats, like it does in a browser. Past
    // the end of its source range the clip plays the range again instead of stopping, so it can be
    // dragged out to any length. A ramped clip keeps its own mapping and does not loop.
    bool loopsSource() const
    {
        return type == ClipType::Video && !hasSpeedCurve()
               && path.endsWith(QLatin1String(".gif"), Qt::CaseInsensitive);
    }

    TimeUs timelineToSourceUs(TimeUs timelineUs) const
    {
        const TimeUs rel = qBound(TimeUs{0}, timelineUs - timelineStart, timelineDuration);
        TimeUs offset =
            hasSpeedCurve() ? speedCurve.sourceOffsetForTimelineOffset(rel, srcOut - srcIn)
                            : sourceDeltaForTimelineDelta(rel);
        if (loopsSource() && srcOut > srcIn) {
            const TimeUs range = srcOut - srcIn;
            const TimeUs total = offset + loopPhaseUs;
            offset = total % range;
            // The clip's very end (a range query, not a frame) reports the last source time
            // rather than the first one of the next pass.
            if (offset == 0 && total > 0 && rel >= timelineDuration)
                offset = range;
        }
        if (!reverse)
            return srcIn + offset;

        if (srcOut <= srcIn)
            return srcIn;
        const TimeUs range = srcOut - srcIn;
        return srcOut - qMin(offset, range);
    }

    // Constant-speed mapping that keeps going past either end of the clip, into the media on
    // either side of its trim: where a transition handle reads from. Ramped clips have no handles,
    // so this ignores the curve.
    TimeUs timelineToSourceUsUnclamped(TimeUs timelineUs) const
    {
        const TimeUs rel = timelineUs - timelineStart;
        const TimeUs offset = static_cast<TimeUs>(llround(static_cast<double>(rel) * effectiveSpeed()));
        return reverse ? srcOut - offset : srcIn + offset;
    }

    // Inverse of timelineToSourceUs relative to timelineStart: source time → clip-local time.
    TimeUs sourceUsToClipLocalUs(TimeUs sourceUs) const
    {
        const TimeUs range = srcOut - srcIn;
        if (range <= 0)
            return 0;
        TimeUs offset = reverse ? (srcOut - sourceUs) : (sourceUs - srcIn);
        offset = qBound(TimeUs{0}, offset, range);
        if (hasSpeedCurve())
            return speedCurve.timelineOffsetForSourceOffset(offset, range);
        return static_cast<TimeUs>(llround(static_cast<double>(offset) / effectiveSpeed()));
    }

    void syncSrcOutFromSpeed(TimeUs maxSourceUs)
    {
        srcOut = qMin(srcOut, maxSourceUs);
        if (effectiveSpeed() > 0.0) {
            const TimeUs actualSpan = srcOut - srcIn;
            timelineDuration = static_cast<TimeUs>(llround(static_cast<double>(actualSpan) / effectiveSpeed()));
            timelineDuration = qMax(timelineDuration, TimeUs{1});
        }
    }

    // Curved clips invert the scalar relationship: the source range is what the user framed
    // and the ramp decides how long it takes to play.
    void syncDurationFromSpeedCurve()
    {
        if (!hasSpeedCurve())
            return;
        timelineDuration = qMax(speedCurve.retimedDurationUs(srcOut - srcIn), TimeUs{1});
    }

    bool containsTime(TimeUs time) const
    {
        return time >= timelineStart && time < timelineEnd();
    }

    // Fade gain in [0,1] at a timeline time. CapCut Fade In/Out animations own
    // the ramp when set; otherwise edge fadeInUs/Out + clip fadeCurve apply
    // (audio, timeline handles, legacy projects).
    // skipIn/skipOut drop that edge's ramp, for an edge an audio transition already shapes.
    double fadeMultiplier(TimeUs timelineUs, bool skipIn = false, bool skipOut = false) const
    {
        const bool animFadeIn = !skipIn && animIn.kind == ClipAnimKind::Fade && animIn.durationUs > 0;
        const bool animFadeOut = !skipOut && animOut.kind == ClipAnimKind::Fade && animOut.durationUs > 0;
        if (!animFadeIn && !animFadeOut && fadeInUs <= 0 && fadeOutUs <= 0)
            return 1.0;

        const TimeUs rel = qBound(TimeUs{0}, timelineUs - timelineStart, timelineDuration);
        const TimeUs fromEnd = timelineDuration - rel;

        double in = 1.0;
        if (animFadeIn && rel < animIn.durationUs) {
            const double t = static_cast<double>(rel) / static_cast<double>(animIn.durationUs);
            in = shapedProgress(t, animIn.curve, animIn.shape);
        } else if (!skipIn && fadeInUs > 0 && rel < fadeInUs) {
            in = shapedProgress(static_cast<double>(rel) / static_cast<double>(fadeInUs),
                                fadeCurve, fadeShape);
        }

        double out = 1.0;
        if (animFadeOut && fromEnd < animOut.durationUs) {
            const double t = static_cast<double>(fromEnd) / static_cast<double>(animOut.durationUs);
            out = shapedProgress(t, animOut.curve, animOut.shape);
        } else if (!skipOut && fadeOutUs > 0 && fromEnd < fadeOutUs) {
            out = shapedProgress(static_cast<double>(fromEnd) / static_cast<double>(fadeOutUs),
                                 fadeCurve, fadeShape);
        }

        return in * out;
    }

    // Gain from audioFadeInUs/audioFadeOutUs. Clamped at the edges like fadeMultiplier: the mixer
    // times samples by truncated µs, so the first sample of a clip can read as a hair before it.
    double audioEdgeMultiplier(TimeUs timelineUs, bool skipIn = false, bool skipOut = false) const
    {
        if ((audioFadeInUs <= 0 || skipIn) && (audioFadeOutUs <= 0 || skipOut))
            return 1.0;
        const TimeUs rel = qBound(TimeUs{0}, timelineUs - timelineStart, timelineDuration);
        const TimeUs half = qMax<TimeUs>(1, timelineDuration / 2);
        const TimeUs inLen = qMin(audioFadeInUs, half);
        const TimeUs outLen = qMin(audioFadeOutUs, half);
        const TimeUs fromEnd = timelineDuration - rel;
        double gain = 1.0;
        if (!skipIn && inLen > 0 && rel < inLen)
            gain *= shapedProgress(static_cast<double>(rel) / static_cast<double>(inLen), FadeCurve::Smooth, {});
        if (!skipOut && outLen > 0 && fromEnd < outLen)
            gain *= shapedProgress(static_cast<double>(fromEnd) / static_cast<double>(outLen), FadeCurve::Smooth, {});
        return gain;
    }
    // Dafin: memberwise, so undo history can tell an unchanged clip list and share it
    // (Project::shareUnchangedClipsWith). The nested types default theirs for the same reason.
    bool operator==(const Clip &) const = default;
};

} // namespace drift
