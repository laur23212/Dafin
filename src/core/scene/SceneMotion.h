#pragma once

// Dafin: Scene Title v2 motion layer (docs/scene-titles.md, "Camera and motion (v2)"): one camera,
// nulls, parenting, per-actor depth, motion blur timing and seeded shake. No pixels and no Skia:
// engine/render2d/scene/ScenePainter draws through the homographies this evaluates.
//
// Mirror of tools/scene-ref/scene_motion.py. Everything is binary64. SceneMotion.cpp is compiled
// without FMA contraction or fast-math (CMakeLists.txt sets -ffp-contract=off on it; the pragmas in
// the file cover clang and MSVC), so the matrices match the reference to 1e-9 (tier A, compare.py
// motion check) and the shake noise is the same function on every platform.

#include "core/scene/SceneMaskKernel.h"
#include "core/scene/SceneTitle.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QRectF>
#include <QString>
#include <QVector>

#include <array>
#include <memory>
#include <optional>

namespace drift::scene {

namespace motion {

using Vec = QVector<double>;
struct FxChain; // SceneFx.h: wiggle, loop, link, time offset, expressions
struct FxGraph;
using Mat3 = std::array<double, 9>;  // row-major
using Mat4 = std::array<double, 16>; // row-major, column vectors

// An animated value: a constant, or {"keys": [{"t": s, "v": value, "ease": name}, ...]}. The ease
// of key k shapes the segment from k to k+1 (default smoothstep); before the first key and after
// the last the value holds. Arrays interpolate per component.
struct Key
{
    double t = 0.0;
    Vec v;
    Ease ease; // default Smoothstep
};

struct Track
{
    Vec constant;     // when keys is empty
    QList<Key> keys;
    bool scalar = true; // written as a number (not [x, y(, z)])
    // Motion modifiers of this property (SceneFx.h); null for the vast majority of tracks.
    std::shared_ptr<const FxChain> fx;

    Track() = default;
    Track(std::initializer_list<double> c, bool isScalar) : constant(c), scalar(isScalar) {}
    bool isKeyed() const { return !keys.isEmpty(); }
    // True when the value can change over time (two or more keys with different values).
    bool moves() const;
    // The value at design time t: the keyframes, then the modifiers (spec M10).
    Vec at(double t) const;
    // The keyframes (or the constant) only.
    Vec rawAt(double t) const;
    double num(double t) const { const Vec v = at(t); return v.isEmpty() ? 0.0 : v.first(); }
    // As a 3-vector (the reference's _vec3): [x, y] gets z = `z`, [x, y, z] stays.
    std::array<double, 3> vec3(double t, double z = 0.0) const;
};

struct Transform
{
    Track anchor{{0.0, 0.0, 0.0}, false};
    Track position; // empty constant and no keys: defaults to the anchor (at the same time)
    bool hasPosition = false;
    Track rotationDeg{{0.0}, true};
    Track scale{{1.0}, true}; // a number s means [s, s, 1]
    Track opacity{{1.0}, true};
};

// One mask of an actor (docs/scene-titles.md, "Masks and mattes (v2)"), as written: every number may be
// a track. `points` is the outline as one flat track [x0, y0, x1, y1, ...] (every key has the same count).
struct MaskDef
{
    QString id;
    maskkernel::Shape shape = maskkernel::Shape::Rect;
    maskkernel::Mode mode = maskkernel::Mode::Add;
    Track box, center, radii, points;
    Track rotationDeg{{0.0}, true};
    Track feather{{0.0}, true};
    Track expansion{{0.0}, true};
    Track opacity{{1.0}, true};
    bool invert = false;
    bool enabled = true;
};

// "matte": another top-level actor or group whose alpha (or luma) cuts this actor. It is drawn at the
// same sample time; hidden itself unless hideSource is false.
struct MatteDef
{
    QString source;
    maskkernel::MatteMode mode = maskkernel::MatteMode::Alpha;
    bool invert = false;
    bool hideSource = true;
    bool enabled = true;
};

// A top-level actor of a v2 scene (drawn, null or the camera), with what the motion layer reads.
struct Node
{
    QList<MaskDef> masks;
    std::optional<MatteDef> matte;
    QString id, type;
    Transform transform;
    bool hasTransform = false;
    Track depthPx{{0.0}, true};
    QString parent;                    // a motion parent ("parent" key), empty = root
    double parentTimeOffsetFrames = 0.0;
    bool motionBlur = true;            // false: sampled at the frame centre in every sample
};

struct Shake
{
    quint32 seed = 1;
    double rateHz = 7.0;
    double positionAmp[3] = {0.0, 0.0, 0.0};
    double rotationAmpDeg[3] = {0.0, 0.0, 0.0};
    bool active() const;
};

struct Camera
{
    QString id;
    Track position{{960.0, 540.0, -1920.0}, false};
    Track anchorWorld{{960.0, 540.0, 0.0}, false};
    Track rotationDeg{{0.0, 0.0, 0.0}, false}; // [pitch, yaw, roll]
    Track focalLengthPx{{1920.0}, true};
    Track zoom{{1.0}, true};
    Track principalPointPx{{960.0, 540.0}, false};
    Track nearPlanePx{{1.0}, true};
    Track nearFadePx{{0.0}, true};
    Shake shake;
};

struct Blur
{
    bool enabled = false;
    double shutterAngleDeg = 180.0;
    double shutterPhaseDeg = 0.0;
    int samples = 8;
};

} // namespace motion

// Built by loadScene for a version 2 scene that uses the motion layer (Scene::motion is null
// otherwise, and the scene draws exactly as v1).
struct MotionRig
{
    std::optional<motion::Camera> camera;
    QHash<QString, motion::Node> nodes; // every top-level actor, nulls included (not the camera)
    QStringList nullIds;                // in actor order
    std::shared_ptr<const motion::FxGraph> fxGraph; // what link and prop() read (null without motionFx)
    motion::Blur blur;
    double designFps = 25.0;
};

namespace motion {

// ---- masks and mattes (spec M7) ---------------------------------------------------------------------
// The mask evaluated at design time t, ready for maskkernel::maskPlane.
maskkernel::Mask maskAt(const MaskDef &mask, double t);
// Every key time of the actor's mask tracks.
QList<double> maskKeyTimes(const Node &node);
// True when the actor must be painted as one isolated unit: it has masks or a matte, or a matte reads it.
bool isCutRoot(const MotionRig &rig, const QString &id);
// True when another actor's enabled matte reads this one and hides it.
bool isHiddenMatteSource(const MotionRig &rig, const QString &id);

// ---- seeded noise (spec M6), exactly the reference's uint32 hash and binary64 mix -----------------
double hash01(quint32 seed, int channel, qint64 k);
double noise(double tSeconds, double rateHz, quint32 seed, int channel);

// ---- loading -----------------------------------------------------------------------------------
// The v2 keys of one actor, kept by the loader (after param substitution) for buildRig.
bool hasMotionKeys(const QJsonObject &actor);
// Reads and checks the motion layer of a loaded scene (actors expanded, `raw` set). Refuses what
// scene_motion.check_scene refuses, with its messages. Sets scene.motion (null when the scene does
// not use the layer). `actorJson` holds each actor's substituted JSON by id.
bool buildRig(Scene &scene, const QHash<QString, QJsonObject> &actorJson, QString *error);
// Parses an animated value (a number, an array, or {"keys": [...]}). For tests and the edit API.
std::optional<Track> parseTrack(const QJsonValue &v, const QString &where, QString *error);

// ---- transforms --------------------------------------------------------------------------------
Mat4 localMatrix(const Node &node, double t);
double localOpacity(const Node &node, double t);
struct World
{
    Mat4 m;
    double opacity = 1.0;
};
// Mworld and the inherited opacity of a top-level actor or null at design time t (spec M5).
World world(const MotionRig &rig, const QString &id, double t);

// The camera basis at design time t, shake at clip time tShake (no shake when absent).
struct CameraState
{
    std::array<double, 3> center;  // Ceff
    std::array<double, 9> rot;     // Reff, row-major, columns = camera right, down, forward
    double focalZoom = 1920.0;     // focalLengthPx · zoom
    double principal[2] = {960.0, 540.0};
    double nearPlane = 1.0, nearFade = 0.0;
};
// nullopt + error when position and anchorWorld coincide or focal length / zoom are not > 0.
std::optional<CameraState> cameraAt(const Camera &camera, double t, std::optional<double> tShake,
                                    QString *error = nullptr);

struct Projection
{
    bool visible = true; // false: hidden by the near plane for this sample
    Mat3 H{};            // actor canvas (x, y, 1) -> screen, not normalised
    double opacity = 1.0; // inherited transform opacity × near fade
};
// H for a top-level actor (spec M4). `restBox` is the actor's rest box (a group: the union of its
// drawn children's), used by the near-plane rule.
Projection project(const Scene &scene, const QString &rootId, double tDesign, double tShake, const QRectF &restBox);

// H divided by H33 equals the identity to 1e-12: the actor is drawn exactly as v1 (decision 8).
bool isIdentity(const Mat3 &H);

// ---- motion blur timing (spec M6) --------------------------------------------------------------
enum class BlurMode
{
    Final,   // the scene's own samples (export, CLI, thumbnails)
    Off,     // one sample at the frame time (live playback)
    Preview, // kPreviewSamples samples at half resolution (paused preview), see below
};
inline constexpr int kPreviewSamples = 4;

// Offsets (s) of the sub-frame samples around the frame time, in sample order. `fps` is the
// render fps. Preview (decision 5: Off, or >= 4 samples at half resolution): a scene with 4 or more
// samples gets kPreviewSamples, and the painter halves the resolution; a scene with fewer (2, 3)
// keeps its own count at full resolution, which costs no more than the final render.
// previewHalfResolution says which.
QVector<double> sampleOffsets(const MotionRig &rig, double fps, BlurMode mode);

bool previewHalfResolution(const MotionRig &rig);

struct SampleTime
{
    double tDesign = 0.0; // keys, channels, parenting
    double tShake = 0.0;  // clip time: shake
};
struct FrameSamples
{
    QList<SampleTime> samples;
    SampleTime center;
};
// The samples of the frame at clip time `clipT` (i/fps): cadence first, the offsets added and
// clamped to [0, clipDuration] (hold at the edges), then stretched with timeMap.
FrameSamples sampleTimes(const Scene &scene, double clipT, double clipDuration, double fps, BlurMode mode);

// ---- the per-sample plan, in draw order -----------------------------------------------------------
struct ActorPlan
{
    int index = -1;      // into scene.actors
    QString root;        // the top-level actor whose H applies
    Channels channels;   // drawChannels at the actor's sample time
    bool skip = false;   // drawn by a flattened group (as drawChannels' skip)
    Projection proj;
    bool identity = true;
};
// Every drawn actor of one sample (as render.py walk: not hidden, not a camera or null, not a
// plain group). `restBoxes` as skia::sceneRestBoxes gives them. Actors with motionBlur false use
// the centre time.
QList<ActorPlan> plan(const Scene &scene, const SampleTime &sample, const SampleTime &center,
                      const QHash<QString, QRectF> &restBoxes);

// The matrix contract of one frame, as render.py motion_matrices / matrices.json: one object per
// sample with tDesign, tShake, actors {id: {H, opacity}} (H null when hidden) and nulls
// {id: {M, opacity}}.
QJsonArray frameMatrices(const Scene &scene, double clipT, double clipDuration, double fps,
                         const QHash<QString, QRectF> &restBoxes, BlurMode mode = BlurMode::Final);

} // namespace motion

} // namespace drift::scene
