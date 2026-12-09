// Dafin: masks and track mattes of a Scene Title (docs/scene-titles.md "Masks and mattes", docs/scene-mask-ui.md).
// Core only (no Skia, no GL, no Qt Quick), so it runs headless in CI. Three kinds of test:
//   * tier A against the Python reference's goldens (tools/scene-ref/masks/golden): the loader refuses
//     what the reference refuses with its sentence, evaluates every mask track to the same numbers, and the
//     kernel gives the same projected outlines (1e-9) and plane sums (1e-7);
//   * the edit API and the panel logic (SceneMaskEdit, SceneMaskUi);
//   * one parity test per MCP tool: the tool gives the same document as the edit call it wraps, and
//     refuses a missing or mistyped argument with a sentence that names it.
// The painter (Skia) is not built here: see docs/scene-titles.md for what is and is not tested.

#include "core/scene/SceneMaskEdit.h"
#include "core/scene/SceneMaskKernel.h"
#include "core/scene/SceneMaskUi.h"
#include "core/scene/SceneMotion.h"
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
namespace mk = drift::scene::maskkernel;

namespace {

QJsonDocument readDoc(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll());
}

const QString kMasks = QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/masks");

QJsonObject golden(const QString &name)
{
    return readDoc(kMasks + QStringLiteral("/scenes/%1.scene.json").arg(name)).object();
}

// Two drawn actors without masks: the base of the edit tests.
QJsonObject plain()
{
    QJsonObject d = golden(QStringLiteral("01_iris_feather"));
    QJsonArray actors = d.value(QStringLiteral("actors")).toArray();
    for (int i = 0; i < actors.size(); ++i) {
        QJsonObject a = actors.at(i).toObject();
        a.remove(QStringLiteral("masks"));
        actors.replace(i, a);
    }
    d.insert(QStringLiteral("actors"), actors);
    return d;
}

QJsonObject actorOf(const QJsonObject &doc, const QString &id)
{
    for (const QJsonValue &v : doc.value(QStringLiteral("actors")).toArray())
        if (v.toObject().value(QStringLiteral("id")).toString() == id)
            return v.toObject();
    return {};
}

QJsonObject maskOf(const QJsonObject &doc, const QString &actor, const QString &mask)
{
    for (const QJsonValue &v : actorOf(doc, actor).value(QStringLiteral("masks")).toArray())
        if (v.toObject().value(QStringLiteral("id")).toString() == mask)
            return v.toObject();
    return {};
}

bool near(double a, double b, double rel)
{
    return std::abs(a - b) <= rel * std::max(1.0, std::max(std::abs(a), std::abs(b)));
}

// The first drawn actor of the document, with `shape` masks added: base for the edit tests.
QJsonObject withMask(const QString &shape = QStringLiteral("rect"))
{
    const edit::Result r = edit::addMask(plain(), QStringLiteral("plate"), shape);
    return r.doc;
}

} // namespace

class TestSceneMask : public QObject
{
    Q_OBJECT

    // ---- tier A: the reference's goldens ------------------------------------------------------------
private slots:
    void goldenScenesLoad()
    {
        for (const QString &n : {QStringLiteral("01_iris_feather"), QStringLiteral("02_combine_modes"), QStringLiteral("03_matte_modes"),
                                 QStringLiteral("04_matte_camera_blur"), QStringLiteral("05_mask_perspective")}) {
            QString error;
            QVERIFY2(scene::loadScene(golden(n), {}, &error).has_value(), qPrintable(n + ": " + error));
        }
    }

    void loaderRefusesWhatTheReferenceRefusesWithItsSentence()
    {
        const QJsonArray cases = readDoc(kMasks + QStringLiteral("/golden/refusals.json")).array();
        QVERIFY(cases.size() >= 20);
        for (const QJsonValue &v : cases) {
            const QJsonObject c = v.toObject();
            QString error;
            const auto sc = scene::loadScene(c.value(QStringLiteral("doc")).toObject(), {}, &error);
            QVERIFY2(!sc.has_value(), qPrintable(c.value(QStringLiteral("name")).toString() + ": was accepted"));
            QVERIFY2(error.contains(c.value(QStringLiteral("error")).toString()),
                     qPrintable(QStringLiteral("%1: got '%2', the reference says '%3'")
                                    .arg(c.value(QStringLiteral("name")).toString(), error, c.value(QStringLiteral("error")).toString())));
        }
    }

    void evaluatedMaskNumbersMatchTheReference()
    {
        const QJsonObject all = readDoc(kMasks + QStringLiteral("/golden/params.json")).object();
        int compared = 0;
        for (auto sceneIt = all.begin(); sceneIt != all.end(); ++sceneIt) {
            const auto sc = scene::loadScene(golden(sceneIt.key()));
            QVERIFY(sc && sc->motion);
            for (const QJsonValue &fv : sceneIt.value().toObject()) {
                for (const QJsonValue &sv : fv.toArray()) {
                    const QJsonObject sample = sv.toObject();
                    const double t = sample.value(QStringLiteral("t")).toDouble();
                    const QJsonObject actors = sample.value(QStringLiteral("actors")).toObject();
                    for (auto ai = actors.begin(); ai != actors.end(); ++ai) {
                        const scene::motion::Node &node = sc->motion->nodes[ai.key()];
                        const QJsonArray want = ai.value().toObject().value(QStringLiteral("masks")).toArray();
                        QCOMPARE(int(node.masks.size()), int(want.size()));
                        for (int i = 0; i < want.size(); ++i) {
                            const QJsonObject w = want.at(i).toObject();
                            const mk::Mask m = scene::motion::maskAt(node.masks.at(i), t);
                            QCOMPARE(node.masks.at(i).id, w.value(QStringLiteral("id")).toString());
                            QCOMPARE(node.masks.at(i).enabled, w.value(QStringLiteral("enabled")).toBool());
                            const QString mode = w.value(QStringLiteral("mode")).toString();
                            QCOMPARE(int(m.mode), mode == QLatin1String("subtract") ? int(mk::Mode::Subtract)
                                                  : mode == QLatin1String("intersect") ? int(mk::Mode::Intersect) : int(mk::Mode::Add));
                            QVERIFY(near(m.feather, w.value(QStringLiteral("feather")).toDouble(), 1e-12));
                            QVERIFY(near(m.expansion, w.value(QStringLiteral("expansion")).toDouble(), 1e-12));
                            QVERIFY(near(m.opacity, w.value(QStringLiteral("opacity")).toDouble(), 1e-12));
                            QVERIFY(near(m.rotationDeg, w.value(QStringLiteral("rotationDeg")).toDouble(), 1e-12));
                            QCOMPARE(m.invert, w.value(QStringLiteral("invert")).toBool());
                            if (w.contains(QStringLiteral("box"))) {
                                const QJsonArray b = w.value(QStringLiteral("box")).toArray();
                                for (int k = 0; k < 4; ++k)
                                    QVERIFY(near(m.box[size_t(k)], b.at(k).toDouble(), 1e-12));
                            }
                            if (w.contains(QStringLiteral("center"))) {
                                const QJsonArray c = w.value(QStringLiteral("center")).toArray(), r = w.value(QStringLiteral("radii")).toArray();
                                for (int k = 0; k < 2; ++k) {
                                    QVERIFY(near(m.center[size_t(k)], c.at(k).toDouble(), 1e-12));
                                    QVERIFY(near(m.radii[size_t(k)], r.at(k).toDouble(), 1e-12));
                                }
                            }
                            if (w.contains(QStringLiteral("points"))) {
                                const QJsonArray p = w.value(QStringLiteral("points")).toArray();
                                QCOMPARE(int(m.points.size()), int(p.size()));
                                for (int k = 0; k < p.size(); ++k)
                                    for (int c = 0; c < 2; ++c)
                                        QVERIFY(near(m.points[size_t(k)][size_t(c)], p.at(k).toArray().at(c).toDouble(), 1e-12));
                            }
                            ++compared;
                        }
                    }
                }
            }
        }
        QVERIFY(compared > 40);
    }

    // The contract of compare.py masks: projected outlines 1e-9, plane sums 1e-7, from the loader's own numbers
    // and the reference's matrices.
    void outlinesAndSumsMatchTheReference()
    {
        const QJsonObject contract = readDoc(kMasks + QStringLiteral("/golden/contract.json")).object();
        const QJsonObject params = readDoc(kMasks + QStringLiteral("/golden/params.json")).object();
        int polys = 0, sums = 0;
        for (auto si = contract.begin(); si != contract.end(); ++si) {
            const QJsonObject doc = golden(si.key());
            const auto sc = scene::loadScene(doc);
            QVERIFY(sc && sc->motion);
            const int w = doc.value(QStringLiteral("canvas")).toObject().value(QStringLiteral("width")).toInt();
            const int h = doc.value(QStringLiteral("canvas")).toObject().value(QStringLiteral("height")).toInt();
            const QJsonObject frames = si.value().toObject();
            for (auto fi = frames.begin(); fi != frames.end(); ++fi) {
                const QJsonArray wantSamples = fi.value().toArray();
                const QJsonArray haveSamples = params.value(si.key()).toObject().value(fi.key()).toArray();
                QCOMPARE(wantSamples.size(), haveSamples.size());
                for (int s = 0; s < wantSamples.size(); ++s) {
                    const QJsonObject want = wantSamples.at(s).toObject(), have = haveSamples.at(s).toObject();
                    const double t = have.value(QStringLiteral("t")).toDouble();
                    for (auto ai = want.begin(); ai != want.end(); ++ai) {
                        if (!ai.value().toObject().contains(QStringLiteral("masks")))
                            continue; // a matte-only actor
                        const QJsonArray hv = have.value(QStringLiteral("actors")).toObject().value(ai.key()).toObject().value(QStringLiteral("H")).toArray();
                        QCOMPARE(int(hv.size()), 9);
                        mk::Mat3 H;
                        for (int k = 0; k < 9; ++k)
                            H[size_t(k)] = hv.at(k).toDouble();
                        const auto &defs = sc->motion->nodes[ai.key()].masks;
                        const QJsonArray wm = ai.value().toObject().value(QStringLiteral("masks")).toArray();
                        std::vector<mk::Plane> planes;
                        int rec = 0;
                        for (const scene::motion::MaskDef &d : defs) {
                            if (!d.enabled)
                                continue;
                            const mk::Mask m = scene::motion::maskAt(d, t);
                            mk::Poly outline;
                            const std::vector<double> cov = mk::maskPlane(m, H, w, h, &outline);
                            double sum = 0.0;
                            for (double v : cov)
                                sum += v;
                            const QJsonObject r = wm.at(rec++).toObject();
                            QCOMPARE(d.id, r.value(QStringLiteral("id")).toString());
                            QVERIFY2(near(sum, r.value(QStringLiteral("sum")).toDouble(), 1e-7),
                                     qPrintable(QStringLiteral("%1 %2 %3: plane sum %4 vs %5").arg(si.key(), fi.key(), d.id)
                                                    .arg(sum).arg(r.value(QStringLiteral("sum")).toDouble())));
                            ++sums;
                            const QJsonValue pv = r.value(QStringLiteral("poly"));
                            if (pv.isNull()) {
                                QVERIFY(outline.empty());
                            } else {
                                const QJsonArray pa = pv.toArray();
                                QCOMPARE(int(outline.size()), int(pa.size()));
                                for (int k = 0; k < pa.size(); ++k)
                                    for (int c = 0; c < 2; ++c)
                                        QVERIFY(near(outline[size_t(k)][size_t(c)], pa.at(k).toArray().at(c).toDouble(), 1e-9));
                                ++polys;
                            }
                            planes.push_back({m.mode, cov, m.opacity});
                        }
                        std::vector<double> combined;
                        if (mk::combine(planes, &combined)) {
                            double sum = 0.0;
                            for (double v : combined)
                                sum += v;
                            QVERIFY(near(sum, ai.value().toObject().value(QStringLiteral("sum")).toDouble(), 1e-7));
                        }
                    }
                }
            }
        }
        QVERIFY(polys > 30 && sums > 30);
    }

    // ---- the loader's reading of mattes -------------------------------------------------------------
    void matteSourcesAreHiddenAndTargetsAreCutRoots()
    {
        const auto sc = scene::loadScene(golden(QStringLiteral("03_matte_modes")));
        QVERIFY(sc && sc->motion);
        const scene::MotionRig &rig = *sc->motion;
        QVERIFY(rig.nodes[QStringLiteral("tgt1")].matte.has_value());
        QCOMPARE(rig.nodes[QStringLiteral("tgt1")].matte->source, QStringLiteral("src1"));
        QVERIFY(rig.nodes[QStringLiteral("tgt2")].matte->invert);
        QCOMPARE(int(rig.nodes[QStringLiteral("tgt3")].matte->mode), int(mk::MatteMode::Luma));
        QVERIFY(scene::motion::isHiddenMatteSource(rig, QStringLiteral("src1")));
        QVERIFY(scene::motion::isCutRoot(rig, QStringLiteral("tgt1")));
        QVERIFY(scene::motion::isCutRoot(rig, QStringLiteral("src1")));
        QVERIFY(!scene::motion::isCutRoot(rig, QStringLiteral("back")));
        QVERIFY(!scene::motion::isHiddenMatteSource(rig, QStringLiteral("back")));
    }

    // ---- the edit API --------------------------------------------------------------------------------
    void addMaskGivesADefaultShapeInTheActorsBox()
    {
        for (const QString &shape : edit::maskShapes()) {
            const edit::Result r = edit::addMask(plain(), QStringLiteral("plate"), shape);
            QVERIFY2(r.ok, qPrintable(shape + ": " + r.error));
            QCOMPARE(r.id, QStringLiteral("mask1"));
            QCOMPARE(maskOf(r.doc, QStringLiteral("plate"), r.id).value(QStringLiteral("shape")).toString(), shape);
            QCOMPARE(r.doc.value(QStringLiteral("version")).toInt(), 2);
        }
        QVERIFY(!edit::addMask(plain(), QStringLiteral("plate"), QStringLiteral("star")).ok);
        QVERIFY(!edit::addMask(plain(), QStringLiteral("camera"), QStringLiteral("rect")).ok);
        QVERIFY(edit::addMask(plain(), QStringLiteral("nobody"), QStringLiteral("rect")).error.contains(QStringLiteral("no top-level actor")));
        // The input document is never changed.
        const QJsonObject before = plain();
        edit::addMask(before, QStringLiteral("plate"), QStringLiteral("rect"));
        QCOMPARE(before, plain());
    }

    void theFirstMaskIsAlwaysAdd()
    {
        QVERIFY(edit::addMask(plain(), QStringLiteral("plate"), QStringLiteral("rect"), {}, {{"mode", "subtract"}}).error.contains(QStringLiteral("first mask must be")));
        const QJsonObject two = edit::addMask(withMask(), QStringLiteral("plate"), QStringLiteral("ellipse"), {}, {{"mode", "subtract"}}).doc;
        QCOMPARE(maskOf(two, QStringLiteral("plate"), QStringLiteral("mask2")).value(QStringLiteral("mode")).toString(), QStringLiteral("subtract"));
        // Moving the subtract mask first would break the rule.
        const edit::Result moved = edit::moveMask(two, QStringLiteral("plate"), QStringLiteral("mask2"), 0);
        QVERIFY(!moved.ok);
        QVERIFY(moved.error.contains(QStringLiteral("first mask must be")));
        // Removing the first mask makes the next one the seed: it becomes add.
        const QJsonObject left = edit::removeMask(two, QStringLiteral("plate"), QStringLiteral("mask1")).doc;
        QVERIFY(!maskOf(left, QStringLiteral("plate"), QStringLiteral("mask2")).contains(QStringLiteral("mode")));
    }

    void propertiesAreConstantsOrKeysAndTheFirstKeyKeepsEarlierFrames()
    {
        const QJsonObject d = withMask(QStringLiteral("ellipse"));
        const QString a = QStringLiteral("plate"), m = QStringLiteral("mask1");
        const edit::Result c = edit::setMaskProperty(d, a, m, QStringLiteral("feather"), 12.0);
        QVERIFY(c.ok);
        QCOMPARE(maskOf(c.doc, a, m).value(QStringLiteral("feather")).toDouble(), 12.0);
        // key at 1 s: the 12 stays at 0 s
        const edit::Result k = edit::setMaskProperty(c.doc, a, m, QStringLiteral("feather"), 40.0, 1.0, true);
        QVERIFY(k.ok);
        const QJsonArray keys = maskOf(k.doc, a, m).value(QStringLiteral("feather")).toObject().value(QStringLiteral("keys")).toArray();
        QCOMPARE(int(keys.size()), 2);
        QCOMPARE(keys.at(0).toObject().value(QStringLiteral("t")).toDouble(), 0.0);
        QCOMPARE(keys.at(0).toObject().value(QStringLiteral("v")).toDouble(), 12.0);
        const auto sc = scene::loadScene(k.doc);
        QCOMPARE(scene::motion::maskAt(sc->motion->nodes[a].masks.first(), 0.0).feather, 12.0);
        QCOMPARE(scene::motion::maskAt(sc->motion->nodes[a].masks.first(), 1.0).feather, 40.0);
        // a constant is refused while it is animated, and says what to do
        const edit::Result bad = edit::setMaskProperty(k.doc, a, m, QStringLiteral("feather"), 3.0);
        QVERIFY(!bad.ok);
        QVERIFY(bad.error.contains(QStringLiteral("animated")));
        // replacing the key at the same time keeps two keys
        const edit::Result again = edit::setMaskProperty(k.doc, a, m, QStringLiteral("feather"), 50.0, 1.0, true);
        QCOMPARE(int(maskOf(again.doc, a, m).value(QStringLiteral("feather")).toObject().value(QStringLiteral("keys")).toArray().size()), 2);
        // removing the last-but-one key leaves a constant
        const edit::Result gone = edit::removeMaskKeyframe(k.doc, a, m, QStringLiteral("feather"), 1.0);
        QVERIFY(gone.ok);
        QVERIFY(maskOf(gone.doc, a, m).value(QStringLiteral("feather")).isDouble());
        QVERIFY(!edit::removeMaskKeyframe(k.doc, a, m, QStringLiteral("feather"), 0.7).ok);
        // out of range values are refused by the loader's own check
        QVERIFY(!edit::setMaskProperty(d, a, m, QStringLiteral("opacity"), 2.0).ok);
        QVERIFY(!edit::setMaskProperty(d, a, m, QStringLiteral("feather"), -1.0).ok);
        QVERIFY(!edit::setMaskProperty(d, a, m, QStringLiteral("wobble"), 1.0).ok);
        // plain properties
        QVERIFY(edit::setMaskProperty(d, a, m, QStringLiteral("invert"), true).ok);
        QVERIFY(!edit::setMaskProperty(d, a, m, QStringLiteral("invert"), QStringLiteral("yes")).ok);
        QVERIFY(!edit::setMaskProperty(d, a, m, QStringLiteral("mode"), QStringLiteral("xor")).ok);
        const QJsonObject off = edit::setMaskProperty(d, a, m, QStringLiteral("enabled"), false).doc;
        QCOMPARE(maskOf(off, a, m).value(QStringLiteral("enabled")).toBool(true), false);
        QVERIFY(!maskOf(edit::setMaskProperty(off, a, m, QStringLiteral("enabled"), true).doc, a, m).contains(QStringLiteral("enabled")));
    }

    void pathPointsMoveInsertAndDeleteInEveryKey()
    {
        const QString a = QStringLiteral("plate"), m = QStringLiteral("mask1");
        const QJsonObject d = withMask(QStringLiteral("path")); // 4 corners
        const edit::Result mv = edit::editMaskPoint(d, a, m, QStringLiteral("move"), 2, 700.0, 500.0);
        QVERIFY2(mv.ok, qPrintable(mv.error));
        QCOMPARE(maskOf(mv.doc, a, m).value(QStringLiteral("points")).toArray().at(2).toArray().at(0).toDouble(), 700.0);
        const edit::Result ins = edit::editMaskPoint(d, a, m, QStringLiteral("insert"), 0, std::nan(""), std::nan(""));
        QVERIFY(ins.ok);
        QCOMPARE(int(maskOf(ins.doc, a, m).value(QStringLiteral("points")).toArray().size()), 5);
        const edit::Result del = edit::editMaskPoint(ins.doc, a, m, QStringLiteral("delete"), 1);
        QCOMPARE(int(maskOf(del.doc, a, m).value(QStringLiteral("points")).toArray().size()), 4);
        // never below three points
        const QJsonObject tri = edit::editMaskPoint(d, a, m, QStringLiteral("delete"), 0).doc;
        const edit::Result tooFew = edit::editMaskPoint(tri, a, m, QStringLiteral("delete"), 0);
        QVERIFY(!tooFew.ok);
        QVERIFY(tooFew.error.contains(QStringLiteral("at least 3")));
        QVERIFY(!edit::editMaskPoint(d, a, m, QStringLiteral("move"), 9, 1.0, 1.0).ok);
        QVERIFY(!edit::editMaskPoint(withMask(), a, m, QStringLiteral("move"), 0, 1.0, 1.0).ok); // a rect has no points
        // moving a point at a time records a key; the other keys follow the new count
        const edit::Result k = edit::editMaskPoint(d, a, m, QStringLiteral("move"), 1, 800.0, 100.0, 1.0, true);
        QVERIFY2(k.ok, qPrintable(k.error));
        const edit::Result kins = edit::editMaskPoint(k.doc, a, m, QStringLiteral("insert"), 0, std::nan(""), std::nan(""));
        QVERIFY2(kins.ok, qPrintable(kins.error));
        for (const QJsonValue &key : maskOf(kins.doc, a, m).value(QStringLiteral("points")).toObject().value(QStringLiteral("keys")).toArray())
            QCOMPARE(int(key.toObject().value(QStringLiteral("v")).toArray().size()), 5);
    }

    void simplifyingAStroke()
    {
        QJsonArray circle;
        for (int i = 0; i < 2000; ++i)
            circle.append(QJsonArray{960.0 + 300.0 * std::cos(i * 6.283185307 / 2000.0), 540.0 + 200.0 * std::sin(i * 6.283185307 / 2000.0)});
        const QJsonArray path = edit::simplifyStroke(circle);
        QVERIFY(path.size() >= 8 && path.size() <= 512);
        QJsonArray line;
        for (int i = 0; i < 50; ++i)
            line.append(QJsonArray{double(i), double(i) * 2.0});
        QCOMPARE(int(edit::simplifyStroke(line).size()), 3); // a straight scribble still makes a valid triangle
        QJsonArray dup{QJsonArray{1.0, 1.0}, QJsonArray{1.0, 1.0}, QJsonArray{5.0, 1.0}};
        QVERIFY(edit::simplifyStroke(dup).isEmpty()); // two distinct points are not a shape
        QJsonArray noisy;
        for (int i = 0; i < 5000; ++i) // more points than a path may hold even after the first pass
            noisy.append(QJsonArray{double(i % 100) * 10.0, double((i * 37) % 997)});
        QVERIFY(edit::simplifyStroke(noisy, 0.0).size() <= 512);
    }

    void duplicateReorderAndResetMasks()
    {
        const QString a = QStringLiteral("plate");
        QJsonObject d = withMask(QStringLiteral("ellipse"));
        d = edit::setMaskProperty(d, a, QStringLiteral("mask1"), QStringLiteral("feather"), 20.0).doc;
        d = edit::setMaskProperty(d, a, QStringLiteral("mask1"), QStringLiteral("expansion"), 5.0).doc;
        const edit::Result dup = edit::duplicateMask(d, a, QStringLiteral("mask1"));
        QVERIFY(dup.ok);
        QCOMPARE(dup.id, QStringLiteral("mask12"));
        QCOMPARE(actorOf(dup.doc, a).value(QStringLiteral("masks")).toArray().at(1).toObject().value(QStringLiteral("id")).toString(), dup.id);
        const edit::Result mv = edit::moveMask(dup.doc, a, dup.id, 0); // both are add: allowed
        QVERIFY(mv.ok);
        QCOMPARE(actorOf(mv.doc, a).value(QStringLiteral("masks")).toArray().at(0).toObject().value(QStringLiteral("id")).toString(), dup.id);
        const edit::Result edge = edit::resetMask(d, a, QStringLiteral("mask1"), QStringLiteral("edge"));
        QVERIFY(edge.ok);
        QVERIFY(!maskOf(edge.doc, a, QStringLiteral("mask1")).contains(QStringLiteral("feather")));
        QVERIFY(!maskOf(edge.doc, a, QStringLiteral("mask1")).contains(QStringLiteral("expansion")));
        QVERIFY(maskOf(edge.doc, a, QStringLiteral("mask1")).contains(QStringLiteral("radii"))); // the shape stays
        QJsonObject blend = edit::setMaskProperty(d, a, QStringLiteral("mask1"), QStringLiteral("invert"), true).doc;
        blend = edit::setMaskProperty(blend, a, QStringLiteral("mask1"), QStringLiteral("opacity"), 0.5).doc;
        blend = edit::resetMask(blend, a, QStringLiteral("mask1"), QStringLiteral("blend")).doc;
        QVERIFY(!maskOf(blend, a, QStringLiteral("mask1")).contains(QStringLiteral("invert")));
        QVERIFY(!maskOf(blend, a, QStringLiteral("mask1")).contains(QStringLiteral("opacity")));
        QVERIFY(maskOf(blend, a, QStringLiteral("mask1")).contains(QStringLiteral("feather"))); // other groups stay
        const edit::Result shape = edit::resetMask(edit::setMaskProperty(d, a, QStringLiteral("mask1"), QStringLiteral("center"), QJsonArray{1.0, 2.0}).doc,
                                                   a, QStringLiteral("mask1"), QStringLiteral("shape"));
        QVERIFY(shape.ok);
        QCOMPARE(maskOf(shape.doc, a, QStringLiteral("mask1")).value(QStringLiteral("center")), maskOf(d, a, QStringLiteral("mask1")).value(QStringLiteral("center")));
        QVERIFY(!edit::resetMask(d, a, QStringLiteral("mask1"), QStringLiteral("everything")).ok);
    }

    void mattesAreSetClearedAndTakeTheLayerAbove()
    {
        const QJsonObject d = plain(); // actors: camera, plate, title, bar
        QCOMPARE(edit::layerAbove(d, QStringLiteral("plate")), QStringLiteral("title"));
        QCOMPARE(edit::layerAbove(d, QStringLiteral("bar")), QString());
        const edit::Result r = edit::setMatte(d, QStringLiteral("plate"), QStringLiteral("above"), QStringLiteral("luma"), true);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.id, QStringLiteral("title"));
        const QJsonObject m = actorOf(r.doc, QStringLiteral("plate")).value(QStringLiteral("matte")).toObject();
        QCOMPARE(m.value(QStringLiteral("source")).toString(), QStringLiteral("title"));
        QCOMPARE(m.value(QStringLiteral("mode")).toString(), QStringLiteral("luma"));
        QVERIFY(m.value(QStringLiteral("invert")).toBool());
        QVERIFY(edit::setMatte(d, QStringLiteral("bar"), QStringLiteral("above")).error.contains(QStringLiteral("no layer above")));
        QVERIFY(!edit::setMatte(d, QStringLiteral("plate"), QStringLiteral("plate")).ok);
        QVERIFY(!edit::setMatte(d, QStringLiteral("plate"), QStringLiteral("camera")).ok);
        QVERIFY(!edit::setMatte(d, QStringLiteral("plate"), QStringLiteral("title"), QStringLiteral("gamma")).ok);
        // a loop is refused
        const QJsonObject back = edit::setMatte(d, QStringLiteral("title"), QStringLiteral("plate")).doc;
        QVERIFY(!edit::setMatte(back, QStringLiteral("plate"), QStringLiteral("title")).ok);
        const edit::Result cleared = edit::clearMatte(r.doc, QStringLiteral("plate"));
        QVERIFY(cleared.ok);
        QVERIFY(!actorOf(cleared.doc, QStringLiteral("plate")).contains(QStringLiteral("matte")));
        QVERIFY(!edit::clearMatte(d, QStringLiteral("plate")).ok);
    }

    // ---- the panel logic -----------------------------------------------------------------------------
    void maskRowsSayWhatEachMaskDoes()
    {
        const QJsonObject doc = golden(QStringLiteral("02_combine_modes"));
        const QJsonArray rows = ui::maskRows(doc, QStringLiteral("plate"), 0.0);
        QCOMPARE(int(rows.size()), 4);
        QVERIFY(rows.at(0).toObject().value(QStringLiteral("modeLocked")).toBool());
        QVERIFY(!rows.at(1).toObject().value(QStringLiteral("modeLocked")).toBool());
        QCOMPARE(rows.at(1).toObject().value(QStringLiteral("mode")).toString(), QStringLiteral("subtract"));
        QVERIFY(rows.at(1).toObject().value(QStringLiteral("summary")).toString().contains(QStringLiteral("Cuts")));
        QCOMPARE(rows.at(0).toObject().value(QStringLiteral("label")).toString(), QStringLiteral("Rectangle 1"));
        QCOMPARE(rows.at(3).toObject().value(QStringLiteral("label")).toString(), QStringLiteral("Ellipse 2"));
        const QJsonArray iris = ui::maskRows(golden(QStringLiteral("01_iris_feather")), QStringLiteral("plate"), 0.8);
        QVERIFY(iris.at(0).toObject().value(QStringLiteral("keyed")).toArray().contains(QStringLiteral("feather")));
        QVERIFY(iris.at(0).toObject().value(QStringLiteral("summary")).toString().contains(QStringLiteral("Soft edge")));
        QVERIFY(ui::maskRows(plain(), QStringLiteral("plate"), 0.0).isEmpty()); // the empty state
    }

    void theMattePanelOffersCandidatesAndAnAboveLayer()
    {
        const QJsonObject none = ui::mattePanel(plain(), QStringLiteral("plate"));
        QVERIFY(!none.value(QStringLiteral("has")).toBool());
        QCOMPARE(none.value(QStringLiteral("above")).toString(), QStringLiteral("title"));
        QVERIFY(none.value(QStringLiteral("summary")).toString().contains(QStringLiteral("No matte")));
        QStringList ids;
        for (const QJsonValue &c : none.value(QStringLiteral("candidates")).toArray())
            ids << c.toObject().value(QStringLiteral("id")).toString();
        QVERIFY(!ids.contains(QStringLiteral("plate")) && !ids.contains(QStringLiteral("camera")));
        QVERIFY(ids.contains(QStringLiteral("title")) && ids.contains(QStringLiteral("bar")));
        const QJsonObject d = edit::setMatte(plain(), QStringLiteral("plate"), QStringLiteral("title")).doc;
        const QHash<QString, QRectF> rest{{QStringLiteral("title"), QRectF(10, 20, 300, 80)}};
        const QJsonObject on = ui::mattePanel(d, QStringLiteral("plate"), rest);
        QVERIFY(on.value(QStringLiteral("has")).toBool());
        QVERIFY(on.value(QStringLiteral("summary")).toString().contains(QStringLiteral("only where")));
        QCOMPARE(on.value(QStringLiteral("sourceBox")).toArray().at(2).toDouble(), 300.0);
        // title cannot take plate as its matte any more: that would be a loop, and the panel says so
        for (const QJsonValue &c : ui::mattePanel(d, QStringLiteral("title")).value(QStringLiteral("candidates")).toArray())
            if (c.toObject().value(QStringLiteral("id")).toString() == QLatin1String("plate"))
                QVERIFY(!c.toObject().value(QStringLiteral("ok")).toBool());
        // the source's own panel warns that it is not drawn
        QVERIFY(!ui::mattePanel(d, QStringLiteral("title")).value(QStringLiteral("warnings")).toArray().isEmpty());
    }

    void theGizmoDrawsTheEdgeAndADottedFeatherOutline()
    {
        const QJsonObject d = edit::setMaskProperty(edit::setMaskProperty(withMask(QStringLiteral("rect")), QStringLiteral("plate"), QStringLiteral("mask1"),
                                                    QStringLiteral("feather"), 20.0).doc,
                                                    QStringLiteral("plate"), QStringLiteral("mask1"), QStringLiteral("expansion"), 10.0).doc;
        const QJsonObject g = ui::maskGizmo(d, QStringLiteral("plate"), QStringLiteral("mask1"), 0.0);
        QVERIFY(g.value(QStringLiteral("ok")).toBool());
        const QJsonArray outline = g.value(QStringLiteral("outline")).toArray(), edge = g.value(QStringLiteral("edge")).toArray(),
                         soft = g.value(QStringLiteral("featherOutline")).toArray();
        QCOMPARE(int(outline.size()), 4);
        QCOMPARE(int(soft.size()), 4);
        // the edge is 10 px outside the shape, the dotted outline 20 px outside the edge
        QVERIFY(near(outline.at(0).toArray().at(0).toDouble() - edge.at(0).toArray().at(0).toDouble(), 10.0, 1e-9));
        QVERIFY(near(edge.at(0).toArray().at(0).toDouble() - soft.at(0).toArray().at(0).toDouble(), 20.0, 1e-9));
        bool feather = false;
        for (const QJsonValue &h : g.value(QStringLiteral("handles")).toArray())
            feather |= h.toObject().value(QStringLiteral("kind")).toString() == QLatin1String("feather");
        QVERIFY(feather);
        QVERIFY(ui::maskGizmo(plain(), QStringLiteral("plate"), QStringLiteral("none"), 0.0).value(QStringLiteral("ok")).toBool() == false);
        QVERIFY(ui::maskGizmo(withMask(), QStringLiteral("plate"), QStringLiteral("mask1"), 0.0).value(QStringLiteral("featherOutline")).toArray().isEmpty());
    }

    void dragNumbers()
    {
        QCOMPARE(ui::featherFromDrag(10.0, 7.3), 17.5);
        QCOMPARE(ui::featherFromDrag(10.0, -50.0), 0.0);
        QCOMPARE(ui::featherFromDrag(990.0, 500.0), 1000.0);
        const QJsonObject r = ui::shapeFromDrag(QStringLiteral("rect"), 100, 100, 50, 80);
        QCOMPARE(r.value(QStringLiteral("box")).toArray().at(0).toDouble(), 50.0); // dragged up and to the left still gives x0 < x1
        QCOMPARE(r.value(QStringLiteral("box")).toArray().at(3).toDouble(), 100.0);
        const QJsonObject e = ui::shapeFromDrag(QStringLiteral("ellipse"), 100, 100, 140, 120, true);
        QCOMPARE(e.value(QStringLiteral("center")).toArray().at(0).toDouble(), 100.0);
        QCOMPARE(e.value(QStringLiteral("radii")).toArray().at(0).toDouble(), 40.0);
        const QJsonObject sq = ui::shapeFromDrag(QStringLiteral("rect"), 0, 0, 100, 40, false, true);
        QCOMPARE(sq.value(QStringLiteral("box")).toArray().at(3).toDouble(), 100.0);
        QVERIFY(ui::shapeFromDrag(QStringLiteral("rect"), 5, 5, 6, 5).isEmpty());
    }

    void layerRowsShowMaskAndMatteBadges()
    {
        const QJsonObject d = edit::setMatte(withMask(), QStringLiteral("bar"), QStringLiteral("title")).doc;
        QJsonObject plate, bar, title;
        for (const QJsonValue &v : ui::layerRows(d, 0.0)) {
            const QJsonObject r = v.toObject();
            if (r.value(QStringLiteral("id")).toString() == QLatin1String("plate")) plate = r;
            if (r.value(QStringLiteral("id")).toString() == QLatin1String("bar")) bar = r;
            if (r.value(QStringLiteral("id")).toString() == QLatin1String("title")) title = r;
        }
        QCOMPARE(plate.value(QStringLiteral("maskCount")).toInt(), 1);
        QVERIFY(plate.value(QStringLiteral("badges")).toArray().contains(QStringLiteral("1 mask")));
        QCOMPARE(bar.value(QStringLiteral("matteSource")).toString(), QStringLiteral("title"));
        QVERIFY(title.value(QStringLiteral("isMatteSource")).toBool());
    }

    // ---- MCP tools: one parity test each -------------------------------------------------------------
    void toolsAreListed()
    {
        for (const QString &n : {QStringLiteral("add_scene_mask"), QStringLiteral("set_scene_mask"), QStringLiteral("remove_scene_mask_key"),
                                 QStringLiteral("edit_scene_mask_point"), QStringLiteral("remove_scene_mask"), QStringLiteral("duplicate_scene_mask"),
                                 QStringLiteral("reorder_scene_mask"), QStringLiteral("reset_scene_mask"), QStringLiteral("set_scene_matte"),
                                 QStringLiteral("clear_scene_matte")}) {
            QVERIFY2(tools::toolNames().contains(n), qPrintable(n));
            QVERIFY2(tools::isEditTool(n), qPrintable(n));
        }
        QVERIFY(tools::toolNames().contains(QStringLiteral("describe_scene")));
        QVERIFY(tools::toolNames().contains(QStringLiteral("render_frame")));
    }

    void toolAddSceneMask()
    {
        const auto run = [](const QJsonObject &args) { return tools::run(QStringLiteral("add_scene_mask"), args, plain()); };
        const ui::Outcome o = run({{"actor", "plate"}, {"shape", "ellipse"}, {"feather", 8.0}});
        QVERIFY(o.ok);
        QCOMPARE(o.doc, edit::addMask(plain(), QStringLiteral("plate"), QStringLiteral("ellipse"), {}, {{"feather", 8.0}}).doc);
        QCOMPARE(o.info.value(QStringLiteral("mask")).toString(), QStringLiteral("mask1"));
        // dragged out on the preview
        const ui::Outcome drag = run({{"actor", "plate"}, {"shape", "rect"}, {"drag", QJsonArray{100, 100, 400, 300}}});
        QVERIFY(drag.ok);
        QCOMPARE(maskOf(drag.doc, QStringLiteral("plate"), QStringLiteral("mask1")).value(QStringLiteral("box")).toArray().at(2).toDouble(), 400.0);
        // freehand
        QJsonArray stroke;
        for (int i = 0; i < 300; ++i)
            stroke.append(QJsonArray{500.0 + 200.0 * std::cos(i * 0.021), 400.0 + 150.0 * std::sin(i * 0.021)});
        const ui::Outcome free = run({{"actor", "plate"}, {"shape", "path"}, {"stroke", stroke}});
        QVERIFY2(free.ok, qPrintable(free.error));
        QVERIFY(free.info.value(QStringLiteral("points")).toInt() >= 3);
        // arguments
        QVERIFY(run({{"shape", "rect"}}).error.contains(QStringLiteral("'actor'")));
        QVERIFY(run({{"actor", "plate"}}).error.contains(QStringLiteral("'shape'")));
        QVERIFY(run({{"actor", "plate"}, {"shape", "rect"}, {"feather", "soft"}}).error.contains(QStringLiteral("'feather'")));
        QVERIFY(run({{"actor", "plate"}, {"shape", "rect"}, {"drag", QJsonArray{1, 2}}}).error.contains(QStringLiteral("'drag'")));
        QVERIFY(run({{"actor", "plate"}, {"shape", "rect"}, {"drag", QJsonArray{1, 1, 2, 1}}}).error.contains(QStringLiteral("too small")));
        QVERIFY(run({{"actor", "plate"}, {"shape", "path"}, {"stroke", QJsonArray{QJsonArray{1, 1}, QJsonArray{2, 2}}}}).error.contains(QStringLiteral("3 different")));
        QVERIFY(!run({{"actor", "plate"}, {"shape", "rect"}, {"mode", "subtract"}}).ok); // first mask
    }

    void toolSetSceneMask()
    {
        const auto run = [](const QJsonObject &args, const QJsonObject &doc) { return tools::run(QStringLiteral("set_scene_mask"), args, doc); };
        const QJsonObject d = withMask(QStringLiteral("ellipse"));
        const ui::Outcome o = run({{"actor", "plate"}, {"mask", "mask1"}, {"property", "feather"}, {"value", 9.0}, {"key", true}, {"t", 0.5}}, d);
        QVERIFY(o.ok);
        QCOMPARE(o.doc, edit::setMaskProperty(d, QStringLiteral("plate"), QStringLiteral("mask1"), QStringLiteral("feather"), 9.0, 0.5, true).doc);
        QVERIFY(run({{"actor", "plate"}, {"mask", "mask1"}, {"property", "invert"}, {"value", true}}, d).ok);
        QVERIFY(run({{"mask", "mask1"}, {"property", "feather"}, {"value", 1.0}}, d).error.contains(QStringLiteral("'actor'")));
        QVERIFY(run({{"actor", "plate"}, {"property", "feather"}, {"value", 1.0}}, d).error.contains(QStringLiteral("'mask'")));
        QVERIFY(run({{"actor", "plate"}, {"mask", "mask1"}, {"value", 1.0}}, d).error.contains(QStringLiteral("'property'")));
        QVERIFY(run({{"actor", "plate"}, {"mask", "mask1"}, {"property", "feather"}}, d).error.contains(QStringLiteral("'value'")));
        QVERIFY(run({{"actor", "plate"}, {"mask", "mask1"}, {"property", "feather"}, {"value", 1.0}, {"t", "x"}}, d).error.contains(QStringLiteral("'t'")));
        QVERIFY(run({{"actor", "plate"}, {"mask", "ghost"}, {"property", "feather"}, {"value", 1.0}}, d).error.contains(QStringLiteral("no mask")));
    }

    void toolRemoveSceneMaskKey()
    {
        const auto keyed = []() {
            return edit::setMaskProperty(withMask(QStringLiteral("ellipse")), QStringLiteral("plate"), QStringLiteral("mask1"),
                                         QStringLiteral("feather"), 30.0, 1.0, true).doc;
        };
        const ui::Outcome o = tools::run(QStringLiteral("remove_scene_mask_key"),
                                         {{"actor", "plate"}, {"mask", "mask1"}, {"property", "feather"}, {"t", 1.0}}, keyed());
        QVERIFY(o.ok);
        QCOMPARE(o.doc, edit::removeMaskKeyframe(keyed(), QStringLiteral("plate"), QStringLiteral("mask1"), QStringLiteral("feather"), 1.0).doc);
        QVERIFY(tools::run(QStringLiteral("remove_scene_mask_key"), {{"actor", "plate"}, {"mask", "mask1"}, {"property", "feather"}}, keyed())
                    .error.contains(QStringLiteral("'t'")));
    }

    void toolEditSceneMaskPoint()
    {
        const QJsonObject d = withMask(QStringLiteral("path"));
        const ui::Outcome o = tools::run(QStringLiteral("edit_scene_mask_point"),
                                         {{"actor", "plate"}, {"mask", "mask1"}, {"op", "move"}, {"index", 1}, {"x", 800.0}, {"y", 300.0}}, d);
        QVERIFY(o.ok);
        QCOMPARE(o.doc, edit::editMaskPoint(d, QStringLiteral("plate"), QStringLiteral("mask1"), QStringLiteral("move"), 1, 800.0, 300.0).doc);
        QVERIFY(tools::run(QStringLiteral("edit_scene_mask_point"), {{"actor", "plate"}, {"mask", "mask1"}, {"op", "insert"}, {"index", 0}}, d).ok);
        QVERIFY(tools::run(QStringLiteral("edit_scene_mask_point"), {{"actor", "plate"}, {"mask", "mask1"}, {"op", "move"}}, d).error.contains(QStringLiteral("'index'")));
        QVERIFY(tools::run(QStringLiteral("edit_scene_mask_point"), {{"actor", "plate"}, {"mask", "mask1"}, {"op", "move"}, {"index", 0.5}}, d).error.contains(QStringLiteral("whole number")));
        QVERIFY(!tools::run(QStringLiteral("edit_scene_mask_point"), {{"actor", "plate"}, {"mask", "mask1"}, {"op", "move"}, {"index", 0}}, d).ok); // no x, y
    }

    void toolRemoveSceneMask()
    {
        const QJsonObject d = withMask();
        const ui::Outcome o = tools::run(QStringLiteral("remove_scene_mask"), {{"actor", "plate"}, {"mask", "mask1"}}, d);
        QVERIFY(o.ok);
        QCOMPARE(o.doc, edit::removeMask(d, QStringLiteral("plate"), QStringLiteral("mask1")).doc);
        QVERIFY(!actorOf(o.doc, QStringLiteral("plate")).contains(QStringLiteral("masks")));
        QVERIFY(tools::run(QStringLiteral("remove_scene_mask"), {{"actor", "plate"}}, d).error.contains(QStringLiteral("'mask'")));
    }

    void toolDuplicateSceneMask()
    {
        const QJsonObject d = withMask();
        const ui::Outcome o = tools::run(QStringLiteral("duplicate_scene_mask"), {{"actor", "plate"}, {"mask", "mask1"}}, d);
        QVERIFY(o.ok);
        QCOMPARE(o.doc, edit::duplicateMask(d, QStringLiteral("plate"), QStringLiteral("mask1")).doc);
        QCOMPARE(o.info.value(QStringLiteral("mask")).toString(), QStringLiteral("mask12"));
        QVERIFY(tools::run(QStringLiteral("duplicate_scene_mask"), {{"mask", "mask1"}}, d).error.contains(QStringLiteral("'actor'")));
    }

    void toolReorderSceneMask()
    {
        const QJsonObject d = edit::addMask(withMask(), QStringLiteral("plate"), QStringLiteral("ellipse"), {}, {{"mode", "subtract"}}).doc;
        const ui::Outcome bad = tools::run(QStringLiteral("reorder_scene_mask"), {{"actor", "plate"}, {"mask", "mask2"}, {"to_index", 0}}, d);
        QVERIFY(!bad.ok);
        QVERIFY(bad.error.contains(QStringLiteral("first mask must be")));
        const QJsonObject two = edit::addMask(withMask(), QStringLiteral("plate"), QStringLiteral("ellipse")).doc;
        const ui::Outcome o = tools::run(QStringLiteral("reorder_scene_mask"), {{"actor", "plate"}, {"mask", "mask2"}, {"to_index", 0}}, two);
        QVERIFY(o.ok);
        QCOMPARE(o.doc, edit::moveMask(two, QStringLiteral("plate"), QStringLiteral("mask2"), 0).doc);
        QVERIFY(tools::run(QStringLiteral("reorder_scene_mask"), {{"actor", "plate"}, {"mask", "mask2"}}, two).error.contains(QStringLiteral("'to_index'")));
    }

    void toolResetSceneMask()
    {
        const QJsonObject d = edit::setMaskProperty(withMask(), QStringLiteral("plate"), QStringLiteral("mask1"), QStringLiteral("feather"), 4.0).doc;
        const ui::Outcome o = tools::run(QStringLiteral("reset_scene_mask"), {{"actor", "plate"}, {"mask", "mask1"}, {"group", "edge"}}, d);
        QVERIFY(o.ok);
        QCOMPARE(o.doc, edit::resetMask(d, QStringLiteral("plate"), QStringLiteral("mask1"), QStringLiteral("edge")).doc);
        QVERIFY(tools::run(QStringLiteral("reset_scene_mask"), {{"actor", "plate"}, {"mask", "mask1"}}, d).error.contains(QStringLiteral("'group'")));
    }

    void toolSetSceneMatte()
    {
        const ui::Outcome o = tools::run(QStringLiteral("set_scene_matte"),
                                         {{"actor", "plate"}, {"source", "above"}, {"mode", "luma"}, {"invert", true}, {"hide_source", false}}, plain());
        QVERIFY(o.ok);
        QCOMPARE(o.doc, edit::setMatte(plain(), QStringLiteral("plate"), QStringLiteral("above"), QStringLiteral("luma"), true, false).doc);
        QCOMPARE(o.info.value(QStringLiteral("source")).toString(), QStringLiteral("title"));
        QVERIFY(tools::run(QStringLiteral("set_scene_matte"), {{"actor", "plate"}}, plain()).error.contains(QStringLiteral("'source'")));
        QVERIFY(tools::run(QStringLiteral("set_scene_matte"), {{"actor", "plate"}, {"source", "title"}, {"invert", "yes"}}, plain()).error.contains(QStringLiteral("'invert'")));
    }

    void toolClearSceneMatte()
    {
        const QJsonObject d = edit::setMatte(plain(), QStringLiteral("plate"), QStringLiteral("title")).doc;
        const ui::Outcome o = tools::run(QStringLiteral("clear_scene_matte"), {{"actor", "plate"}}, d);
        QVERIFY(o.ok);
        QCOMPARE(o.doc, edit::clearMatte(d, QStringLiteral("plate")).doc);
        QVERIFY(!tools::run(QStringLiteral("clear_scene_matte"), {{"actor", "plate"}}, plain()).ok);
    }

    void describeSceneCarriesMasksAndMattes()
    {
        const QJsonObject d = edit::setMatte(withMask(), QStringLiteral("bar"), QStringLiteral("title")).doc;
        const QJsonObject out = tools::describe({{"t", 0.0}}, d);
        QVERIFY(out.value(QStringLiteral("ok")).toBool(true));
        bool sawMask = false, sawMatte = false;
        for (const QJsonValue &v : out.value(QStringLiteral("actors")).toArray()) {
            const QJsonObject r = v.toObject();
            if (r.value(QStringLiteral("id")).toString() == QLatin1String("plate"))
                sawMask = r.value(QStringLiteral("masks")).toArray().size() == 1;
            if (r.value(QStringLiteral("id")).toString() == QLatin1String("bar"))
                sawMatte = r.value(QStringLiteral("matte")).toObject().value(QStringLiteral("source")).toString() == QLatin1String("title");
        }
        QVERIFY(sawMask && sawMatte);
    }
};

QTEST_APPLESS_MAIN(TestSceneMask)
#include "tst_scenemask.moc"
