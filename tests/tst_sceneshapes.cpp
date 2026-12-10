// Dafin: Scene Title v2 shapes, core only (no Skia, no GL): the loader's rules for path actors and
// tier A of docs/scene-titles.md "Shapes and operators (v2)": the geometry of every path actor of the
// six golden scenes (flatten, trim, dashes, Offset Path, nested Repeater) against
// tools/scene-ref/shapes/golden/geometry.json to 1e-9 relative, plus the refusals and the spec's
// repeater numbers. Merge Paths outlines are tier B (the reference traces a raster mask); only their
// copies are compared here.

#include "core/scene/SceneShapes.h"
#include "core/scene/SceneShapesEdit.h"
#include "core/scene/SceneTitle.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtTest>

#include <cmath>

using namespace drift;
using namespace drift::scene;

namespace {
QJsonObject readJson(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

QString shapeScene(const QString &name)
{
    return QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/shapes/scenes/%1.scene.json").arg(name);
}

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

QJsonObject pathActor(const QJsonObject &extra = {})
{
    QJsonObject a{{QStringLiteral("id"), QStringLiteral("p")},
                  {QStringLiteral("type"), QStringLiteral("path")},
                  {QStringLiteral("points"), QJsonArray{QJsonArray{0, 0}, QJsonArray{100, 0}}},
                  {QStringLiteral("stroke"), QJsonObject{{QStringLiteral("width"), 4}}}};
    for (auto it = extra.begin(); it != extra.end(); ++it)
        a.insert(it.key(), it.value());
    return a;
}

QString parseError(const QJsonObject &actor, int version = 2)
{
    QString err;
    const auto spec = shapes::parsePath(actor, version, &err);
    return spec ? QString() : err;
}

QJsonObject op(const QString &type, const QJsonObject &fields = {})
{
    QJsonObject o = fields;
    o.insert(QStringLiteral("type"), type);
    return o;
}
} // namespace

class TstSceneShapes : public QObject
{
    Q_OBJECT
private slots:

    // The edit API (what the pen tool, the operator panel and the MCP scene_* tools call): every edit
    // loads, the four presets are exactly the operators of golden scenes 02-05 (anchor aside, which the
    // editor leaves to default to the shape's centre), and the refusals are the loader's.
    void editApi()
    {
        namespace e = drift::scene::edit;
        QJsonObject doc = readJson(shapeScene(QStringLiteral("01_pen_drawon")));
        doc.insert(QStringLiteral("version"), 2);
        auto r = e::addPath(doc, {QPointF(100, 100), QPointF(400, 300), QPointF(800, 100)}, false, QStringLiteral("pen"));
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.id, QStringLiteral("pen"));
        QVERIFY(!e::addPath(r.doc, {QPointF(0, 0)}).ok);                                  // one point
        QVERIFY(!e::addPath(r.doc, {QPointF(0, 0), QPointF(1, 1)}, true).ok);             // closed needs 3
        QVERIFY(!e::addPath(r.doc, {QPointF(0, 0), QPointF(1, 1)}, false, QStringLiteral("pen")).ok); // id taken
        r = e::setNode(r.doc, QStringLiteral("pen"), 1, QPointF(420, 280), QPointF(-60, 0), QPointF(60, 0));
        QVERIFY2(r.ok, qPrintable(r.error));
        r = e::setNode(r.doc, QStringLiteral("pen"), -1, QPointF(900, 400));              // append
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(!e::setNode(r.doc, QStringLiteral("pen"), 9, QPointF()).ok);
        r = e::removeNode(r.doc, QStringLiteral("pen"), 3);
        QVERIFY2(r.ok, qPrintable(r.error));
        r = e::setClosed(r.doc, QStringLiteral("pen"), true);
        r = e::setFill(r.doc, QStringLiteral("pen"), QStringLiteral("AQUA"));
        QVERIFY2(r.ok, qPrintable(r.error));
        r = e::setStroke(r.doc, QStringLiteral("pen"), {{QStringLiteral("width"), 14}, {QStringLiteral("dash"), QJsonArray{1, 26}}});
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(!e::setStroke(r.doc, QStringLiteral("pen"), {{QStringLiteral("cap"), QStringLiteral("pointy")}}).ok);
        r = e::setDrawOn(r.doc, QStringLiteral("pen"), 0.2, 1.2);
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(!e::setDrawOn(r.doc, QStringLiteral("pen"), 0.0, 0.0).ok);
        r = e::setTrim(r.doc, QStringLiteral("pen"), 0.1, 0.8, 0.0);
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(!e::setNode(doc, QStringLiteral("nobody"), 0, QPointF()).ok);

        // operators: geometry operators stay before repeaters whatever the order they are added in
        r = e::addOperator(r.doc, QStringLiteral("pen"), QStringLiteral("repeater"));
        r = e::addOperator(r.doc, QStringLiteral("pen"), QStringLiteral("offsetPath"), {{QStringLiteral("amount"), 10}});
        QVERIFY2(r.ok, qPrintable(r.error));
        QJsonArray ops;
        for (const QJsonValue &a : r.doc.value(QStringLiteral("actors")).toArray())
            if (a.toObject().value(QStringLiteral("id")).toString() == QLatin1String("pen"))
                ops = a.toObject().value(QStringLiteral("operators")).toArray();
        QCOMPARE(ops.at(0).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("offsetPath"));
        QCOMPARE(ops.at(1).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("repeater"));
        QVERIFY(!e::addOperator(r.doc, QStringLiteral("pen"), QStringLiteral("repeater"), {{QStringLiteral("count"), 300}}).ok);
        QVERIFY(!e::addOperator(r.doc, QStringLiteral("pen"), QStringLiteral("wobble")).ok);
        r = e::setOperator(r.doc, QStringLiteral("pen"), 1, {{QStringLiteral("count"), 7}});
        QVERIFY2(r.ok, qPrintable(r.error));
        r = e::removeOperator(r.doc, QStringLiteral("pen"), 0);
        r = e::clearOperators(r.doc, QStringLiteral("pen"));
        QVERIFY2(r.ok, qPrintable(r.error));

        const QStringList presets = e::operatorPresets();
        const QStringList scenes{QStringLiteral("02_radial_burst"), QStringLiteral("03_grid"), QStringLiteral("04_trail"),
                                 QStringLiteral("05_ripple")};
        QCOMPARE(presets.size(), scenes.size());
        for (int i = 0; i < presets.size(); ++i) {
            QJsonArray golden = readJson(shapeScene(scenes[i])).value(QStringLiteral("actors")).toArray().at(0).toObject()
                                    .value(QStringLiteral("operators")).toArray();
            for (int k = 0; k < golden.size(); ++k) {
                QJsonObject o = golden.at(k).toObject();
                o.remove(QStringLiteral("anchor"));
                golden.replace(k, o);
            }
            QCOMPARE(e::presetOperators(presets[i]), golden);
            const auto applied = e::applyOperatorPreset(r.doc, QStringLiteral("pen"), presets[i]);
            QVERIFY2(applied.ok, qPrintable(presets[i] + QStringLiteral(": ") + applied.error));
        }
        QVERIFY(!e::applyOperatorPreset(r.doc, QStringLiteral("pen"), QStringLiteral("nope")).ok);
    }
    void geometryMatchesReference()
    {
        const QJsonObject golden = readJson(QStringLiteral(DAFIN_SOURCE_DIR "/tools/scene-ref/shapes/golden/geometry.json"));
        QVERIFY(!golden.isEmpty());
        int compared = 0;
        for (auto sit = golden.begin(); sit != golden.end(); ++sit) {
            QString err;
            const auto sc = loadScene(readJson(shapeScene(sit.key())), {}, &err);
            QVERIFY2(sc, qPrintable(sit.key() + ": " + err));
            const QJsonObject times = sit.value().toObject();
            for (auto tit = times.begin(); tit != times.end(); ++tit) {
                const double t = tit.key().toDouble();
                const QJsonObject want = tit.value().toObject();
                QCOMPARE(want.keys().size() > 0, true);
                for (const Actor &a : sc->actors) {
                    if (a.type != QLatin1String("path"))
                        continue;
                    QVERIFY(a.path);
                    const Channels ch = channels(a, t);
                    const QJsonObject got = shapes::dumpGeometry(*a.path, t, ch.progress, ch.opacity);
                    const QString diff = compareJson(want.value(a.id), got, sit.key() + "@" + tit.key() + "/" + a.id);
                    QVERIFY2(diff.isEmpty(), qPrintable(diff));
                    ++compared;
                }
            }
        }
        QVERIFY2(compared >= 35, qPrintable(QString::number(compared)));
    }

    void version1FilesRefusePaths()
    {
        QJsonObject doc = readJson(shapeScene(QStringLiteral("02_radial_burst")));
        doc.insert(QStringLiteral("version"), 1);
        QString err;
        QVERIFY(!loadScene(doc, {}, &err));
        QVERIFY2(err.contains(QStringLiteral("need \"version\": 2")), qPrintable(err));
    }

    void loaderRefusesWhatTheSpecRefuses()
    {
        const auto has = [](const QJsonObject &a, const char *m) {
            const QString e = parseError(a);
            QVERIFY2(e.contains(QLatin1String(m)), qPrintable(e));
        };
        has(pathActor({{"stroke", QJsonObject{{"cap", "flat"}}}}), "stroke.cap");
        has(pathActor({{"operators", QJsonArray{op("repeater", {{"count", 257}})}}}), "repeater.count");
        has(pathActor({{"operators", QJsonArray{op("repeater", {{"count", 20}}), op("repeater", {{"count", 20}})}}}), "limit is 256");
        has(pathActor({{"operators", QJsonArray{op("offsetPath", {{"amount", 1}})}}}), "closed contours");
        has(pathActor({{"operators", QJsonArray{op("nope")}}}), "unknown operator");
        has(pathActor({{"closed", true}, {"points", QJsonArray{QJsonArray{0, 0}, QJsonArray{1, 1}}}}), "three nodes");
        has(pathActor({{"contours", QJsonArray{QJsonObject{{"points", QJsonArray{QJsonArray{0, 0}, QJsonArray{1, 1}}}, {"mode", "subtract"}}}}}),
            "first contour");
        QVERIFY(!parseError(pathActor({{"operators", QJsonArray{op("repeater", {{"count", 4}})}}})).size());
        QVERIFY(parseError(pathActor(), 1).contains(QStringLiteral("need \"version\": 2")));
    }

    void repeaterMatricesFollowTheSpec()
    {
        QString err;
        QJsonObject repeaterArgs;
        repeaterArgs.insert(QStringLiteral("count"), 3);
        repeaterArgs.insert(QStringLiteral("positionStep"), QJsonArray{10, 5});
        repeaterArgs.insert(QStringLiteral("rotationStepDeg"), 90);
        repeaterArgs.insert(QStringLiteral("scaleStep"), 0.5);
        repeaterArgs.insert(QStringLiteral("opacityStep"), -0.5);
        QJsonArray repeaterOps;
        repeaterOps.append(op("repeater", repeaterArgs));
        QJsonObject repeaterOverrides;
        repeaterOverrides.insert(QStringLiteral("operators"), repeaterOps);
        const auto spec = shapes::parsePath(pathActor(repeaterOverrides), 2, &err);
        QVERIFY2(spec, qPrintable(err));
        const auto c = shapes::repeaterCopies(spec->ops.first(), 1.0, QPointF(0, 0), 0.0);
        QCOMPARE(c.size(), 3);
        QVERIFY(std::abs(c[2].A[0] + 2.0) < 1e-12 && std::abs(c[2].A[3] + 2.0) < 1e-12 && std::abs(c[2].A[1]) < 1e-12);
        QCOMPARE(c[2].t, QPointF(20, 10));
        QCOMPARE(c[2].opacity, 0.0);
        QCOMPARE(c[0].A[0], 1.0);
    }

    void repeaterKeepsItsAnchorAndNeverMirrors()
    {
        QString err;
        const auto spec = shapes::parsePath(
            pathActor({{"operators", QJsonArray{op("repeater", {{"count", 5}, {"rotationStepDeg", 33}, {"scaleStep", 0.2}})}}}), 2, &err);
        for (const auto &c : shapes::repeaterCopies(spec->ops.first(), 1.0, QPointF(300, 200), 0.0)) {
            const double x = c.A[0] * 300 + c.A[1] * 200 + c.t.x(), y = c.A[2] * 300 + c.A[3] * 200 + c.t.y();
            QVERIFY(std::abs(x - 300) < 1e-9 && std::abs(y - 200) < 1e-9);
        }
        const auto clamp = shapes::parsePath(pathActor({{"operators", QJsonArray{op("repeater", {{"count", 4}, {"scaleStep", -0.5}})}}}), 2, &err);
        const auto cs = shapes::repeaterCopies(clamp->ops.first(), 1.0, QPointF(0, 0), 0.0);
        QCOMPARE(cs[0].A[0], 1.0);
        QCOMPARE(cs[1].A[0], 0.5);
        QCOMPARE(cs[2].A[0], 0.0);
        QCOMPARE(cs[3].A[0], 0.0);
    }

    void trimAndDash()
    {
        shapes::Contour line{{QPointF(0, 0), QPointF(100, 0)}, false};
        const auto t = shapes::trim(line, 0.5, 0.25, 0.0); // swapped
        QCOMPARE(t.size(), 1);
        QCOMPARE(t[0].pts.first(), QPointF(25, 0));
        QCOMPARE(t[0].pts.last(), QPointF(50, 0));
        QVERIFY(shapes::trim(line, 0.4, 0.4, 0.0).isEmpty());
        QString err;
        const auto d = shapes::dash(line, {10, 10}, 0.0, &err);
        QCOMPARE(d.size(), 5);
        QCOMPARE(d[1].pts.first(), QPointF(20, 0));
        const auto d2 = shapes::dash(line, {10, 10}, 5.0, &err);
        QCOMPARE(d2[0].pts.last(), QPointF(5, 0));
        QCOMPARE(d2[1].pts.first(), QPointF(15, 0));
        QVERIFY(shapes::dash(line, {0, 0}, 0.0, &err).isEmpty() && !err.isEmpty());
        shapes::Contour loop{{QPointF(0, 0), QPointF(100, 0), QPointF(100, 100), QPointF(0, 100)}, true};
        const auto parts = shapes::trim(loop, 0.0, 0.25, 0.9);
        QCOMPARE(parts.size(), 2);
        QVERIFY(shapes::trim(loop, 0.0, 1.0, 0.3)[0].closed);
    }

    void offsetPath()
    {
        shapes::Contour sq{{QPointF(0, 0), QPointF(10, 0), QPointF(10, 10), QPointF(0, 10)}, true};
        QString err;
        const auto m = shapes::offsetClosed(sq, 2, QStringLiteral("miter"), 4, &err);
        QCOMPARE(m.pts.size(), 4);
        QCOMPARE(m.pts[0], QPointF(-2, -2));
        QCOMPARE(shapes::offsetClosed(sq, 2, QStringLiteral("bevel"), 4, &err).pts.size(), 8);
        QVERIFY(shapes::offsetClosed(sq, 2, QStringLiteral("round"), 4, &err).pts.size() > 8);
        const auto s = shapes::offsetClosed(sq, -2, QStringLiteral("miter"), 4, &err);
        QCOMPARE(s.pts[0], QPointF(2, 2));
        QVERIFY(std::abs(std::abs(shapes::signedArea(m.pts)) - 196.0) < 1e-9);
        QVector<QPointF> rev{sq.pts.rbegin(), sq.pts.rend()};
        QVERIFY(std::abs(std::abs(shapes::signedArea(shapes::offsetClosed({rev, true}, 3, QStringLiteral("miter"), 4, &err).pts)) - 256.0) < 1e-9);
    }
};

QTEST_APPLESS_MAIN(TstSceneShapes)
#include "tst_sceneshapes.moc"
