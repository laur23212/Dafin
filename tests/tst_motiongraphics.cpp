// Dafin: the Motion Graphics workspace's core (docs/motion-graphics-workspace.md), headless: starter
// presets, pinned controls, authoring <-> clip documents, the Media library, updating the uses of an
// asset, the save -> insert -> edit round trip, and one parity test per MCP tool (MotionGraphicsTools).
#include "core/project/sources/SceneSource.h"
#include "core/scene/MotionGraphics.h"
#include "core/scene/MotionGraphicsTools.h"
#include "core/scene/SceneMotionTools.h"
#include "core/scene/SceneMotionUi.h"
#include "core/scene/SceneTitle.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>

using namespace drift;
using namespace drift::scene;

namespace {

QJsonObject build(const QString &preset, double dur = 6.0, const QString &aspect = QStringLiteral("16:9"))
{
    const mg::Outcome o = mg::newGraphic(preset, dur, aspect);
    if (!o.ok)
        qWarning() << preset << o.error;
    return o.doc;
}

QJsonObject actor(const QJsonObject &doc, const QString &id)
{
    for (const QJsonValue &a : doc.value(QStringLiteral("actors")).toArray())
        if (a.toObject().value(QStringLiteral("id")).toString() == id)
            return a.toObject();
    return {};
}

double zoomAt(const QJsonObject &doc, double t, const QJsonObject &params = {})
{
    return ui::cameraSummary(doc, t, params).value(QStringLiteral("zoom")).toDouble(-1);
}

QString textOf(const QJsonObject &doc, const QString &id, const QJsonObject &params = {})
{
    const auto sc = loadScene(doc, params);
    if (!sc)
        return QStringLiteral("<load failed>");
    const Actor *a = sc->actor(id);
    return a ? a->text : QStringLiteral("<no actor>");
}

QStringList pinnablePaths(const QJsonObject &doc)
{
    QStringList out;
    for (const QJsonValue &r : mg::pinnableProperties(doc))
        out << r.toObject().value(QStringLiteral("path")).toString();
    return out;
}

QJsonObject pinned(QJsonObject doc, const QStringList &paths)
{
    for (const QString &p : paths) {
        const mg::Outcome o = mg::pinProperty(doc, p);
        if (!o.ok)
            qWarning() << p << o.error;
        doc = o.doc;
    }
    return doc;
}

// A stand-in for the app's timeline, the same shape the parity tests give the tools: clips with a
// SceneSource, on tracks.
struct FakeHost : mg::tools::Host
{
    mg::AssetLibrary lib;
    QJsonObject session;          // the workspace's authoring document (empty: closed)
    QString sessionOrigin;        // clip id the session edits, empty for a new graphic
    struct C
    {
        QString id;
        int track = 0;
        double start = 0, duration = 0;
        SceneSource scene;
    };
    QList<C> clips;
    int nextId = 1;

    explicit FakeHost(const QString &root)
        : lib(root)
    {
    }
    mg::AssetLibrary &library() override { return lib; }
    QJsonObject sessionDocument() const override { return session; }
    bool sessionOpen() const override { return !session.isEmpty(); }
    bool setSessionDocument(const QJsonObject &doc, const QString &) override
    {
        session = doc;
        return true;
    }
    QString openSession(const QJsonObject &doc, const QString &originClipId) override
    {
        session = doc;
        sessionOrigin = originClipId;
        return QStringLiteral("session");
    }
    std::optional<mg::tools::ClipDoc> clipDocument(const QString &clipId) const override
    {
        for (const C &c : clips)
            if (c.id == clipId)
                return mg::tools::ClipDoc{c.scene.document, c.scene.params};
        return std::nullopt;
    }
    QString addSceneClip(const QJsonObject &doc, const QJsonObject &params, double at, int track, QString *) override
    {
        C c;
        c.id = QStringLiteral("clip%1").arg(nextId++);
        c.track = track < 0 ? 0 : track;
        c.start = at < 0 ? 0 : at;
        c.duration = doc.value(QStringLiteral("timing")).toObject().value(QStringLiteral("duration")).toDouble();
        c.scene.document = doc;
        c.scene.params = params;
        clips.append(c);
        return c.id;
    }
    QStringList sceneClipIds() const override
    {
        QStringList ids;
        for (const C &c : clips)
            ids << c.id;
        return ids;
    }
    bool replaceSceneClip(const QString &clipId, const QJsonObject &doc, const QJsonObject &params, const QString &) override
    {
        for (C &c : clips)
            if (c.id == clipId) {
                c.scene.document = doc;
                c.scene.params = params;
                return true;
            }
        return false;
    }
    QString sessionOriginClip() const override { return sessionOrigin; }
};

} // namespace

class MotionGraphicsTest : public QObject
{
    Q_OBJECT

private slots:
    void everyStarterPresetLoads()
    {
        const QJsonArray presets = mg::starterPresets();
        QCOMPARE(presets.size(), 6);
        QCOMPARE(presets.first().toObject().value(QStringLiteral("id")).toString(), QStringLiteral("title-zoom"));
        for (const QJsonValue &pv : presets) {
            const QString id = pv.toObject().value(QStringLiteral("id")).toString();
            for (const QJsonValue &av : mg::aspectChoices()) {
                const QString aspect = av.toObject().value(QStringLiteral("id")).toString();
                const mg::Outcome o = mg::newGraphic(id, 6.0, aspect);
                QVERIFY2(o.ok, qPrintable(id + QLatin1Char(' ') + aspect + QStringLiteral(": ") + o.error));
                QString err;
                const auto sc = loadScene(o.doc, {}, &err);
                QVERIFY2(sc, qPrintable(err));
                QCOMPARE(sc->duration, 6.0);
                QCOMPARE(o.doc.value(QStringLiteral("canvas")).toObject().value(QStringLiteral("width")).toInt(),
                         av.toObject().value(QStringLiteral("width")).toInt());
                QVERIFY(!actor(o.doc, QStringLiteral("camera")).isEmpty()); // every preset has the camera
                QVERIFY(sc->holdStart <= sc->holdEnd);
            }
        }
    }

    void presetsUseTheFeatureTheySay()
    {
        QCOMPARE(zoomAt(build(QStringLiteral("title-zoom")), 0.0), 1.0);
        QVERIFY(zoomAt(build(QStringLiteral("title-zoom")), 6.0) > 1.1);
        const QJsonObject dolly = build(QStringLiteral("title-dolly"));
        QCOMPARE(actor(dolly, QStringLiteral("plate")).value(QStringLiteral("depthPx")).toDouble(), 900.0);
        QVERIFY(actor(dolly, QStringLiteral("camera")).value(QStringLiteral("position")).isObject()); // keyed
        QVERIFY(!actor(build(QStringLiteral("lower-third-wipe")), QStringLiteral("plate")).value(QStringLiteral("masks")).toArray().isEmpty());
        QCOMPARE(build(QStringLiteral("badge-wiggle")).value(QStringLiteral("motionFx")).toArray().size(), 1);
        QVERIFY(!actor(build(QStringLiteral("burst-lines")), QStringLiteral("ray")).value(QStringLiteral("operators")).toArray().isEmpty());
        QCOMPARE(build(QStringLiteral("blank")).value(QStringLiteral("actors")).toArray().size(), 1);
    }

    void newGraphicRefusesInWords()
    {
        QVERIFY(mg::newGraphic(QStringLiteral("nope")).error.contains(QStringLiteral("no starter preset")));
        QVERIFY(mg::newGraphic({}, 0.1).error.contains(QStringLiteral("between 0.5 and 60")));
        QVERIFY(mg::newGraphic({}, 6, QStringLiteral("3:2")).error.contains(QStringLiteral("16:9, 9:16, 1:1 or 4:5")));
        const mg::Outcome o = mg::newGraphic({}, 4.0, {}, QStringLiteral("  Intro  "));
        QVERIFY(o.ok);
        QCOMPARE(o.doc.value(QStringLiteral("label")).toString(), QStringLiteral("Intro"));
        QCOMPARE(o.info.value(QStringLiteral("preset")).toString(), QStringLiteral("title-zoom"));
    }

    void pinnableListsTheBeginnerControls()
    {
        const QStringList paths = pinnablePaths(build(QStringLiteral("title-zoom")));
        for (const char *p : {"title.text", "title.font", "title.size", "accent.color", "subtitle.text", "camera.zoom.keys.1.v", "scene.speed"})
            QVERIFY2(paths.contains(QString::fromLatin1(p)), p);
        // Key times are never offered (Speed covers them); nor is a blank's speed (nothing moves).
        for (const QString &p : paths)
            QVERIFY(!p.endsWith(QStringLiteral(".t")));
        QVERIFY(!pinnablePaths(build(QStringLiteral("blank"))).contains(QStringLiteral("scene.speed")));
    }

    void pinUnpinEditRefuse()
    {
        QJsonObject doc = build(QStringLiteral("title-zoom"));
        mg::Outcome o = mg::pinProperty(doc, QStringLiteral("title.text"), QStringLiteral("Title text"));
        QVERIFY(o.ok);
        QCOMPARE(o.info.value(QStringLiteral("id")).toString(), QStringLiteral("mg_title_text"));
        doc = o.doc;
        QVERIFY(mg::pinProperty(doc, QStringLiteral("title.text")).error.contains(QStringLiteral("already")));
        QVERIFY(mg::pinProperty(doc, QStringLiteral("camera.zoom.keys.1.t")).error.contains(QStringLiteral("cannot be pinned")));
        QVERIFY(mg::pinProperty(doc, QStringLiteral("ghost.text")).error.contains(QStringLiteral("cannot be pinned")));
        doc = pinned(doc, {QStringLiteral("accent.color"), QStringLiteral("scene.speed")});
        QCOMPARE(mg::controls(doc).size(), 3);
        o = mg::editControl(doc, QStringLiteral("scene.speed"), QStringLiteral("How fast"), 0);
        QVERIFY(o.ok);
        QCOMPARE(mg::controls(o.doc).first().toObject().value(QStringLiteral("label")).toString(), QStringLiteral("How fast"));
        o = mg::unpinProperty(o.doc, QStringLiteral("accent.color"));
        QVERIFY(o.ok);
        QCOMPARE(mg::controls(o.doc).size(), 2);
        QVERIFY(mg::unpinProperty(o.doc, QStringLiteral("accent.color")).error.contains(QStringLiteral("not pinned")));
        // The authoring document keeps plain values: pinning never writes an expression into it.
        QCOMPARE(actor(o.doc, QStringLiteral("title")).value(QStringLiteral("text")).toString(), QStringLiteral("Your Title"));
    }

    void compiledControlsDriveTheScene()
    {
        const QJsonObject authoring = pinned(build(QStringLiteral("title-zoom")),
                                             {QStringLiteral("title.text"), QStringLiteral("accent.color"), QStringLiteral("title.font"),
                                              QStringLiteral("camera.zoom.keys.1.v")});
        const mg::Outcome c = mg::compile(authoring);
        QVERIFY2(c.ok, qPrintable(c.error));
        QCOMPARE(c.doc.value(QStringLiteral("params")).toArray().size(), 4);
        // Defaults: the clip looks exactly like the authoring document.
        QCOMPARE(textOf(c.doc, QStringLiteral("title")), QStringLiteral("Your Title"));
        QCOMPARE(zoomAt(c.doc, 6.0), zoomAt(authoring, 6.0));
        // Overrides drive the pinned values.
        const QJsonObject p{{QStringLiteral("mg_title_text"), QStringLiteral("Hello")},
                            {QStringLiteral("mg_camera_zoom_keys_1_v"), 1.5},
                            {QStringLiteral("mg_accent_color"), QJsonArray{255, 0, 0}},
                            {QStringLiteral("mg_title_font"), QStringLiteral("regular")}};
        QCOMPARE(textOf(c.doc, QStringLiteral("title"), p), QStringLiteral("Hello"));
        QVERIFY(std::abs(zoomAt(c.doc, 6.0, p) - 1.5) < 1e-9);
        const auto sc = loadScene(c.doc, p);
        QVERIFY(sc);
        QCOMPARE(sc->actor(QStringLiteral("title"))->font, QStringLiteral("regular"));
        // A font that is not in the scene is refused by the existing params check.
        QVERIFY(!loadScene(c.doc, {{QStringLiteral("mg_title_font"), QStringLiteral("comic")}}));
    }

    void speedScalesEveryMove()
    {
        const QJsonObject authoring = pinned(build(QStringLiteral("title-zoom")), {QStringLiteral("scene.speed")});
        const mg::Outcome c = mg::compile(authoring);
        QVERIFY2(c.ok, qPrintable(c.error));
        const double end = zoomAt(authoring, 6.0);
        QVERIFY(std::abs(zoomAt(c.doc, 3.0, {{QStringLiteral("mg_scene_speed"), 2.0}}) - end) < 1e-9); // twice as fast: done at 3 s
        QVERIFY(std::abs(zoomAt(c.doc, 3.0) - zoomAt(authoring, 3.0)) < 1e-9);                         // speed 1 = unchanged
        QVERIFY(zoomAt(c.doc, 6.0, {{QStringLiteral("mg_scene_speed"), 0.5}}) <= end + 1e-9);          // slower: clamped to the length
    }

    void speedScalesEntrancesExitsAndWiggles()
    {
        const QJsonObject authoring = pinned(build(QStringLiteral("badge-wiggle")), {QStringLiteral("scene.speed")});
        const mg::Outcome c = mg::compile(authoring);
        QVERIFY2(c.ok, qPrintable(c.error));
        const auto opacityAt = [&](double t, double speed) {
            const auto sc = loadScene(c.doc, {{QStringLiteral("mg_scene_speed"), speed}});
            return sc ? channels(*sc->actor(QStringLiteral("title")), t).opacity : -1.0;
        };
        // The title fades in over 0.25..0.75 s: at speed 2 it is done by 0.4 s, at speed 1 it is not.
        QVERIFY(opacityAt(0.4, 1.0) < 0.999);
        QCOMPARE(opacityAt(0.4, 2.0), 1.0);
        // The exit stays anchored to the end: fully visible a moment before it, gone at the end.
        QCOMPARE(opacityAt(5.3, 2.0), 1.0);
        QVERIFY(opacityAt(6.0, 2.0) < 0.01);
        // The wiggle's rate is bound to Speed too.
        QVERIFY(c.doc.value(QStringLiteral("motionFx")).toArray().first().toObject().value(QStringLiteral("freqHz")).isObject());
        QVERIFY(loadScene(c.doc, {{QStringLiteral("mg_scene_speed"), 0.5}}));
        // Open for editing at speed 2 writes the faster numbers in.
        const mg::Outcome back = mg::openForEditing(c.doc, {{QStringLiteral("mg_scene_speed"), 2.0}});
        QVERIFY2(back.ok, qPrintable(back.error));
        QCOMPARE(back.doc.value(QStringLiteral("motionFx")).toArray().first().toObject().value(QStringLiteral("freqHz")).toDouble(), 4.0);
        QCOMPARE(actor(back.doc, QStringLiteral("title")).value(QStringLiteral("in")).toObject().value(QStringLiteral("dur")).toDouble(), 0.25);
        // Speed 1: exactly the authoring document again.
        QCOMPARE(mg::openForEditing(c.doc).doc, authoring);
        // Never slower than keeps the entrances before the exits.
        double minS = 0;
        for (const QJsonValue &p : c.doc.value(QStringLiteral("params")).toArray())
            if (p.toObject().value(QStringLiteral("id")).toString() == QLatin1String("mg_scene_speed"))
                minS = p.toObject().value(QStringLiteral("min")).toDouble();
        QVERIFY(minS >= 0.5 && minS <= 1.0);
    }

    void graphEditorReadsAndWritesCurves()
    {
        QJsonObject doc = build(QStringLiteral("title-dolly"));
        QJsonArray curves = mg::keyCurves(doc);
        QJsonObject cam;
        for (const QJsonValue &c : curves)
            if (c.toObject().value(QStringLiteral("target")).toString() == QLatin1String("camera.position"))
                cam = c.toObject();
        QVERIFY(!cam.isEmpty());
        const QJsonObject seg = cam.value(QStringLiteral("segments")).toArray().first().toObject();
        QCOMPARE(seg.value(QStringLiteral("curve")).toArray().size(), 25);
        QCOMPARE(seg.value(QStringLiteral("bezier")).toArray().at(1).toDouble(), 0.0); // smoothstep = cubic-bezier(1/3, 0, 2/3, 1)
        // A handle drag writes a cubic-bezier through the existing key-feel tool, and reads back.
        const QString ease = mg::bezierEase(0.1, 0.9, 0.2, 1.4);
        QCOMPARE(ease, QStringLiteral("cubic-bezier(0.1, 0.9, 0.2, 1.4)"));
        const auto o = tools::run(QStringLiteral("set_scene_key_feel"),
                                  {{QStringLiteral("target"), QStringLiteral("camera.position")}, {QStringLiteral("t"), seg.value(QStringLiteral("t0"))},
                                   {QStringLiteral("ease"), ease}}, doc);
        QVERIFY2(o.ok, qPrintable(o.error));
        for (const QJsonValue &c : mg::keyCurves(o.doc))
            if (c.toObject().value(QStringLiteral("target")).toString() == QLatin1String("camera.position")) {
                const QJsonObject s = c.toObject().value(QStringLiteral("segments")).toArray().first().toObject();
                QCOMPARE(s.value(QStringLiteral("bezier")).toArray().at(3).toDouble(), 1.4);
                QVERIFY(s.value(QStringLiteral("curve")).toArray().at(18).toArray().at(1).toDouble() > 1.0); // overshoots
            }
        // Overshoot has no cubic, so no handles; the curve is still drawn.
        QVERIFY(mg::bezierEase(-1, 5, 2, -3) == QStringLiteral("cubic-bezier(0, 2, 1, -1)"));
    }

    void openForEditingGoesBack()
    {
        const QJsonObject authoring = pinned(build(QStringLiteral("title-zoom")),
                                             {QStringLiteral("title.text"), QStringLiteral("scene.speed"), QStringLiteral("camera.zoom.keys.1.v")});
        const QJsonObject clip = mg::compile(authoring).doc;
        // No overrides: exactly the authoring document again.
        mg::Outcome back = mg::openForEditing(clip);
        QVERIFY2(back.ok, qPrintable(back.error));
        QCOMPARE(back.doc, authoring);
        // The clip's values become plain values; the controls stay pinned.
        back = mg::openForEditing(clip, {{QStringLiteral("mg_title_text"), QStringLiteral("Edited")},
                                         {QStringLiteral("mg_scene_speed"), 2.0},
                                         {QStringLiteral("mg_camera_zoom_keys_1_v"), 1.3}});
        QVERIFY(back.ok);
        QCOMPARE(actor(back.doc, QStringLiteral("title")).value(QStringLiteral("text")).toString(), QStringLiteral("Edited"));
        QVERIFY(std::abs(zoomAt(back.doc, 3.0) - 1.3) < 1e-9);
        QCOMPARE(mg::controls(back.doc).size(), 3);
        QVERIFY(!back.doc.contains(QStringLiteral("params")));
        // A scene that never was a motion graphic comes back as it is.
        const QJsonObject plain = build(QStringLiteral("blank"));
        QCOMPARE(mg::openForEditing(mg::compile(plain).doc).doc.value(QStringLiteral("actors")), plain.value(QStringLiteral("actors")));
    }

    void stretchKeepsEntranceAndExit()
    {
        const QJsonObject clip = mg::compile(build(QStringLiteral("title-zoom"), 6.0)).doc;
        const auto sc = loadScene(clip);
        QVERIFY(sc);
        // A 12 s clip: the entrance plays at the start, the exit at the end; the middle holds.
        QCOMPARE(timeMap(*sc, 12.0, 0.3), 0.3);
        QVERIFY(std::abs(timeMap(*sc, 12.0, 11.9) - 5.9) < 1e-9);
        QVERIFY(sc->holdEnd > sc->holdStart);
    }

    void libraryStoresRevisions()
    {
        QTemporaryDir dir;
        mg::AssetLibrary lib(dir.path());
        QVERIFY(lib.list().isEmpty());
        const QJsonObject authoring = pinned(build(QStringLiteral("title-zoom")), {QStringLiteral("title.text")});
        QString err;
        const auto e1 = lib.save(authoring, QStringLiteral("Intro"), {}, QByteArray("png"), {}, &err);
        QVERIFY2(e1, qPrintable(err));
        QCOMPARE(e1->revision, 1);
        QVERIFY(QFile::exists(e1->folder + QStringLiteral("/thumb.png")));
        QVERIFY(!QFile::exists(e1->folder + QStringLiteral("/preview.png")));
        const auto doc = lib.load(e1->id);
        QVERIFY(doc);
        QVERIFY(mg::isInstanceOf(*doc, e1->id));
        QCOMPARE(doc->value(QStringLiteral("params")).toArray().size(), 1); // stored compiled
        const auto e2 = lib.save(authoring, QStringLiteral("Intro v2"), e1->id);
        QVERIFY(e2);
        QCOMPARE(e2->revision, 2);
        QCOMPARE(lib.list().size(), 1);
        QVERIFY(lib.rename(e1->id, QStringLiteral("Opening")));
        QCOMPARE(lib.find(e1->id)->name, QStringLiteral("Opening"));
        QCOMPARE(mg::assetInfo(*lib.load(e1->id)).value(QStringLiteral("name")).toString(), QStringLiteral("Opening"));
        QVERIFY(!lib.rename(e1->id, QStringLiteral("   "), &err));
        QVERIFY(!lib.load(QStringLiteral("../etc"), &err));
        QVERIFY(err.contains(QStringLiteral("no motion graphic")));
        QVERIFY(lib.remove(e1->id));
        QVERIFY(lib.list().isEmpty());
    }

    void updateInstanceKeepsValidValues()
    {
        QJsonObject authoring = pinned(build(QStringLiteral("title-zoom")), {QStringLiteral("title.text"), QStringLiteral("accent.color")});
        const QJsonObject oldParams{{QStringLiteral("mg_title_text"), QStringLiteral("Mine")},
                                    {QStringLiteral("mg_accent_color"), QJsonArray{1, 2, 3}},
                                    {QStringLiteral("gone"), 4}};
        authoring = mg::unpinProperty(authoring, QStringLiteral("accent.color")).doc;
        const mg::InstanceUpdate u = mg::updateInstance(mg::compile(authoring).doc, oldParams);
        QCOMPARE(u.params, (QJsonObject{{QStringLiteral("mg_title_text"), QStringLiteral("Mine")}}));
    }

    void oldProjectsAreUnaffected()
    {
        // A Scene clip saved before this work: no dafinMg, nothing changes through save and reopen.
        SceneSource old;
        old.document = loadFile(QStringLiteral(DAFIN_SOURCE_DIR "/presets/scene-titles/04_Chapter_C_reconstructed.scene.json"));
        QVERIFY(!old.document.isEmpty());
        old.params = {{QStringLiteral("label"), QStringLiteral("CAPITOLUL 04")}};
        const SceneSource again = SceneSource::fromJson(QJsonDocument::fromJson(QJsonDocument(old.toJson()).toJson()).object());
        QCOMPARE(again, old);
        QVERIFY(!mg::isInstanceOf(again.document, QStringLiteral("mg-x")));
        QCOMPARE(mg::assetInfo(again.document).value(QStringLiteral("assetId")).toString(), QString());
        const mg::Outcome o = mg::openForEditing(again.document, again.params);
        QVERIFY2(o.ok, qPrintable(o.error));
        QCOMPARE(o.doc, old.document);
    }

    // The loop of the brief: new -> pin -> save to Media -> insert -> edit (this clip only) -> save
    // (update all uses) -> project save and reopen (SceneSource JSON) -> the edited values are there.
    void saveInsertEditRoundTrip()
    {
        QTemporaryDir dir;
        FakeHost host(dir.path());
        using mg::tools::run;
        QVariantMap r = run(host, QStringLiteral("create_motion_graphic"), {{QStringLiteral("preset"), QStringLiteral("title-zoom")}});
        QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(r.value(QStringLiteral("error")).toString()));
        QVERIFY(run(host, QStringLiteral("pin_property"), {{QStringLiteral("path"), QStringLiteral("title.text")}}).value(QStringLiteral("ok")).toBool());
        r = run(host, QStringLiteral("save_to_media"), {{QStringLiteral("name"), QStringLiteral("Intro")}});
        QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(r.value(QStringLiteral("error")).toString()));
        const QString asset = r.value(QStringLiteral("assetId")).toString();
        QVERIFY(mg::isInstanceOf(host.session, asset)); // the open graphic is now that asset
        for (double at : {0.0, 10.0})
            QVERIFY(run(host, QStringLiteral("insert_motion_graphic"), {{QStringLiteral("asset"), asset}, {QStringLiteral("time"), at}})
                        .value(QStringLiteral("ok")).toBool());
        QCOMPARE(host.clips.size(), 2);
        host.clips[0].scene.params = {{QStringLiteral("mg_title_text"), QStringLiteral("First")}};
        host.clips[1].scene.params = {{QStringLiteral("mg_title_text"), QStringLiteral("Second")}};

        // Edit the first clip only.
        r = run(host, QStringLiteral("open_in_workspace"), {{QStringLiteral("clip"), host.clips[0].id}});
        QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(r.value(QStringLiteral("error")).toString()));
        QCOMPARE(actor(host.session, QStringLiteral("title")).value(QStringLiteral("text")).toString(), QStringLiteral("First"));
        QJsonObject edited = host.session;
        QJsonArray actors = edited.value(QStringLiteral("actors")).toArray();
        for (int i = 0; i < actors.size(); ++i)
            if (actors[i].toObject().value(QStringLiteral("id")).toString() == QLatin1String("accent")) {
                QJsonObject a = actors[i].toObject();
                a.insert(QStringLiteral("color"), QStringLiteral("WHITE"));
                actors[i] = a;
            }
        edited.insert(QStringLiteral("actors"), actors);
        host.session = edited;
        r = mg::tools::applyToClip(host);
        QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(r.value(QStringLiteral("error")).toString()));
        QCOMPARE(actor(host.clips[0].scene.document, QStringLiteral("accent")).value(QStringLiteral("color")).toString(), QStringLiteral("WHITE"));
        QCOMPARE(actor(host.clips[1].scene.document, QStringLiteral("accent")).value(QStringLiteral("color")).toString(), QStringLiteral("AQUA"));
        QCOMPARE(textOf(host.clips[0].scene.document, QStringLiteral("title"), host.clips[0].scene.params), QStringLiteral("First"));

        // Save updates the asset; the uses are counted and updated on request, keeping their texts.
        QCOMPARE(mg::tools::countUses(host, asset), 2);
        r = run(host, QStringLiteral("save_to_media"), {});
        QVERIFY(r.value(QStringLiteral("ok")).toBool());
        QCOMPARE(r.value(QStringLiteral("revision")).toInt(), 2);
        QCOMPARE(r.value(QStringLiteral("uses")).toInt(), 2);
        r = run(host, QStringLiteral("update_asset_instances"), {{QStringLiteral("asset"), asset}});
        QVERIFY(r.value(QStringLiteral("ok")).toBool());
        QCOMPARE(r.value(QStringLiteral("updated")).toInt(), 2);
        QCOMPARE(actor(host.clips[1].scene.document, QStringLiteral("accent")).value(QStringLiteral("color")).toString(), QStringLiteral("WHITE"));
        QCOMPARE(textOf(host.clips[1].scene.document, QStringLiteral("title"), host.clips[1].scene.params), QStringLiteral("Second"));

        // Project save and reopen: the clip's SceneSource goes through JSON unchanged.
        const SceneSource reopened = SceneSource::fromJson(QJsonDocument::fromJson(QJsonDocument(host.clips[1].scene.toJson()).toJson()).object());
        QCOMPARE(reopened, host.clips[1].scene);
        QCOMPARE(textOf(reopened.document, QStringLiteral("title"), reopened.params), QStringLiteral("Second"));
        QVERIFY(mg::isInstanceOf(reopened.document, asset));
    }

    // ---- one parity test per MCP tool: the tool and the UI's call give the same result -------------
    void parityCreateMotionGraphic()
    {
        QTemporaryDir dir;
        FakeHost viaTool(dir.path()), viaUi(dir.path());
        const QVariantMap r = mg::tools::run(viaTool, QStringLiteral("create_motion_graphic"),
                                             {{QStringLiteral("preset"), QStringLiteral("badge-wiggle")}, {QStringLiteral("duration"), 4.0},
                                              {QStringLiteral("aspect"), QStringLiteral("1:1")}, {QStringLiteral("name"), QStringLiteral("B")}});
        QVERIFY(r.value(QStringLiteral("ok")).toBool());
        const mg::Outcome ui = mg::newGraphic(QStringLiteral("badge-wiggle"), 4.0, QStringLiteral("1:1"), QStringLiteral("B"));
        viaUi.openSession(ui.doc, {});
        QVERIFY(sameGraphic(viaTool.session, viaUi.session));
        QVERIFY(mg::tools::run(viaTool, QStringLiteral("create_motion_graphic"), {{QStringLiteral("duration"), QStringLiteral("long")}})
                    .value(QStringLiteral("error")).toString().contains(QStringLiteral("duration")));
    }

    void parityOpenInWorkspace()
    {
        QTemporaryDir dir;
        FakeHost h(dir.path());
        const QJsonObject clipDoc = mg::compile(pinned(build(QStringLiteral("title-zoom")), {QStringLiteral("title.text")})).doc;
        const QString id = h.addSceneClip(clipDoc, {{QStringLiteral("mg_title_text"), QStringLiteral("X")}}, 0, 0, nullptr);
        QVERIFY(mg::tools::run(h, QStringLiteral("open_in_workspace"), {{QStringLiteral("clip"), id}}).value(QStringLiteral("ok")).toBool());
        QCOMPARE(h.session, mg::openForEditing(clipDoc, {{QStringLiteral("mg_title_text"), QStringLiteral("X")}}).doc);
        QCOMPARE(h.sessionOrigin, id);
        QVERIFY(mg::tools::run(h, QStringLiteral("open_in_workspace"), {{QStringLiteral("clip"), QStringLiteral("nope")}})
                    .value(QStringLiteral("error")).toString().contains(QStringLiteral("no Scene clip")));
    }

    void parityPinProperty()
    {
        QTemporaryDir dir;
        FakeHost h(dir.path());
        h.openSession(build(QStringLiteral("title-zoom")), {});
        const QJsonObject before = h.session;
        QVERIFY(mg::tools::run(h, QStringLiteral("pin_property"), {{QStringLiteral("path"), QStringLiteral("accent.color")},
                                                                   {QStringLiteral("label"), QStringLiteral("Accent color")}})
                    .value(QStringLiteral("ok")).toBool());
        QCOMPARE(h.session, mg::pinProperty(before, QStringLiteral("accent.color"), QStringLiteral("Accent color")).doc);
        QVERIFY(mg::tools::run(h, QStringLiteral("pin_property"), {{QStringLiteral("path"), QStringLiteral("accent.color")},
                                                                   {QStringLiteral("unpin"), true}})
                    .value(QStringLiteral("ok")).toBool());
        QCOMPARE(h.session, before);
        FakeHost closed(dir.path());
        QVERIFY(mg::tools::run(closed, QStringLiteral("pin_property"), {{QStringLiteral("path"), QStringLiteral("title.text")}})
                    .value(QStringLiteral("error")).toString().contains(QStringLiteral("Motion Graphics")));
    }

    void paritySaveToMedia()
    {
        QTemporaryDir a, b;
        FakeHost viaTool(a.path()), viaUi(b.path());
        const QJsonObject doc = pinned(build(QStringLiteral("title-zoom")), {QStringLiteral("title.text")});
        viaTool.openSession(doc, {});
        const QVariantMap r = mg::tools::run(viaTool, QStringLiteral("save_to_media"), {{QStringLiteral("name"), QStringLiteral("N")}});
        QVERIFY(r.value(QStringLiteral("ok")).toBool());
        const auto e = viaUi.lib.save(doc, QStringLiteral("N"));
        QVERIFY(e);
        QCOMPARE(viaTool.lib.list().size(), 1);
        QJsonObject x = *viaTool.lib.load(r.value(QStringLiteral("assetId")).toString());
        QJsonObject y = *viaUi.lib.load(e->id);
        QVERIFY(sameGraphic(x, y));
        QCOMPARE(r.value(QStringLiteral("name")).toString(), QStringLiteral("N"));
        QVERIFY(r.value(QStringLiteral("justSaved")).toBool());
    }

    void parityInsertMotionGraphic()
    {
        QTemporaryDir dir;
        FakeHost h(dir.path());
        const auto e = h.lib.save(pinned(build(QStringLiteral("title-zoom")), {QStringLiteral("title.text")}), QStringLiteral("I"));
        const QVariantMap r = mg::tools::run(h, QStringLiteral("insert_motion_graphic"),
                                             {{QStringLiteral("asset"), e->id}, {QStringLiteral("time"), 2.5}, {QStringLiteral("track"), 1}});
        QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(r.value(QStringLiteral("error")).toString()));
        QCOMPARE(h.clips.size(), 1);
        QCOMPARE(h.clips[0].start, 2.5);
        QCOMPARE(h.clips[0].track, 1);
        QCOMPARE(h.clips[0].scene.document, *h.lib.load(e->id)); // the UI drop inserts the same stored document
        QVERIFY(mg::tools::run(h, QStringLiteral("insert_motion_graphic"), {{QStringLiteral("asset"), QStringLiteral("mg-none")}})
                    .value(QStringLiteral("error")).toString().contains(QStringLiteral("no motion graphic")));
    }

    void parityUpdateAssetInstances()
    {
        QTemporaryDir dir;
        FakeHost h(dir.path());
        QJsonObject doc = pinned(build(QStringLiteral("title-zoom")), {QStringLiteral("title.text")});
        const auto e = h.lib.save(doc, QStringLiteral("U"));
        const QJsonObject v1 = *h.lib.load(e->id);
        h.addSceneClip(v1, {{QStringLiteral("mg_title_text"), QStringLiteral("Keep")}}, 0, 0, nullptr);
        h.addSceneClip(mg::compile(build(QStringLiteral("blank"))).doc, {}, 5, 0, nullptr); // not a use
        doc = mg::pinProperty(doc, QStringLiteral("accent.color")).doc;
        h.lib.save(doc, QStringLiteral("U"), e->id);
        const QVariantMap r = mg::tools::run(h, QStringLiteral("update_asset_instances"), {{QStringLiteral("asset"), e->id}});
        QCOMPARE(r.value(QStringLiteral("updated")).toInt(), 1);
        const mg::InstanceUpdate ui = mg::updateInstance(*h.lib.load(e->id), {{QStringLiteral("mg_title_text"), QStringLiteral("Keep")}});
        QCOMPARE(h.clips[0].scene.document, ui.doc);
        QCOMPARE(h.clips[0].scene.params, ui.params);
        QCOMPARE(mg::tools::countUses(h, e->id), 1);
    }

    void parityAddMotionGraphicLayer()
    {
        QTemporaryDir dir;
        FakeHost h(dir.path());
        h.openSession(build(QStringLiteral("blank")), {});
        const QJsonObject before = h.session;
        QVariantMap r = mg::tools::run(h, QStringLiteral("add_motion_graphic_layer"), {{QStringLiteral("kind"), QStringLiteral("text")},
                                                                                      {QStringLiteral("text"), QStringLiteral("Hi")}});
        QVERIFY2(r.value(QStringLiteral("ok")).toBool(), qPrintable(r.value(QStringLiteral("error")).toString()));
        QCOMPARE(r.value(QStringLiteral("id")).toString(), QStringLiteral("text"));
        QCOMPARE(h.session, mg::addLayer(before, QStringLiteral("text"), QStringLiteral("Hi")).doc);
        QCOMPARE(textOf(h.session, QStringLiteral("text")), QStringLiteral("Hi"));
        r = mg::tools::run(h, QStringLiteral("add_motion_graphic_layer"), {{QStringLiteral("kind"), QStringLiteral("shape")}});
        QVERIFY(r.value(QStringLiteral("ok")).toBool());
        QCOMPARE(actor(h.session, QStringLiteral("shape")).value(QStringLiteral("type")).toString(), QStringLiteral("rect"));
        QVERIFY(mg::tools::run(h, QStringLiteral("add_motion_graphic_layer"), {{QStringLiteral("kind"), QStringLiteral("null")}})
                    .value(QStringLiteral("error")).toString().contains(QStringLiteral("add_null")));
        // The new layers can be pinned like any other.
        QVERIFY(mg::pinnableProperties(h.session).toVariantList().size() > 3);
    }

    void imageLayersLoadAndRefuseInWords()
    {
        // A 2x1 PNG (red, transparent), as the app would embed it.
        const QString png = QStringLiteral("data:image/png;base64,"
                                           "iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAYAAAD0In+KAAAAEUlEQVR4nGP4z8DwH4QZYAwAR8oH+Rq28akAAAAASUVORK5CYII=");
        mg::Outcome o = mg::addImageLayer(build(QStringLiteral("blank")), png, 200, 100);
        QVERIFY2(o.ok, qPrintable(o.error));
        const QJsonObject img = actor(o.doc, QStringLiteral("image"));
        QCOMPARE(img.value(QStringLiteral("type")).toString(), QStringLiteral("image"));
        const QJsonArray box = img.value(QStringLiteral("box")).toArray();
        QCOMPARE(box.at(2).toDouble() - box.at(0).toDouble(), 2.0 * (box.at(3).toDouble() - box.at(1).toDouble())); // keeps 2:1
        const auto sc = loadScene(o.doc);
        QVERIFY(sc);
        QVERIFY(!sc->actor(QStringLiteral("image"))->imageBytes.isEmpty());
        QCOMPARE(sc->actor(QStringLiteral("image"))->imageFit, QStringLiteral("cover"));
        // The camera and masks reach it like any layer.
        QVERIFY(tools::run(QStringLiteral("set_depth"), {{QStringLiteral("actor"), QStringLiteral("image")}, {QStringLiteral("depth_px"), 300}}, o.doc).ok);
        // Refusals in words.
        QJsonObject bad = o.doc;
        QJsonArray actors = bad.value(QStringLiteral("actors")).toArray();
        for (int i = 0; i < actors.size(); ++i)
            if (actors[i].toObject().value(QStringLiteral("id")).toString() == QLatin1String("image")) {
                QJsonObject a = actors[i].toObject();
                a.insert(QStringLiteral("src"), QStringLiteral("http://example.com/x.png"));
                actors[i] = a;
            }
        bad.insert(QStringLiteral("actors"), actors);
        QString err;
        QVERIFY(!loadScene(bad, {}, &err));
        QVERIFY(err.contains(QStringLiteral("data:image")));
        QVERIFY(!mg::addImageLayer(build(QStringLiteral("blank")), png, 0, 0).ok);
        // Through the tool: the Host reads the file (the stand-in host cannot).
        QTemporaryDir dir;
        FakeHost h(dir.path());
        h.openSession(build(QStringLiteral("blank")), {});
        QVERIFY(mg::tools::run(h, QStringLiteral("add_motion_graphic_layer"), {{QStringLiteral("kind"), QStringLiteral("image")}})
                    .value(QStringLiteral("error")).toString().contains(QStringLiteral("'path' is required")));
    }

    void parityDescribeAndRenderAreKept()
    {
        // describe_scene and render_frame stay the camera toolbox's (SceneMotionTools); this layer adds
        // describe_motion_graphic for the session and refuses to shadow them.
        const QStringList names = mg::tools::toolNames();
        QVERIFY(!names.contains(QStringLiteral("describe_scene")));
        QVERIFY(!names.contains(QStringLiteral("render_frame")));
        QTemporaryDir dir;
        FakeHost h(dir.path());
        h.openSession(pinned(build(QStringLiteral("title-zoom")), {QStringLiteral("title.text")}), {});
        const QVariantMap d = mg::tools::run(h, QStringLiteral("describe_motion_graphic"), {});
        QVERIFY(d.value(QStringLiteral("ok")).toBool());
        QCOMPARE(d.value(QStringLiteral("controls")).toList().size(), 1);
        QVERIFY(d.value(QStringLiteral("pinnable")).toList().size() > 4);
        QVERIFY(d.value(QStringLiteral("presets")).toList().size() == 6);
        QCOMPARE(mg::tools::toolNames().size(), 8);
    }

private:
    static QJsonObject loadFile(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject{};
    }
    // Two graphics built the same way differ only in their minted ids.
    static bool sameGraphic(QJsonObject a, QJsonObject b)
    {
        for (QJsonObject *o : {&a, &b}) {
            o->remove(QStringLiteral("id"));
            QJsonObject mg = o->value(QStringLiteral("dafinMg")).toObject();
            mg.remove(QStringLiteral("assetId"));
            o->insert(QStringLiteral("dafinMg"), mg);
        }
        return a == b;
    }
};

QTEST_GUILESS_MAIN(MotionGraphicsTest)
#include "tst_motiongraphics.moc"
