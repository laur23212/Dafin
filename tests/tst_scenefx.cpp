// Dafin: Scene Title motion expressions (wiggle, loop, link, time offset, expression whitelist, overshoot and bounce
// eases), core only (no Skia, no GL): tier A against tools/scene-ref/fx/golden (every modified property at every
// frame and a third of a frame later, every matrix of every frame, 1e-9 relative), the loader's refusals (the
// reference's exact sentences), the expression language, the edit API, the panel logic and one parity test per
// MCP tool (docs/scene-titles.md, "Motion expressions (v2)").

#include "core/scene/SceneFx.h"
#include "core/scene/SceneFxEdit.h"
#include "core/scene/SceneFxUi.h"
#include "core/scene/SceneMotionTools.h"
#include "core/scene/SceneMotion.h"
#include "core/scene/SceneTitle.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtTest>

#include <cmath>

using namespace drift;

namespace {

QJsonValue readJsonValue(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QJsonDocument d = QJsonDocument::fromJson(f.readAll());
    return d.isArray() ? QJsonValue(d.array()) : QJsonValue(d.object());
}

QJsonObject readJson(const QString &path)
{
    return readJsonValue(path).toObject();
}

QString fxScene(const QString &name)
{
    return QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/fx/scenes/%1.scene.json").arg(name);
}

QHash<QString, QRectF> refBoxes(const QString &scene)
{
    static const QJsonObject all = readJson(QStringLiteral(DRIFT_TEST_DATA_DIR "/scene-fx/rest_boxes.json"));
    QHash<QString, QRectF> out;
    const QJsonObject s = all.value(scene).toObject();
    for (auto it = s.begin(); it != s.end(); ++it) {
        const QJsonArray b = it.value().toArray();
        out.insert(it.key(), QRectF(QPointF(b.at(0).toDouble(), b.at(1).toDouble()), QPointF(b.at(2).toDouble(), b.at(3).toDouble())));
    }
    return out;
}

// |a - b| <= 1e-9 * max(1, |a|) on every number; structure must match. Returns the first difference.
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
        if (x.keys() != y.keys())
            return QStringLiteral("%1: keys %2 vs %3").arg(path, x.keys().join(','), y.keys().join(','));
        for (auto it = x.begin(); it != x.end(); ++it)
            if (const QString d = compareJson(it.value(), y.value(it.key()), path + QLatin1Char('.') + it.key()); !d.isEmpty())
                return d;
        return {};
    }
    return a == b ? QString() : QStringLiteral("%1: differs").arg(path);
}

const QStringList kScenes = {QStringLiteral("01_wiggle"), QStringLiteral("02_loop"), QStringLiteral("03_link"),
                             QStringLiteral("04_ease_offset"), QStringLiteral("05_expr"), QStringLiteral("06_chain")};

std::optional<scene::Scene> loadFx(const QString &name, QString *error = nullptr)
{
    return scene::loadScene(readJson(fxScene(name)), {}, error);
}

// A copy of the 01_wiggle scene with another motionFx list.
QJsonObject withFx(const QJsonArray &fx, int version = 2)
{
    QJsonObject d = readJson(fxScene(QStringLiteral("01_wiggle")));
    d.insert(QStringLiteral("version"), version);
    d.insert(QStringLiteral("motionFx"), fx);
    return d;
}

// A scene with keyed properties and no motion modifiers: the base of the edit and tool tests.
QJsonObject base()
{
    QJsonObject d = readJson(fxScene(QStringLiteral("02_loop")));
    d.remove(QStringLiteral("motionFx"));
    return d;
}

QJsonObject itemOf(const QJsonObject &doc, const QString &id)
{
    for (const QJsonValue &v : doc.value(QStringLiteral("motionFx")).toArray())
        if (v.toObject().value(QStringLiteral("id")).toString() == id)
            return v.toObject();
    return {};
}

namespace edit = drift::scene::edit;
namespace ui = drift::scene::ui;
namespace tools = drift::scene::tools;

} // namespace

class TestSceneFx : public QObject
{
    Q_OBJECT

private slots:
    // The noise is the K1 function; the new eases are plain closed forms. Pinned from the reference.
    void easesAndNoiseArePinned()
    {
        scene::Ease o, b;
        o.kind = scene::Ease::Overshoot;
        b.kind = scene::Ease::Bounce;
        QCOMPARE(o(0.0), 0.0);
        QCOMPARE(o(1.0), 1.0);
        QCOMPARE(b(0.0), 0.0);
        QCOMPARE(b(1.0), 1.0);
        QVERIFY(std::abs(o(0.25) - 0.8174096875000003) < 1e-12);
        QVERIFY(std::abs(o(0.5) - 1.0876975) < 1e-12);
        QVERIFY(std::abs(o(0.75) - 1.0641365625) < 1e-12);
        QVERIFY(std::abs(b(0.25) - 0.47265625) < 1e-12);
        QVERIFY(std::abs(b(0.5) - 0.765625) < 1e-12);
        QVERIFY(std::abs(b(0.75) - 0.97265625) < 1e-12);
        QVERIFY(o(0.5) > 1.0); // it really runs past the end
        QVERIFY(std::abs(scene::motion::noise(0.37, 3.0, 7, 1) - 0.02966919905017895) < 1e-12);
    }

    void valuesMatchReference_data()
    {
        QTest::addColumn<QString>("name");
        for (const QString &n : kScenes)
            QTest::newRow(qPrintable(n)) << n;
    }

    // Tier A: every modified property at every frame and one third of a frame later.
    void valuesMatchReference()
    {
        QFETCH(QString, name);
        static const QJsonObject golden = readJson(QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/fx/golden/values.json"));
        QVERIFY(!golden.isEmpty());
        QString error;
        const std::optional<scene::Scene> sc = loadFx(name, &error);
        QVERIFY2(sc, qPrintable(error));
        QVERIFY(sc->motion && sc->motion->fxGraph);
        const QJsonObject g = golden.value(name).toObject();
        const QJsonArray times = g.value(QStringLiteral("times")).toArray();
        const QJsonObject values = g.value(QStringLiteral("values")).toObject();
        QVERIFY(!values.isEmpty());
        for (auto it = values.begin(); it != values.end(); ++it) {
            const auto prop = sc->motion->fxGraph->props.constFind(it.key());
            QVERIFY2(prop != sc->motion->fxGraph->props.constEnd(), qPrintable(it.key()));
            QVERIFY2(prop->fx, qPrintable(it.key() + QStringLiteral(" has no modifiers")));
            const QJsonArray rows = it.value().toArray();
            QCOMPARE(rows.size(), times.size());
            for (int i = 0; i < rows.size(); ++i) {
                const scene::motion::Vec v = prop->at(times.at(i).toDouble());
                QJsonArray got;
                for (double x : v)
                    got << x;
                const QString d = compareJson(rows.at(i), got, QStringLiteral("%1 %2 t=%3").arg(name, it.key()).arg(times.at(i).toDouble()));
                QVERIFY2(d.isEmpty(), qPrintable(d));
            }
            QCOMPARE(prop->fx->hits.load(), 0);
        }
    }

    void matricesMatchReference_data()
    {
        QTest::addColumn<QString>("name");
        for (const QString &n : kScenes)
            QTest::newRow(qPrintable(n)) << n;
    }

    // Tier A: every frame, every sample, every drawn actor's H and opacity, every null's Mworld.
    void matricesMatchReference()
    {
        QFETCH(QString, name);
        static const QJsonObject golden = readJson(QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/fx/golden/matrices.json"));
        QVERIFY(!golden.isEmpty());
        QString error;
        const std::optional<scene::Scene> sc = loadFx(name, &error);
        QVERIFY2(sc, qPrintable(error));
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

    // A scene without motionFx evaluates exactly as before: no chain on any track.
    void scenesWithoutFxCarryNoChains()
    {
        QString error;
        const std::optional<scene::Scene> sc = scene::loadScene(readJson(QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/motion/scenes/06_parent_chain.scene.json")), {}, &error);
        QVERIFY2(sc, qPrintable(error));
        QVERIFY(!sc->motion->fxGraph);
        for (const scene::Actor &a : sc->actors) {
            const auto n = sc->motion->nodes.constFind(a.id);
            if (n != sc->motion->nodes.constEnd())
                QVERIFY(!n->transform.rotationDeg.fx && !n->transform.opacity.fx && !n->depthPx.fx);
        }
    }

    void refusalsMatchReference()
    {
        const QJsonArray cases = readJsonValue(QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/fx/golden/refusals.json")).toArray();
        QVERIFY(cases.size() >= 60);
        for (const QJsonValue &c : cases) {
            const QJsonObject o = c.toObject();
            QString error;
            const std::optional<scene::Scene> sc = scene::loadScene(o.value(QStringLiteral("doc")).toObject(), {}, &error);
            QVERIFY2(!sc, qPrintable(QStringLiteral("not refused: ") + o.value(QStringLiteral("name")).toString()));
            QCOMPARE(error, o.value(QStringLiteral("error")).toString());
        }
    }

    void disabledItemsDoNotCount()
    {
        // A cycle made of one disabled link is no cycle, and a disabled wiggle changes nothing.
        QJsonArray fx = {QJsonObject{{"id", "a"}, {"type", "link"}, {"target", "bar.transform.opacity"}, {"source", "title.transform.opacity"}},
                         QJsonObject{{"id", "b"}, {"type", "link"}, {"target", "title.transform.opacity"}, {"source", "bar.transform.opacity"}, {"enabled", false}}};
        QString error;
        const std::optional<scene::Scene> sc = scene::loadScene(withFx(fx), {}, &error);
        QVERIFY2(sc, qPrintable(error));
        const auto &g = sc->motion->fxGraph->props;
        QCOMPARE(g.value(QStringLiteral("title.transform.opacity")).at(0.5), scene::motion::Vec{1.0});
        fx = {QJsonObject{{"id", "w"}, {"type", "wiggle"}, {"target", "title.transform.position"}, {"amp", 9}, {"enabled", false}}};
        const std::optional<scene::Scene> s2 = scene::loadScene(withFx(fx), {}, &error);
        QVERIFY2(s2, qPrintable(error));
        const auto &p = s2->motion->fxGraph->props.value(QStringLiteral("title.transform.position"));
        QCOMPARE(p.at(0.7), p.rawAt(0.7));
    }

    // A result that is not finite between two frames never reaches the matrices: the plain keyframe value is used and
    // the chain counts it (the load check already refuses what happens on a frame or a key time).
    void nonFiniteBetweenFramesFallsBack()
    {
        const QJsonArray fx = {QJsonObject{{"id", "e"}, {"type", "expr"}, {"target", "bar.transform.opacity"}, {"expr", "1 / (time - 0.41)"}}};
        QString error;
        const std::optional<scene::Scene> sc = scene::loadScene(withFx(fx), {}, &error);
        QVERIFY2(sc, qPrintable(error)); // 0.41 is not a frame or a key time
        const auto &p = sc->motion->fxGraph->props.value(QStringLiteral("bar.transform.opacity"));
        QCOMPARE(p.at(0.41), p.rawAt(0.41));
        QCOMPARE(p.fx->hits.load(), 1);
        QVERIFY(p.at(0.5)[0] != p.rawAt(0.5)[0]);
        QCOMPARE(p.fx->hits.load(), 1);
    }

    // The same expression as a string and as its JSON AST gives the same numbers, and the AST round-trips.
    void stringAndJsonAstAreTheSameExpression()
    {
        using namespace scene::motion;
        const QString src = QStringLiteral("clamp(mapRange(time, 0.2, 1.2, 0, 1), 0, 1) * -(value + 2) / 4 - min(1, 2, 3) + lerp(0, 10, 0.25)");
        const Expr a = fx::parseExpression(src, QStringLiteral("t"));
        const QJsonValue j = fx::exprToJson(a);
        const Expr b = fx::parseExpression(j, QStringLiteral("t"));
        QCOMPARE(QJsonDocument(j.toObject()).toJson(QJsonDocument::Compact), QJsonDocument(fx::exprToJson(b).toObject()).toJson(QJsonDocument::Compact));
        const auto none = [](const Expr &, double &) { return false; };
        for (double t : {0.0, 0.3, 0.7, 1.5}) {
            double x = 0, y = 0;
            QString w;
            QVERIFY(fx::evalExpr(a, t, 3.0, 0.0, none, x, &w));
            QVERIFY(fx::evalExpr(b, t, 3.0, 0.0, none, y, &w));
            QCOMPARE(x, y);
        }
        double r = 0;
        QVERIFY(fx::evalExpr(fx::parseExpression(QStringLiteral("2 + 3 * 4 - 6 / 3"), QStringLiteral("t")), 0, 0, 0, none, r, nullptr));
        QCOMPARE(r, 12.0); // precedence
        QVERIFY(fx::evalExpr(fx::parseExpression(QStringLiteral("sin(0) + cos(0) + noise(0.37, 3, 7, 1)"), QStringLiteral("t")), 0, 0, 0, none, r, nullptr));
        QVERIFY(std::abs(r - (1.0 + 0.02966919905017895)) < 1e-12);
        QString what;
        QVERIFY(!fx::evalExpr(fx::parseExpression(QStringLiteral("1 / (value - 3)"), QStringLiteral("t")), 0, 3.0, 0, none, r, &what));
        QCOMPARE(what, QStringLiteral("a division by zero"));
        QCOMPARE(fx::exprProps(fx::parseExpression(QStringLiteral("prop(\"a.depthPx\") + prop(\"b.zoom\")"), QStringLiteral("t"))),
                 (QStringList{QStringLiteral("a.depthPx"), QStringLiteral("b.zoom")}));
    }

    void targetablePropertiesListEverythingAddressable()
    {
        QString error;
        const std::optional<scene::Scene> sc = loadFx(QStringLiteral("01_wiggle"), &error);
        QVERIFY2(sc, qPrintable(error));
        const auto props = scene::motion::fx::targetableProperties(*sc, *sc->motion);
        QSet<QString> have;
        for (const auto &p : props)
            have.insert(p.path);
        for (const char *want : {"camera.zoom", "camera.position", "title.transform.position", "title.transform.rotationDeg", "title.depthPx",
                                 "bar.transform.opacity"})
            QVERIFY2(have.contains(QString::fromLatin1(want)), want);
        QVERIFY(!have.contains(QStringLiteral("camera.transform.position")));
        for (const auto &p : props)
            if (p.path == QLatin1String("title.transform.position"))
                QCOMPARE(p.dims, 2);
    }


    // ---- edit API and panel logic --------------------------------------------------------------------
    void editApiAddsChecksAndRemoves()
    {
        const QJsonObject d = base();
        QVERIFY(!d.contains(QStringLiteral("motionFx")));
        const edit::Result w = edit::addWiggle(d, QStringLiteral("title.transform.position"), 3.0, 10.0);
        QVERIFY2(w.ok, qPrintable(w.error));
        QCOMPARE(w.id, QStringLiteral("wiggle"));
        QCOMPARE(itemOf(w.doc, QStringLiteral("wiggle")).value(QStringLiteral("seed")).toInt(), 1);
        const edit::Result w2 = edit::addWiggle(w.doc, QStringLiteral("subtitle.transform.opacity"), 2.0, 0.1);
        QVERIFY2(w2.ok, qPrintable(w2.error));
        QCOMPARE(w2.id, QStringLiteral("wiggle2"));
        QCOMPARE(itemOf(w2.doc, QStringLiteral("wiggle2")).value(QStringLiteral("seed")).toInt(), 2); // another pattern by default
        // a document that was not edited stays what it was; the first edit says version 2
        QCOMPARE(w.doc.value(QStringLiteral("version")).toInt(), 2);
        // the loader's own sentences come back
        QVERIFY(!edit::addWiggle(d, QStringLiteral("ghost.transform.position"), 3.0, 10.0).ok);
        QVERIFY(!edit::addWiggle(d, QStringLiteral("title.transform.position"), 0.0, 10.0).ok);
        QVERIFY(!edit::addLoop(d, QStringLiteral("plate.transform.opacity")).ok); // nothing to loop
        // a loop of the same property changes its mode instead of piling up
        const edit::Result l = edit::addLoop(d, QStringLiteral("title.transform.position"));
        QVERIFY2(l.ok, qPrintable(l.error));
        const edit::Result l2 = edit::addLoop(l.doc, QStringLiteral("title.transform.position"), QStringLiteral("pingpong"));
        QCOMPARE(l2.doc.value(QStringLiteral("motionFx")).toArray().size(), 1);
        QCOMPARE(itemOf(l2.doc, l.id).value(QStringLiteral("mode")).toString(), QStringLiteral("pingpong"));
        // removing the last one takes the key away again
        const edit::Result gone = edit::removeMotion(l.doc, l.id);
        QVERIFY(gone.ok);
        QVERIFY(!gone.doc.contains(QStringLiteral("motionFx")));
        QVERIFY(!edit::removeMotion(d, QStringLiteral("nothing")).ok);
        // by property: every modifier of it, a component included
        const edit::Result two = edit::addWiggle(w.doc, QStringLiteral("title.transform.position.y"), 1.0, 4.0);
        QVERIFY2(two.ok, qPrintable(two.error));
        QCOMPARE(edit::removeMotion(two.doc, QStringLiteral("title.transform.position")).doc.value(QStringLiteral("motionFx")).toArray().size(), 0);
    }

    void panelLogic()
    {
        const QJsonObject d = base();
        const QJsonObject menu = ui::addMotionMenu(d, QStringLiteral("title.transform.position"));
        QVERIFY(menu.value(QStringLiteral("ok")).toBool());
        QStringList kinds;
        for (const QJsonValue &e : menu.value(QStringLiteral("entries")).toArray()) {
            kinds << e.toObject().value(QStringLiteral("kind")).toString();
            QVERIFY(!e.toObject().value(QStringLiteral("summary")).toString().isEmpty());
        }
        QCOMPARE(kinds, QStringList({QStringLiteral("wiggle"), QStringLiteral("loop"), QStringLiteral("link"), QStringLiteral("delay"), QStringLiteral("formula")}));
        // an unkeyed property cannot loop, and the entry says why in a sentence
        const QJsonObject flat = ui::addMotionMenu(d, QStringLiteral("plate.transform.opacity"));
        for (const QJsonValue &e : flat.value(QStringLiteral("entries")).toArray()) {
            const QJsonObject o = e.toObject();
            if (o.value(QStringLiteral("kind")).toString() == QLatin1String("loop")) {
                QVERIFY(!o.value(QStringLiteral("enabled")).toBool());
                QVERIFY(o.value(QStringLiteral("reason")).toString().contains(QStringLiteral("key this property")));
            }
            if (o.value(QStringLiteral("kind")).toString() == QLatin1String("wiggle"))
                QVERIFY(o.value(QStringLiteral("enabled")).toBool());
        }
        QVERIFY(!ui::addMotionMenu(d, QStringLiteral("title.transform.nope")).value(QStringLiteral("ok")).toBool());
        // the panels: sliders with a default, a range and a plain tooltip
        const QJsonObject wig = ui::motionPanel(d, QStringLiteral("wiggle"), QStringLiteral("title.transform.position"));
        QCOMPARE(wig.value(QStringLiteral("sliders")).toArray().size(), 3);
        for (const QJsonValue &sv : wig.value(QStringLiteral("sliders")).toArray()) {
            const QJsonObject o = sv.toObject();
            QVERIFY(o.value(QStringLiteral("min")).toDouble() < o.value(QStringLiteral("max")).toDouble());
            QVERIFY(!o.value(QStringLiteral("tooltip")).toString().isEmpty());
            QVERIFY(!o.contains(QStringLiteral("expr")));
        }
        QCOMPARE(ui::motionPanel(d, QStringLiteral("loop"), QStringLiteral("title.transform.position")).value(QStringLiteral("choices")).toArray().at(0).toObject().value(QStringLiteral("options")).toArray().size(), 3);
        QVERIFY(!ui::motionPanel(d, QStringLiteral("magic"), QStringLiteral("title.transform.position")).value(QStringLiteral("ok")).toBool());
        // the pickwhip lists every property and refuses a loop with the loader's reason
        const ui::Outcome a = ui::addMotion(d, QStringLiteral("link"), QStringLiteral("subtitle.transform.opacity"),
                                            {{QStringLiteral("source"), QStringLiteral("bar.transform.opacity")}});
        QVERIFY2(a.ok, qPrintable(a.error));
        bool sawSelf = false, sawCycle = false, sawOk = false;
        for (const QJsonValue &v : ui::pickwhipTargets(a.doc, QStringLiteral("bar.transform.opacity"))) {
            const QJsonObject o = v.toObject();
            if (o.value(QStringLiteral("path")).toString() == QLatin1String("bar.transform.opacity"))
                sawSelf = !o.value(QStringLiteral("ok")).toBool();
            if (o.value(QStringLiteral("path")).toString() == QLatin1String("subtitle.transform.opacity"))
                sawCycle = !o.value(QStringLiteral("ok")).toBool() && !o.value(QStringLiteral("reason")).toString().isEmpty();
            if (o.value(QStringLiteral("ok")).toBool())
                sawOk = true;
        }
        QVERIFY(sawSelf);
        QVERIFY(sawCycle);
        QVERIFY(sawOk);
        // badges and rows
        const QJsonObject st = ui::motionState(a.doc, 0.5);
        QVERIFY(st.value(QStringLiteral("badges")).toObject().contains(QStringLiteral("subtitle.transform.opacity")));
        QCOMPARE(st.value(QStringLiteral("badges")).toObject().value(QStringLiteral("subtitle.transform.opacity")).toArray().at(0).toString(), QStringLiteral("linked"));
        const QJsonObject row = st.value(QStringLiteral("items")).toArray().at(0).toObject();
        QVERIFY(row.value(QStringLiteral("label")).toString().endsWith(QLatin1Char('.')));
        QVERIFY(row.contains(QStringLiteral("value")));
        QVERIFY(ui::motionState(d, 0.0).contains(QStringLiteral("empty")));
        // a wiggle of a position reads "up to 12 px", not "12, 12 px"; the pick whip offers each part of a vector
        const ui::Outcome wg = ui::addMotion(d, QStringLiteral("wiggle"), QStringLiteral("title.transform.position"));
        QVERIFY(wg.ok);
        QVERIFY2(ui::motionRows(wg.doc).at(0).toObject().value(QStringLiteral("label")).toString().contains(QStringLiteral("up to 12 px.")),
                 qPrintable(ui::motionRows(wg.doc).at(0).toObject().value(QStringLiteral("label")).toString()));
        QStringList paths;
        for (const QJsonValue &v : ui::pickwhipTargets(d, QStringLiteral("bar.transform.opacity")))
            paths << v.toObject().value(QStringLiteral("path")).toString();
        QVERIFY(paths.contains(QStringLiteral("title.transform.position.x")));
        QVERIFY(!paths.contains(QStringLiteral("title.transform.position"))); // a vector cannot be followed by a single number
    }

    // ---- MCP tools: one parity test each -------------------------------------------------------------
    void toolsAreListed()
    {
        for (const QString &n : {QStringLiteral("add_scene_wiggle"), QStringLiteral("add_scene_loop"), QStringLiteral("add_scene_link"),
                                 QStringLiteral("set_scene_time_offset"), QStringLiteral("add_scene_expression"), QStringLiteral("set_scene_motion"),
                                 QStringLiteral("reroll_scene_wiggle"), QStringLiteral("reset_scene_motion"), QStringLiteral("remove_scene_motion"),
                                 QStringLiteral("set_scene_key_feel")}) {
            QVERIFY2(tools::toolNames().contains(n), qPrintable(n));
            QVERIFY2(tools::isEditTool(n), qPrintable(n));
        }
        QVERIFY(tools::toolNames().contains(QStringLiteral("list_scene_motion")));
        QVERIFY(!tools::isEditTool(QStringLiteral("list_scene_motion")));
        QVERIFY(tools::toolNames().contains(QStringLiteral("describe_scene")));
        QVERIFY(tools::toolNames().contains(QStringLiteral("render_frame")));
    }

    void toolAddSceneWiggle()
    {
        const auto run = [](const QJsonObject &args, const QJsonObject &doc = base()) { return tools::run(QStringLiteral("add_scene_wiggle"), args, doc); };
        const ui::Outcome o = run({{"target", "title.transform.position"}, {"freq_hz", 3.0}, {"amount", 10.0}});
        QVERIFY2(o.ok, qPrintable(o.error));
        QCOMPARE(o.doc, edit::addWiggle(base(), QStringLiteral("title.transform.position"), 3.0, 10.0).doc);
        QCOMPARE(o.info.value(QStringLiteral("id")).toString(), QStringLiteral("wiggle"));
        // without numbers: the property's own sensible amount (12 px for a position)
        const ui::Outcome d = run({{"target", "title.transform.position"}});
        QVERIFY(d.ok);
        QCOMPARE(itemOf(d.doc, QStringLiteral("wiggle")).value(QStringLiteral("amp")).toArray().at(0).toDouble(), 12.0);
        QVERIFY(run({{"freq_hz", 1.0}}).error.contains(QStringLiteral("'target'")));
        QVERIFY(run({{"target", "title.transform.position"}, {"freq_hz", "fast"}}).error.contains(QStringLiteral("'freq_hz'")));
        QVERIFY(run({{"target", "title.transform.position"}, {"seed", 1.5}}).error.contains(QStringLiteral("whole number")));
        QVERIFY(run({{"target", "title.transform.position"}, {"amount", "big"}}).error.contains(QStringLiteral("'amount'")));
        QVERIFY(!run({{"target", "nothing.transform.position"}}).ok);
    }

    void toolAddSceneLoop()
    {
        const auto run = [](const QJsonObject &args, const QJsonObject &doc = base()) { return tools::run(QStringLiteral("add_scene_loop"), args, doc); };
        const ui::Outcome o = run({{"target", "title.transform.position"}, {"mode", "pingpong"}});
        QVERIFY2(o.ok, qPrintable(o.error));
        QCOMPARE(o.doc, edit::addLoop(base(), QStringLiteral("title.transform.position"), QStringLiteral("pingpong")).doc);
        QVERIFY(run({}).error.contains(QStringLiteral("'target'")));
        QVERIFY(run({{"target", "title.transform.position"}, {"mode", 3}}).error.contains(QStringLiteral("'mode'")));
        QVERIFY(!run({{"target", "title.transform.position"}, {"mode", "forever"}}).ok);
        QVERIFY(!run({{"target", "plate.transform.opacity"}}).ok);
        QVERIFY(run({{"target", "title.transform.position.x"}}).error.contains(QStringLiteral("whole property")));
    }

    void toolAddSceneLink()
    {
        const auto run = [](const QJsonObject &args, const QJsonObject &doc = base()) { return tools::run(QStringLiteral("add_scene_link"), args, doc); };
        const ui::Outcome o = run({{"target", "subtitle.transform.opacity"}, {"source", "bar.transform.scale.x"}, {"scale", 0.5}, {"offset", 0.1}});
        QVERIFY2(o.ok, qPrintable(o.error));
        QCOMPARE(o.doc, edit::addLink(base(), QStringLiteral("subtitle.transform.opacity"), QStringLiteral("bar.transform.scale.x"), 0.5, 0.1).doc);
        QVERIFY(run({{"source", "bar.transform.scale"}}).error.contains(QStringLiteral("'target'")));
        QVERIFY(run({{"target", "subtitle.transform.opacity"}}).error.contains(QStringLiteral("'source'")));
        QVERIFY(run({{"target", "subtitle.transform.opacity"}, {"source", "bar.transform.scale"}, {"scale", "x"}}).error.contains(QStringLiteral("'scale'")));
        // a loop is refused with the loader's sentence
        QVERIFY(!run({{"target", "bar.transform.opacity"}, {"source", "bar.transform.opacity"}}).ok);
        const ui::Outcome a = run({{"target", "subtitle.transform.opacity"}, {"source", "bar.transform.opacity"}});
        QVERIFY(a.ok);
        QVERIFY(!run({{"target", "bar.transform.opacity"}, {"source", "subtitle.transform.opacity"}}, a.doc).ok);
    }

    void toolSetSceneTimeOffset()
    {
        const auto run = [](const QJsonObject &args, const QJsonObject &doc = base()) { return tools::run(QStringLiteral("set_scene_time_offset"), args, doc); };
        const ui::Outcome o = run({{"target", "title.transform.position"}, {"seconds", 0.4}});
        QVERIFY2(o.ok, qPrintable(o.error));
        QCOMPARE(o.doc, edit::setTimeOffset(base(), QStringLiteral("title.transform.position"), 0.4).doc);
        // 0 takes it away again
        const ui::Outcome z = run({{"target", "title.transform.position"}, {"seconds", 0.0}}, o.doc);
        QVERIFY(z.ok);
        QVERIFY(!z.doc.contains(QStringLiteral("motionFx")));
        QVERIFY(run({{"seconds", 1.0}}).error.contains(QStringLiteral("'target'")));
        QVERIFY(run({{"target", "title.transform.position"}}).error.contains(QStringLiteral("'seconds'")));
        QVERIFY(!run({{"target", "title.transform.position"}, {"seconds", 100000.0}}).ok);
    }

    void toolAddSceneExpression()
    {
        const auto run = [](const QJsonObject &args, const QJsonObject &doc = base()) { return tools::run(QStringLiteral("add_scene_expression"), args, doc); };
        const ui::Outcome o = run({{"target", "subtitle.transform.opacity"}, {"expr", "clamp(value + 0.2 * sin(time * 3), 0, 1)"}});
        QVERIFY2(o.ok, qPrintable(o.error));
        QCOMPARE(o.doc, edit::addExpression(base(), QStringLiteral("subtitle.transform.opacity"), QStringLiteral("clamp(value + 0.2 * sin(time * 3), 0, 1)")).doc);
        // the same formula as the JSON AST
        const QJsonObject ast{{"op", "+"}, {"args", QJsonArray{QJsonObject{{"var", "value"}}, 0.1}}};
        QVERIFY2(run({{"target", "subtitle.transform.opacity"}, {"expr", ast}}).ok, "json ast");
        QVERIFY(run({{"expr", "1"}}).error.contains(QStringLiteral("'target'")));
        QVERIFY(run({{"target", "subtitle.transform.opacity"}}).error.contains(QStringLiteral("'expr'")));
        // nothing outside the whitelist
        QVERIFY(!run({{"target", "subtitle.transform.opacity"}, {"expr", "system(1)"}}).ok);
        QVERIFY(!run({{"target", "subtitle.transform.opacity"}, {"expr", "1 / 0"}}).ok);
    }

    void toolSetSceneMotion()
    {
        const auto run = [](const QJsonObject &args, const QJsonObject &doc) { return tools::run(QStringLiteral("set_scene_motion"), args, doc); };
        const QJsonObject d = edit::addWiggle(base(), QStringLiteral("title.transform.position"), 3.0, 10.0).doc;
        const ui::Outcome o = run({{"id", "wiggle"}, {"field", "freqHz"}, {"value", 5.0}}, d);
        QVERIFY2(o.ok, qPrintable(o.error));
        QCOMPARE(o.doc, edit::setMotion(d, QStringLiteral("wiggle"), QStringLiteral("freqHz"), 5.0).doc);
        const ui::Outcome off = run({{"id", "wiggle"}, {"field", "enabled"}, {"value", false}}, d);
        QVERIFY(off.ok);
        QVERIFY(!itemOf(off.doc, QStringLiteral("wiggle")).value(QStringLiteral("enabled")).toBool(true));
        QVERIFY(run({{"field", "freqHz"}, {"value", 5.0}}, d).error.contains(QStringLiteral("'id'")));
        QVERIFY(run({{"id", "wiggle"}, {"value", 5.0}}, d).error.contains(QStringLiteral("'field'")));
        QVERIFY(run({{"id", "wiggle"}, {"field", "freqHz"}}, d).error.contains(QStringLiteral("'value'")));
        QVERIFY(run({{"id", "ghost"}, {"field", "freqHz"}, {"value", 5.0}}, d).error.contains(QStringLiteral("no motion")));
        QVERIFY(run({{"id", "wiggle"}, {"field", "colour"}, {"value", 5.0}}, d).error.contains(QStringLiteral("not a field")));
        QVERIFY(!run({{"id", "wiggle"}, {"field", "freqHz"}, {"value", 100000.0}}, d).ok); // the loader's limit
    }

    void toolRerollSceneWiggle()
    {
        const QJsonObject d = edit::addWiggle(base(), QStringLiteral("title.transform.position"), 3.0, 10.0).doc;
        const ui::Outcome o = tools::run(QStringLiteral("reroll_scene_wiggle"), {{"id", "wiggle"}}, d);
        QVERIFY2(o.ok, qPrintable(o.error));
        QCOMPARE(o.doc, edit::rerollWiggle(d, QStringLiteral("wiggle")).doc);
        QCOMPARE(itemOf(o.doc, QStringLiteral("wiggle")).value(QStringLiteral("seed")).toInt(), 2);
        QVERIFY(tools::run(QStringLiteral("reroll_scene_wiggle"), {}, d).error.contains(QStringLiteral("'id'")));
        const QJsonObject l = edit::addLoop(base(), QStringLiteral("title.transform.position")).doc;
        QVERIFY(tools::run(QStringLiteral("reroll_scene_wiggle"), {{"id", "loop"}}, l).error.contains(QStringLiteral("not a wiggle")));
    }

    void toolResetSceneMotion()
    {
        QJsonObject d = edit::addWiggle(base(), QStringLiteral("title.transform.position"), 9.0, 77.0, 5).doc;
        const ui::Outcome o = tools::run(QStringLiteral("reset_scene_motion"), {{"id", "wiggle"}}, d);
        QVERIFY2(o.ok, qPrintable(o.error));
        QCOMPARE(o.doc, ui::resetMotion(d, QStringLiteral("wiggle")).doc);
        const QJsonObject w = itemOf(o.doc, QStringLiteral("wiggle"));
        QCOMPARE(w.value(QStringLiteral("freqHz")).toDouble(), 2.0);
        QCOMPARE(w.value(QStringLiteral("seed")).toInt(), 1);
        QCOMPARE(w.value(QStringLiteral("amp")).toArray().at(0).toDouble(), 12.0); // what the panel starts with for a position
        QCOMPARE(w.value(QStringLiteral("target")).toString(), QStringLiteral("title.transform.position")); // the target stays
        QVERIFY(tools::run(QStringLiteral("reset_scene_motion"), {}, d).error.contains(QStringLiteral("'id'")));
        QVERIFY(!tools::run(QStringLiteral("reset_scene_motion"), {{"id", "ghost"}}, d).ok);
    }

    void toolRemoveSceneMotion()
    {
        const QJsonObject d = edit::addWiggle(base(), QStringLiteral("title.transform.position"), 3.0, 10.0).doc;
        const ui::Outcome o = tools::run(QStringLiteral("remove_scene_motion"), {{"id", "wiggle"}}, d);
        QVERIFY2(o.ok, qPrintable(o.error));
        QCOMPARE(o.doc, edit::removeMotion(d, QStringLiteral("wiggle")).doc);
        QVERIFY(tools::run(QStringLiteral("remove_scene_motion"), {{"id", "title.transform.position"}}, d).ok); // by property
        QVERIFY(tools::run(QStringLiteral("remove_scene_motion"), {{"id", "title"}}, d).ok);                    // by actor
        QVERIFY(tools::run(QStringLiteral("remove_scene_motion"), {}, d).error.contains(QStringLiteral("'id'")));
        QVERIFY(tools::run(QStringLiteral("remove_scene_motion"), {{"id", "ghost"}}, d).error.contains(QStringLiteral("nothing to remove")));
    }

    void toolSetSceneKeyFeel()
    {
        const auto run = [](const QJsonObject &args) { return tools::run(QStringLiteral("set_scene_key_feel"), args, base()); };
        const QJsonArray keys = base().value(QStringLiteral("actors")).toArray().at(3).toObject().value(QStringLiteral("transform")).toObject()
                                    .value(QStringLiteral("position")).toObject().value(QStringLiteral("keys")).toArray();
        QVERIFY(keys.size() >= 2);
        const double t0 = keys.at(0).toObject().value(QStringLiteral("t")).toDouble();
        const ui::Outcome o = run({{"target", "title.transform.position"}, {"t", t0}, {"ease", "overshoot"}});
        QVERIFY2(o.ok, qPrintable(o.error));
        QCOMPARE(o.doc, edit::setKeyEase(base(), QStringLiteral("title.transform.position"), t0, QStringLiteral("overshoot")).doc);
        QVERIFY(run({{"target", "title.transform.position"}, {"t", t0}, {"ease", "bounce"}}).ok);
        QVERIFY(run({{"t", t0}, {"ease", "bounce"}}).error.contains(QStringLiteral("'target'")));
        QVERIFY(run({{"target", "title.transform.position"}, {"ease", "bounce"}}).error.contains(QStringLiteral("'t'")));
        QVERIFY(run({{"target", "title.transform.position"}, {"t", t0}}).error.contains(QStringLiteral("'ease'")));
        QVERIFY(run({{"target", "title.transform.position"}, {"t", 0.123}, {"ease", "bounce"}}).error.contains(QStringLiteral("no key")));
        QVERIFY(run({{"target", "plate.transform.opacity"}, {"t", 0.0}, {"ease", "bounce"}}).error.contains(QStringLiteral("no keyframes")));
        QVERIFY(!run({{"target", "title.transform.position"}, {"t", t0}, {"ease", "wobbly"}}).ok);
    }

    void toolListSceneMotionAndDescribe()
    {
        const QJsonObject d = edit::addWiggle(base(), QStringLiteral("title.transform.position"), 3.0, 10.0).doc;
        const QJsonObject l = tools::listMotion({{"t", 0.5}, {"target", "title.transform.position"}, {"panel", "wiggle"}}, d);
        QVERIFY(l.value(QStringLiteral("ok")).toBool());
        QCOMPARE(l.value(QStringLiteral("items")).toArray().size(), 1);
        QVERIFY(l.contains(QStringLiteral("menu")));
        QVERIFY(l.contains(QStringLiteral("pickwhip")));
        QVERIFY(l.contains(QStringLiteral("panel")));
        QVERIFY(!tools::listMotion({{"t", "x"}}, d).value(QStringLiteral("ok")).toBool());
        QVERIFY(!tools::listMotion({{"target", "nope.transform.position"}}, d).value(QStringLiteral("ok")).toBool());
        // describe_scene carries the same motion section
        const QJsonObject desc = tools::describe({{"t", 0.5}}, d);
        QVERIFY(desc.value(QStringLiteral("ok")).toBool());
        QCOMPARE(desc.value(QStringLiteral("motion")).toObject().value(QStringLiteral("items")).toArray().size(), 1);
        QVERIFY(tools::describe({{"t", 0.5}}, base()).value(QStringLiteral("motion")).toObject().contains(QStringLiteral("empty")));
    }
};

QTEST_GUILESS_MAIN(TestSceneFx)
#include "tst_scenefx.moc"
