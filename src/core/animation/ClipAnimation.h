#pragma once

#include "core/animation/FadeShape.h"
#include "core/base/Time.h"

#include <QJsonObject>
#include <QList>
#include <QString>

namespace drift {

// CapCut-style body intro/outro for a whole clip (video/image/shape/text).
// Fade is one kind among slide/zoom/pop — same duration + style (curve) as the rest.
// Dafin: a Filmora-sized gallery. New kinds are appended (the enum is never saved as a number,
// only as the id from clipAnimKindTable()), and the Loop kinds play over the whole clip from
// Clip::animLoop, one period every `durationUs`.
enum class ClipAnimKind {
    None,
    Fade,
    SlideUp,
    SlideDown,
    SlideLeft,
    SlideRight,
    ZoomIn,
    ZoomOut,
    Pop,
    SpinCW,
    SpinCCW,
    Bounce,
    // In / Out, Dafin
    Rise,
    Sink,
    FlyLeft,
    FlyRight,
    FlyUp,
    FlyDown,
    Grow,
    CrashZoom,
    ZoomSpin,
    StretchWide,
    StretchTall,
    Spin360,
    SwingIn,
    RollLeft,
    RollRight,
    Tilt,
    FlipX,
    FlipY,
    Elastic,
    Jelly,
    DropBounce,
    SpringUp,
    ShakeIn,
    FlickerIn,
    Glitch,
    SpiralIn,
    CornerPop,
    Drift,
    Swoop,
    Tumble,
    Squeeze,
    Unfold,
    StringBlur,
    Typewriter,
    // Loop, Dafin
    LoopFloat,
    LoopPulse,
    LoopHeartbeat,
    LoopSwing,
    LoopSway,
    LoopShake,
    LoopSpin,
    LoopWobble,
    LoopBlink,
    LoopFlicker,
    LoopBreathe,
    LoopHop,
    LoopOrbit,
    LoopTada,
    LoopRubberBand,
    LoopTremble
};

// One gallery entry. `category` is the chip it sits under (basic, slide, zoom, rotate, flip,
// bounce, vfx for In / Out; motion, vfx for Loop).
struct ClipAnimKindInfo
{
    ClipAnimKind kind;
    const char *id;
    const char *label;
    const char *category;
    bool loop;
};
const QList<ClipAnimKindInfo> &clipAnimKindTable();
const ClipAnimKindInfo *clipAnimKindInfo(ClipAnimKind kind);
inline bool clipAnimKindIsLoop(ClipAnimKind kind)
{
    const ClipAnimKindInfo *info = clipAnimKindInfo(kind);
    return info && info->loop;
}

// Legacy ease names kept for project JSON compatibility. New UI uses FadeCurve.
enum class ClipAnimEase { Linear, EaseOut, EaseInOut, Back };

struct ClipAnimation
{
    ClipAnimKind kind = ClipAnimKind::None;
    TimeUs durationUs = 500000; // 0.5s
    ClipAnimEase ease = ClipAnimEase::EaseOut; // legacy
    FadeCurve curve = FadeCurve::Smooth;
    FadeShape shape; // when curve == Custom
    double strength = 1.0; // Loop kinds: how far they move (0..3); saved only when not 1
    bool operator==(const ClipAnimation &) const = default; // Dafin: lets undo history share unchanged clips
};

struct ClipAnimSample
{
    double opacity = 1.0;
    double dx = 0.0;
    double dy = 0.0;
    double scale = 1.0;
    double rotationDeg = 0.0;
    double scaleX = 1.0; // Dafin: on top of `scale`, for flips, stretches and wobbles
    double scaleY = 1.0;
    double blur = 0.0;   // Dafin: a blur radius as a share of the layout height (String blur)
    double reveal = 1.0; // Dafin: how much of the clip shows, from its left edge, 0..1 (Typewriter)
};

QString clipAnimKindToString(ClipAnimKind kind);
ClipAnimKind clipAnimKindFromString(const QString &kind);

QString clipAnimEaseToString(ClipAnimEase ease);
ClipAnimEase clipAnimEaseFromString(const QString &ease);

FadeCurve clipAnimEaseToCurve(ClipAnimEase ease);
ClipAnimEase clipAnimCurveToEase(FadeCurve curve);

QJsonObject clipAnimationToJson(const ClipAnimation &anim);
ClipAnimation clipAnimationFromJson(const QJsonObject &object);

// Settled sample for the clip at `timelineUs`. `layoutW`/`layoutH` are canvas pixels
// (already render-scaled) so slide travel matches what the user sees.
// Fade kind is a no-op here — opacity comes from Clip::fadeMultiplier.
ClipAnimSample evaluateClipAnimation(TimeUs timelineStart, TimeUs timelineDuration,
                                     const ClipAnimation &animIn, const ClipAnimation &animOut,
                                     TimeUs timelineUs, double layoutW, double layoutH);
// Dafin: the same plus the Loop slot (a Loop kind, `durationUs` = one period), which runs from
// the clip's start to its end on top of In and Out.
ClipAnimSample evaluateClipAnimation(TimeUs timelineStart, TimeUs timelineDuration,
                                     const ClipAnimation &animIn, const ClipAnimation &animOut,
                                     const ClipAnimation &animLoop, TimeUs timelineUs,
                                     double layoutW, double layoutH);
inline bool hasClipBodyAnimation(const ClipAnimation &animIn, const ClipAnimation &animOut,
                                 const ClipAnimation &animLoop)
{
    return animIn.kind != ClipAnimKind::None || animOut.kind != ClipAnimKind::None
           || animLoop.kind != ClipAnimKind::None;
}

// Dafin: the gallery tile's preview. `slot` is "in", "out" or "loop"; `progress` runs 0..1 over
// the tile's own cycle (In: arrive then hold, Out: hold then leave, Loop: two periods). The
// layout is a unit box, so dx / dy come back as fractions of the tile.
ClipAnimSample previewClipAnimation(ClipAnimKind kind, const QString &slot, double progress);

} // namespace drift
