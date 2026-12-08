// Dafin: building a 3D scene — the sun's shadows, the 360° sky, camera follow, real-size models and
// 3D scene clips (objects). The maths is checked on the CPU; the pictures go through the real
// compositor and are skipped where there is no OpenGL (CI runs them under Xvfb with Mesa).

#include "core/edit/TimelineOps.h"
#include "core/project/Project.h"
#include "core/project/SceneSun.h"
#include "core/project/clip/Clip.h"
#include "engine/compositor/FrameCompositor.h"
#include "engine/compositor/GpuCompositor.h"
#include "engine/render3d/editor/FloorDrag.h"
#include "engine/render3d/models/ModelAnimation.h"
#include "engine/render3d/models/ModelAsset.h"
#include "engine/render3d/models/ModelAutoRig.h"
#include "engine/render3d/models/ModelClipTransform.h"
#include "engine/render3d/models/ModelPoseSolver.h"
#include "engine/render3d/scene/SceneCamera3d.h"
#include "engine/render3d/scene/Sky.h"
#include "engine/render3d/scene/SunShadow.h"

#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>

namespace {

const QString kCube = QStringLiteral(DRIFT_TEST_DATA_DIR "/cube.glb");

bool near(double a, double b, double tolerance = 1e-3)
{
    return std::abs(a - b) <= tolerance;
}

bool nearVec(const QVector3D &a, const QVector3D &b, float tolerance = 1e-3f)
{
    return (a - b).length() <= tolerance;
}

bool nearMatrix(const QMatrix4x4 &a, const QMatrix4x4 &b, float tolerance)
{
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            if (std::abs(a(r, c) - b(r, c)) > tolerance * std::max(1.f, std::abs(b(r, c))))
                return false;
        }
    }
    return true;
}

drift::Clip modelClip(const QString &id, const QRectF &rect, double seconds = 4.0)
{
    drift::Clip clip;
    clip.id = id;
    clip.name = id;
    clip.type = drift::ClipType::Model3d;
    clip.path = kCube;
    clip.model3d.path = kCube;
    clip.layer3d = true;
    clip.depthOcclude = true;
    clip.timelineDuration = drift::secondsToUs(seconds);
    clip.srcOut = clip.timelineDuration;
    clip.transformX.setKeyframe(0, rect.x());
    clip.transformY.setKeyframe(0, rect.y());
    clip.transformW.setKeyframe(0, rect.width());
    clip.transformH.setKeyframe(0, rect.height());
    return clip;
}

double meanGray(const QImage &image, const QRect &area)
{
    double sum = 0.0;
    int n = 0;
    for (int y = area.top(); y <= area.bottom(); ++y) {
        for (int x = area.left(); x <= area.right(); ++x) {
            sum += qGray(image.pixel(x, y));
            ++n;
        }
    }
    return n ? sum / n : 0.0;
}


// A camera above and in front of the scene, looking down at it: world -> canvas px on a
// 1000 x 1000 canvas (y down, +z away, as the preview's world).
QMatrix4x4 tiltedView()
{
    QMatrix4x4 toCanvas;
    toCanvas.translate(500.f, 500.f, 0.f);
    toCanvas.scale(500.f, -500.f, 1.f);
    QMatrix4x4 projection;
    projection.perspective(40.f, 1.f, 1.f, 10000.f);
    QMatrix4x4 view;
    // World up is -y.
    view.lookAt(QVector3D(500.f, -900.f, -900.f), QVector3D(500.f, 0.f, 300.f), QVector3D(0.f, -1.f, 0.f));
    return toCanvas * projection * view;
}

QPointF toCanvasPoint(const QMatrix4x4 &m, const QVector3D &p)
{
    const QVector4D h = m.map(QVector4D(p, 1.f));
    return QPointF(h.x() / h.w(), h.y() / h.w());
}

// A three-joint arm: shoulder at (0, 1, 0), elbow one unit out along +x, hand one more. The rig's
// normalisation is identity, so rig space and model space are the same.
drift::ModelRig armRig()
{
    drift::ModelRig rig;
    const auto node = [&](const char *name, int parent, const QVector3D &t) {
        drift::ModelNode n;
        n.name = QString::fromLatin1(name);
        n.parent = parent;
        n.translation = t;
        rig.nodes.append(n);
    };
    node("Root", -1, QVector3D(0.f, 0.f, 0.f));
    node("Shoulder", 0, QVector3D(0.f, 1.f, 0.f));
    node("Elbow", 1, QVector3D(1.f, 0.f, 0.f));
    node("Hand", 2, QVector3D(1.f, 0.f, 0.f));
    drift::ModelSkin skin;
    for (int i = 0; i < rig.nodes.size(); ++i) {
        skin.joints.append(i);
        skin.inverseBind.append(QMatrix4x4());
    }
    skin.paletteBase = int(rig.nodes.size());
    rig.skins.append(skin);
    rig.paletteSize = int(rig.nodes.size()) * 2;
    return rig;
}

QVector3D jointAt(const drift::ModelRig &rig, const drift::ModelLocalPose &base, const drift::ModelPoseOffsets &offsets,
                  int node)
{
    drift::ModelLocalPose local = base;
    drift::applyModelPoseOffsets(rig, &local, offsets);
    return drift::modelNodeWorld(rig, local).at(node).column(3).toVector3D();
}

// A standing figure in a T-pose made of point clouds (no faces needed to fit a rig): a trunk, a
// head, two outstretched arms and two legs, 2 units tall, facing +z, +y up.
drift::ModelAsset standingFigure()
{
    drift::ModelAsset asset;
    QRandomGenerator rng(7);
    const auto box = [&](const QVector3D &lo, const QVector3D &hi, int count) {
        for (int i = 0; i < count; ++i) {
            const QVector3D p(lo.x() + float(rng.generateDouble()) * (hi.x() - lo.x()),
                              lo.y() + float(rng.generateDouble()) * (hi.y() - lo.y()),
                              lo.z() + float(rng.generateDouble()) * (hi.z() - lo.z()));
            asset.vertices << p.x() << p.y() << p.z() << 0.f << 0.f << 1.f << 0.f << 0.f;
        }
    };
    box(QVector3D(-0.25f, 0.95f, -0.12f), QVector3D(0.25f, 1.65f, 0.12f), 600);  // trunk
    box(QVector3D(-0.12f, 1.65f, -0.12f), QVector3D(0.12f, 2.0f, 0.12f), 200);   // head
    box(QVector3D(0.25f, 1.52f, -0.06f), QVector3D(0.95f, 1.64f, 0.06f), 300);   // left arm (+x)
    box(QVector3D(-0.95f, 1.52f, -0.06f), QVector3D(-0.25f, 1.64f, 0.06f), 300); // right arm
    box(QVector3D(0.05f, 0.0f, -0.08f), QVector3D(0.22f, 0.95f, 0.08f), 400);    // left leg
    box(QVector3D(-0.22f, 0.0f, -0.08f), QVector3D(-0.05f, 0.95f, 0.08f), 400);  // right leg
    const int count = asset.vertexCount();
    for (int i = 0; i < count; ++i)
        asset.indices << uint32_t(i);
    drift::ModelPrimitive primitive;
    primitive.indexCount = count;
    asset.primitives.append(primitive);
    asset.materials.append(drift::ModelMaterial());
    asset.aabbMin = QVector3D(-0.95f, 0.f, -0.12f);
    asset.aabbMax = QVector3D(0.95f, 2.f, 0.12f);
    asset.unitsPerNormalised = 0.9f;
    return asset;
}

} // namespace

class Scene3dTest : public QObject
{
    Q_OBJECT

private slots:
    // CPU
    void sunDirectionPointsWhereItSays();
    void sunMapHoldsEveryCaster();
    void sunSavesOnlyOnceTouched();
    void skyRayAtRestLooksAhead();
    void skyFollowsTheCameraTurn();
    void cameraFollowRidesAlong();
    void clipFrameIsTheFitlessClipWorld();
    void objectPoseRoundTrips();
    void mergedClipKeepsItsPlace();
    void sceneObjectsSaveAndLoad();
    void realExtentIsTheFilesSize();
    // Dafin: decorating and posing
    void floorDragSlidesUnderThePointer();
    void levelViewDragsAcrossTheScreen();
    void reachPutsTheHandOnTheTarget();
    void aimTurnsOnlyTheJointAbove();
    void retargetCopiesTurnsAcrossRigs();
    void poseKeysBlendAndSave();
    void autoRigFitsAStandingFigure();
    void autoRigDrawsUnchangedAtRest();
    void chainRigFollowsTheLongestSide();
    void smoothingKeepsWeightsWhole();
    // GPU
    void sunCastsOnTheGround();
    void modelsShadowEachOther();
    void noSunDrawsAsBefore();
    void skyTurnsWithTheCamera();
    void sceneObjectsDrawInOnePass();
};

void Scene3dTest::sunDirectionPointsWhereItSays()
{
    const QVector3D front = drift::sunDirection(0.0, 45.0);
    QVERIFY(near(front.x(), 0.0));
    QVERIFY(front.y() < -0.5f); // up
    QVERIFY(front.z() < -0.5f); // the viewer's side
    const QVector3D right = drift::sunDirection(90.0, 30.0);
    QVERIFY(right.x() > 0.8f);
    QVERIFY(near(right.z(), 0.0));
    const QVector3D overhead = drift::sunDirection(123.0, 90.0);
    QVERIFY(nearVec(overhead, QVector3D(0.f, -1.f, 0.f)));
    QVERIFY(near(front.length(), 1.0));
}

void Scene3dTest::sunMapHoldsEveryCaster()
{
    QRandomGenerator rng(7);
    for (int round = 0; round < 20; ++round) {
        QList<QVector3D> points;
        for (int i = 0; i < 40; ++i) {
            points.append(QVector3D(float(rng.bounded(4000.0) - 2000.0), float(rng.bounded(2000.0)),
                                    float(rng.bounded(6000.0) - 3000.0)));
        }
        const QVector3D toSun = drift::sunDirection(rng.bounded(360.0), 5.0 + rng.bounded(85.0));
        float texel = 0.f;
        float range = 0.f;
        bool ok = false;
        const QMatrix4x4 light = drift::sunLightViewProjection(toSun, points, 2048, &texel, &range, &ok);
        QVERIFY(ok);
        QVERIFY(texel > 0.f);
        QVERIFY(range > 0.f);
        float nearest = 2.f;
        float farthest = -2.f;
        for (const QVector3D &p : points) {
            const QVector3D q = light.map(p);
            QVERIFY2(std::abs(q.x()) < 1.f && std::abs(q.y()) < 1.f && std::abs(q.z()) < 1.f,
                     qPrintable(QStringLiteral("%1 %2 %3").arg(q.x()).arg(q.y()).arg(q.z())));
            nearest = std::min(nearest, q.z());
            farthest = std::max(farthest, q.z());
        }
        // Depth runs away from the sun: the point nearest the sun has the smallest depth.
        QVector3D sunward = points.first();
        for (const QVector3D &p : points) {
            if (QVector3D::dotProduct(p, toSun) > QVector3D::dotProduct(sunward, toSun))
                sunward = p;
        }
        QVERIFY(near(light.map(sunward).z(), nearest, 1e-4));
    }
    bool ok = true;
    drift::sunLightViewProjection(QVector3D(0, -1, 0), {}, 2048, nullptr, nullptr, &ok);
    QVERIFY(!ok);
}

void Scene3dTest::sunSavesOnlyOnceTouched()
{
    drift::Project project;
    QVERIFY(!project.toJson().contains(QStringLiteral("sun")));
    drift::SceneSun sun;
    sun.enabled = true;
    sun.azimuth = 200.0;
    sun.elevation = 20.0;
    sun.strength = 0.7;
    sun.softness = 0.1;
    sun.ground = drift::SceneSun::Ground::Fixed;
    sun.groundY = 900.0;
    project.setSun(sun);
    const QJsonObject json = project.toJson();
    QVERIFY(json.contains(QStringLiteral("sun")));
    const drift::SceneSun back = drift::Project::fromJson(json).sun();
    QVERIFY(back.enabled);
    QCOMPARE(back.azimuth, 200.0);
    QCOMPARE(back.elevation, 20.0);
    QCOMPARE(back.strength, 0.7);
    QCOMPARE(back.softness, 0.1);
    QCOMPARE(back.ground, drift::SceneSun::Ground::Fixed);
    QCOMPARE(back.groundY, 900.0);
    // Out-of-range values come back clamped, not as given.
    QJsonObject wild = sun.toJson();
    wild.insert(QStringLiteral("elevation"), 400.0);
    wild.insert(QStringLiteral("strength"), -3.0);
    wild.insert(QStringLiteral("azimuth"), -90.0);
    const drift::SceneSun clamped = drift::SceneSun::fromJson(wild);
    QCOMPARE(clamped.elevation, 90.0);
    QCOMPARE(clamped.strength, 0.0);
    QCOMPARE(clamped.azimuth, 270.0);
}

void Scene3dTest::skyRayAtRestLooksAhead()
{
    const QSizeF canvas(1920, 1080);
    const drift::SceneCamera3d rest = drift::defaultSceneCamera(canvas);
    const QMatrix4x4 view = drift::cameraViewProjection(rest, canvas);
    // The eye read off the projection is the camera's.
    const QVector4D eye = drift::viewEyeHomogeneous(view);
    QVERIFY(std::abs(eye.w()) > 1e-6f);
    QVERIFY(nearVec(eye.toVector3DAffine(), drift::sceneCameraEye(rest), 0.05f));

    const QVector3D ahead = drift::skyRayDirection(view, QPointF(960, 540));
    QVERIFY2(nearVec(ahead, QVector3D(0, 0, 1)), qPrintable(QStringLiteral("%1 %2 %3").arg(ahead.x()).arg(ahead.y()).arg(ahead.z())));
    const QPointF uv = drift::equirectUv(ahead, 0.0);
    QVERIFY(near(uv.x(), 0.5) && near(uv.y(), 0.5));
    // Right of centre is to the right of ahead; above is up.
    QVERIFY(drift::skyRayDirection(view, QPointF(1900, 540)).x() > 0.1f);
    QVERIFY(drift::skyRayDirection(view, QPointF(960, 10)).y() < -0.1f);
    QVERIFY(drift::equirectUv(drift::skyRayDirection(view, QPointF(1900, 540)), 0.0).x() > 0.5);
    QVERIFY(drift::equirectUv(drift::skyRayDirection(view, QPointF(960, 10)), 0.0).y() < 0.5);
    // Moving the camera never moves the sky.
    drift::SceneCamera3d moved = rest;
    moved.positionX += 5000.0;
    moved.positionY -= 300.0;
    moved.positionZ += 12000.0;
    const QVector3D movedAhead = drift::skyRayDirection(drift::cameraViewProjection(moved, canvas), QPointF(960, 540));
    QVERIFY(nearVec(movedAhead, ahead));
}

void Scene3dTest::skyFollowsTheCameraTurn()
{
    const QSizeF canvas(1920, 1080);
    drift::SceneCamera3d camera = drift::defaultSceneCamera(canvas);
    camera.rotationX = -90.0; // looking straight down (+ tips the view up)
    QVector3D down = drift::skyRayDirection(drift::cameraViewProjection(camera, canvas), QPointF(960, 540));
    QVERIFY2(nearVec(down, QVector3D(0, 1, 0), 2e-3f), qPrintable(QStringLiteral("%1 %2 %3").arg(down.x()).arg(down.y()).arg(down.z())));
    QVERIFY(near(drift::equirectUv(down, 0.0).y(), 1.0, 2e-3));

    camera = drift::defaultSceneCamera(canvas);
    camera.rotationY = 90.0; // + turns toward +x
    const QVector3D right = drift::skyRayDirection(drift::cameraViewProjection(camera, canvas), QPointF(960, 540));
    QVERIFY(nearVec(right, QVector3D(1, 0, 0), 2e-3f));
    QVERIFY(near(drift::equirectUv(right, 0.0).x(), 0.75, 1e-3));
    // A heading turns the sky: straight ahead with the sky turned 90° to the right shows u = 0.25.
    QVERIFY(near(drift::equirectUv(QVector3D(0, 0, 1), 90.0).x(), 0.25, 1e-6));
}

void Scene3dTest::cameraFollowRidesAlong()
{
    const QSizeF project(1920, 1080);
    QList<drift::Track> tracks;
    const int cameraTrack = drift::insertCameraTrack(tracks);
    drift::Clip camera = drift::makeCameraClip(0, drift::secondsToUs(4.0));
    camera.id = QStringLiteral("cam");
    tracks[cameraTrack].clips.append(camera);
    drift::Track models{.type = drift::TrackType::Shape};
    drift::Clip car = modelClip(QStringLiteral("car"), QRectF(100, 500, 200, 100));
    car.transformX.setKeyframe(drift::secondsToUs(4.0), 1100.0);
    car.positionZ.setKeyframe(0, 0.0);
    car.positionZ.setKeyframe(drift::secondsToUs(4.0), 800.0);
    models.clips.append(car);
    tracks.append(models);

    const drift::Clip &cam = tracks.at(cameraTrack).clips.first();
    const drift::SceneCamera3d plain = drift::sceneCameraFromClip(cam, drift::secondsToUs(2.0), 1.0, project);
    // No follow: identical either way.
    QVERIFY(nearVec(drift::sceneCameraEye(drift::sceneCameraFromClip(cam, drift::secondsToUs(2.0), 1.0, project, tracks)),
                    drift::sceneCameraEye(plain)));

    tracks[cameraTrack].clips[0].cameraFollowId = QStringLiteral("car");
    const drift::Clip &following = tracks.at(cameraTrack).clips.first();
    // At 2 s the car has moved +500 x and +400 z; at render scale 0.5 half of that.
    const drift::SceneCamera3d half = drift::sceneCameraFromClip(following, drift::secondsToUs(2.0), 0.5, project, tracks);
    const drift::SceneCamera3d halfPlain = drift::sceneCameraFromClip(following, drift::secondsToUs(2.0), 0.5, project);
    QVERIFY(nearVec(drift::sceneCameraEye(half) - drift::sceneCameraEye(halfPlain), QVector3D(250.f, 0.f, 200.f), 0.01f));
    QVERIFY(nearVec(drift::cameraFollowOffset(following, tracks, drift::secondsToUs(2.0), 1.0, project),
                    QVector3D(500.f, 0.f, 400.f), 0.01f));
    QVERIFY(!half.aimAtTarget);

    tracks[cameraTrack].clips[0].cameraFollowAim = true;
    const drift::SceneCamera3d aiming = drift::sceneCameraFromClip(tracks.at(cameraTrack).clips.first(),
                                                                   drift::secondsToUs(2.0), 1.0, project, tracks);
    QVERIFY(aiming.aimAtTarget);
    // The car's centre at 2 s: x 600 + 100, y 550, z 400.
    QVERIFY(near(aiming.targetX, 700.0, 0.01) && near(aiming.targetY, 550.0, 0.01) && near(aiming.targetZ, 400.0, 0.01));

    // A follow of a clip that is gone is no follow.
    tracks[cameraTrack].clips[0].cameraFollowId = QStringLiteral("nothing");
    QVERIFY(nearVec(drift::sceneCameraEye(drift::sceneCameraFromClip(tracks.at(cameraTrack).clips.first(),
                                                                     drift::secondsToUs(2.0), 1.0, project, tracks)),
                    drift::sceneCameraEye(plain)));

    // Saved and loaded.
    drift::Clip saved = tracks.at(cameraTrack).clips.first();
    saved.cameraFollowId = QStringLiteral("car");
    drift::Project p;
    p.tracks() = tracks;
    p.tracks()[cameraTrack].clips[0] = saved;
    const drift::Project loaded = drift::Project::fromJson(p.toJson());
    const drift::Clip *loadedCamera = drift::cameraClipAt(loaded.tracks(), 0);
    QVERIFY(loadedCamera);
    QCOMPARE(loadedCamera->cameraFollowId, QStringLiteral("car"));
    QVERIFY(loadedCamera->cameraFollowAim);
}

void Scene3dTest::clipFrameIsTheFitlessClipWorld()
{
    const QSizeF canvas(1920, 1080);
    const QRectF rect(300, 200, 600, 400);
    drift::ClipPose3d pose;
    pose.rotationX = 20.0;
    pose.rotationY = -35.0;
    pose.positionZ = 150.0;
    const QVector3D aabbMin(-0.5f, -0.4f, -0.3f);
    const QVector3D aabbMax(0.5f, 0.3f, 0.2f);
    const QMatrix4x4 world = drift::modelClipWorld(rect, 12.0, pose, aabbMin, aabbMax, canvas, 1.3, 0.8);
    QMatrix4x4 fit;
    const double sx = rect.width() / 1.0;
    const double sy = rect.height() / 0.7;
    fit.scale(float(sx), float(-sy), float(-std::sqrt(sx * sy)));
    fit.translate(-(aabbMin + aabbMax) * 0.5f);
    QVERIFY(nearMatrix(drift::modelClipFrame(rect, 12.0, pose, 1.3, 0.8) * fit, world, 1e-4f));
}

void Scene3dTest::objectPoseRoundTrips()
{
    QRandomGenerator rng(11);
    const QSizeF canvas(1920, 1080);
    const QVector3D aabbMin(-0.5f, -0.9f, -0.25f);
    const QVector3D aabbMax(0.5f, 0.1f, 0.25f);
    for (int round = 0; round < 50; ++round) {
        drift::ClipPose3d pose;
        pose.rotationX = rng.bounded(60.0) - 30.0;
        pose.rotationY = rng.bounded(360.0) - 180.0;
        const QMatrix4x4 frame = drift::modelClipFrame(QRectF(200, 100, 500, 400), rng.bounded(40.0) - 20.0, pose, 1.0 + rng.bounded(1.0));
        drift::Model3dObject object;
        object.x = rng.bounded(2000.0) - 1000.0;
        object.y = rng.bounded(400.0) - 200.0;
        object.z = rng.bounded(2000.0) - 1000.0;
        object.rotationX = rng.bounded(160.0) - 80.0;
        object.rotationY = rng.bounded(340.0) - 170.0;
        object.rotationZ = rng.bounded(160.0) - 80.0;
        object.scale = 0.2 + rng.bounded(3.0);
        const QMatrix4x4 world = drift::modelObjectWorld(frame, object, 100.0, 1.7, aabbMin, aabbMax);
        drift::Model3dObject back;
        double stretch = 0.0;
        QVERIFY(drift::modelObjectFromWorld(frame, world, 100.0, 1.7, aabbMin, aabbMax, &back, &stretch));
        QVERIFY(near(stretch, 1.0, 1e-3));
        QVERIFY(nearMatrix(drift::modelObjectWorld(frame, back, 100.0, 1.7, aabbMin, aabbMax), world, 2e-3f));
        QVERIFY(near(back.scale, object.scale, 1e-3 * object.scale));
    }
    // The base stands at the object's position: the bottom centre of the box lands on (x, y, z).
    drift::Model3dObject standing;
    standing.x = 10;
    standing.y = 20;
    standing.z = 30;
    const QMatrix4x4 world = drift::modelObjectWorld(QMatrix4x4(), standing, 100.0, 2.0, aabbMin, aabbMax);
    QVERIFY(nearVec(world.map(QVector3D(0.f, -0.9f, 0.f)), QVector3D(10, 20, 30)));
    // Its top is above it (y down): 1.0 normalised units * 2 m * 100 px.
    QVERIFY(nearVec(world.map(QVector3D(0.f, 0.1f, 0.f)), QVector3D(10, 20 - 200, 30), 1e-2f));
}

void Scene3dTest::mergedClipKeepsItsPlace()
{
    const QSizeF canvas(1920, 1080);
    const QVector3D aabbMin(-0.5f, -0.5f, -0.5f);
    const QVector3D aabbMax(0.5f, 0.5f, 0.5f);
    drift::ClipPose3d hostPose;
    hostPose.rotationY = 25.0;
    hostPose.positionZ = 400.0;
    const QMatrix4x4 frame = drift::modelClipFrame(QRectF(800, 400, 300, 300), 0.0, hostPose, 1.0);
    drift::ClipPose3d otherPose;
    otherPose.rotationX = -10.0;
    otherPose.rotationY = 70.0;
    otherPose.positionZ = -120.0;
    // A square box on a cube: uniform, so it merges exactly.
    const QMatrix4x4 other = drift::modelClipWorld(QRectF(100, 600, 250, 250), 15.0, otherPose, aabbMin, aabbMax, canvas, 1.2);
    drift::Model3dObject object;
    QVERIFY(drift::modelObjectFromWorld(frame, other, 100.0, 1.0, aabbMin, aabbMax, &object));
    QVERIFY(nearMatrix(drift::modelObjectWorld(frame, object, 100.0, 1.0, aabbMin, aabbMax), other, 2e-3f));
    // A stretched box says so.
    const QMatrix4x4 stretched = drift::modelClipWorld(QRectF(100, 600, 500, 250), 0.0, otherPose, aabbMin, aabbMax, canvas);
    double stretch = 1.0;
    QVERIFY(drift::modelObjectFromWorld(frame, stretched, 100.0, 1.0, aabbMin, aabbMax, &object, &stretch));
    QVERIFY(stretch > 1.5);
}

void Scene3dTest::sceneObjectsSaveAndLoad()
{
    drift::Model3dSource source;
    source.path = kCube;
    source.pxPerMetre = 60.0;
    source.realExtent = QVector3D(2, 1, 0.5);
    drift::Model3dObject person;
    person.path = QStringLiteral("/models/person.glb");
    person.name = QStringLiteral("Ana");
    person.x = -120.5;
    person.y = 3;
    person.z = 900;
    person.rotationY = 45;
    person.scale = 1.1;
    person.hidden = true;
    person.animation = 0;
    person.animations.append({QStringLiteral("Walk"), drift::secondsToUs(1.2)});
    person.loop = drift::VectorLoop::PingPong;
    person.startOffsetUs = drift::secondsToUs(0.4);
    source.objects.append(person);
    const drift::Model3dSource back = drift::Model3dSource::fromJson(source.toJson());
    QCOMPARE(back.pxPerMetre, 60.0);
    QCOMPARE(back.realExtent, QVector3D(2, 1, 0.5));
    QCOMPARE(back.objects.size(), 1);
    const drift::Model3dObject &p = back.objects.first();
    QCOMPARE(p.path, person.path);
    QCOMPARE(p.name, person.name);
    QCOMPARE(p.x, person.x);
    QCOMPARE(p.z, person.z);
    QCOMPARE(p.rotationY, person.rotationY);
    QCOMPARE(p.scale, person.scale);
    QVERIFY(p.hidden);
    QCOMPARE(p.loop, drift::VectorLoop::PingPong);
    QCOMPARE(p.startOffsetUs, person.startOffsetUs);
    QCOMPARE(p.animations.size(), 1);
    // A clip without objects saves as before.
    drift::Model3dSource plain;
    plain.path = kCube;
    const QJsonObject json = plain.toJson();
    QVERIFY(!json.contains(QStringLiteral("objects")));
    QVERIFY(!json.contains(QStringLiteral("pxPerMetre")));
    QVERIFY(!json.contains(QStringLiteral("realExtent")));
}

void Scene3dTest::realExtentIsTheFilesSize()
{
    const auto asset = drift::loadModelAsset(kCube);
    QVERIFY(asset);
    const QVector3D extent = drift::modelRealExtent(*asset);
    QVERIFY(extent.x() > 0.f && extent.y() > 0.f && extent.z() > 0.f);
    // cube.glb is the usual 1 m (2 unit) test cube: its sides are equal.
    QVERIFY(near(extent.x(), extent.y(), 1e-3) && near(extent.y(), extent.z(), 1e-3));
}

// ---- GPU ----------------------------------------------------------------------------------

namespace {

drift::Project shadowProject(bool sunOn, bool receive = true, bool cast = true)
{
    drift::Project project;
    project.setResolution(256, 256);
    project.tracks().clear();
    drift::Background background;
    background.color = Qt::white;
    project.setBackground(background);
    drift::Track models{.type = drift::TrackType::Shape};
    drift::Clip left = modelClip(QStringLiteral("left"), QRectF(40, 90, 70, 70));
    left.castShadow = cast;
    drift::Clip right = modelClip(QStringLiteral("right"), QRectF(140, 90, 70, 70));
    right.receiveShadow = receive;
    // Behind the left cube along the light, which comes from the front left.
    right.positionZ.setKeyframe(0, 58.0);
    models.clips.append(left);
    drift::Track models2{.type = drift::TrackType::Shape};
    models2.clips.append(right);
    project.tracks() = {models, models2};
    project.ensureTrackIds();
    drift::SceneSun sun;
    sun.enabled = sunOn;
    sun.azimuth = 300.0; // from the front left
    sun.elevation = 15.0;
    sun.strength = 0.8;
    sun.softness = 0.1;
    project.setSun(sun);
    return project;
}

QImage renderAt(const drift::Project &project, drift::TimeUs at = drift::secondsToUs(1.0))
{
    FrameCompositor compositor;
    compositor.setProject(&project);
    const QImage image = compositor.compositeAt(at).convertToFormat(QImage::Format_RGB32);
    // DAFIN_SCENE3D_DUMP=<dir> keeps every picture for a look.
    static int counter = 0;
    const QString dump = qEnvironmentVariable("DAFIN_SCENE3D_DUMP");
    if (!dump.isEmpty())
        image.save(QStringLiteral("%1/%2-%3.png").arg(dump, QString::fromLatin1(QTest::currentTestFunction())).arg(counter++));
    return image;
}

} // namespace

void Scene3dTest::noSunDrawsAsBefore()
{
    if (!GpuCompositor::isAvailable())
        QSKIP("OpenGL offscreen context unavailable");
    // A sun that is off, and one that is on with nothing casting, draw exactly what no sun draws.
    const QImage off = renderAt(shadowProject(false));
    QVERIFY(!off.isNull());
    const QImage noCasters = renderAt(shadowProject(true, true, false));
    drift::Project bare = shadowProject(false);
    bare.setSun(drift::SceneSun{});
    const QImage none = renderAt(bare);
    QCOMPARE(off, none);
    // Not casting: the left cube draws nothing into the map, and the right one only shadows itself
    // where the light cannot reach anyway, so its lit face stays as it was.
    QVERIFY(std::abs(meanGray(noCasters, QRect(150, 100, 20, 50)) - meanGray(off, QRect(150, 100, 20, 50))) < 25.0);

    FrameCompositor compositor;
    const drift::Project project = shadowProject(false);
    compositor.setProject(&project);
    GpuScene scene;
    QVERIFY(compositor.buildSceneAt(drift::secondsToUs(1.0), {}, &scene));
    QVERIFY(!scene.sun.active());
}

void Scene3dTest::modelsShadowEachOther()
{
    if (!GpuCompositor::isAvailable())
        QSKIP("OpenGL offscreen context unavailable");
    // A low sun from the front left: the left cube's shadow falls back and right, across the
    // right cube, which stands behind it along the light.
    const QImage lit = renderAt(shadowProject(false));
    const QImage shadowed = renderAt(shadowProject(true));
    const QImage notReceiving = renderAt(shadowProject(true, false));
    const QRect rightFace(145, 100, 60, 50);
    const double litGray = meanGray(lit, rightFace);
    const double shadowGray = meanGray(shadowed, rightFace);
    QVERIFY2(litGray > 40.0, qPrintable(QString::number(litGray)));
    QVERIFY2(shadowGray < litGray - 15.0, qPrintable(QStringLiteral("lit %1 shadowed %2").arg(litGray).arg(shadowGray)));
    // A model that does not receive is drawn as if there were no sun.
    QVERIFY2(std::abs(meanGray(notReceiving, rightFace) - litGray) < 3.0,
             qPrintable(QStringLiteral("not receiving %1 lit %2").arg(meanGray(notReceiving, rightFace)).arg(litGray)));
    // The scene carries the sun only while it is on.
    FrameCompositor compositor;
    const drift::Project project = shadowProject(true);
    compositor.setProject(&project);
    GpuScene scene;
    QVERIFY(compositor.buildSceneAt(drift::secondsToUs(1.0), {}, &scene));
    QVERIFY(scene.sun.active());
    int casters = 0;
    for (const GpuItem &item : scene.items)
        casters += item.layer.castShadow ? 1 : 0;
    QCOMPARE(casters, 2);
}

void Scene3dTest::sunCastsOnTheGround()
{
    if (!GpuCompositor::isAvailable())
        QSKIP("OpenGL offscreen context unavailable");
    // One cube on a grey background, the sun behind it and fairly low, so its shadow falls
    // toward the viewer, onto the Auto floor at the cube's bottom, in front of the cube.
    const auto project = [](drift::SceneSun::Ground ground) {
        drift::Project p;
        p.setResolution(256, 256);
        p.tracks().clear();
        drift::Background background;
        background.color = QColor(128, 128, 128); // the cube is lit near white
        p.setBackground(background);
        drift::Track models{.type = drift::TrackType::Shape};
        // Below the eye (the canvas centre), so the floor it stands on is seen from above.
        models.clips.append(modelClip(QStringLiteral("cube"), QRectF(98, 150, 60, 60)));
        p.tracks() = {models};
        p.ensureTrackIds();
        drift::SceneSun sun;
        sun.enabled = true;
        sun.azimuth = 180.0;
        sun.elevation = 30.0;
        sun.strength = 0.9;
        sun.softness = 0.0;
        sun.ground = ground;
        p.setSun(sun);
        return p;
    };
    const QImage floorless = renderAt(project(drift::SceneSun::Ground::Off));
    const QImage withFloor = renderAt(project(drift::SceneSun::Ground::Auto));
    // The cube's lowest covered row in the middle column.
    int bottom = -1;
    for (int y = 0; y < 256; ++y) {
        if (std::abs(qGray(floorless.pixel(128, y)) - 128) > 12)
            bottom = y;
    }
    QVERIFY2(bottom > 180 && bottom < 245, qPrintable(QString::number(bottom)));
    // Below the cube: plain grey without a floor, darkened with one. Off to the side: grey in both.
    const QRect under(118, std::min(bottom + 3, 246), 20, 6);
    QVERIFY2(std::abs(meanGray(floorless, under) - 128.0) < 3.0, qPrintable(QString::number(meanGray(floorless, under))));
    QVERIFY2(meanGray(withFloor, under) < 90.0, qPrintable(QString::number(meanGray(withFloor, under))));
    const QRect aside(5, std::min(bottom + 3, 246), 20, 6);
    QVERIFY(std::abs(meanGray(withFloor, aside) - 128.0) < 3.0);
    // The floor darkens what is behind the models only: the cube itself is drawn as before.
    const QRect face(115, 165, 26, 26);
    QVERIFY(std::abs(meanGray(withFloor, face) - meanGray(floorless, face)) < 2.0);
}

void Scene3dTest::skyTurnsWithTheCamera()
{
    if (!GpuCompositor::isAvailable())
        QSKIP("OpenGL offscreen context unavailable");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    // Four bands of longitude: behind-left blue, ahead-left red, ahead-right green, behind-right
    // yellow (u = 0.5 is straight ahead).
    QImage pano(512, 256, QImage::Format_RGBA8888);
    QPainter painter(&pano);
    painter.fillRect(0, 0, 128, 256, Qt::blue);
    painter.fillRect(128, 0, 128, 256, Qt::red);
    painter.fillRect(256, 0, 128, 256, Qt::green);
    painter.fillRect(384, 0, 128, 256, Qt::yellow);
    painter.end();
    const QString path = dir.filePath(QStringLiteral("sky.png"));
    QVERIFY(pano.save(path));

    drift::Project project;
    project.setResolution(200, 100);
    project.tracks().clear();
    project.tracks().append(drift::Track{.type = drift::TrackType::Video});
    drift::Clip sky;
    sky.id = QStringLiteral("sky");
    sky.type = drift::ClipType::Image;
    sky.path = path;
    sky.sky = true;
    sky.timelineDuration = drift::secondsToUs(4.0);
    sky.srcOut = sky.timelineDuration;
    // A small card: as a sky its size and place do not matter.
    sky.transformX.setKeyframe(0, 10.0);
    sky.transformY.setKeyframe(0, 10.0);
    sky.transformW.setKeyframe(0, 20.0);
    sky.transformH.setKeyframe(0, 20.0);
    project.tracks()[0].clips.append(sky);
    project.ensureTrackIds();

    const auto isColour = [](QRgb rgb, QColor want) {
        return std::abs(qRed(rgb) - want.red()) < 40 && std::abs(qGreen(rgb) - want.green()) < 40
               && std::abs(qBlue(rgb) - want.blue()) < 40;
    };
    // No camera: straight ahead, red left of centre, green right of it, covering the canvas.
    const QImage rest = renderAt(project);
    QVERIFY(isColour(rest.pixel(80, 50), Qt::red));
    QVERIFY(isColour(rest.pixel(120, 50), Qt::green));
    QVERIFY(isColour(rest.pixel(2, 2), Qt::red));

    // A camera turned 90° right looks at the green/yellow edge; one that only moves sees what rest sees.
    const int cameraTrack = drift::insertCameraTrack(project.tracks());
    drift::Clip camera = drift::makeCameraClip(0, drift::secondsToUs(4.0));
    camera.rotationY.setKeyframe(0, 90.0);
    project.tracks()[cameraTrack].clips.append(camera);
    drift::normalizeCameraLayers(project.tracks());
    project.ensureTrackIds();
    const QImage turned = renderAt(project);
    QVERIFY(isColour(turned.pixel(80, 50), Qt::green));
    QVERIFY(isColour(turned.pixel(120, 50), Qt::yellow));

    const int camTrack = drift::cameraTrackIndex(project.tracks());
    drift::Clip &cam = project.tracks()[camTrack].clips[0];
    cam.rotationY = {};
    cam.transformX.setKeyframe(0, 5000.0);
    cam.positionZ.setKeyframe(0, 9000.0);
    const QImage moved = renderAt(project);
    QVERIFY(isColour(moved.pixel(80, 50), Qt::red));
    QVERIFY(isColour(moved.pixel(120, 50), Qt::green));

    // The clip's rotation turns the sky: 90° to the right brings the red/green edge to where
    // blue/red was, so the centre-left is now blue.
    cam.transformX = {};
    cam.positionZ = {};
    project.tracks()[drift::cameraTrackIndex(project.tracks()) == 0 ? 1 : 0].clips[0].rotation.setKeyframe(0, 90.0);
    const QImage headed = renderAt(project);
    QVERIFY(isColour(headed.pixel(80, 50), Qt::blue));
    QVERIFY(isColour(headed.pixel(120, 50), Qt::red));
}

void Scene3dTest::sceneObjectsDrawInOnePass()
{
    if (!GpuCompositor::isAvailable())
        QSKIP("OpenGL offscreen context unavailable");
    // A scene clip with its own cube in the middle and one object off to the right: both appear,
    // from one clip on one track.
    drift::Project project;
    project.setResolution(256, 256);
    project.tracks().clear();
    drift::Track models{.type = drift::TrackType::Shape};
    drift::Clip scene = modelClip(QStringLiteral("scene"), QRectF(98, 98, 60, 60));
    drift::Model3dObject object;
    object.path = kCube;
    object.x = 80.0;
    object.y = 30.0; // base 30 px below the box centre
    object.scale = 0.5;
    scene.model3d.objects.append(object);
    scene.model3d.pxPerMetre = 60.0;
    models.clips.append(scene);
    project.tracks() = {models};
    project.ensureTrackIds();

    const QImage out = renderAt(project);
    QVERIFY(qGray(out.pixel(128, 128)) > 30);
    QVERIFY(qGray(out.pixel(208, 128 + 30 - 10)) > 30); // the object, just above its base
    QVERIFY(qGray(out.pixel(40, 40)) < 10);              // the background

    // Hidden, it is gone; the clip's own cube is unaffected.
    project.tracks()[0].clips[0].model3d.objects[0].hidden = true;
    const QImage hidden = renderAt(project);
    QVERIFY(qGray(hidden.pixel(208, 128 + 30 - 10)) < 10);
    QVERIFY(qGray(hidden.pixel(128, 128)) > 30);
}


// ---- Dafin: decorating and posing ---------------------------------------------------------------

void Scene3dTest::floorDragSlidesUnderThePointer()
{
    namespace fd = drift::floordrag;
    const QMatrix4x4 view = tiltedView();
    const QVector3D anchor(500.f, 0.f, 300.f);
    QVERIFY(fd::floorVisible(view, anchor));
    QCOMPARE(fd::modeFor(view, anchor, false), fd::Mode::Floor);
    QCOMPARE(fd::modeFor(view, anchor, true), fd::Mode::Lift);

    // The grabbed point stays under the pointer: drag from where the anchor is drawn to where a
    // spot 100 right and 50 farther is drawn, and the anchor moves there, on the floor.
    const QVector3D goal = anchor + QVector3D(100.f, 0.f, 50.f);
    const auto delta = fd::dragDelta(view, anchor, toCanvasPoint(view, anchor), toCanvasPoint(view, goal), fd::Mode::Floor);
    QVERIFY(delta.has_value());
    QVERIFY2(nearVec(*delta, QVector3D(100.f, 0.f, 50.f), 0.5f),
             qPrintable(QStringLiteral("%1 %2 %3").arg(delta->x()).arg(delta->y()).arg(delta->z())));

    // Lift moves it up only.
    const QVector3D up = anchor + QVector3D(0.f, -80.f, 0.f);
    const auto lift = fd::dragDelta(view, anchor, toCanvasPoint(view, anchor), toCanvasPoint(view, up), fd::Mode::Lift);
    QVERIFY(lift.has_value());
    QVERIFY(nearVec(*lift, QVector3D(0.f, -80.f, 0.f), 0.5f));

    // Snapping lands the anchor on the grid along the floor axes only.
    const QVector3D snapped = fd::snapDelta(anchor, QVector3D(97.f, 3.f, 52.f), 25.0, fd::Mode::Floor);
    QVERIFY(nearVec(anchor + snapped, QVector3D(600.f, 3.f, 350.f)));
}

void Scene3dTest::levelViewDragsAcrossTheScreen()
{
    namespace fd = drift::floordrag;
    // The Edit preview without a scene camera looks straight ahead: the floor is edge-on.
    const QSizeF canvas(1920, 1080);
    const QMatrix4x4 view = drift::clipEyeView(drift::defaultClipPerspective(canvas.height()), canvas);
    const QVector3D anchor(960.f, 540.f, 0.f);
    QVERIFY(!fd::floorVisible(view, anchor));
    QCOMPARE(fd::modeFor(view, anchor, false), fd::Mode::Screen);
    const auto moved = fd::dragDelta(view, anchor, QPointF(960, 540), QPointF(1060, 500), fd::Mode::Screen);
    QVERIFY(moved.has_value());
    QVERIFY(nearVec(*moved, QVector3D(100.f, -40.f, 0.f), 0.5f));
    // Shift pushes it away when the pointer goes up the screen.
    const auto deeper = fd::dragDelta(view, anchor, QPointF(960, 540), QPointF(960, 440), fd::Mode::Depth);
    QVERIFY(deeper.has_value());
    QVERIFY(deeper->z() > 50.f);
}

void Scene3dTest::reachPutsTheHandOnTheTarget()
{
    const drift::ModelRig rig = armRig();
    const drift::ModelLocalPose base = drift::sampleModelLocalPose(rig, nullptr, 0.0);
    drift::ModelPoseOffsets offsets;
    QVERIFY(nearVec(jointAt(rig, base, offsets, 3), QVector3D(2.f, 1.f, 0.f)));

    // Within reach: the hand lands on it and the bones keep their lengths.
    const QVector3D target(1.f, 2.f, 0.5f);
    QVERIFY(drift::solveModelPoseDrag(rig, base, &offsets, 3, target, true));
    QVERIFY(nearVec(jointAt(rig, base, offsets, 3), target, 1e-3f));
    QVERIFY(near((jointAt(rig, base, offsets, 2) - jointAt(rig, base, offsets, 1)).length(), 1.0));
    QVERIFY(near((jointAt(rig, base, offsets, 3) - jointAt(rig, base, offsets, 2)).length(), 1.0));
    QVERIFY(nearVec(jointAt(rig, base, offsets, 1), QVector3D(0.f, 1.f, 0.f)));

    // Out of reach: the arm points straight at it.
    const QVector3D far(0.f, 1.f, 5.f);
    QVERIFY(drift::solveModelPoseDrag(rig, base, &offsets, 3, far, true));
    const QVector3D hand = jointAt(rig, base, offsets, 3);
    QVERIFY(near((hand - QVector3D(0.f, 1.f, 0.f)).length(), 2.0, 1e-2));
    QVERIFY(nearVec((hand - QVector3D(0.f, 1.f, 0.f)).normalized(), QVector3D(0.f, 0.f, 1.f), 1e-2f));

    // Saved by joint name and read back to the same pose.
    drift::Model3dPose saved;
    for (auto it = offsets.cbegin(); it != offsets.cend(); ++it)
        saved.insert(drift::modelJointKey(rig, it.key()), it.value());
    QVERIFY(saved.contains(QStringLiteral("Shoulder")));
    const drift::ModelPoseOffsets back = drift::modelPoseOffsets(rig, saved);
    QVERIFY(nearVec(jointAt(rig, base, back, 3), hand, 1e-4f));
}

void Scene3dTest::aimTurnsOnlyTheJointAbove()
{
    const drift::ModelRig rig = armRig();
    const drift::ModelLocalPose base = drift::sampleModelLocalPose(rig, nullptr, 0.0);
    drift::ModelPoseOffsets offsets;
    QVERIFY(drift::solveModelPoseDrag(rig, base, &offsets, 3, QVector3D(1.f, 3.f, 0.f), false));
    // The elbow stays put and the forearm points up at the target.
    QVERIFY(nearVec(jointAt(rig, base, offsets, 2), QVector3D(1.f, 1.f, 0.f)));
    QVERIFY(nearVec(jointAt(rig, base, offsets, 3), QVector3D(1.f, 2.f, 0.f), 1e-4f));
    QVERIFY(!offsets.contains(1));

    // A twist about the forearm leaves the hand where it is.
    QVERIFY(drift::twistModelJoint(rig, base, &offsets, 3, 45.0));
    QVERIFY(nearVec(jointAt(rig, base, offsets, 3), QVector3D(1.f, 2.f, 0.f), 1e-4f));
}

void Scene3dTest::retargetCopiesTurnsAcrossRigs()
{
    // `from` names its joints with an exporter's prefix and holds its elbow turned 90° at rest;
    // `to` is the plain arm. Turning `from`'s shoulder 90° about z turns `to`'s the same way.
    drift::ModelRig from = armRig();
    for (drift::ModelNode &node : from.nodes)
        node.name = QStringLiteral("mixamorig:") + node.name;
    from.nodes[2].rotation = QQuaternion::fromAxisAndAngle(0.f, 1.f, 0.f, 90.f);
    drift::ModelAnimation anim;
    drift::ModelAnimSampler sampler;
    sampler.interp = drift::ModelAnimSampler::Interp::Step;
    sampler.components = 4;
    sampler.times = {0.f};
    const QQuaternion turn = QQuaternion::fromAxisAndAngle(0.f, 0.f, 1.f, 90.f);
    sampler.values = {turn.x(), turn.y(), turn.z(), turn.scalar()};
    anim.samplers.append(sampler);
    drift::ModelAnimChannel channel;
    channel.path = drift::ModelAnimChannel::Path::Rotation;
    channel.node = 1;
    anim.channels.append(channel);
    anim.durationSec = 1.0;

    const drift::ModelRig to = armRig();
    QCOMPARE(drift::modelRigSharedJoints(from, to), 4);
    const drift::ModelRetarget map = drift::makeModelRetarget(from, to);
    QCOMPARE(map.matched, 4);
    const drift::ModelLocalPose local = drift::retargetModelPose(from, anim, 0.0, to, map);
    const QVector<QMatrix4x4> world = drift::modelNodeWorld(to, local);
    // The arm that lay along +x now points along +y.
    QVERIFY(nearVec(world.at(3).column(3).toVector3D(), QVector3D(0.f, 3.f, 0.f), 1e-4f));
}

void Scene3dTest::poseKeysBlendAndSave()
{
    drift::Model3dSource source;
    source.path = kCube;
    const QQuaternion a = QQuaternion::fromAxisAndAngle(0.f, 0.f, 1.f, 0.f);
    const QQuaternion b = QQuaternion::fromAxisAndAngle(0.f, 0.f, 1.f, 90.f);
    source.setPoseAt(0, {{QStringLiteral("Shoulder"), b}}, 0);
    QVERIFY(source.poseKeys.isEmpty()); // no keys yet: the plain pose
    QCOMPARE(source.pose.size(), 1);

    source.poseKeys = {drift::Model3dPoseKey{0, {{QStringLiteral("Shoulder"), a}}},
                       drift::Model3dPoseKey{drift::secondsToUs(2.0), {{QStringLiteral("Shoulder"), b}}}};
    QVERIFY(source.isAnimated());
    const QQuaternion mid = source.poseAt(drift::secondsToUs(1.0)).value(QStringLiteral("Shoulder"));
    float angle = 0.f;
    QVector3D axis;
    mid.getAxisAndAngle(&axis, &angle);
    QVERIFY(near(angle, 45.0, 0.5));
    QVERIFY(source.resolvedAt(drift::secondsToUs(1.0)).poseKeys.isEmpty());

    // A pose set at a new time makes a key there, in order.
    source.setPoseAt(drift::secondsToUs(1.0), {}, drift::secondsToUs(0.01));
    QCOMPARE(source.poseKeys.size(), 3);
    QCOMPARE(source.poseKeys.at(1).timeUs, drift::secondsToUs(1.0));

    source.autoRig = {drift::Model3dRigJoint{QStringLiteral("Hips"), -1, QVector3D(0.f, 1.f, 0.f)},
                      drift::Model3dRigJoint{QStringLiteral("Spine"), 0, QVector3D(0.f, 1.2f, 0.f)}};
    source.animations.append(drift::Model3dAnimationRef{QStringLiteral("Walk"), drift::secondsToUs(1.2),
                                                        QStringLiteral("/tmp/walk.glb"), 0});
    const drift::Model3dSource back = drift::Model3dSource::fromJson(source.toJson());
    QCOMPARE(back.poseKeys.size(), 3);
    QCOMPARE(back.autoRig.size(), 2);
    QCOMPARE(back.autoRig.at(1).parent, 0);
    QVERIFY(back.animations.last().isImported());
    QCOMPARE(back.animations.last().file, QStringLiteral("/tmp/walk.glb"));
    const QQuaternion keyed = back.poseKeys.last().joints.value(QStringLiteral("Shoulder"));
    QVERIFY(near(QQuaternion::dotProduct(keyed, b), 1.0, 1e-4));

    // Nothing posed saves exactly as before.
    drift::Model3dSource plain;
    plain.path = kCube;
    const QJsonObject json = plain.toJson();
    QVERIFY(!json.contains(QStringLiteral("pose")));
    QVERIFY(!json.contains(QStringLiteral("poseKeys")));
    QVERIFY(!json.contains(QStringLiteral("autoRig")));
}

void Scene3dTest::autoRigFitsAStandingFigure()
{
    const drift::ModelAsset figure = standingFigure();
    const QList<drift::Model3dRigJoint> joints = drift::fitHumanoidRig(figure);
    QCOMPARE(joints.size(), 23);
    const auto find = [&](const char *name) {
        for (int i = 0; i < joints.size(); ++i) {
            if (joints.at(i).name == QLatin1String(name))
                return i;
        }
        return -1;
    };
    const int hips = find("Hips");
    const int leftHand = find("LeftHand");
    const int rightHand = find("RightHand");
    const int leftFoot = find("LeftFoot");
    QVERIFY(hips >= 0 && leftHand >= 0 && rightHand >= 0 && leftFoot >= 0);
    // Parents come first.
    for (int i = 0; i < joints.size(); ++i)
        QVERIFY(joints.at(i).parent < i);
    QVERIFY(std::abs(joints.at(hips).position.x()) < 0.05f);
    QVERIFY(near(joints.at(hips).position.y(), 1.04, 0.05));
    // The hands are found out along the outstretched arms, the left one on +x.
    QVERIFY(joints.at(leftHand).position.x() > 0.6f);
    QVERIFY(joints.at(rightHand).position.x() < -0.6f);
    QVERIFY(near(joints.at(leftHand).position.y(), 1.58, 0.1));
    QVERIFY(joints.at(leftFoot).position.x() > 0.05f && joints.at(leftFoot).position.y() < 0.2f);
    QCOMPARE(drift::mirroredRigJoint(joints, leftHand), rightHand);

    // A point on the left forearm is bound to the left arm, not the right.
    const drift::RigBinding binding = drift::bindToRig({QVector3D(0.8f, 1.58f, 0.f)}, joints);
    float leftWeight = 0.f;
    float total = 0.f;
    for (int k = 0; k < 4; ++k) {
        const QString name = joints.at(binding.joints[k]).name;
        total += binding.weights[k];
        if (name.startsWith(QLatin1String("Left")))
            leftWeight += binding.weights[k];
    }
    QVERIFY(near(total, 1.0, 1e-4));
    QVERIFY(leftWeight > 0.8f);
}

void Scene3dTest::autoRigDrawsUnchangedAtRest()
{
    auto figure = std::make_shared<const drift::ModelAsset>(standingFigure());
    const QList<drift::Model3dRigJoint> joints = drift::fitHumanoidRig(*figure);
    const auto rigged = drift::autoRiggedAsset(figure, joints);
    QVERIFY(rigged && rigged->rig);
    QVERIFY(!rigged->variant.isEmpty());
    QVERIFY(drift::modelRigIsPosable(*rigged->rig));
    QCOMPARE(rigged->rig->paletteSize, int(joints.size()) * 2);
    // Asked again with the same joints: the same copy.
    QCOMPARE(drift::autoRiggedAsset(figure, joints).get(), rigged.get());
    // The real size reads the same through the rig.
    QVERIFY(near(drift::modelUnitsPerNormalised(*rigged, true), 0.9, 1e-5));

    // At rest every skinned vertex lands back where the file had it.
    const drift::ModelPose pose = drift::evaluateModelPose(*rigged->rig, -1, 0.0);
    for (int i = 0; i < rigged->rig->vertexCount(); i += 97) {
        const float *v = rigged->rig->vertices.constData() + i * drift::kRigVertStride;
        QVector3D skinned;
        for (int k = 0; k < 4; ++k) {
            const int row = int(v[8 + k]);
            skinned += pose.palette.at(row).map(QVector3D(v[0], v[1], v[2])) * v[12 + k];
        }
        const float *baked = figure->vertices.constData() + i * 8;
        QVERIFY(nearVec(skinned, QVector3D(baked[0], baked[1], baked[2]), 1e-4f));
    }

    // Bending the left elbow moves the left hand's vertices and leaves the right hand's alone.
    drift::ModelPoseOffsets offsets;
    offsets.insert(drift::modelJointByKey(*rigged->rig, QStringLiteral("LeftForeArm")),
                   QQuaternion::fromAxisAndAngle(0.f, 0.f, 1.f, 60.f));
    const drift::ModelPose bent = drift::evaluateModelPose(*rigged->rig, -1, 0.0, &offsets);
    int movedLeft = 0;
    int movedRight = 0;
    for (int i = 0; i < rigged->rig->vertexCount(); ++i) {
        const float *v = rigged->rig->vertices.constData() + i * drift::kRigVertStride;
        QVector3D a;
        QVector3D b;
        for (int k = 0; k < 4; ++k) {
            const int row = int(v[8 + k]);
            a += pose.palette.at(row).map(QVector3D(v[0], v[1], v[2])) * v[12 + k];
            b += bent.palette.at(row).map(QVector3D(v[0], v[1], v[2])) * v[12 + k];
        }
        const bool moved = (a - b).length() > 0.05f;
        const float *baked = figure->vertices.constData() + i * 8;
        if (baked[0] > 0.85f && moved)
            ++movedLeft;
        if (baked[0] < -0.85f && moved)
            ++movedRight;
    }
    QVERIFY(movedLeft > 10);
    QCOMPARE(movedRight, 0);
}

void Scene3dTest::chainRigFollowsTheLongestSide()
{
    // A rod lying along x that bows up in the middle: the chain runs along x, its joints follow
    // the bow, each the child of the one before.
    drift::ModelAsset rod;
    for (int i = 0; i <= 200; ++i) {
        const float x = -1.f + float(i) / 100.f;
        const float y = 0.3f * (1.f - x * x);
        for (const float dz : {-0.05f, 0.05f})
            rod.vertices << x << y << dz << 0.f << 1.f << 0.f << 0.f << 0.f;
    }
    const QList<drift::Model3dRigJoint> chain = drift::fitChainRig(rod, 5);
    QCOMPARE(chain.size(), 5);
    for (int j = 0; j < chain.size(); ++j) {
        QCOMPARE(chain.at(j).parent, j - 1);
        QVERIFY(near(chain.at(j).position.x(), -1.0 + 0.5 * j, 1e-4));
    }
    QVERIFY(chain.at(2).position.y() > 0.25f);  // the middle of the bow
    QVERIFY(chain.at(0).position.y() < 0.1f);   // its ends (a slice's mean sits a little above the tip)
    QCOMPARE(drift::mirroredRigJoint(chain, 1), -1);
}

void Scene3dTest::smoothingKeepsWeightsWhole()
{
    const drift::ModelAsset figure = standingFigure();
    const QList<drift::Model3dRigJoint> joints = drift::fitHumanoidRig(figure);
    QVector<QVector3D> points;
    for (int i = 0; i < figure.vertexCount(); ++i)
        points.append(QVector3D(figure.vertices[i * 8], figure.vertices[i * 8 + 1], figure.vertices[i * 8 + 2]));
    const drift::RigBinding smooth = drift::bindToRig(points, joints, &figure.indices);
    for (int v = 0; v < points.size(); ++v) {
        float total = 0.f;
        for (int k = 0; k < 4; ++k) {
            total += smooth.weights[v * 4 + k];
            // A clearly left-side point never leans on a right-side joint, smoothed or not.
            if (points[v].x() > 0.3f && smooth.weights[v * 4 + k] > 0.f)
                QVERIFY(!joints.at(smooth.joints[v * 4 + k]).name.startsWith(QLatin1String("Right")));
        }
        QVERIFY(near(total, 1.0, 1e-4));
    }
}

QTEST_MAIN(Scene3dTest)
#include "tst_scene3d.moc"
