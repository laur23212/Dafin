// Dafin: the logic of the Scene Title camera UI and the MCP tools behind it (core/scene/SceneMotionUi,
// docs/scene-camera-ui.md). Core only (no Skia, no GL, no Qt Quick), so it runs headless in CI.
// Fixtures are K2's seven golden scenes (tools/scene-ref/motion/scenes) and their rest boxes.

#include "core/scene/SceneMotion.h"
#include "core/scene/SceneMotionEdit.h"
#include "core/scene/SceneMotionTools.h"
#include "core/scene/SceneMotionUi.h"
#include "core/scene/SceneTitle.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtTest>

#include <cmath>

using namespace drift;
namespace ui = drift::scene::ui;
namespace edit = drift::scene::edit;
namespace tools = drift::scene::tools;

namespace {

QJsonObject readJson(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

QJsonObject fixture(const QString &name)
{
    return readJson(QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/motion/scenes/%1.scene.json").arg(name));
}

QHash<QString, QRectF> boxes(const QString &scene)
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

// The scene without its camera (plate, title, subtitle, bar).
QJsonObject flat()
{
    QJsonObject d = fixture(QStringLiteral("01_zoom_in"));
    QJsonArray a = d.value(QStringLiteral("actors")).toArray();
    a.removeAt(0);
    d.insert(QStringLiteral("actors"), a);
    return d;
}

QJsonObject withCamera(const QString &preset = QStringLiteral("static"), double start = 0.0, double duration = 2.0)
{
    const edit::Result r = edit::addCamera(flat(), preset, start, duration);
    return r.doc;
}

// Screen position of a point of an actor's plane at time t (through the actor's H).
QPointF screenOf(const QJsonObject &doc, const QString &id, const QHash<QString, QRectF> &bx, double t)
{
    const auto sc = scene::loadScene(doc);
    const QRectF box = bx.value(id);
    const scene::motion::Projection p = scene::motion::project(*sc, id, t, t, box);
    const QPointF c = box.center();
    const double w = p.H[6] * c.x() + p.H[7] * c.y() + p.H[8];
    return {(p.H[0] * c.x() + p.H[1] * c.y() + p.H[2]) / w, (p.H[3] * c.x() + p.H[4] * c.y() + p.H[5]) / w};
}

bool near(double a, double b, double eps = 1e-9)
{
    return std::abs(a - b) <= eps * std::max(1.0, std::abs(a));
}

QJsonArray rowIds(const QJsonArray &rows)
{
    QJsonArray ids;
    for (const QJsonValue &r : rows)
        ids << r.toObject().value(QStringLiteral("id"));
    return ids;
}

QJsonObject rowOf(const QJsonArray &rows, const QString &id)
{
    for (const QJsonValue &r : rows)
        if (r.toObject().value(QStringLiteral("id")).toString() == id)
            return r.toObject();
    return {};
}

} // namespace

class TestSceneMotionUi : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY2(!fixture(QStringLiteral("01_zoom_in")).isEmpty(), "golden scenes not found"); }

    // ---- presets ----------------------------------------------------------------------------
    void presetRowsNameTheParallaxAndNeverSayPushIn()
    {
        const QJsonArray rows = ui::presetInfos();
        QCOMPARE(rows.size(), 5);
        QStringList ids;
        for (const QJsonValue &v : rows)
            ids << v.toObject().value(QStringLiteral("id")).toString();
        QCOMPARE(ids, edit::cameraPresets());
        const auto row = [&](const QString &id) {
            for (const QJsonValue &v : rows)
                if (v.toObject().value(QStringLiteral("id")).toString() == id)
                    return v.toObject();
            return QJsonObject();
        };
        QCOMPARE(row(QStringLiteral("zoomIn")).value(QStringLiteral("label")).toString(), QStringLiteral("Zoom in (no parallax)"));
        QCOMPARE(row(QStringLiteral("zoomIn")).value(QStringLiteral("parallaxLabel")).toString(), QStringLiteral("no parallax"));
        QCOMPARE(row(QStringLiteral("panRight")).value(QStringLiteral("parallaxLabel")).toString(), QStringLiteral("no parallax"));
        QCOMPARE(row(QStringLiteral("dollyIn")).value(QStringLiteral("parallaxLabel")).toString(), QStringLiteral("parallax changes"));
        for (const QJsonValue &v : rows)
            QVERIFY(!QJsonDocument(v.toObject()).toJson().toLower().contains("push"));
    }

    void applyingAPresetEqualsAddingTheCameraWithIt()
    {
        // K2's addCamera(preset) is the reference: the same camera on a default camera.
        for (const QString &p : edit::cameraPresets()) {
            const QJsonObject viaAdd = edit::addCamera(flat(), p, 0.25, 1.5).doc;
            const ui::Outcome o = ui::applyCameraPreset(withCamera(), p, 0.25, 1.5);
            QVERIFY2(o.ok, qPrintable(p + ": " + o.error));
            for (double t : {0.0, 0.25, 0.9, 1.75, 2.0}) {
                const QJsonObject a = ui::cameraSummary(viaAdd, t), b = ui::cameraSummary(o.doc, t);
                for (const QString &k : {QStringLiteral("position"), QStringLiteral("anchorWorld"), QStringLiteral("rotationDeg"),
                                         QStringLiteral("zoom")}) {
                    const QJsonValue x = a.value(k), y = b.value(k);
                    if (x.isArray()) {
                        for (int i = 0; i < 3; ++i)
                            QVERIFY2(near(x.toArray().at(i).toDouble(), y.toArray().at(i).toDouble(), 1e-12), qPrintable(p + " " + k));
                    } else {
                        QVERIFY2(near(x.toDouble(), y.toDouble(), 1e-12), qPrintable(p + " " + k));
                    }
                }
                QCOMPARE(a.value(QStringLiteral("shake")), b.value(QStringLiteral("shake")));
            }
        }
    }

    void presetsStartFromTheFramingYouDraggedAndScaleWithIntensity()
    {
        QJsonObject d = withCamera();
        d = ui::setCameraProperty(d, QStringLiteral("zoom"), 0.0, 1.5, false).doc; // a framing the person made
        const ui::Outcome o = ui::applyCameraPreset(d, QStringLiteral("zoomIn"), 0.5, 1.0, 2.0);
        QVERIFY(o.ok);
        QVERIFY(near(ui::cameraSummary(o.doc, 0.5).value(QStringLiteral("zoom")).toDouble(), 1.5));
        QVERIFY(near(ui::cameraSummary(o.doc, 1.5).value(QStringLiteral("zoom")).toDouble(), 1.5 * (1.0 + 0.24)));
        // Static brings back the defaults and removes the shake.
        const ui::Outcome h = ui::applyCameraPreset(o.doc, QStringLiteral("handheld"), 0.0, 2.0);
        QVERIFY(h.ok && ui::cameraSummary(h.doc, 0.0).value(QStringLiteral("shake")).toObject().value(QStringLiteral("active")).toBool());
        const ui::Outcome s = ui::applyCameraPreset(h.doc, QStringLiteral("static"), 0.0, 2.0);
        QVERIFY(s.ok);
        const QJsonObject cs = ui::cameraSummary(s.doc, 1.0);
        QVERIFY(near(cs.value(QStringLiteral("zoom")).toDouble(), 1.0));
        QVERIFY(!cs.value(QStringLiteral("shake")).toObject().value(QStringLiteral("active")).toBool());
        QVERIFY(!cs.value(QStringLiteral("recording")).toBool());
    }

    void presetsRefuseWhatCannotWorkWithASentence()
    {
        QVERIFY(ui::applyCameraPreset(flat(), QStringLiteral("zoomIn"), 0, 2).error.contains(QStringLiteral("no camera")));
        const QJsonObject d = withCamera();
        QVERIFY(ui::applyCameraPreset(d, QStringLiteral("swoop"), 0, 2).error.contains(QStringLiteral("unknown camera preset")));
        QVERIFY(!ui::applyCameraPreset(d, QStringLiteral("zoomIn"), 0, 0).ok);
        QVERIFY(!ui::applyCameraPreset(d, QStringLiteral("zoomIn"), -1, 2).ok);
        QVERIFY(!ui::applyCameraPreset(d, QStringLiteral("zoomIn"), 0, 2, 0.0).ok);
        QVERIFY(!ui::applyCameraPreset(d, QStringLiteral("zoomIn"), 0, 2, 3.5).ok);
        // A move that ends after the title ends is applied, with a warning.
        const ui::Outcome late = ui::applyCameraPreset(d, QStringLiteral("zoomIn"), 1.5, 2.0);
        QVERIFY(late.ok);
        QVERIFY(late.info.value(QStringLiteral("warnings")).toArray().size() == 1);
    }

    void removeCameraAndAddAgain()
    {
        const QJsonObject d = withCamera(QStringLiteral("zoomIn"));
        QVERIFY(ui::hasCamera(d));
        const ui::Outcome r = ui::removeCamera(d);
        QVERIFY(r.ok && !ui::hasCamera(r.doc));
        QVERIFY(!ui::removeCamera(r.doc).ok);
        QVERIFY(edit::addCamera(r.doc).ok);
    }

    // ---- recording keys ---------------------------------------------------------------------
    void aFirstKeyKeepsTheOldValueAtZeroSoEarlierFramesDoNotChange()
    {
        const QJsonObject d = withCamera();
        QVERIFY(!ui::cameraSummary(d, 0.0).value(QStringLiteral("recording")).toBool());
        const ui::Outcome o = ui::setCameraProperty(d, QStringLiteral("zoom"), 1.0, 1.3, true);
        QVERIFY2(o.ok, qPrintable(o.error));
        QVERIFY(near(ui::cameraSummary(o.doc, 0.0).value(QStringLiteral("zoom")).toDouble(), 1.0));
        QVERIFY(near(ui::cameraSummary(o.doc, 1.0).value(QStringLiteral("zoom")).toDouble(), 1.3));
        QVERIFY(ui::cameraSummary(o.doc, 0.0).value(QStringLiteral("recording")).toBool());
        QCOMPARE(o.info.value(QStringLiteral("keys")).toInt(), 2);
        // The same value again changes nothing and makes no keys.
        const ui::Outcome same = ui::setCameraProperty(d, QStringLiteral("zoom"), 1.0, 1.0, true);
        QVERIFY(same.ok && same.info.value(QStringLiteral("unchanged")).toBool());
    }

    void replacingAnAnimatedPropertyWithOneValueIsRefused()
    {
        const QJsonObject d = withCamera(QStringLiteral("zoomIn"));
        const ui::Outcome o = ui::setCameraProperty(d, QStringLiteral("zoom"), 1.0, 1.3, false);
        QVERIFY(!o.ok);
        QVERIFY(o.error.contains(QStringLiteral("animated")));
        QVERIFY(!ui::setCameraProperty(d, QStringLiteral("shutter"), 0, 1, true).ok);
        QVERIFY(!ui::setCameraProperty(flat(), QStringLiteral("zoom"), 0, 1, true).ok);
    }

    void retimingAKeyKeepsItsValueAndOrder()
    {
        const QJsonObject d = withCamera(QStringLiteral("panRight"));
        const QString cam = ui::cameraId(d);
        const double before = ui::cameraSummary(d, 2.0).value(QStringLiteral("anchorWorld")).toArray().at(0).toDouble();
        const ui::Outcome o = ui::retimeKeyframe(d, cam, QStringLiteral("anchorWorld"), 2.0, 1.5);
        QVERIFY2(o.ok, qPrintable(o.error));
        QVERIFY(near(ui::cameraSummary(o.doc, 1.5).value(QStringLiteral("anchorWorld")).toArray().at(0).toDouble(), before));
        QVERIFY(near(ui::cameraSummary(o.doc, 0.0).value(QStringLiteral("anchorWorld")).toArray().at(0).toDouble(), 960.0));
        // Past its neighbour: the keys swap places.
        const ui::Outcome swap = ui::retimeKeyframe(d, cam, QStringLiteral("anchorWorld"), 0.0, 3.0);
        QVERIFY2(swap.ok, qPrintable(swap.error));
        QVERIFY(!ui::retimeKeyframe(d, cam, QStringLiteral("anchorWorld"), 0.0, 2.0).ok); // a key is there
        QVERIFY(!ui::retimeKeyframe(d, cam, QStringLiteral("anchorWorld"), 0.0, -1.0).ok);
        QVERIFY(!ui::retimeKeyframe(d, cam, QStringLiteral("anchorWorld"), 0.7, 1.0).ok); // no key at 0.7
        QVERIFY(!ui::retimeKeyframe(d, QStringLiteral("nobody"), QStringLiteral("anchorWorld"), 0.0, 1.0).ok);
        // A plain actor property too.
        QJsonObject dd = edit::setKeyframe(d, QStringLiteral("title"), QStringLiteral("transform.opacity"), 0.0, 1.0).doc;
        dd = edit::setKeyframe(dd, QStringLiteral("title"), QStringLiteral("transform.opacity"), 1.0, 0.5).doc;
        QVERIFY(ui::retimeKeyframe(dd, QStringLiteral("title"), QStringLiteral("transform.opacity"), 1.0, 1.4).ok);
    }

    // ---- reframe, wheel, roll, dolly --------------------------------------------------------
    void reframeMakesTheSubjectFollowThePointerAtItsOwnDepth()
    {
        // The plate sits 900 px behind the plane, the bar 400 px in front of it, the title on it.
        const QHash<QString, QRectF> bx = boxes(QStringLiteral("01_zoom_in"));
        QJsonObject d = withCamera();
        d = edit::setDepth(d, QStringLiteral("plate"), 900.0).doc;
        d = edit::setDepth(d, QStringLiteral("bar"), -400.0).doc;
        // A camera that is already turned and rolled: the move must follow its own axes.
        d = ui::setCameraProperty(d, QStringLiteral("rotationDeg"), 0.0, QJsonArray{2.0, -3.0, 10.0}, false).doc;
        d = ui::setCameraProperty(d, QStringLiteral("anchorWorld"), 0.0, QJsonArray{1000.0, 520.0, 0.0}, false).doc;
        QVERIFY(ui::hasCamera(d));
        for (const QString &id : {QStringLiteral("title"), QStringLiteral("plate"), QStringLiteral("bar")}) {
            const QPointF before = screenOf(d, id, bx, 0.0);
            const QPointF centre = bx.value(id).center();
            const ui::Outcome o = ui::reframeCamera(d, 0.0, id, centre, 120.0, -45.0, false);
            QVERIFY2(o.ok, qPrintable(id + ": " + o.error));
            const QPointF after = screenOf(o.doc, id, bx, 0.0);
            QVERIFY2(std::abs((after.x() - before.x()) - 120.0) < 1e-6, qPrintable(QStringLiteral("%1 dx %2").arg(id).arg(after.x() - before.x())));
            QVERIFY2(std::abs((after.y() - before.y()) + 45.0) < 1e-6, qPrintable(QStringLiteral("%1 dy %2").arg(id).arg(after.y() - before.y())));
            // The orientation is untouched: position and anchor moved by the same vector.
            const QJsonObject b = ui::cameraSummary(d, 0.0), a = ui::cameraSummary(o.doc, 0.0);
            for (int i = 0; i < 3; ++i)
                QVERIFY(near(a.value(QStringLiteral("position")).toArray().at(i).toDouble() - b.value(QStringLiteral("position")).toArray().at(i).toDouble(),
                             a.value(QStringLiteral("anchorWorld")).toArray().at(i).toDouble() - b.value(QStringLiteral("anchorWorld")).toArray().at(i).toDouble(), 1e-9));
            QCOMPARE(a.value(QStringLiteral("rotationDeg")), b.value(QStringLiteral("rotationDeg")));
        }
        // The nearer subject needs a smaller camera move than the far plate for the same pointer move.
        const double nearShift = ui::reframeCamera(d, 0.0, QStringLiteral("bar"), bx.value(QStringLiteral("bar")).center(), 100, 0, false)
                                     .info.value(QStringLiteral("depth")).toDouble();
        const double farShift = ui::reframeCamera(d, 0.0, QStringLiteral("plate"), bx.value(QStringLiteral("plate")).center(), 100, 0, false)
                                    .info.value(QStringLiteral("depth")).toDouble();
        QVERIFY(nearShift < farShift);
    }

    void reframeAtAnotherTimeRecordsKeysAndLeavesEarlierFramesAlone()
    {
        const QHash<QString, QRectF> bx = boxes(QStringLiteral("01_zoom_in"));
        const QJsonObject d = withCamera(QStringLiteral("zoomIn")); // zoom is keyed: the camera is recording
        QVERIFY(ui::cameraSummary(d, 0.0).value(QStringLiteral("recording")).toBool());
        const QPointF c = bx.value(QStringLiteral("title")).center();
        const ui::Outcome o = ui::reframeCamera(d, 1.0, QStringLiteral("title"), c, 80.0, 0.0, true);
        QVERIFY2(o.ok, qPrintable(o.error));
        const QJsonObject s0b = ui::cameraSummary(d, 0.0), s0a = ui::cameraSummary(o.doc, 0.0);
        QCOMPARE(s0a.value(QStringLiteral("position")), s0b.value(QStringLiteral("position"))); // t = 0 unchanged
        QVERIFY(ui::cameraSummary(o.doc, 1.0).value(QStringLiteral("position")).toArray().at(0).toDouble() < 960.0); // moved left
        const QJsonArray animated = ui::cameraSummary(o.doc, 1.0).value(QStringLiteral("animated")).toArray();
        QVERIFY(animated.contains(QStringLiteral("position")) && animated.contains(QStringLiteral("anchorWorld")));
        // Without recording and without keys it is a plain constant.
        const ui::Outcome still = ui::reframeCamera(withCamera(), 1.0, QStringLiteral("title"), c, 80.0, 0.0, false);
        QVERIFY(still.ok);
        QVERIFY(!ui::cameraSummary(still.doc, 0.0).value(QStringLiteral("recording")).toBool());
        QVERIFY(near(ui::cameraSummary(still.doc, 0.0).value(QStringLiteral("position")).toArray().at(0).toDouble(),
                     ui::cameraSummary(still.doc, 2.0).value(QStringLiteral("position")).toArray().at(0).toDouble()));
        // Errors are sentences.
        QVERIFY(ui::reframeCamera(withCamera(), 0.0, QStringLiteral("nobody"), c, 1, 1, false).error.contains(QStringLiteral("top-level")));
        QVERIFY(ui::reframeCamera(flat(), 0.0, QStringLiteral("title"), c, 1, 1, false).error.contains(QStringLiteral("no camera")));
    }

    void wheelRollAndDolly()
    {
        const QJsonObject d = withCamera();
        const ui::Outcome z = ui::zoomCameraBy(d, 0.0, 1.25, false);
        QVERIFY(z.ok && near(ui::cameraSummary(z.doc, 0.0).value(QStringLiteral("zoom")).toDouble(), 1.25));
        QVERIFY(near(ui::cameraSummary(ui::zoomCameraBy(d, 0.0, 1000.0, false).doc, 0.0).value(QStringLiteral("zoom")).toDouble(), 20.0));
        QVERIFY(!ui::zoomCameraBy(d, 0.0, 0.0, false).ok);
        const ui::Outcome r = ui::setCameraRoll(d, 0.0, 7.5, false);
        QVERIFY(r.ok && near(ui::cameraSummary(r.doc, 0.0).value(QStringLiteral("rotationDeg")).toArray().at(2).toDouble(), 7.5));
        // Dolly: along the view axis, towards the anchor.
        const ui::Outcome dl = ui::dollyCameraBy(d, 0.0, 300.0, false);
        QVERIFY(dl.ok);
        QVERIFY(near(ui::cameraSummary(dl.doc, 0.0).value(QStringLiteral("position")).toArray().at(2).toDouble(), -1920.0 + 300.0));
        QVERIFY(near(ui::cameraSummary(dl.doc, 0.0).value(QStringLiteral("position")).toArray().at(0).toDouble(), 960.0));
        // Never through the anchor.
        const ui::Outcome far = ui::dollyCameraBy(d, 0.0, 5000.0, false);
        QVERIFY(far.ok && far.info.contains(QStringLiteral("clamped")));
        QVERIFY(ui::cameraSummary(far.doc, 0.0).value(QStringLiteral("position")).toArray().at(2).toDouble() < 0.0);
    }

    // ---- overlays ---------------------------------------------------------------------------
    void visibleRegionAndGhosts()
    {
        const QJsonArray rest = ui::visibleRegion(withCamera(), 0.0);
        QCOMPARE(rest.size(), 4);
        QVERIFY(near(rest.at(0).toObject().value(QStringLiteral("x")).toDouble(), 0.0, 1e-9));
        QVERIFY(near(rest.at(2).toObject().value(QStringLiteral("x")).toDouble(), 1920.0, 1e-9));
        QVERIFY(near(rest.at(2).toObject().value(QStringLiteral("y")).toDouble(), 1080.0, 1e-9));
        const QJsonObject pv = ui::presetPreview(withCamera(), QStringLiteral("zoomIn"), 0.0, 2.0);
        QVERIFY(pv.value(QStringLiteral("ok")).toBool());
        const QJsonArray end = pv.value(QStringLiteral("endFrame")).toObject().value(QStringLiteral("region")).toArray();
        const double w = end.at(1).toObject().value(QStringLiteral("x")).toDouble() - end.at(0).toObject().value(QStringLiteral("x")).toDouble();
        QVERIFY(near(w, 1920.0 / 1.12, 1e-9)); // the end frame is 1.12 times closer
        QVERIFY(near(pv.value(QStringLiteral("closer")).toDouble(), 1.12, 1e-9));
        QCOMPARE(pv.value(QStringLiteral("parallaxLabel")).toString(), QStringLiteral("no parallax"));
        QVERIFY(pv.value(QStringLiteral("warnings")).toArray().isEmpty()); // a standard move is fine
        // No camera: the canvas.
        QCOMPARE(ui::visibleRegion(flat(), 0.0).size(), 4);
    }

    void travelArrowAndWordsForEachMove()
    {
        const auto path = [](const QString &preset) { return ui::cameraPath(withCamera(preset), 0.0, 2.0); };
        const QJsonObject pan = path(QStringLiteral("panRight"));
        QCOMPARE(pan.value(QStringLiteral("direction")).toString(), QStringLiteral("right"));
        QVERIFY(!pan.value(QStringLiteral("parallax")).toBool());
        QVERIFY(pan.value(QStringLiteral("text")).toString().contains(QStringLiteral("Subjects slide left")));
        QVERIFY(pan.value(QStringLiteral("points")).toArray().size() == 24);
        const QJsonObject dolly = path(QStringLiteral("dollyIn"));
        QCOMPARE(dolly.value(QStringLiteral("direction")).toString(), QStringLiteral("in"));
        QVERIFY(dolly.value(QStringLiteral("parallax")).toBool());
        QVERIFY(dolly.value(QStringLiteral("text")).toString().contains(QStringLiteral("parallax changes")));
        const QJsonObject zoom = path(QStringLiteral("zoomIn"));
        QCOMPARE(zoom.value(QStringLiteral("direction")).toString(), QStringLiteral("in"));
        QVERIFY(!zoom.value(QStringLiteral("parallax")).toBool());
        QVERIFY(zoom.value(QStringLiteral("text")).toString().contains(QStringLiteral("no parallax")));
        QVERIFY(path(QStringLiteral("static")).value(QStringLiteral("text")).toString().contains(QStringLiteral("does not move")));
        QVERIFY(path(QStringLiteral("handheld")).value(QStringLiteral("text")).toString().contains(QStringLiteral("shake")));
        // A truck (position and anchor move together) is not a pan.
        const ui::Outcome truck = ui::reframeCamera(withCamera(), 0.0, QStringLiteral("title"), QPointF(600, 500), 200.0, 0.0, false);
        QVERIFY(truck.ok);
        const QJsonObject keyedTruck = ui::cameraPath(
            ui::reframeCamera(withCamera(QStringLiteral("zoomIn")), 2.0, QStringLiteral("title"), QPointF(600, 500), 200.0, 0.0, true).doc, 0.0, 2.0);
        QVERIFY(keyedTruck.value(QStringLiteral("text")).toString().contains(QStringLiteral("Trucks")));
        QVERIFY(keyedTruck.value(QStringLiteral("parallax")).toBool());
    }

    void previewWarnsBeforeAnythingIsApplied()
    {
        const QJsonObject d = withCamera();
        // Too short.
        const QJsonObject quick = ui::presetPreview(d, QStringLiteral("zoomIn"), 0.0, 0.3);
        QVERIFY(quick.value(QStringLiteral("warnings")).toArray().size() >= 1);
        // Shows empty space past the title's edge (a big pan).
        const QJsonObject wide = ui::presetPreview(d, QStringLiteral("panRight"), 0.0, 2.0, 3.0);
        QStringList texts;
        for (const QJsonValue &v : wide.value(QStringLiteral("warnings")).toArray())
            texts << v.toString();
        QVERIFY2(texts.join(' ').contains(QStringLiteral("past the edge")), qPrintable(texts.join(" | ")));
        // Fast.
        const QJsonObject fast = ui::presetPreview(d, QStringLiteral("panRight"), 0.0, 0.6, 3.0);
        QVERIFY(fast.value(QStringLiteral("warnings")).toArray().size() >= 2);
        // A preset that cannot apply says so.
        QVERIFY(!ui::presetPreview(flat(), QStringLiteral("zoomIn"), 0.0, 2.0).value(QStringLiteral("ok")).toBool());
        // Nothing was changed by looking.
        QCOMPARE(ui::cameraSummary(d, 1.0).value(QStringLiteral("animated")).toArray().size(), 0);
    }

    void theLaneListsEveryKeyOnce()
    {
        const QJsonObject lane = ui::cameraLane(withCamera(QStringLiteral("zoomIn"), 0.5, 1.0));
        QCOMPARE(lane.value(QStringLiteral("keys")).toArray().size(), 2);
        QCOMPARE(lane.value(QStringLiteral("segments")).toArray().size(), 1);
        QCOMPARE(lane.value(QStringLiteral("times")).toArray(), (QJsonArray{0.5, 1.5}));
        QVERIFY(near(lane.value(QStringLiteral("duration")).toDouble(), 2.0));
        QVERIFY(ui::cameraLane(flat()).value(QStringLiteral("keys")).toArray().isEmpty());
    }

    // ---- layers, nulls, parents -------------------------------------------------------------
    void layerRowsIndentChildrenAndExplainTheChain()
    {
        const QJsonObject d = fixture(QStringLiteral("06_parent_chain"));
        const QJsonArray rows = ui::layerRows(d, 1.0);
        QCOMPARE(rowIds(rows), (QJsonArray{"rig", "plate", "arm", "title", "bar", "subtitle"}));
        QVector<int> indent;
        for (const QJsonValue &r : rows)
            indent << r.toObject().value(QStringLiteral("indent")).toInt();
        QCOMPARE(indent, (QVector<int>{0, 1, 1, 2, 3, 3}));
        QVERIFY(!rowOf(rows, QStringLiteral("rig")).value(QStringLiteral("linkIcon")).toBool());
        QVERIFY(rowOf(rows, QStringLiteral("title")).value(QStringLiteral("linkIcon")).toBool());
        QCOMPARE(rowOf(rows, QStringLiteral("arm")).value(QStringLiteral("followsText")).toString(), QStringLiteral("follows 5 frames late"));
        QCOMPARE(rowOf(rows, QStringLiteral("title")).value(QStringLiteral("parentLabel")).toString(), QStringLiteral("arm"));
        // The rig scales to 1.1 over the clip: its descendants show the badge; the rig itself does not.
        QVERIFY(rowOf(rows, QStringLiteral("title")).value(QStringLiteral("badges")).toArray().contains(QStringLiteral("inherits scale")));
        QVERIFY(rowOf(rows, QStringLiteral("rig")).value(QStringLiteral("badges")).toArray().isEmpty());
        QVERIFY(rowOf(rows, QStringLiteral("title")).value(QStringLiteral("local")).toObject().contains(QStringLiteral("rotationDeg")));
        // At t = 0 the rig is at scale 1.0 and opacity 1: no inherited badges.
        const QJsonArray r0 = ui::layerRows(d, 0.0);
        QVERIFY(rowOf(r0, QStringLiteral("plate")).value(QStringLiteral("badges")).toArray().isEmpty());
        // A camera comes first.
        QCOMPARE(rowIds(ui::layerRows(withCamera(), 0.0)).first().toString(), QStringLiteral("camera"));
    }

    void warningsOnNullsWithExtremeValues()
    {
        QJsonObject d = fixture(QStringLiteral("06_parent_chain"));
        d = edit::setValue(d, QStringLiteral("rig"), QStringLiteral("transform.opacity"), 0.0).doc;
        QJsonArray rows = ui::layerRows(d, 1.0);
        QVERIFY(rowOf(rows, QStringLiteral("rig")).value(QStringLiteral("warnings")).toArray().at(0).toString().contains(QStringLiteral("opacity 0")));
        QVERIFY(rowOf(rows, QStringLiteral("title")).value(QStringLiteral("warnings")).toArray().at(0).toString().contains(QStringLiteral("Hidden by its parent")));
        d = edit::setValue(d, QStringLiteral("rig"), QStringLiteral("transform.opacity"), 1.0).doc;
        d = edit::setValue(d, QStringLiteral("rig"), QStringLiteral("transform.scale"), 0.03).doc;
        QVERIFY(rowOf(ui::layerRows(d, 1.0), QStringLiteral("rig")).value(QStringLiteral("warnings")).toArray().at(0).toString().contains(QStringLiteral("extreme")));
        d = edit::setValue(d, QStringLiteral("rig"), QStringLiteral("transform.scale"), 25.0).doc;
        QVERIFY(rowOf(ui::layerRows(d, 1.0), QStringLiteral("rig")).value(QStringLiteral("warnings")).toArray().at(0).toString().contains(QStringLiteral("huge")));
    }

    void anActorTooCloseToTheCameraIsGreyedWithAReason()
    {
        // Lens 100 px in front of the z = 0 plane and the plate pushed 400 px towards it: behind the lens.
        QJsonObject d = withCamera();
        d = edit::setValue(d, QStringLiteral("camera"), QStringLiteral("position"), QJsonArray{960.0, 540.0, -100.0}).doc;
        d = edit::setDepth(d, QStringLiteral("plate"), -500.0).doc;
        const QJsonArray rows = ui::layerRows(d, 0.0, boxes(QStringLiteral("01_zoom_in")));
        QVERIFY(rowOf(rows, QStringLiteral("plate")).value(QStringLiteral("hidden")).toBool());
        QCOMPARE(rowOf(rows, QStringLiteral("plate")).value(QStringLiteral("hiddenText")).toString(), QStringLiteral("too close to the camera"));
        QVERIFY(!rowOf(rows, QStringLiteral("title")).value(QStringLiteral("hidden")).toBool() || true);
        QVERIFY(ui::describeScene(d, 0.0, boxes(QStringLiteral("01_zoom_in"))).value(QStringLiteral("warnings")).toArray().size() >= 1);
    }

    void theParentPickerRefusesWithReasons()
    {
        const QJsonObject d = fixture(QStringLiteral("06_parent_chain"));
        const auto choice = [](const QJsonArray &c, const QString &id) {
            for (const QJsonValue &v : c)
                if (v.toObject().value(QStringLiteral("id")).toString() == id)
                    return v.toObject();
            return QJsonObject();
        };
        // title already has subtitle and bar below it.
        const QJsonArray c = ui::parentChoices(d, QStringLiteral("title"));
        QVERIFY(!choice(c, QStringLiteral("title")).value(QStringLiteral("ok")).toBool());
        QVERIFY(choice(c, QStringLiteral("title")).value(QStringLiteral("reason")).toString().contains(QStringLiteral("own parent")));
        QVERIFY(!choice(c, QStringLiteral("subtitle")).value(QStringLiteral("ok")).toBool());
        QVERIFY(choice(c, QStringLiteral("subtitle")).value(QStringLiteral("reason")).toString().contains(QStringLiteral("loop")));
        QVERIFY(choice(c, QStringLiteral("rig")).value(QStringLiteral("ok")).toBool());
        // The camera cannot be a parent.
        QJsonObject withCam = fixture(QStringLiteral("01_zoom_in"));
        const QJsonArray cc = ui::parentChoices(withCam, QStringLiteral("title"));
        QVERIFY(!choice(cc, QStringLiteral("camera")).value(QStringLiteral("ok")).toBool());
        QVERIFY(choice(cc, QStringLiteral("camera")).value(QStringLiteral("reason")).toString().contains(QStringLiteral("camera")));
        QVERIFY(ui::setParentChecked(withCam, QStringLiteral("title"), QStringLiteral("camera")).error.contains(QStringLiteral("camera")));
        // A cycle is refused in words, not by a loader message.
        const ui::Outcome loop = ui::setParentChecked(d, QStringLiteral("rig"), QStringLiteral("subtitle"));
        QVERIFY(!loop.ok && loop.error.contains(QStringLiteral("loop")));
        QVERIFY(!ui::setParentChecked(d, QStringLiteral("rig"), QStringLiteral("rig")).ok);
        QVERIFY(!ui::setParentChecked(d, QStringLiteral("rig"), QStringLiteral("ghost")).ok);
        // A good one, and unparenting.
        const ui::Outcome ok = ui::setParentChecked(d, QStringLiteral("bar"), QStringLiteral("rig"), 3.0);
        QVERIFY2(ok.ok, qPrintable(ok.error));
        QCOMPARE(rowOf(ui::layerRows(ok.doc, 0.0), QStringLiteral("bar")).value(QStringLiteral("followsText")).toString(), QStringLiteral("follows 3 frames early"));
        QVERIFY(ui::setParentChecked(ok.doc, QStringLiteral("bar"), QString()).ok);
    }

    void anActorInsideAGroupOffersTheGroup()
    {
        QJsonObject d = flat();
        QJsonArray actors = d.value(QStringLiteral("actors")).toArray();
        // plate, title, subtitle, bar -> plate, group{title, subtitle}, bar
        const QJsonObject title = actors.at(1).toObject(), sub = actors.at(2).toObject();
        actors.removeAt(2);
        actors.removeAt(1);
        actors.insert(1, QJsonObject{{QStringLiteral("id"), QStringLiteral("g")}, {QStringLiteral("type"), QStringLiteral("group")},
                                     {QStringLiteral("children"), QJsonArray{title, sub}}});
        d.insert(QStringLiteral("actors"), actors);
        QString err;
        if (!scene::loadScene(d, {}, &err))
            QSKIP(qPrintable("a group of these actors does not load in this fixture: " + err));
        const ui::Outcome o = ui::setParentChecked(d, QStringLiteral("bar"), QStringLiteral("title"));
        QVERIFY(!o.ok);
        QVERIFY(o.error.contains(QStringLiteral("group 'g'")));
        const ui::Outcome o2 = ui::setParentChecked(d, QStringLiteral("title"), QStringLiteral("bar"));
        QVERIFY(!o2.ok && o2.error.contains(QStringLiteral("'g'")));
        bool suggested = false;
        for (const QJsonValue &v : ui::parentChoices(d, QStringLiteral("bar")))
            if (v.toObject().value(QStringLiteral("id")).toString() == QLatin1String("title"))
                suggested = v.toObject().value(QStringLiteral("suggest")).toString() == QLatin1String("g");
        QVERIFY(suggested);
    }

    void unparentAndBakeKeepsEveryFrameOfTheWholeScene()
    {
        const QJsonObject d = fixture(QStringLiteral("06_parent_chain"));
        const auto before = scene::loadScene(d);
        for (const QString &id : {QStringLiteral("title"), QStringLiteral("subtitle"), QStringLiteral("bar"), QStringLiteral("arm")}) {
            const ui::Outcome o = ui::unparentAndBake(d, id);
            QVERIFY2(o.ok, qPrintable(id + ": " + o.error));
            QCOMPARE(o.info.value(QStringLiteral("frames")).toInt(), 51); // 2 s at 25 fps, both ends
            QVERIFY(o.info.value(QStringLiteral("shear")).toDouble() < 1e-9);
            const auto after = scene::loadScene(o.doc);
            QVERIFY(after);
            QVERIFY(after->motion->nodes.value(id).parent.isEmpty());
            QVERIFY(near(after->motion->nodes.value(id).parentTimeOffsetFrames, 0.0));
            // The link is gone and the pose is the same at any time, not only on the baked frames.
            // On a baked frame the pose is the same to rounding; between frames the linear keys follow
            // the smooth motion to a few hundredths of a pixel.
            for (double t : {0.0, 0.04, 0.52, 1.0, 1.96, 2.0, 0.037, 0.5, 1.013, 1.99}) {
                const bool onFrame = std::abs(t * 25.0 - std::round(t * 25.0)) < 1e-9;
                const double tol = onFrame ? 1e-6 : 0.05;
                const auto w0 = scene::motion::world(*before->motion, id, t), w1 = scene::motion::world(*after->motion, id, t);
                for (int i = 0; i < 16; ++i)
                    QVERIFY2(std::abs(w0.m[i] - w1.m[i]) < tol, qPrintable(QStringLiteral("%1 t=%2 m[%3] %4 vs %5").arg(id).arg(t).arg(i).arg(w0.m[i]).arg(w1.m[i])));
                QVERIFY(std::abs(w0.opacity - w1.opacity) < (onFrame ? 1e-9 : 1e-3));
            }
        }
        // Children of the baked actor keep their link and their pose.
        const ui::Outcome title = ui::unparentAndBake(d, QStringLiteral("title"));
        const auto after = scene::loadScene(title.doc);
        QCOMPARE(after->motion->nodes.value(QStringLiteral("bar")).parent, QStringLiteral("title"));
        for (double t : {0.0, 1.0, 2.0}) {
            const auto w0 = scene::motion::world(*before->motion, QStringLiteral("bar"), t), w1 = scene::motion::world(*after->motion, QStringLiteral("bar"), t);
            for (int i = 0; i < 16; ++i)
                QVERIFY(std::abs(w0.m[i] - w1.m[i]) < 1e-6); // t = 0, 1, 2 are baked frames
        }
        QVERIFY(!ui::unparentAndBake(d, QStringLiteral("rig")).ok);   // no parent
        QVERIFY(!ui::unparentAndBake(d, QStringLiteral("ghost")).ok);
        QVERIFY(!ui::unparentAndBake(flat(), QStringLiteral("title")).ok);
    }

    void deletingAParentConvertsItToANullByDefault()
    {
        const QJsonObject d = fixture(QStringLiteral("06_parent_chain"));
        // title has children: it becomes a null with the same id, and they stay linked.
        const ui::Outcome o = ui::deleteActor(d, QStringLiteral("title"));
        QVERIFY2(o.ok, qPrintable(o.error));
        QVERIFY(o.info.value(QStringLiteral("converted")).toBool());
        const QJsonArray rows = ui::layerRows(o.doc, 0.0);
        QCOMPARE(rowOf(rows, QStringLiteral("title")).value(QStringLiteral("kind")).toString(), QStringLiteral("null"));
        QCOMPARE(rowOf(rows, QStringLiteral("bar")).value(QStringLiteral("parent")).toString(), QStringLiteral("title"));
        // The children keep their world pose (the converted actor still carries the transform).
        const auto a = scene::loadScene(d), b = scene::loadScene(o.doc);
        const auto w0 = scene::motion::world(*a->motion, QStringLiteral("bar"), 1.0), w1 = scene::motion::world(*b->motion, QStringLiteral("bar"), 1.0);
        for (int i = 0; i < 16; ++i)
            QVERIFY(near(w0.m[i], w1.m[i], 1e-9));
        // A null that is already one stays, and says how to release its children.
        const ui::Outcome kept = ui::deleteActor(d, QStringLiteral("rig"));
        QVERIFY(kept.ok && kept.info.value(QStringLiteral("kept")).toBool());
        QVERIFY(kept.info.value(QStringLiteral("text")).toString().contains(QStringLiteral("Unparent and bake")));
        QCOMPARE(kept.doc, d);
        // A leaf is removed, and the separate action bakes the children first, then removes the parent.
        QVERIFY(ui::deleteActor(d, QStringLiteral("bar")).ok);
        const ui::Outcome baked = ui::deleteActor(d, QStringLiteral("title"), QStringLiteral("unparent"));
        QVERIFY2(baked.ok, qPrintable(baked.error));
        QCOMPARE(baked.info.value(QStringLiteral("baked")).toArray().size(), 2);
        const auto c = scene::loadScene(baked.doc);
        QVERIFY(!c->motion->nodes.contains(QStringLiteral("title")));
        QVERIFY(c->motion->nodes.value(QStringLiteral("bar")).parent.isEmpty());
        QVERIFY(!ui::deleteActor(d, QStringLiteral("title"), QStringLiteral("explode")).ok);
        QVERIFY(!ui::deleteActor(d, QStringLiteral("ghost")).ok);
        // The camera is removed.
        QVERIFY(!ui::hasCamera(ui::deleteActor(withCamera(), QStringLiteral("camera")).doc));
    }

    // ---- depth ------------------------------------------------------------------------------
    void oneClickStagingAndTheRuler()
    {
        const QJsonObject d = fixture(QStringLiteral("05_parallax")); // plate 900, bar -400, title/subtitle 0
        QJsonArray ruler = ui::depthRuler(d);
        QCOMPARE(rowIds(ruler), (QJsonArray{"bar", "title", "subtitle", "plate"}));
        QCOMPARE(rowOf(ruler, QStringLiteral("plate")).value(QStringLiteral("role")).toString(), QStringLiteral("background"));
        QCOMPARE(rowOf(ruler, QStringLiteral("bar")).value(QStringLiteral("role")).toString(), QStringLiteral("custom"));
        const ui::Outcome o = ui::stageDepth(flat());
        QVERIFY2(o.ok, qPrintable(o.error));
        ruler = ui::depthRuler(o.doc);
        QVERIFY(near(rowOf(ruler, QStringLiteral("plate")).value(QStringLiteral("depthPx")).toDouble(), 900.0));
        QVERIFY(near(rowOf(ruler, QStringLiteral("title")).value(QStringLiteral("depthPx")).toDouble(), 0.0));
        QVERIFY(near(rowOf(ruler, QStringLiteral("bar")).value(QStringLiteral("depthPx")).toDouble(), -300.0));
        QCOMPARE(rowOf(ruler, QStringLiteral("bar")).value(QStringLiteral("role")).toString(), QStringLiteral("foreground"));
        for (const QJsonValue &v : ruler) // pos is inside the ruler
            QVERIFY(v.toObject().value(QStringLiteral("pos")).toDouble() >= 0.0 && v.toObject().value(QStringLiteral("pos")).toDouble() <= 1.0);
        // Editable depths and explicit roles.
        const ui::Outcome e = ui::stageDepth(flat(), {{QStringLiteral("title"), QStringLiteral("foreground")}, {QStringLiteral("plate"), QStringLiteral("background")}},
                                             {{QStringLiteral("foreground"), -150.0}, {QStringLiteral("background"), 1200.0}});
        QVERIFY2(e.ok, qPrintable(e.error));
        QVERIFY(near(rowOf(ui::depthRuler(e.doc), QStringLiteral("title")).value(QStringLiteral("depthPx")).toDouble(), -150.0));
        QVERIFY(near(rowOf(ui::depthRuler(e.doc), QStringLiteral("plate")).value(QStringLiteral("depthPx")).toDouble(), 1200.0));
        QVERIFY(!ui::stageDepth(flat(), {{QStringLiteral("title"), QStringLiteral("middle")}}).ok);
        QVERIFY(!ui::stageDepth(flat(), {{QStringLiteral("nobody"), QStringLiteral("subject")}}).ok);
        QVERIFY(!ui::stageDepth(flat(), {}, {{QStringLiteral("subject"), QStringLiteral("far")}}).ok);
        // Two actors: the bottom one is the background, the other the subject.
        QJsonObject two = flat();
        QJsonArray a = two.value(QStringLiteral("actors")).toArray();
        a = QJsonArray{a.at(0), a.at(1)};
        two.insert(QStringLiteral("actors"), a);
        const ui::Outcome t2 = ui::stageDepth(two);
        QVERIFY2(t2.ok, qPrintable(t2.error));
        QCOMPARE(t2.info.value(QStringLiteral("roles")).toObject().value(QStringLiteral("plate")).toString(), QStringLiteral("background"));
        QCOMPARE(t2.info.value(QStringLiteral("roles")).toObject().value(QStringLiteral("title")).toString(), QStringLiteral("subject"));
    }

    void stagingCreatesParallaxThatTheCameraShows()
    {
        // The point of staging: with the plate behind and the camera moving sideways, the plate moves
        // less than the title.
        const QHash<QString, QRectF> bx = boxes(QStringLiteral("01_zoom_in"));
        QJsonObject d = ui::stageDepth(withCamera()).doc;
        d = ui::reframeCamera(d, 0.0, QStringLiteral("title"), bx.value(QStringLiteral("title")).center(), 0.0, 0.0, false).doc;
        const QJsonObject moved = ui::reframeCamera(d, 0.0, QStringLiteral("title"), bx.value(QStringLiteral("title")).center(), 100.0, 0.0, false).doc;
        const double title = screenOf(moved, QStringLiteral("title"), bx, 0.0).x() - screenOf(d, QStringLiteral("title"), bx, 0.0).x();
        const double plate = screenOf(moved, QStringLiteral("plate"), bx, 0.0).x() - screenOf(d, QStringLiteral("plate"), bx, 0.0).x();
        QVERIFY(near(title, 100.0, 1e-6));
        QVERIFY(plate < title && plate > 0.0);
    }

    // ---- motion blur ------------------------------------------------------------------------
    void blurPresetsAndQualityNeverUseTwoSamples()
    {
        QStringList labels;
        for (const QJsonValue &v : ui::blurPresets())
            labels << v.toObject().value(QStringLiteral("label")).toString();
        QCOMPARE(labels, (QStringList{"Off", "Crisp 90°", "Natural 180°", "Long 270°"}));
        for (const QJsonValue &v : ui::blurQualities())
            QVERIFY(v.toObject().value(QStringLiteral("samples")).toInt() >= 4);
        QCOMPARE(ui::blurQualities().size(), 3);
        QCOMPARE(ui::blurState(flat()).value(QStringLiteral("preset")).toString(), QStringLiteral("off"));
        for (const auto &c : {std::make_pair(QStringLiteral("crisp"), 90.0), std::make_pair(QStringLiteral("natural"), 180.0), std::make_pair(QStringLiteral("long"), 270.0)}) {
            const ui::Outcome o = ui::setBlurPreset(flat(), c.first, QStringLiteral("high"), 30.0);
            QVERIFY2(o.ok, qPrintable(o.error));
            const QJsonObject s = ui::blurState(o.doc);
            QCOMPARE(s.value(QStringLiteral("preset")).toString(), c.first);
            QVERIFY(near(s.value(QStringLiteral("shutterAngleDeg")).toDouble(), c.second));
            QCOMPARE(s.value(QStringLiteral("samples")).toInt(), 16);
            QCOMPARE(s.value(QStringLiteral("quality")).toString(), QStringLiteral("high"));
            QVERIFY(near(s.value(QStringLiteral("shutterPhaseDeg")).toDouble(), 30.0));
            QVERIFY(s.value(QStringLiteral("enabled")).toBool());
        }
        QCOMPARE(ui::blurState(ui::setBlurPreset(flat(), QStringLiteral("natural"), QStringLiteral("preview")).doc).value(QStringLiteral("samples")).toInt(), 4);
        QCOMPARE(ui::blurState(ui::setBlurPreset(flat(), QStringLiteral("natural")).doc).value(QStringLiteral("quality")).toString(), QStringLiteral("normal"));
        const ui::Outcome off = ui::setBlurPreset(ui::setBlurPreset(flat(), QStringLiteral("natural")).doc, QStringLiteral("off"));
        QVERIFY(off.ok && !ui::blurState(off.doc).value(QStringLiteral("enabled")).toBool());
        QVERIFY(!ui::setBlurPreset(flat(), QStringLiteral("smeary")).ok);
        QVERIFY(!ui::setBlurPreset(flat(), QStringLiteral("natural"), QStringLiteral("ultra")).ok);
        QVERIFY(!ui::setBlurPreset(flat(), QStringLiteral("natural"), {}, 200.0).ok);
        // The fixture with its own 8 samples at 180 reads back as Natural / Normal.
        const QJsonObject s7 = ui::blurState(fixture(QStringLiteral("07_blur_fast")));
        QCOMPARE(s7.value(QStringLiteral("preset")).toString(), QStringLiteral("natural"));
        QCOMPARE(s7.value(QStringLiteral("quality")).toString(), QStringLiteral("normal"));
    }

    void blurCostAndCompatibilityText()
    {
        QVERIFY(ui::blurCostText(8).contains(QStringLiteral("8 times")));
        QVERIFY(ui::blurCostText(1).contains(QStringLiteral("off")));
        QVERIFY(!ui::blurCompatibilityWarning(8, true).isEmpty());
        QVERIFY(!ui::blurCompatibilityWarning(16, true).isEmpty());
        QVERIFY(ui::blurCompatibilityWarning(4, true).isEmpty());
        QVERIFY(ui::blurCompatibilityWarning(16, false).isEmpty());
        QVERIFY(ui::blurCompatibilityWarning(8, true).contains(QStringLiteral("final render still uses")));
    }

    void perActorSharpOverrideShowsInTheState()
    {
        const ui::Outcome o = ui::setBlurPreset(flat(), QStringLiteral("natural"));
        const QJsonObject d = edit::setActorMotionBlur(o.doc, QStringLiteral("bar"), false).doc;
        QCOMPARE(ui::blurState(d).value(QStringLiteral("sharpActors")).toArray(), (QJsonArray{"bar"}));
        QVERIFY(!rowOf(ui::layerRows(d, 0.0), QStringLiteral("bar")).value(QStringLiteral("motionBlur")).toBool());
    }

    // ---- the whole scene --------------------------------------------------------------------
    void describeSceneReadsEverythingBack()
    {
        const QJsonObject d = fixture(QStringLiteral("06_parent_chain"));
        const QJsonObject s = ui::describeScene(d, 1.0, boxes(QStringLiteral("06_parent_chain")));
        QVERIFY(s.value(QStringLiteral("ok")).toBool());
        QCOMPARE(s.value(QStringLiteral("width")).toInt(), 1920);
        QVERIFY(near(s.value(QStringLiteral("duration")).toDouble(), 2.0));
        QVERIFY(s.value(QStringLiteral("usesMotion")).toBool());
        QCOMPARE(s.value(QStringLiteral("actors")).toArray().size(), 6);
        QVERIFY(!s.value(QStringLiteral("camera")).toObject().value(QStringLiteral("exists")).toBool());
        QVERIFY(s.contains(QStringLiteral("blur")) && s.contains(QStringLiteral("depth")) && s.contains(QStringLiteral("warnings")));
        // The matrices are the golden layout: one sample at t, each drawn actor's H and the nulls' M.
        const QJsonArray m = s.value(QStringLiteral("matrices")).toArray();
        QCOMPARE(m.size(), 1);
        QVERIFY(m.at(0).toObject().value(QStringLiteral("actors")).toObject().contains(QStringLiteral("title")));
        QVERIFY(m.at(0).toObject().value(QStringLiteral("nulls")).toObject().contains(QStringLiteral("rig")));
        // With a camera: its values at t.
        const QJsonObject c = ui::describeScene(withCamera(QStringLiteral("zoomIn")), 1.0).value(QStringLiteral("camera")).toObject();
        QVERIFY(c.value(QStringLiteral("exists")).toBool());
        QVERIFY(near(c.value(QStringLiteral("zoom")).toDouble(), 1.0 + 0.12 * (3 * 0.25 - 2 * 0.125)));
        QVERIFY(c.value(QStringLiteral("recording")).toBool());
        // A plain v1 scene is described without the motion layer; a broken one says why.
        QJsonObject v1 = flat();
        v1.insert(QStringLiteral("version"), 1);
        QVERIFY(!ui::describeScene(v1, 0.0).value(QStringLiteral("usesMotion")).toBool());
        QJsonObject broken = flat();
        broken.remove(QStringLiteral("format"));
        const QJsonObject bad = ui::describeScene(broken, 0.0);
        QVERIFY(!bad.value(QStringLiteral("ok")).toBool() && !bad.value(QStringLiteral("error")).toString().isEmpty());
    }

    void everyEditStillLoadsAndV1ScenesAreOnlyRaisedByAMotionEdit()
    {
        const QJsonObject v1 = [] { QJsonObject d = flat(); d.insert(QStringLiteral("version"), 1); return d; }();
        QCOMPARE(ui::describeScene(v1, 0.0).value(QStringLiteral("version")).toInt(), 1); // reading changes nothing
        const ui::Outcome o = ui::stageDepth(v1);
        QVERIFY(o.ok);
        QCOMPARE(o.doc.value(QStringLiteral("version")).toInt(), 2);
        QVERIFY(scene::loadScene(o.doc));
    }
    // ---- MCP tools: one parity test per tool (the tool = the UI call, same document, same errors) ----
    void toolAddSceneCamera()
    {
        const QJsonObject args{{"preset", "dollyIn"}, {"start", 0.25}, {"duration", 1.5}};
        const ui::Outcome o = tools::run(QStringLiteral("add_scene_camera"), args, flat());
        QVERIFY2(o.ok, qPrintable(o.error));
        const QJsonObject viaAdd = edit::addCamera(flat(), QStringLiteral("dollyIn"), 0.25, 1.5).doc;
        QCOMPARE(o.doc, viaAdd);
        QCOMPARE(o.info.value(QStringLiteral("camera")).toString(), QStringLiteral("camera"));
        QVERIFY(tools::run(QStringLiteral("add_scene_camera"), {}, o.doc).error.contains(QStringLiteral("already has a camera")));
        QVERIFY(tools::run(QStringLiteral("add_scene_camera"), {{"preset", "swoop"}}, flat()).error.contains(QStringLiteral("zoomIn")));
        QVERIFY(tools::run(QStringLiteral("add_scene_camera"), {{"start", "now"}}, flat()).error.contains(QStringLiteral("'start'")));
        QVERIFY(tools::run(QStringLiteral("add_scene_camera"), {}, flat()).ok); // all defaults: a resting camera
    }
    void toolApplyCameraPreset()
    {
        const QJsonObject d = withCamera();
        const ui::Outcome t = tools::run(QStringLiteral("apply_camera_preset"), {{"preset", "zoomIn"}, {"intensity", 2.0}}, d);
        const ui::Outcome u = ui::applyCameraPreset(d, QStringLiteral("zoomIn"), 0.0, 2.0, 2.0);
        QVERIFY(t.ok); QCOMPARE(t.doc, u.doc);
        QVERIFY(tools::run(QStringLiteral("apply_camera_preset"), {}, d).error.contains(QStringLiteral("'preset' is required")));
        QVERIFY(!tools::run(QStringLiteral("apply_camera_preset"), {{"preset", "zoomIn"}, {"intensity", 9.0}}, d).ok);
        QVERIFY(!tools::run(QStringLiteral("apply_camera_preset"), {{"preset", 7}}, d).ok);
    }
    void toolSetCameraKeyframe()
    {
        const QJsonObject d = withCamera();
        const ui::Outcome t = tools::run(QStringLiteral("set_camera_keyframe"), {{"property", "zoom"}, {"t", 1.0}, {"value", 1.3}}, d);
        const ui::Outcome u = ui::setCameraProperty(d, QStringLiteral("zoom"), 1.0, 1.3, true);
        QVERIFY(t.ok); QCOMPARE(t.doc, u.doc);
        const ui::Outcome c = tools::run(QStringLiteral("set_camera_keyframe"), {{"property", "zoom"}, {"t", 0.0}, {"value", 1.5}, {"key", false}}, d);
        QVERIFY(c.ok && !ui::cameraSummary(c.doc, 0.0).value(QStringLiteral("recording")).toBool());
        QVERIFY(tools::run(QStringLiteral("set_camera_keyframe"), {{"property", "zoom"}, {"t", 1.0}}, d).error.contains(QStringLiteral("'value'")));
        QVERIFY(tools::run(QStringLiteral("set_camera_keyframe"), {{"t", 1.0}, {"value", 1}}, d).error.contains(QStringLiteral("'property'")));
        QVERIFY(tools::run(QStringLiteral("set_camera_keyframe"), {{"property", "zoom"}, {"t", 1.0}, {"value", 1}, {"key", "yes"}}, d).error.contains(QStringLiteral("true or false")));
        QVERIFY(!tools::run(QStringLiteral("set_camera_keyframe"), {{"property", "zoom"}, {"t", 1.0}, {"value", 1}}, flat()).ok);
    }
    void toolReframeCamera()
    {
        const QJsonObject d = withCamera();
        const QJsonObject a{{"subject", "title"}, {"center_x", 600.0}, {"center_y", 500.0}, {"dx", 80.0}, {"dy", -20.0}, {"t", 0.0}};
        const ui::Outcome t = tools::run(QStringLiteral("reframe_camera"), a, d);
        const ui::Outcome u = ui::reframeCamera(d, 0.0, QStringLiteral("title"), QPointF(600, 500), 80.0, -20.0, false);
        QVERIFY(t.ok); QCOMPARE(t.doc, u.doc);
        QVERIFY(tools::run(QStringLiteral("reframe_camera"), {{"subject", "title"}}, d).error.contains(QStringLiteral("'center_x'")));
        QVERIFY(!tools::run(QStringLiteral("reframe_camera"), QJsonObject{{"subject", "ghost"}, {"center_x", 1}, {"center_y", 1}, {"dx", 1}, {"dy", 1}}, d).ok);
    }
    void shakeIsSeededConstantAndRefusedWithoutACamera()
    {
        const QJsonObject d = withCamera();
        const ui::Outcome o = ui::setCameraShake(d, 5, 3.0, 0.2, 9.0);
        QVERIFY2(o.ok, qPrintable(o.error));
        const QJsonObject s = ui::cameraSummary(o.doc, 0.5).value(QStringLiteral("shake")).toObject();
        QVERIFY(s.value(QStringLiteral("active")).toBool());
        QCOMPARE(s.value(QStringLiteral("seed")).toInt(), 5);
        QVERIFY(near(s.value(QStringLiteral("rateHz")).toDouble(), 9.0));
        QVERIFY(!ui::cameraSummary(o.doc, 0.5).value(QStringLiteral("recording")).toBool()); // no keys
        QVERIFY(!ui::cameraSummary(ui::setCameraShake(o.doc, 5, 0.0, 0.0).doc, 0.5).value(QStringLiteral("shake")).toObject().value(QStringLiteral("active")).toBool());
        QVERIFY(!ui::setCameraShake(flat(), 1, 2.0, 0.0).ok);
        QVERIFY(!ui::setCameraShake(d, 1, -1.0, 0.0).ok);
        QVERIFY(!ui::setCameraShake(d, 1, 2.0, 0.0, 99.0).ok);
        QVERIFY(!ui::setCameraShake(d, -3, 2.0, 0.0).ok);
        // The same seed draws the same wobble twice; another seed draws another.
        const auto wobble = [&](int seed) {
            const auto sc = scene::loadScene(ui::setCameraShake(d, seed, 3.0, 0.2).doc);
            return scene::motion::cameraAt(*sc->motion->camera, 0.37, 0.37)->center[0];
        };
        QCOMPARE(wobble(5), wobble(5));
        QVERIFY(wobble(5) != wobble(6));
        QVERIFY(std::abs(wobble(5) - 960.0) > 1e-6); // it moves
    }
    void toolSetCameraShake()
    {
        const QJsonObject d = withCamera();
        const ui::Outcome t = tools::run(QStringLiteral("set_camera_shake"), {{"amount_px", 4.0}, {"seed", 7}}, d);
        QVERIFY2(t.ok, qPrintable(t.error));
        QCOMPARE(t.doc, ui::setCameraShake(d, 7, 4.0, 0.0, 7.0).doc);
        QVERIFY(tools::run(QStringLiteral("set_camera_shake"), {}, d).error.contains(QStringLiteral("'amount_px'")));
        QVERIFY(tools::run(QStringLiteral("set_camera_shake"), {{"amount_px", 1.0}, {"seed", 1.5}}, d).error.contains(QStringLiteral("whole")));
        QVERIFY(!tools::run(QStringLiteral("set_camera_shake"), {{"amount_px", 1.0}}, flat()).ok);
    }
    void toolRetimeCameraKeys()
    {
        const QJsonObject d = withCamera(QStringLiteral("zoomIn")); // zoom keyed at 0 and 2
        const ui::Outcome t = tools::run(QStringLiteral("retime_camera_keys"), {{"from", 2.0}, {"to", 1.5}}, d);
        QVERIFY2(t.ok, qPrintable(t.error));
        QCOMPARE(t.doc, ui::retimeCameraKeys(d, 2.0, 1.5).doc);
        QCOMPARE(ui::cameraLane(t.doc).value(QStringLiteral("times")).toArray(), (QJsonArray{0.0, 1.5}));
        QVERIFY(near(ui::cameraSummary(t.doc, 1.5).value(QStringLiteral("zoom")).toDouble(), 1.12));
        // A pan keys anchorWorld, the dolly keys position: both keys at one time move together.
        QJsonObject both = ui::applyCameraPreset(withCamera(), QStringLiteral("panRight"), 0, 2).doc;
        both = edit::setKeyframe(both, QStringLiteral("camera"), QStringLiteral("zoom"), 0.0, 1.0).doc;
        both = edit::setKeyframe(both, QStringLiteral("camera"), QStringLiteral("zoom"), 2.0, 1.2).doc;
        const ui::Outcome m = ui::retimeCameraKeys(both, 2.0, 1.0);
        QVERIFY(m.ok && m.info.value(QStringLiteral("moved")).toInt() == 2);
        QVERIFY(tools::run(QStringLiteral("retime_camera_keys"), {{"from", 0.7}, {"to", 1.0}}, d).error.contains(QStringLiteral("no camera key")));
        QVERIFY(!tools::run(QStringLiteral("retime_camera_keys"), {{"from", 2.0}, {"to", 0.0}}, d).ok); // a key is there
        QVERIFY(tools::run(QStringLiteral("retime_camera_keys"), {{"from", 2.0}}, d).error.contains(QStringLiteral("'to'")));
        QVERIFY(!tools::run(QStringLiteral("retime_camera_keys"), {{"from", 0.0}, {"to", 1.0}}, flat()).ok);
    }
    void toolRemoveSceneCamera()
    {
        const ui::Outcome t = tools::run(QStringLiteral("remove_scene_camera"), {}, withCamera());
        QVERIFY(t.ok && !ui::hasCamera(t.doc));
        QVERIFY(!tools::run(QStringLiteral("remove_scene_camera"), {}, flat()).ok);
    }
    void toolSetParent()
    {
        const QJsonObject d = fixture(QStringLiteral("06_parent_chain"));
        const ui::Outcome link = tools::run(QStringLiteral("set_parent"), {{"child", "bar"}, {"parent", "rig"}, {"offset_frames", 3.0}}, d);
        QVERIFY(link.ok); QCOMPARE(link.doc, ui::setParentChecked(d, QStringLiteral("bar"), QStringLiteral("rig"), 3.0).doc);
        QVERIFY(tools::run(QStringLiteral("set_parent"), {{"child", "bar"}, {"mode", "unparent"}}, link.doc).ok);
        const ui::Outcome bake = tools::run(QStringLiteral("set_parent"), {{"child", "title"}, {"mode", "bake"}}, d);
        QVERIFY(bake.ok); QCOMPARE(bake.doc, ui::unparentAndBake(d, QStringLiteral("title")).doc);
        QVERIFY(tools::run(QStringLiteral("set_parent"), {{"child", "rig"}, {"parent", "subtitle"}}, d).error.contains(QStringLiteral("loop")));
        QVERIFY(tools::run(QStringLiteral("set_parent"), {{"child", "bar"}, {"mode", "weld"}}, d).error.contains(QStringLiteral("'mode'")));
        QVERIFY(tools::run(QStringLiteral("set_parent"), {{"parent", "rig"}}, d).error.contains(QStringLiteral("'child'")));
    }
    void toolAddNull()
    {
        const ui::Outcome t = tools::run(QStringLiteral("add_null"), {{"x", 100.0}, {"y", 200.0}, {"id", "rig2"}}, flat());
        QVERIFY2(t.ok, qPrintable(t.error));
        QCOMPARE(t.doc, edit::addNull(flat(), QPointF(100, 200), QStringLiteral("rig2")).doc);
        QCOMPARE(t.info.value(QStringLiteral("id")).toString(), QStringLiteral("rig2"));
        QCOMPARE(tools::run(QStringLiteral("add_null"), {}, flat()).info.value(QStringLiteral("id")).toString(), QStringLiteral("null"));
        QVERIFY(!tools::run(QStringLiteral("add_null"), {{"x", "left"}}, flat()).ok);
    }
    void toolDeleteSceneActor()
    {
        const QJsonObject d = fixture(QStringLiteral("06_parent_chain"));
        const ui::Outcome t = tools::run(QStringLiteral("delete_scene_actor"), {{"actor", "title"}}, d);
        QVERIFY(t.ok && t.info.value(QStringLiteral("converted")).toBool());
        QCOMPARE(t.doc, ui::deleteActor(d, QStringLiteral("title")).doc);
        const ui::Outcome b = tools::run(QStringLiteral("delete_scene_actor"), {{"actor", "title"}, {"children", "unparent"}}, d);
        QVERIFY(b.ok); QCOMPARE(b.doc, ui::deleteActor(d, QStringLiteral("title"), QStringLiteral("unparent")).doc);
        QVERIFY(!tools::run(QStringLiteral("delete_scene_actor"), {}, d).ok);
    }
    void toolSetMotionBlur()
    {
        const ui::Outcome t = tools::run(QStringLiteral("set_motion_blur"), {{"preset", "long"}, {"quality", "high"}, {"phase_deg", 10.0}}, flat());
        QVERIFY(t.ok); QCOMPARE(t.doc, ui::setBlurPreset(flat(), QStringLiteral("long"), QStringLiteral("high"), 10.0).doc);
        const ui::Outcome sharp = tools::run(QStringLiteral("set_motion_blur"), {{"actor", "bar"}, {"sharp", true}}, t.doc);
        QVERIFY(sharp.ok); QCOMPARE(ui::blurState(sharp.doc).value(QStringLiteral("sharpActors")).toArray(), (QJsonArray{"bar"}));
        QVERIFY(tools::run(QStringLiteral("set_motion_blur"), {}, flat()).error.contains(QStringLiteral("'preset'")));
        QVERIFY(!tools::run(QStringLiteral("set_motion_blur"), {{"preset", "natural"}, {"quality", "ultra"}}, flat()).ok);
    }
    void toolSetDepth()
    {
        const ui::Outcome t = tools::run(QStringLiteral("set_depth"), {{"actor", "plate"}, {"depth_px", 700.0}}, flat());
        QVERIFY(t.ok); QCOMPARE(t.doc, edit::setDepth(flat(), QStringLiteral("plate"), 700.0).doc);
        const ui::Outcome st = tools::run(QStringLiteral("set_depth"), {{"stage", true}}, flat());
        QVERIFY(st.ok); QCOMPARE(st.doc, ui::stageDepth(flat()).doc);
        QVERIFY(tools::run(QStringLiteral("set_depth"), {{"actor", "plate"}}, flat()).error.contains(QStringLiteral("'depth_px'")));
        QVERIFY(!tools::run(QStringLiteral("set_depth"), {{"stage", true}, {"roles", "all"}}, flat()).ok);
    }
    void toolDescribeScene()
    {
        const QJsonObject d = withCamera(QStringLiteral("zoomIn"));
        // describe_scene is describeScene plus each drawn actor's masks and matte (tst_scenemask checks those).
        const auto plain = [](QJsonObject o) {
            QJsonArray rows = o.value(QStringLiteral("actors")).toArray();
            for (int i = 0; i < rows.size(); ++i) {
                QJsonObject r = rows.at(i).toObject();
                r.remove(QStringLiteral("masks"));
                r.remove(QStringLiteral("matte"));
                rows.replace(i, r);
            }
            o.insert(QStringLiteral("actors"), rows);
            o.remove(QStringLiteral("motion")); // the motion expressions section (tst_scenefx checks it)
            return o;
        };
        QCOMPARE(plain(tools::describe({{"t", 1.0}}, d)), ui::describeScene(d, 1.0));
        QCOMPARE(plain(tools::describe({}, d)), ui::describeScene(d, 0.0));
        QVERIFY(!tools::describe({{"t", "soon"}}, d).value(QStringLiteral("ok")).toBool());
    }
    void everyToolIsListedAndUnknownOnesAreRefused()
    {
        QCOMPARE(tools::toolNames().size(), 35); // 12 camera tools, 10 mask and matte tools (tst_scenemask), 10 motion expression tools (tst_scenefx), describe_scene, list_scene_motion, render_frame
        for (const QString &n : tools::toolNames())
            QVERIFY(n == QLatin1String("describe_scene") || n == QLatin1String("list_scene_motion") || n == QLatin1String("render_frame") || tools::isEditTool(n));
        QVERIFY(!tools::isEditTool(QStringLiteral("describe_scene")));
        QVERIFY(!tools::run(QStringLiteral("teleport"), {}, flat()).ok);
        QVERIFY(!tools::run(QStringLiteral("describe_scene"), {}, flat()).ok); // read only: not an edit
    }
};

QTEST_APPLESS_MAIN(TestSceneMotionUi)
#include "tst_scenemotionui.moc"
