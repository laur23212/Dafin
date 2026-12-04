// Dafin: building a 3D scene — the sun's shadows, the 360° sky, camera follow, real-size models and
// 3D scene clips (objects). The maths is checked on the CPU; the pictures go through the real
// compositor and are skipped where there is no OpenGL (CI runs them under Xvfb with Mesa).

#include "core/edit/TimelineOps.h"
#include "core/project/Project.h"
#include "core/project/SceneSun.h"
#include "core/project/clip/Clip.h"
#include "engine/compositor/FrameCompositor.h"
#include "engine/compositor/GpuCompositor.h"
#include "engine/render3d/models/ModelAsset.h"
#include "engine/render3d/models/ModelClipTransform.h"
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

QTEST_MAIN(Scene3dTest)
#include "tst_scene3d.moc"
