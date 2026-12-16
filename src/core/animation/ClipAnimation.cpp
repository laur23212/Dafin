#include "core/animation/ClipAnimation.h"

#include <QEasingCurve>
#include <QtGlobal>

#include <algorithm>
#include <cmath>

namespace drift {

const QList<ClipAnimKindInfo> &clipAnimKindTable()
{
    // Order is the gallery order. Labels are translated by the UI (ClipAnimationGallery context).
    static const QList<ClipAnimKindInfo> table{
        {ClipAnimKind::Fade, "fade", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Fade"), "basic", false},
        {ClipAnimKind::Rise, "rise", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Rise"), "basic", false},
        {ClipAnimKind::Sink, "sink", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Sink"), "basic", false},
        {ClipAnimKind::Drift, "drift", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Drift"), "basic", false},
        {ClipAnimKind::Pop, "pop", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Pop"), "bounce", false},
        {ClipAnimKind::SlideUp, "slideUp", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Slide up"), "slide", false},
        {ClipAnimKind::SlideDown, "slideDown", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Slide down"), "slide", false},
        {ClipAnimKind::SlideLeft, "slideLeft", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Slide left"), "slide", false},
        {ClipAnimKind::SlideRight, "slideRight", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Slide right"), "slide", false},
        {ClipAnimKind::FlyLeft, "flyLeft", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Fly left"), "slide", false},
        {ClipAnimKind::FlyRight, "flyRight", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Fly right"), "slide", false},
        {ClipAnimKind::FlyUp, "flyUp", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Fly up"), "slide", false},
        {ClipAnimKind::FlyDown, "flyDown", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Fly down"), "slide", false},
        {ClipAnimKind::Swoop, "swoop", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Swoop"), "slide", false},
        {ClipAnimKind::CornerPop, "cornerPop", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Corner pop"), "slide", false},
        {ClipAnimKind::ZoomIn, "zoomIn", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Zoom in"), "zoom", false},
        {ClipAnimKind::ZoomOut, "zoomOut", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Zoom out"), "zoom", false},
        {ClipAnimKind::Grow, "grow", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Grow"), "zoom", false},
        {ClipAnimKind::CrashZoom, "crashZoom", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Crash zoom"), "zoom", false},
        {ClipAnimKind::ZoomSpin, "zoomSpin", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Zoom spin"), "zoom", false},
        {ClipAnimKind::StretchWide, "stretchWide", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Stretch wide"), "zoom", false},
        {ClipAnimKind::StretchTall, "stretchTall", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Stretch tall"), "zoom", false},
        {ClipAnimKind::Squeeze, "squeeze", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Squeeze"), "zoom", false},
        {ClipAnimKind::SpinCW, "spinCW", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Spin CW"), "rotate", false},
        {ClipAnimKind::SpinCCW, "spinCCW", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Spin CCW"), "rotate", false},
        {ClipAnimKind::Spin360, "spin360", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Spin 360"), "rotate", false},
        {ClipAnimKind::SpiralIn, "spiralIn", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Spiral"), "rotate", false},
        {ClipAnimKind::SwingIn, "swingIn", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Swing"), "rotate", false},
        {ClipAnimKind::RollLeft, "rollLeft", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Roll left"), "rotate", false},
        {ClipAnimKind::RollRight, "rollRight", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Roll right"), "rotate", false},
        {ClipAnimKind::Tilt, "tilt", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Tilt"), "rotate", false},
        {ClipAnimKind::Tumble, "tumble", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Tumble"), "rotate", false},
        {ClipAnimKind::FlipX, "flipX", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Flip"), "flip", false},
        {ClipAnimKind::FlipY, "flipY", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Flip vertical"), "flip", false},
        {ClipAnimKind::Unfold, "unfold", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Unfold"), "flip", false},
        {ClipAnimKind::Bounce, "bounce", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Bounce"), "bounce", false},
        {ClipAnimKind::DropBounce, "dropBounce", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Drop bounce"), "bounce", false},
        {ClipAnimKind::SpringUp, "springUp", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Spring up"), "bounce", false},
        {ClipAnimKind::Elastic, "elastic", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Elastic"), "bounce", false},
        {ClipAnimKind::Jelly, "jelly", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Jelly"), "bounce", false},
        {ClipAnimKind::ShakeIn, "shakeIn", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Shake"), "vfx", false},
        {ClipAnimKind::FlickerIn, "flickerIn", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Flicker"), "vfx", false},
        {ClipAnimKind::Glitch, "glitch", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Glitch"), "vfx", false},
        {ClipAnimKind::StringBlur, "stringBlur", QT_TRANSLATE_NOOP("ClipAnimationGallery", "String blur"), "vfx", false},
        {ClipAnimKind::Typewriter, "typewriter", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Typewriter"), "vfx", false},
        {ClipAnimKind::LoopFloat, "float", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Float"), "motion", true},
        {ClipAnimKind::LoopPulse, "pulse", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Pulse"), "motion", true},
        {ClipAnimKind::LoopHeartbeat, "heartbeat", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Heartbeat"), "motion", true},
        {ClipAnimKind::LoopSwing, "swing", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Swing"), "motion", true},
        {ClipAnimKind::LoopSway, "sway", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Sway"), "motion", true},
        {ClipAnimKind::LoopHop, "hop", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Bounce"), "motion", true},
        {ClipAnimKind::LoopOrbit, "orbit", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Orbit"), "motion", true},
        {ClipAnimKind::LoopWobble, "wobble", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Wobble"), "motion", true},
        {ClipAnimKind::LoopRubberBand, "rubberBand", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Rubber band"), "motion", true},
        {ClipAnimKind::LoopTada, "tada", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Tada"), "motion", true},
        {ClipAnimKind::LoopBreathe, "breathe", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Breathe"), "motion", true},
        {ClipAnimKind::LoopSpin, "spinLoop", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Spin"), "motion", true},
        {ClipAnimKind::LoopShake, "shake", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Shake"), "vfx", true},
        {ClipAnimKind::LoopTremble, "tremble", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Trembling"), "vfx", true},
        {ClipAnimKind::LoopBlink, "blink", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Blink"), "vfx", true},
        {ClipAnimKind::LoopFlicker, "flicker", QT_TRANSLATE_NOOP("ClipAnimationGallery", "Flicker"), "vfx", true},
    };
    return table;
}

const ClipAnimKindInfo *clipAnimKindInfo(ClipAnimKind kind)
{
    for (const ClipAnimKindInfo &info : clipAnimKindTable())
        if (info.kind == kind)
            return &info;
    return nullptr;
}

QString clipAnimKindToString(ClipAnimKind kind)
{
    if (const ClipAnimKindInfo *info = clipAnimKindInfo(kind))
        return QLatin1String(info->id);
    return QStringLiteral("none");
}

ClipAnimKind clipAnimKindFromString(const QString &kind)
{
    for (const ClipAnimKindInfo &info : clipAnimKindTable())
        if (kind == QLatin1String(info.id))
            return info.kind;
    return ClipAnimKind::None;
}

QString clipAnimEaseToString(ClipAnimEase ease)
{
    switch (ease) {
    case ClipAnimEase::Linear:
        return QStringLiteral("linear");
    case ClipAnimEase::EaseInOut:
        return QStringLiteral("easeInOut");
    case ClipAnimEase::Back:
        return QStringLiteral("back");
    case ClipAnimEase::EaseOut:
        return QStringLiteral("easeOut");
    }
    return QStringLiteral("easeOut");
}

ClipAnimEase clipAnimEaseFromString(const QString &ease)
{
    if (ease == QStringLiteral("linear"))
        return ClipAnimEase::Linear;
    if (ease == QStringLiteral("easeInOut"))
        return ClipAnimEase::EaseInOut;
    if (ease == QStringLiteral("back"))
        return ClipAnimEase::Back;
    return ClipAnimEase::EaseOut;
}

FadeCurve clipAnimEaseToCurve(ClipAnimEase ease)
{
    switch (ease) {
    case ClipAnimEase::Linear:
        return FadeCurve::Linear;
    case ClipAnimEase::EaseInOut:
        return FadeCurve::Smooth;
    case ClipAnimEase::Back:
        return FadeCurve::Smooth;
    case ClipAnimEase::EaseOut:
        return FadeCurve::EqualPower;
    }
    return FadeCurve::Smooth;
}

ClipAnimEase clipAnimCurveToEase(FadeCurve curve)
{
    switch (curve) {
    case FadeCurve::Linear:
        return ClipAnimEase::Linear;
    case FadeCurve::Smooth:
        return ClipAnimEase::EaseInOut;
    case FadeCurve::EqualPower:
        return ClipAnimEase::EaseOut;
    case FadeCurve::Custom:
        return ClipAnimEase::EaseInOut;
    case FadeCurve::Bezier:
        // The legacy ease enum predates both hand-drawn modes and has no member for either.
        return ClipAnimEase::EaseInOut;
    }
    return ClipAnimEase::EaseOut;
}

QJsonObject clipAnimationToJson(const ClipAnimation &anim)
{
    QJsonObject object{
        {QStringLiteral("kind"), clipAnimKindToString(anim.kind)},
        {QStringLiteral("durationUs"), static_cast<double>(anim.durationUs)},
        {QStringLiteral("ease"), clipAnimEaseToString(anim.ease)},
        {QStringLiteral("curve"), fadeCurveToString(anim.curve)},
    };
    if (!qFuzzyCompare(anim.strength, 1.0))
        object.insert(QStringLiteral("strength"), anim.strength);
    if ((anim.curve == FadeCurve::Custom && !anim.shape.isEmpty())
        || (anim.curve == FadeCurve::Bezier && anim.shape.hasHandles()))
        object.insert(QStringLiteral("shape"), anim.shape.toJson());
    return object;
}

ClipAnimation clipAnimationFromJson(const QJsonObject &object)
{
    ClipAnimation anim;
    anim.kind = clipAnimKindFromString(object.value(QStringLiteral("kind")).toString());
    if (object.contains(QStringLiteral("durationUs")))
        anim.durationUs = static_cast<TimeUs>(object.value(QStringLiteral("durationUs")).toDouble());
    else if (object.contains(QStringLiteral("duration")))
        anim.durationUs = secondsToUs(object.value(QStringLiteral("duration")).toDouble(0.5));
    anim.ease = clipAnimEaseFromString(object.value(QStringLiteral("ease")).toString());
    if (object.contains(QStringLiteral("curve"))) {
        anim.curve = fadeCurveFromString(object.value(QStringLiteral("curve")).toString());
    } else {
        // Older projects only stored ease — map into the shared style system.
        anim.curve = clipAnimEaseToCurve(anim.ease);
    }
    if (object.contains(QStringLiteral("shape")))
        anim.shape = FadeShape::fromJson(object.value(QStringLiteral("shape")));
    anim.strength = qBound(0.0, object.value(QStringLiteral("strength")).toDouble(1.0), 3.0);
    anim.ease = clipAnimCurveToEase(anim.curve);
    return anim;
}

namespace {

// A stable 0..1 value per (step, lane): flickers and glitches look the same on every render.
double hash01(qint64 step, int lane)
{
    quint64 x = static_cast<quint64>(step) * 0x9E3779B97F4A7C15ull + static_cast<quint64>(lane + 1) * 0xBF58476D1CE4E5B9ull;
    x ^= x >> 31;
    x *= 0x94D049BB133111EBull;
    x ^= x >> 29;
    return static_cast<double>(x & 0xFFFFFFull) / static_cast<double>(0xFFFFFF);
}

double easeOutBack(double a, double overshoot = 1.70158)
{
    QEasingCurve curve(QEasingCurve::OutBack);
    curve.setOvershoot(overshoot);
    return curve.valueForProgress(qBound(0.0, a, 1.0));
}

double easeOutElastic(double a)
{
    QEasingCurve curve(QEasingCurve::OutElastic);
    curve.setAmplitude(1.0);
    curve.setPeriod(0.35);
    return curve.valueForProgress(qBound(0.0, a, 1.0));
}

double ramp(double a, double factor)
{
    return qBound(0.0, a * factor, 1.0);
}

} // namespace

// settled: 0 = fully away, 1 = in place. entering flips slide/spin departure direction.
void applyKind(ClipAnimKind kind, double settled, bool entering, double layoutW, double layoutH,
               FadeCurve curve, const FadeShape &shape, ClipAnimSample *out)
{
    if (kind == ClipAnimKind::None || kind == ClipAnimKind::Fade || !out || clipAnimKindIsLoop(kind))
        return;

    const double a = shapedProgress(qBound(0.0, settled, 1.0), curve, shape);
    const double away = 1.0 - a;
    const double travelX = 0.35 * layoutW;
    const double travelY = 0.35 * layoutH;
    const double sign = entering ? 1.0 : -1.0;
    constexpr double pi = 3.14159265358979323846;

    switch (kind) {
    case ClipAnimKind::SlideUp:
        out->dy += sign * away * travelY;
        out->opacity *= a;
        break;
    case ClipAnimKind::SlideDown:
        out->dy -= sign * away * travelY;
        out->opacity *= a;
        break;
    case ClipAnimKind::SlideLeft:
        out->dx += sign * away * travelX;
        out->opacity *= a;
        break;
    case ClipAnimKind::SlideRight:
        out->dx -= sign * away * travelX;
        out->opacity *= a;
        break;
    case ClipAnimKind::ZoomIn:
        out->scale *= 0.6 + 0.4 * a;
        out->opacity *= a;
        break;
    case ClipAnimKind::ZoomOut:
        out->scale *= entering ? (1.4 - 0.4 * a) : (1.0 + 0.4 * away);
        out->opacity *= a;
        break;
    case ClipAnimKind::Pop:
        // Dafin: overshoots past full size and settles (it was the same as Zoom in).
        out->scale *= qMax(0.0, easeOutBack(a, 2.2));
        out->opacity *= ramp(a, 3.0);
        break;
    case ClipAnimKind::SpinCW:
        out->rotationDeg += sign * away * -90.0;
        out->opacity *= a;
        break;
    case ClipAnimKind::SpinCCW:
        out->rotationDeg += sign * away * 90.0;
        out->opacity *= a;
        break;
    case ClipAnimKind::Bounce: {
        const double b = QEasingCurve(QEasingCurve::OutBounce).valueForProgress(a);
        out->dy += sign * (1.0 - b) * travelY;
        out->opacity *= qBound(0.0, a * 4.0, 1.0);
        break;
    }
    case ClipAnimKind::Rise:
        out->dy += sign * away * 0.08 * layoutH;
        out->opacity *= a;
        break;
    case ClipAnimKind::Sink:
        out->dy -= sign * away * 0.08 * layoutH;
        out->opacity *= a;
        break;
    case ClipAnimKind::FlyLeft:
        out->dx += sign * away * layoutW;
        break;
    case ClipAnimKind::FlyRight:
        out->dx -= sign * away * layoutW;
        break;
    case ClipAnimKind::FlyUp:
        out->dy += sign * away * layoutH;
        break;
    case ClipAnimKind::FlyDown:
        out->dy -= sign * away * layoutH;
        break;
    case ClipAnimKind::Grow:
        out->scale *= a;
        out->opacity *= ramp(a, 5.0);
        break;
    case ClipAnimKind::CrashZoom:
        out->scale *= 1.0 + 1.5 * away;
        out->opacity *= a;
        break;
    case ClipAnimKind::ZoomSpin:
        out->scale *= a;
        out->rotationDeg += sign * away * -180.0;
        out->opacity *= ramp(a, 3.0);
        break;
    case ClipAnimKind::StretchWide:
        out->scaleX *= 1.0 + 1.2 * away;
        out->scaleY *= 0.3 + 0.7 * a;
        out->opacity *= a;
        break;
    case ClipAnimKind::StretchTall:
        out->scaleY *= 1.0 + 1.2 * away;
        out->scaleX *= 0.3 + 0.7 * a;
        out->opacity *= a;
        break;
    case ClipAnimKind::Spin360:
        out->rotationDeg += sign * away * -360.0;
        out->scale *= 0.3 + 0.7 * a;
        out->opacity *= a;
        break;
    case ClipAnimKind::SwingIn:
        // A pendulum that comes to rest exactly at the end.
        out->rotationDeg += sign * 35.0 * std::exp(-3.0 * a) * std::cos(3.0 * pi * a) * away;
        out->opacity *= ramp(a, 4.0);
        break;
    case ClipAnimKind::RollLeft:
        out->dx += sign * away * 0.5 * layoutW;
        out->rotationDeg += sign * away * 180.0;
        out->opacity *= a;
        break;
    case ClipAnimKind::RollRight:
        out->dx -= sign * away * 0.5 * layoutW;
        out->rotationDeg -= sign * away * 180.0;
        out->opacity *= a;
        break;
    case ClipAnimKind::Tilt:
        out->rotationDeg += sign * away * -15.0;
        out->dy += sign * away * 0.05 * layoutH;
        out->opacity *= a;
        break;
    case ClipAnimKind::FlipX:
        out->scaleX *= std::sin(a * pi / 2.0);
        break;
    case ClipAnimKind::FlipY:
        out->scaleY *= std::sin(a * pi / 2.0);
        break;
    case ClipAnimKind::Elastic:
        out->scale *= qMax(0.0, easeOutElastic(a));
        out->opacity *= ramp(a, 5.0);
        break;
    case ClipAnimKind::Jelly: {
        const double wobble = std::sin(a * pi * 5.0) * std::exp(-3.0 * a) * away;
        out->scale *= 0.5 + 0.5 * ramp(a, 2.0);
        out->scaleX *= 1.0 + 0.35 * wobble;
        out->scaleY *= 1.0 - 0.35 * wobble;
        out->opacity *= ramp(a, 4.0);
        break;
    }
    case ClipAnimKind::DropBounce: {
        const double b = QEasingCurve(QEasingCurve::OutBounce).valueForProgress(a);
        out->dy -= sign * (1.0 - b) * travelY;
        out->opacity *= ramp(a, 4.0);
        break;
    }
    case ClipAnimKind::SpringUp:
        out->dy += sign * (1.0 - easeOutBack(a, 2.5)) * travelY * 0.6;
        out->opacity *= ramp(a, 3.0);
        break;
    case ClipAnimKind::ShakeIn:
        out->dx += std::sin(a * pi * 8.0) * away * 0.06 * layoutW;
        out->opacity *= ramp(a, 3.0);
        break;
    case ClipAnimKind::FlickerIn:
        if (a < 0.85)
            out->opacity *= hash01(static_cast<qint64>(std::floor(a * 12.0)), 7) > 0.5 ? 0.9 : 0.05;
        break;
    case ClipAnimKind::Glitch:
        if (a < 0.85) {
            const qint64 step = static_cast<qint64>(std::floor(a * 14.0));
            out->dx += (hash01(step, 0) - 0.5) * 0.24 * away * layoutW;
            out->dy += (hash01(step, 3) - 0.5) * 0.04 * away * layoutH;
            out->scaleX *= 1.0 + (hash01(step, 1) - 0.5) * 0.5 * away;
            out->opacity *= hash01(step, 2) > 0.25 ? 1.0 : 0.15;
        }
        out->opacity *= ramp(a, 5.0);
        break;
    case ClipAnimKind::SpiralIn: {
        const double angle = away * pi * 1.5;
        const double radius = away * 0.3;
        out->dx += sign * std::cos(angle) * radius * layoutW;
        out->dy += sign * std::sin(angle) * radius * layoutH;
        out->rotationDeg += sign * away * -270.0;
        out->scale *= 0.2 + 0.8 * a;
        out->opacity *= a;
        break;
    }
    case ClipAnimKind::CornerPop:
        out->dx -= sign * away * 0.3 * layoutW;
        out->dy += sign * away * 0.3 * layoutH;
        out->scale *= qMax(0.0, 0.3 + 0.7 * easeOutBack(a, 2.0));
        out->opacity *= ramp(a, 3.0);
        break;
    case ClipAnimKind::Drift:
        out->dx += sign * away * 0.06 * layoutW;
        out->dy += sign * away * 0.03 * layoutH;
        out->scale *= 1.0 + 0.06 * away;
        out->opacity *= a;
        break;
    case ClipAnimKind::Swoop:
        out->dx += sign * away * 0.4 * layoutW;
        out->dy -= std::sin(away * pi) * 0.2 * layoutH;
        out->rotationDeg += sign * away * 12.0;
        out->opacity *= a;
        break;
    case ClipAnimKind::Tumble:
        out->rotationDeg += sign * away * -540.0;
        out->dy -= sign * away * 0.5 * layoutH;
        out->opacity *= ramp(a, 3.0);
        break;
    case ClipAnimKind::Squeeze:
        out->scaleX *= 1.0 + 0.6 * away;
        out->scaleY *= 1.0 - 0.5 * away;
        out->opacity *= a;
        break;
    case ClipAnimKind::Unfold:
        out->scaleY *= qMax(0.0, easeOutBack(a, 1.6));
        out->opacity *= ramp(a, 4.0);
        break;
    case ClipAnimKind::StringBlur:
        // Streaks of smear: the clip arrives stretched sideways and blurred, then pulls tight and
        // comes into focus. `blur` is a share of the layout height, turned into pixels by the compositor.
        out->blur += 0.05 * away;
        out->scaleX *= 1.0 + 0.45 * away;
        out->opacity *= ramp(a, 3.0);
        break;
    case ClipAnimKind::Typewriter: {
        // Types the clip in from the left a step at a time (and, leaving, takes it back out from the
        // right): twelve steps, none of them partial.
        constexpr double steps = 12.0;
        out->reveal = qMin(out->reveal, qMax(0.0, std::ceil(a * steps - 1e-9) / steps) + 0.0);
        break;
    }
    default:
        break;
    }
}

// One Loop period at `tSec` seconds into the clip.
void applyLoop(const ClipAnimation &loop, double tSec, double layoutW, double layoutH, ClipAnimSample *out)
{
    const double period = qMax(0.05, usToSeconds(loop.durationUs));
    const double k = loop.strength;
    const double p = std::fmod(qMax(0.0, tSec), period) / period;
    constexpr double pi = 3.14159265358979323846;
    const double wave = std::sin(2.0 * pi * p);
    const double swell = 0.5 - 0.5 * std::cos(2.0 * pi * p);

    switch (loop.kind) {
    case ClipAnimKind::LoopFloat:
        out->dy -= wave * 0.03 * layoutH * k;
        break;
    case ClipAnimKind::LoopPulse:
        out->scale *= 1.0 + 0.06 * k * swell;
        break;
    case ClipAnimKind::LoopHeartbeat: {
        const auto beat = [p](double centre) { return std::exp(-std::pow((p - centre) / 0.045, 2.0)); };
        out->scale *= 1.0 + 0.1 * k * (beat(0.15) + 0.65 * beat(0.33));
        break;
    }
    case ClipAnimKind::LoopSwing:
        out->rotationDeg += 8.0 * k * wave;
        break;
    case ClipAnimKind::LoopSway:
        out->dx += 0.03 * layoutW * k * wave;
        break;
    case ClipAnimKind::LoopHop:
        out->dy -= std::abs(std::sin(pi * p)) * 0.06 * layoutH * k;
        break;
    case ClipAnimKind::LoopWobble:
        out->scaleX *= 1.0 + 0.07 * k * wave;
        out->scaleY *= 1.0 - 0.07 * k * wave;
        break;
    case ClipAnimKind::LoopBreathe:
        out->scale *= 1.0 + 0.035 * k * swell;
        out->opacity *= qBound(0.0, 1.0 - 0.15 * k * (1.0 - swell), 1.0);
        break;
    case ClipAnimKind::LoopSpin:
        out->rotationDeg += 360.0 * p;
        break;
    case ClipAnimKind::LoopShake: {
        const qint64 n = static_cast<qint64>(std::floor(tSec * 20.0));
        out->dx += (hash01(n, 0) - 0.5) * 0.03 * layoutW * k;
        out->dy += (hash01(n, 1) - 0.5) * 0.03 * layoutH * k;
        out->rotationDeg += (hash01(n, 2) - 0.5) * 3.0 * k;
        break;
    }
    case ClipAnimKind::LoopTremble: {
        const qint64 n = static_cast<qint64>(std::floor(tSec * 40.0));
        out->dx += (hash01(n, 4) - 0.5) * 0.008 * layoutW * k;
        out->dy += (hash01(n, 5) - 0.5) * 0.008 * layoutH * k;
        break;
    }
    case ClipAnimKind::LoopBlink:
        if (p > 0.8)
            out->opacity *= qMax(0.0, 1.0 - k);
        break;
    case ClipAnimKind::LoopFlicker:
        if (hash01(static_cast<qint64>(std::floor(tSec * 18.0)), 6) < 0.3)
            out->opacity *= qMax(0.0, 1.0 - 0.7 * k);
        break;
    case ClipAnimKind::LoopOrbit:
        out->dx += std::cos(2.0 * pi * p) * 0.03 * layoutW * k;
        out->dy += wave * 0.03 * layoutH * k;
        break;
    case ClipAnimKind::LoopTada: {
        const double q = p / 0.6;
        if (q < 1.0) {
            out->scale *= 1.0 + 0.1 * k * std::sin(pi * q);
            out->rotationDeg += 4.0 * k * std::sin(q * pi * 6.0) * std::sin(pi * q);
        }
        break;
    }
    case ClipAnimKind::LoopRubberBand: {
        const double q = p / 0.5;
        if (q < 1.0) {
            const double e = std::sin(pi * q * 3.0) * (1.0 - q);
            out->scaleX *= 1.0 + 0.25 * k * e;
            out->scaleY *= 1.0 - 0.25 * k * e;
        }
        break;
    }
    default:
        break;
    }
}

ClipAnimSample evaluateClipAnimation(TimeUs timelineStart, TimeUs timelineDuration,
                                     const ClipAnimation &animIn, const ClipAnimation &animOut,
                                     TimeUs timelineUs, double layoutW, double layoutH)
{
    return evaluateClipAnimation(timelineStart, timelineDuration, animIn, animOut, ClipAnimation{}, timelineUs,
                                 layoutW, layoutH);
}

ClipAnimSample evaluateClipAnimation(TimeUs timelineStart, TimeUs timelineDuration,
                                     const ClipAnimation &animIn, const ClipAnimation &animOut,
                                     const ClipAnimation &animLoop, TimeUs timelineUs,
                                     double layoutW, double layoutH)
{
    ClipAnimSample sample;
    if (timelineDuration <= 0)
        return sample;

    const TimeUs rel = qBound(TimeUs{0}, timelineUs - timelineStart, timelineDuration);

    if (animIn.kind != ClipAnimKind::None && animIn.kind != ClipAnimKind::Fade
        && animIn.durationUs > 0 && rel < animIn.durationUs) {
        const double settled = static_cast<double>(rel) / static_cast<double>(animIn.durationUs);
        applyKind(animIn.kind, settled, true, layoutW, layoutH, animIn.curve, animIn.shape, &sample);
    }

    if (animOut.kind != ClipAnimKind::None && animOut.kind != ClipAnimKind::Fade
        && animOut.durationUs > 0) {
        const TimeUs fromEnd = timelineDuration - rel;
        if (fromEnd < animOut.durationUs) {
            const double settled =
                static_cast<double>(fromEnd) / static_cast<double>(animOut.durationUs);
            applyKind(animOut.kind, settled, false, layoutW, layoutH, animOut.curve, animOut.shape,
                      &sample);
        }
    }

    if (clipAnimKindIsLoop(animLoop.kind) && animLoop.durationUs > 0)
        applyLoop(animLoop, usToSeconds(rel), layoutW, layoutH, &sample);

    return sample;
}

ClipAnimSample previewClipAnimation(ClipAnimKind kind, const QString &slot, double progress)
{
    ClipAnimSample sample;
    progress = qBound(0.0, progress, 1.0);
    if (slot == QLatin1String("loop")) {
        ClipAnimation loop;
        loop.kind = kind;
        loop.durationUs = 1'000'000;
        applyLoop(loop, progress * 2.0, 1.0, 1.0, &sample);
        return sample;
    }
    const bool entering = slot != QLatin1String("out");
    const double settled = entering ? qMin(1.0, progress / 0.55)
                                    : (progress < 0.45 ? 1.0 : 1.0 - (progress - 0.45) / 0.55);
    if (kind == ClipAnimKind::Fade) {
        sample.opacity = shapedProgress(settled, FadeCurve::Smooth, FadeShape{});
        return sample;
    }
    applyKind(kind, settled, entering, 1.0, 1.0, FadeCurve::Smooth, FadeShape{}, &sample);
    return sample;
}

} // namespace drift
