#pragma once

#include "core/animation/Keyframe.h"
#include "core/base/Time.h"
#include "core/project/sources/VectorSource.h"

#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QQuaternion>
#include <QString>
#include <QStringList>
#include <QVector3D>

#include <array>

namespace drift {

// A glTF binary (.glb) placed on a Graphic track (ClipType::Model3d). The file lives in
// Clip::path; this struct carries what was probed from it plus the light knobs. The model is a
// 3D layer like any other: the clip's transform rect is its bounding box's front face (x/y/z,
// width/height), its rotationX/Y and rotation turn it, and its perspective is the eye it is seen
// through when there is no scene camera.

struct Model3dAnimationRef
{
    QString name;
    TimeUs durationUs = 0;
    // Dafin: an animation taken from another file (a character exported with an animation, as
    // Meshy does) and played on this model's rig by joint name. Empty for the model's own.
    QString file;
    int fileAnimation = -1; // its index in that file

    bool isImported() const { return !file.isEmpty(); }
    bool operator==(const Model3dAnimationRef &other) const
    {
        return name == other.name && durationUs == other.durationUs && file == other.file
               && fileAnimation == other.fileAnimation;
    }
};

// Dafin: a hand-made pose: rig joint (modelJointKey) -> a turn laid on the joint's own rotation.
using Model3dPose = QMap<QString, QQuaternion>;

// Dafin: a pose keyframe, at a clip-relative time. Poses between two keys blend joint by joint.
struct Model3dPoseKey
{
    TimeUs timeUs = 0;
    Model3dPose joints;
    bool operator==(const Model3dPoseKey &) const = default; // Dafin: lets undo history share unchanged clips
};

// Dafin: one joint of a rig Dafin made for a model that came without one (Auto-rig). Its position
// is in the model's normalised space (the baked mesh's, see ModelAsset.h; glTF axes, +y up).
// Parents come before their children.
struct Model3dRigJoint
{
    QString name;
    int parent = -1;
    QVector3D position;
    bool operator==(const Model3dRigJoint &) const = default; // Dafin: lets undo history share unchanged clips
};

// One of a model clip's lights, placed the way 3D Relight places its own: x and y across the
// clip's rect (0..1 spans it), z in clip heights from the clip's plane (positive is farther from
// the viewer, like the world's z; negative is nearer), and its reach in clip heights. The frame follows the clip's position and size but not
// its rotation, so turning the model moves the light across it. A spot (cone under 180 degrees)
// points at (aimX, aimY) on the plane through the model's centre. See modelLightFrame.
struct ModelLight
{
    bool enabled = false;
    double x = 0.5;
    double y = 0.5;
    double z = -1.5;
    QColor color = QColor(Qt::white);
    double intensity = 1.0;
    double radius = 3.0;
    double cone = 180.0;
    double aimX = 0.5;
    double aimY = 0.5;
    bool operator==(const ModelLight &) const = default; // Dafin: lets undo history share unchanged clips
};

inline constexpr int kModelLightCount = 4;
std::array<ModelLight, kModelLightCount> defaultModelLights();

// Dafin: a model's size when placed at real size: one file unit (a metre, by glTF's convention)
// is this many world px unless the caller says otherwise. At 100, a 1.8 m person is 180 px tall
// on a 1080 px canvas.
inline constexpr double kDefaultModelPxPerMetre = 100.0;

// Dafin: one more model inside a model clip, which makes the clip a "3D scene": many models on
// one track, drawn in one pass with one depth buffer, moved, turned and scaled as a group by the
// clip's own transform. An object sits in the clip's frame (origin at the clip's pivot, world
// axes: +x right, +y down, +z away from the viewer, px), turned by the clip's rotations and
// scaled by its model scale. Its origin is the bottom centre of its rest bounding box, so objects
// stand on y = 0 when their y is 0. It is drawn at real size: one file unit is the clip's
// pxPerMetre px, times `scale`. Its pose is plain values (no keyframes); its animation plays on
// the clip's time like the clip's own.
struct Model3dObject
{
    QString path; // a .glb (a .gltf package is packed at add time, like a clip's)
    QString name;
    // Probed like the clip's own: animations and the rest bounds (normalised, largest axis 1
    // for a rig, x extent 1 otherwise) plus the true extent in file units.
    QList<Model3dAnimationRef> animations;
    QVector3D aabbMin;
    QVector3D aabbMax;
    QVector3D realExtent;
    int animation = 0;
    VectorLoop loop = VectorLoop::Loop;
    TimeUs startOffsetUs = 0;
    double x = 0.0; // px in the clip's frame
    double y = 0.0;
    double z = 0.0;
    double rotationX = 0.0; // degrees, X then Y then Z, like a clip
    double rotationY = 0.0;
    double rotationZ = 0.0;
    double scale = 1.0; // times real size
    bool hidden = false;

    bool hasAabb() const { return aabbMax != aabbMin; }
    QJsonObject toJson() const;
    static Model3dObject fromJson(const QJsonObject &o);
    bool operator==(const Model3dObject &) const = default; // Dafin: lets undo history share unchanged clips
};

struct Model3dSource
{
    QString path; // kept equal to Clip::path (remapProjectPaths re-points both)

    // Probed when the file was attached so the inspector and the overlay never parse on the GUI
    // thread. Rest-pose bounds are in the renderer's normalised model space (largest axis == 1).
    QList<Model3dAnimationRef> animations;
    QVector3D aabbMin;
    QVector3D aabbMax;
    // Dafin: the rest bounding box in file units (metres), probed with the bounds; zero when the
    // project was saved before it was probed (the Real size action probes again then).
    QVector3D realExtent;

    int animation = 0; // index into animations
    VectorLoop loop = VectorLoop::Loop;
    TimeUs startOffsetUs = 0;

    // Keyframeable statics, keyed in `keyframes` by model3dKeyframeProperties(): "ambient" and
    // "light<n>_<x|y|z|intensity|radius|cone|aimX|aimY>". A light's on switch and colour are
    // plain values (setModel3dLightOption).
    std::array<ModelLight, kModelLightCount> lights = defaultModelLights();
    double ambient = 0.35;
    // Keyed as "modelScale" and "modelScaleZ". Uniform size about the clip's anchor, and a further
    // multiplier on the depth alone (the depth is otherwise the geometric mean of the width and
    // height scales). 1 and 1 draws the model as fitted to the clip's rect.
    double modelScale = 1.0;
    double modelScaleZ = 1.0;
    QMap<QString, KeyframeTrack<double>> keyframes; // clip-relative times
    // Dafin: the other models of a 3D scene clip (see Model3dObject), and the scale they are
    // placed at: world px per file unit.
    QList<Model3dObject> objects;
    double pxPerMetre = kDefaultModelPxPerMetre;

    // Dafin: posing by the rig. `pose` is the pose while there are no pose keys; with keys, the
    // pose at a time is blended from the keys around it (resolvedAt puts it in `pose`).
    Model3dPose pose;
    QList<Model3dPoseKey> poseKeys; // sorted by time
    // Dafin: a rig made by Auto-rig (and moved by hand after) for a model that has none. Empty
    // when the file brings its own rig or none was made.
    QList<Model3dRigJoint> autoRig;

    // The pose at clip-relative `clipTimeUs`: `pose` without keys, the key's own at a key, and
    // between two keys each joint turned part way from one to the other.
    Model3dPose poseAt(TimeUs clipTimeUs) const;
    // The key within `toleranceUs` of `clipTimeUs`, or -1.
    int poseKeyAt(TimeUs clipTimeUs, TimeUs toleranceUs) const;
    // Sets the pose at `clipTimeUs`: into `pose` when there are no keys, else into the key there
    // (made when there is none within `toleranceUs`).
    void setPoseAt(TimeUs clipTimeUs, const Model3dPose &joints, TimeUs toleranceUs);

    // The pose a project from before format 13 kept here, read so Project can move it onto the
    // clip's transform. Never written back; empty for anything current.
    struct LegacyPose
    {
        bool present = false;
        double scale = 0.5; // fraction of project height the largest rest extent spanned
        double depth = 0.5; // 0 = orthographic .. 1 = strong perspective
        double rotX = 0.0;  // degrees, glTF axes (+y up), X then Y then Z, intrinsic
        double rotY = 0.0;
        double rotZ = 0.0;
        QMap<QString, KeyframeTrack<double>> keyframes; // "scale", "depth", "rotX", "rotY", "rotZ"
    bool operator==(const LegacyPose &) const = default; // Dafin: lets undo history share unchanged clips
    };
    LegacyPose legacyPose;

    bool isEmpty() const { return path.isEmpty(); }
    bool hasAnimations() const { return !animations.isEmpty(); }
    bool hasAabb() const { return aabbMax != aabbMin; }
    TimeUs animationDurationUs() const;
    bool isAnimated() const;
    Model3dSource resolvedAt(TimeUs clipTimeUs) const;

    QJsonObject toJson() const;
    static Model3dSource fromJson(const QJsonObject &o);
    bool operator==(const Model3dSource &) const = default; // Dafin: lets undo history share unchanged clips
};

// Fixed order: ambient, modelScale, modelScaleZ, then each light's x, y, z, intensity, radius, cone, aimX, aimY.
const QStringList &model3dKeyframeProperties();
bool model3dScalar(const Model3dSource &source, const QString &key, double *out);
// Clamps into the value's valid range. False for an unknown key.
bool setModel3dScalar(Model3dSource &source, const QString &key, double value);
QString model3dKeyframeLabel(const QString &key);
// "light<n>_enabled" (bool) and "light<n>_color" (a colour name). False for any other key or an
// invalid colour.
bool setModel3dLightOption(Model3dSource &source, const QString &key, const QVariant &value);

} // namespace drift
