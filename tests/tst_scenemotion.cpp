// Dafin: Scene Title v2 motion layer, core only (no Skia, no GL): the loader's version 2 rules,
// the seeded noise, tier A of docs/scene-titles.md M8 (every matrix of every frame of the seven
// golden scenes against tools/scene-ref/motion/golden/matrices.json, 1e-9 relative) and the edit
// API. Rest boxes come from the reference (tests/data/scene-motion/rest_boxes.json, written by
// render.py rest_boxes(0.0)); tst_scenetitle repeats tier A with the painter's own boxes and adds
// tier B (frames).

#include "core/scene/SceneMotion.h"
#include "core/scene/SceneMotionEdit.h"
#include "core/scene/SceneTitle.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtTest>

#include <cmath>

using namespace drift;

namespace {

QJsonObject readJson(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

QString motionScene(const QString &name)
{
    return QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/motion/scenes/%1.scene.json").arg(name);
}

QHash<QString, QRectF> refBoxes(const QString &scene)
{
    static const QJsonObject all = readJson(QStringLiteral(DRIFT_TEST_DATA_DIR "/scene-motion/rest_boxes.json"));
    QHash<QString, QRectF> out;
    const QJsonObject s = all.value(scene).toObject();
    for (auto it = s.begin(); it != s.end(); ++it) {
        const QJsonArray b = it.value().toArray();
        out.insert(it.key(), QRectF(QPointF(b.at(0).toDouble(), b.at(1).toDouble()), QPointF(b.at(2).toDouble(), b.at(3).toDouble())));
    }
    return out;
}

// |a − b| <= 1e-9 · max(1, |a|) on every number; structure must match. Returns the first difference.
QString compareJson(const QJsonValue &a, const QJsonValue &b, const QString &path)
{
    if (a.isDouble() && b.isDouble()) {
        const double x = a.toDouble(), y = b.toDouble();
        return std::abs(x - y) <= 1e-9 * std::max(1.0, std::abs(x)) ? QString()
                                                                        : QStringLiteral("%1: %2 vs %3").arg(path).arg(x, 0, 'g', 17).arg(y, 0, 'g', 17);
    }
    if (a.type() != b.type())
        return QStringLiteral("%1: type differs").arg(path);
    if (a.isArray()) {
        const QJsonArray x = a.toArray(), y = b.toArray();
        if (x.size() != y.size())
            return QStringLiteral("%1: %2 vs %3 items").arg(path).arg(x.size()).arg(y.size());
        for (int i = 0; i < x.size(); ++i)
            if (const QString d = compareJson(x.at(i), y.at(i), QStringLiteral("%1[%2]").arg(path).arg(i)); !d.isEmpty())
                return d;
        return {};
    }
    if (a.isObject()) {
        const QJsonObject x = a.toObject(), y = b.toObject();
        const QStringList kx = x.keys(), ky = y.keys(); // both sorted
        if (kx != ky)
            return QStringLiteral("%1: keys %2 vs %3").arg(path, kx.join(','), ky.join(','));
        for (auto it = x.begin(); it != x.end(); ++it)
            if (const QString d = compareJson(it.value(), y.value(it.key()), path + QLatin1Char('.') + it.key()); !d.isEmpty())
                return d;
        return {};
    }
    return a == b ? QString() : QStringLiteral("%1: differs").arg(path);
}

QJsonObject v2Base()
{
    return readJson(motionScene(QStringLiteral("01_zoom_in")));
}

QJsonObject withActors(QJsonObject doc, const QJsonArray &actors)
{
    doc.insert(QStringLiteral("actors"), actors);
    return doc;
}

QJsonArray actorsOf(const QJsonObject &doc)
{
    return doc.value(QStringLiteral("actors")).toArray();
}

QJsonObject actorById(const QJsonObject &doc, const QString &id)
{
    for (const QJsonValue &v : actorsOf(doc))
        if (v.toObject().value(QStringLiteral("id")).toString() == id)
            return v.toObject();
    return {};
}

QJsonArray drawnOnly(const QJsonObject &doc)
{
    QJsonArray out;
    for (const QJsonValue &v : actorsOf(doc)) {
        QJsonObject a = v.toObject();
        if (a.value(QStringLiteral("type")).toString() == QLatin1String("camera"))
            continue;
        for (const char *k : {"transform", "parent", "parentTimeOffsetFrames", "depthPx", "motionBlur"})
            a.remove(QLatin1String(k));
        out << a;
    }
    return out;
}

} // namespace

class TestSceneMotion : public QObject
{
    Q_OBJECT

private slots:
    void noiseIsPinned()
    {
        // docs/scene-titles.md M6 (the reference's own pinned values, 12 digits)
        QVERIFY(std::abs(scene::motion::hash01(1, 0, 0) - 0.644402112031) < 5e-13);
        QVERIFY(std::abs(scene::motion::hash01(1, 0, 1) - 0.544121920025) < 5e-13);
        QVERIFY(std::abs(scene::motion::hash01(1, 5, -1) - 0.961511146967) < 5e-13);
        QVERIFY(std::abs(scene::motion::noise(0.1, 7, 1, 0) - 0.131564882996) < 5e-13);
        // Same everywhere, every time (no per-frame randomness).
        QCOMPARE(scene::motion::noise(1.234, 7, 9, 4), scene::motion::noise(1.234, 7, 9, 4));
    }

    void matricesMatchReference_data()
    {
        QTest::addColumn<QString>("name");
        for (const char *n : {"01_zoom_in", "02_dolly_in", "03_pan_right", "04_handheld", "05_parallax", "06_parent_chain",
                              "07_blur_fast"})
            QTest::newRow(n) << QString::fromLatin1(n);
    }

    // Tier A: every frame, every sample, every drawn actor's H and opacity, every null's Mworld.
    void matricesMatchReference()
    {
        QFETCH(QString, name);
        static const QJsonObject golden = readJson(QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/motion/golden/matrices.json"));
        QVERIFY(!golden.isEmpty());
        QString error;
        const std::optional<scene::Scene> sc = scene::loadScene(readJson(motionScene(name)), {}, &error);
        QVERIFY2(sc, qPrintable(error));
        QVERIFY(sc->motion);
        const QHash<QString, QRectF> boxes = refBoxes(name);
        QVERIFY(!boxes.isEmpty());
        const QJsonObject frames = golden.value(name).toObject();
        const int count = int(std::lround(sc->duration * sc->fps));
        QCOMPARE(frames.size(), count);
        for (int i = 0; i < count; ++i) {
            const QJsonArray got = scene::motion::frameMatrices(*sc, i / sc->fps, sc->duration, sc->fps, boxes);
            const QString d = compareJson(frames.value(QString::number(i)), got, QStringLiteral("%1[%2]").arg(name).arg(i));
            QVERIFY2(d.isEmpty(), qPrintable(d));
        }
    }

    void version1RefusesTheMotionLayer()
    {
        QJsonObject doc = v2Base();
        doc.insert(QStringLiteral("version"), 1);
        QString error;
        QVERIFY(!scene::loadScene(doc, {}, &error));
        QVERIFY2(error.contains(QLatin1String("need \"version\": 2")), qPrintable(error));
        doc.insert(QStringLiteral("version"), 3);
        QVERIFY(!scene::loadScene(doc, {}, &error));
        QVERIFY(error.contains(QLatin1String("unsupported version")));
    }

    void version1ScenesLoadUnchanged()
    {
        // A shipped v1 port: no motion rig, so it draws exactly as before.
        const QJsonObject doc = readJson(QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/scenes/15_A_Step_Focus.scene.json"));
        QVERIFY(!doc.isEmpty());
        QString error;
        const std::optional<scene::Scene> sc = scene::loadScene(doc, {}, &error);
        QVERIFY2(sc, qPrintable(error));
        QVERIFY(!sc->motion);
        // version 2 without any motion key: still no rig.
        QJsonObject v2 = withActors(v2Base(), drawnOnly(v2Base()));
        v2.remove(QStringLiteral("motionBlur"));
        const std::optional<scene::Scene> s2 = scene::loadScene(v2, {}, &error);
        QVERIFY2(s2, qPrintable(error));
        QVERIFY(!s2->motion);
    }

    void loaderRefusesWhatTheSpecRefuses_data()
    {
        QTest::addColumn<QJsonArray>("extra");
        QTest::addColumn<QString>("message");
        const QJsonObject cam{{"id", "camera"}, {"type", "camera"}, {"active", true}};
        QTest::newRow("two cameras") << QJsonArray{cam, QJsonObject{{"id", "c2"}, {"type", "camera"}}} << "at most one camera";
        QTest::newRow("inactive") << QJsonArray{QJsonObject{{"id", "c"}, {"type", "camera"}, {"active", false}}} << "must be active";
        QTest::newRow("coincident") << QJsonArray{QJsonObject{{"id", "c"}, {"type", "camera"}, {"position", QJsonArray{960, 540, 0}}}}
                                    << "coincide";
        QTest::newRow("zoom 0") << QJsonArray{QJsonObject{{"id", "c"}, {"type", "camera"}, {"zoom", 0}}} << "must be > 0";
        QTest::newRow("camera parent") << QJsonArray{QJsonObject{{"id", "c"}, {"type", "camera"}, {"parent", "n"}},
                                                     QJsonObject{{"id", "n"}, {"type", "null"}}}
                                       << "camera cannot have a parent";
        QTest::newRow("camera as parent") << QJsonArray{cam, QJsonObject{{"id", "n"}, {"type", "null"}, {"parent", "camera"}}}
                                          << "camera cannot be a parent";
        QTest::newRow("missing parent") << QJsonArray{QJsonObject{{"id", "n"}, {"type", "null"}, {"parent", "nope"}}} << "does not exist";
        QTest::newRow("cycle") << QJsonArray{QJsonObject{{"id", "a"}, {"type", "null"}, {"parent", "b"}},
                                             QJsonObject{{"id", "b"}, {"type", "null"}, {"parent", "a"}}}
                               << "parent cycle";
        QTest::newRow("null in") << QJsonArray{QJsonObject{{"id", "n"}, {"type", "null"},
                                                           {"in", QJsonObject{{"start", 0}, {"dur", 1}, {"from", QJsonObject{{"opacity", 0}}}}}}}
                                 << "has no in/out";
        QTest::newRow("xyz rotation") << QJsonArray{QJsonObject{{"id", "n"}, {"type", "null"},
                                                                {"transform", QJsonObject{{"rotationDeg", QJsonArray{0, 0, 5}}}}}}
                                      << "rotate only around Z";
        QTest::newRow("keys not increasing")
            << QJsonArray{QJsonObject{{"id", "n"}, {"type", "null"},
                                      {"transform", QJsonObject{{"opacity", QJsonObject{{"keys", QJsonArray{QJsonObject{{"t", 1}, {"v", 1}},
                                                                                                           QJsonObject{{"t", 1}, {"v", 0}}}}}}}}}}
            << "increase strictly";
        QTest::newRow("bad ease") << QJsonArray{QJsonObject{{"id", "n"}, {"type", "null"},
                                                            {"depthPx", QJsonObject{{"keys", QJsonArray{QJsonObject{{"t", 0}, {"v", 1}, {"ease", "wobble"}}}}}}}}
                                  << "unknown ease";
    }

    void loaderRefusesWhatTheSpecRefuses()
    {
        QFETCH(QJsonArray, extra);
        QFETCH(QString, message);
        QJsonArray actors = drawnOnly(v2Base());
        for (const QJsonValue &v : std::as_const(extra))
            actors.prepend(v);
        QString error;
        QVERIFY(!scene::loadScene(withActors(v2Base(), actors), {}, &error));
        QVERIFY2(error.contains(message), qPrintable(error));
    }

    void shutterIsChecked()
    {
        for (const QJsonObject &mb : {QJsonObject{{"enabled", true}, {"shutterAngleDeg", 400}},
                                      QJsonObject{{"enabled", true}, {"shutterPhaseDeg", -200}},
                                      QJsonObject{{"enabled", true}, {"samples", 0}},
                                      QJsonObject{{"enabled", true}, {"samples", 2.5}}}) {
            QJsonObject doc = v2Base();
            doc.insert(QStringLiteral("motionBlur"), mb);
            QVERIFY(!scene::loadScene(doc, {}, nullptr));
        }
    }

    void defaultCameraIsTheIdentity()
    {
        // Decision 8 / M4: the default camera with every actor at depth 0 draws as the flat scene.
        const scene::edit::Result r = scene::edit::addCamera(withActors(v2Base(), drawnOnly(v2Base())));
        QVERIFY2(r.ok, qPrintable(r.error));
        const std::optional<scene::Scene> sc = scene::loadScene(r.doc);
        QVERIFY(sc && sc->motion && sc->motion->camera);
        for (double t : {0.0, 0.7, 1.9}) {
            const auto plan = scene::motion::plan(*sc, {t, t}, {t, t}, refBoxes(QStringLiteral("01_zoom_in")));
            QVERIFY(!plan.isEmpty());
            for (const auto &p : plan)
                QVERIFY2(p.identity, qPrintable(sc->actors.at(p.index).id));
        }
    }

    void nearPlaneHidesAndFades()
    {
        // A lens 300 px in front of z = 0; the plate pushed 290 px towards it is 10 px away.
        QJsonArray actors = drawnOnly(v2Base());
        actors.prepend(QJsonObject{{"id", "camera"}, {"type", "camera"}, {"position", QJsonArray{960, 540, -300}},
                                   {"focalLengthPx", 300}, {"nearPlanePx", 20}, {"nearFadePx", 0}});
        for (int i = 0; i < actors.size(); ++i) {
            QJsonObject a = actors.at(i).toObject();
            if (a.value(QStringLiteral("id")).toString() == QLatin1String("plate")) {
                a.insert(QStringLiteral("depthPx"), -290);
                actors.replace(i, a);
            }
        }
        const QHash<QString, QRectF> boxes = refBoxes(QStringLiteral("01_zoom_in"));
        std::optional<scene::Scene> sc = scene::loadScene(withActors(v2Base(), actors));
        QVERIFY(sc);
        for (const auto &p : scene::motion::plan(*sc, {0, 0}, {0, 0}, boxes))
            QCOMPARE(p.proj.visible, sc->actors.at(p.index).id != QLatin1String("plate"));
        // Near plane at 5 px, fading over 10: 10 − 5 = 5 px in → half opacity.
        QJsonObject cam = actors.at(0).toObject();
        cam.insert(QStringLiteral("nearPlanePx"), 5);
        cam.insert(QStringLiteral("nearFadePx"), 10);
        actors.replace(0, cam);
        sc = scene::loadScene(withActors(v2Base(), actors));
        QVERIFY(sc);
        for (const auto &p : scene::motion::plan(*sc, {0, 0}, {0, 0}, boxes))
            if (sc->actors.at(p.index).id == QLatin1String("plate"))
                QVERIFY(std::abs(p.proj.opacity - 0.5) < 1e-12);
    }

    void blurSamplesAreMidpointsAndHoldAtTheEdges()
    {
        const std::optional<scene::Scene> sc = scene::loadScene(readJson(motionScene(QStringLiteral("07_blur_fast"))));
        QVERIFY(sc && sc->motion && sc->motion->blur.enabled);
        const auto fs = scene::motion::sampleTimes(*sc, 0.0, sc->duration, sc->fps, scene::motion::BlurMode::Final);
        QCOMPARE(fs.samples.size(), sc->motion->blur.samples);
        for (const auto &s : fs.samples)
            QVERIFY(s.tShake >= 0.0); // frame 0: the early half holds at 0
        QCOMPARE(scene::motion::sampleTimes(*sc, 0.4, sc->duration, sc->fps, scene::motion::BlurMode::Off).samples.size(), 1);
        const auto pv = scene::motion::sampleTimes(*sc, 0.4, sc->duration, sc->fps, scene::motion::BlurMode::Preview);
        QCOMPARE(pv.samples.size(), scene::motion::kPreviewSamples);
        QVERIFY(scene::motion::previewHalfResolution(*sc->motion));
    }

    void editApiBuildsLoadableScenes()
    {
        using namespace scene::edit;
        // From a v1 document: the first motion edit raises it to version 2.
        QJsonObject doc = withActors(v2Base(), drawnOnly(v2Base()));
        doc.remove(QStringLiteral("motionBlur"));
        doc.insert(QStringLiteral("version"), 1);
        QVERIFY(scene::loadScene(doc));

        Result r = addCamera(doc, QStringLiteral("dollyIn"));
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.doc.value(QStringLiteral("version")).toInt(), 2);
        QCOMPARE(r.id, QStringLiteral("camera"));
        QVERIFY(!addCamera(r.doc).ok); // one camera at most
        const QJsonArray z1 = actorById(r.doc, QStringLiteral("camera"))
                                  .value(QStringLiteral("position")).toObject().value(QStringLiteral("keys")).toArray()
                                  .at(1).toObject().value(QStringLiteral("v")).toArray();
        QCOMPARE(z1.at(2).toDouble(), -1745.45);

        r = addNull(r.doc, QPointF(960, 540));
        QVERIFY2(r.ok, qPrintable(r.error));
        const QString null = r.id;
        r = scene::edit::setParent(r.doc, QStringLiteral("title"), null, -3);
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(!scene::edit::setParent(r.doc, null, QStringLiteral("title")).ok);  // cycle
        QVERIFY(!scene::edit::setParent(r.doc, null, QStringLiteral("camera")).ok); // camera as parent
        r = setKeyframe(r.doc, null, QStringLiteral("transform.rotationDeg"), 0.0, 0.0);
        QVERIFY2(r.ok, qPrintable(r.error));
        r = setKeyframe(r.doc, null, QStringLiteral("transform.rotationDeg"), 2.0, 8.0);
        QVERIFY2(r.ok, qPrintable(r.error));
        r = setKeyframe(r.doc, null, QStringLiteral("transform.rotationDeg"), 1.0, 3.0, QStringLiteral("linear"));
        QVERIFY2(r.ok, qPrintable(r.error));
        const QJsonArray keys = actorById(r.doc, null).value(QStringLiteral("transform")).toObject()
                                    .value(QStringLiteral("rotationDeg")).toObject().value(QStringLiteral("keys")).toArray();
        QCOMPARE(keys.size(), 3);
        QCOMPARE(keys.at(1).toObject().value(QStringLiteral("t")).toDouble(), 1.0);
        QVERIFY(!setKeyframe(r.doc, null, QStringLiteral("transform.skew"), 0.0, 1.0).ok);
        QVERIFY(!setKeyframe(r.doc, QStringLiteral("camera"), QStringLiteral("zoom"), 0.0, -1.0).ok); // zoom > 0
        r = removeKeyframe(r.doc, null, QStringLiteral("transform.rotationDeg"), 1.0);
        QVERIFY2(r.ok, qPrintable(r.error));
        r = setDepth(r.doc, QStringLiteral("plate"), 400);
        QVERIFY2(r.ok, qPrintable(r.error));
        r = setShutter(r.doc, true, 180, 0, 8);
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(!setShutter(r.doc, true, 180, 0, 65).ok);
        r = setActorMotionBlur(r.doc, QStringLiteral("title"), false);
        QVERIFY2(r.ok, qPrintable(r.error));

        const std::optional<scene::Scene> sc = scene::loadScene(r.doc);
        QVERIFY(sc && sc->motion);
        QCOMPARE(sc->motion->nodes.value(QStringLiteral("title")).parent, null);
        QCOMPARE(sc->motion->nodes.value(QStringLiteral("title")).parentTimeOffsetFrames, -3.0);
        QVERIFY(!sc->motion->nodes.value(QStringLiteral("title")).motionBlur);
        QCOMPARE(sc->motion->nodes.value(QStringLiteral("plate")).depthPx.num(0), 400.0);
        QCOMPARE(sc->motion->blur.samples, 8);

        // Deleting a parent with children: convert to null keeps the link.
        r = scene::edit::setParent(r.doc, QStringLiteral("subtitle"), QStringLiteral("plate"));
        QVERIFY2(r.ok, qPrintable(r.error));
        r = convertToNull(r.doc, QStringLiteral("plate"));
        QVERIFY2(r.ok, qPrintable(r.error));
        const std::optional<scene::Scene> s2 = scene::loadScene(r.doc);
        QVERIFY(s2);
        QCOMPARE(s2->actor(QStringLiteral("plate"))->type, QStringLiteral("null"));
        QCOMPARE(s2->motion->nodes.value(QStringLiteral("subtitle")).parent, QStringLiteral("plate"));
    }

    void presetsMoveAsSpecified()
    {
        using namespace scene::edit;
        const QJsonObject flat = withActors(v2Base(), drawnOnly(v2Base()));
        for (const QString &p : cameraPresets()) {
            const Result r = addCamera(flat, p);
            QVERIFY2(r.ok, qPrintable(p + QStringLiteral(": ") + r.error));
            const std::optional<scene::Scene> sc = scene::loadScene(r.doc);
            QVERIFY(sc && sc->motion && sc->motion->camera);
            const auto c0 = scene::motion::cameraAt(*sc->motion->camera, 0.0, 0.0);
            const auto c1 = scene::motion::cameraAt(*sc->motion->camera, 2.0, 2.0);
            QVERIFY(c0 && c1);
            if (p == QLatin1String("zoomIn"))
                QVERIFY(std::abs(c1->focalZoom - 1920 * 1.12) < 1e-9);
            if (p == QLatin1String("dollyIn"))
                QVERIFY(std::abs(c1->center[2] + 1745.45) < 1e-9);
            if (p == QLatin1String("static"))
                QCOMPARE(c0->center, c1->center);
            if (p == QLatin1String("handheld"))
                QVERIFY(c0->center != c1->center); // seeded shake moves the lens
        }
    }
};

QTEST_GUILESS_MAIN(TestSceneMotion)
#include "tst_scenemotion.moc"
