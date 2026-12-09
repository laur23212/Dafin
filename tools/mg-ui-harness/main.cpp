// Offscreen screenshot harness for the Motion Graphics workspace QML (not shipped). The real core
// (MotionGraphics, MotionGraphicsTools, the scene UI queries and tools) answers every question; the
// Drift controls and Theme are stand-ins, and the preview is a stand-in picture drawn from the scene's
// actors (the app draws it with Skia).
#include "core/scene/MotionGraphics.h"
#include "core/scene/MotionGraphicsTools.h"
#include "core/scene/SceneFxUi.h"
#include "core/scene/SceneMaskUi.h"
#include "core/scene/SceneMotionTools.h"
#include "core/scene/SceneMotionUi.h"
#include "core/scene/SceneTitle.h"
#include "core/scene/SceneMaskEdit.h"
#include "core/scene/SceneFxEdit.h"

#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QPainter>
#include <QBuffer>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTimer>

namespace mg = drift::scene::mg;

#include "query.inc"

struct HClip
{
    QString id, name;
    double start = 0, duration = 6;
    QJsonObject doc, params;
};

class PreviewStub : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString sceneTool MEMBER sceneTool NOTIFY changed)
    Q_PROPERTY(bool handlesVisible MEMBER handlesVisible NOTIFY changed)
    Q_PROPERTY(QString sceneHoverPreset MEMBER sceneHoverPreset NOTIFY changed)
    Q_PROPERTY(double sceneHoverIntensity MEMBER sceneHoverIntensity NOTIFY changed)
    Q_PROPERTY(QString sceneMaskActor MEMBER sceneMaskActor NOTIFY changed)
    Q_PROPERTY(QString sceneMaskId MEMBER sceneMaskId NOTIFY changed)
public:
    QString sceneTool = QStringLiteral("select"), sceneHoverPreset, sceneMaskActor, sceneMaskId;
    bool handlesVisible = true;
    double sceneHoverIntensity = 1.0;
signals:
    void changed();
};

class ProjectFileStub : public QObject
{
    Q_OBJECT
public:
    Q_INVOKABLE int projectWidth() const { return 1920; }
    Q_INVOKABLE int projectHeight() const { return 1080; }
};

class PlaybackStub : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString previewQuality MEMBER previewQuality NOTIFY changed)
public:
    QString previewQuality = QStringLiteral("half");
signals:
    void changed();
};

class HarnessMg;

class HarnessState : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int selectedTrack READ selectedTrack NOTIFY selectionChanged)
    Q_PROPERTY(int selectedClip READ selectedClip NOTIFY selectionChanged)
    Q_PROPERTY(double playheadSeconds MEMBER playhead NOTIFY playheadSecondsChanged)
    Q_PROPERTY(bool undoAvailable READ undoAvailable NOTIFY tracksChanged)
    Q_PROPERTY(bool redoAvailable READ redoAvailable NOTIFY tracksChanged)
    Q_PROPERTY(bool scenePenActive MEMBER scenePenActive NOTIFY tracksChanged)
    Q_PROPERTY(QString scenePathId MEMBER scenePathId NOTIFY tracksChanged)
    Q_PROPERTY(int tracksRevision MEMBER revision NOTIFY tracksChanged)
    Q_PROPERTY(QObject *preview READ previewObj CONSTANT)
    Q_PROPERTY(QObject *projectFile READ projectFileObj CONSTANT)
    Q_PROPERTY(QObject *playback READ playbackObj CONSTANT)
    Q_PROPERTY(QObject *motionGraphics READ mgObj CONSTANT)

public:
    QList<HClip> main;
    HClip session;
    bool inSession = false;
    int selected = -1;
    double playhead = 0;
    bool scenePenActive = false;
    QString scenePathId;
    int revision = 0;
    QList<QPair<QList<HClip>, HClip>> undoStack;
    int undoIndex = 0;
    PreviewStub preview;
    ProjectFileStub projectFile;
    PlaybackStub playback;
    HarnessMg *mgPtr = nullptr;

    QObject *previewObj() { return &preview; }
    QObject *projectFileObj() { return &projectFile; }
    QObject *playbackObj() { return &playback; }
    QObject *mgObj();
    int selectedTrack() const { return inSession || selected >= 0 ? 0 : -1; }
    int selectedClip() const { return inSession ? 0 : selected; }
    bool undoAvailable() const { return undoIndex > 0; }
    bool redoAvailable() const { return undoIndex < undoStack.size() - 1; }

    HClip *current()
    {
        if (inSession)
            return &session;
        return selected >= 0 && selected < main.size() ? &main[selected] : nullptr;
    }
    void snapshot()
    {
        while (undoStack.size() > undoIndex + 1)
            undoStack.removeLast();
        undoStack.append({main, session});
        undoIndex = int(undoStack.size()) - 1;
    }
    void bump()
    {
        ++revision;
        emit tracksChanged();
    }
    void resetHistory()
    {
        undoStack = {{main, session}};
        undoIndex = 0;
    }

    Q_INVOKABLE QVariantMap clipAt(int, int)
    {
        HClip *c = current();
        if (!c)
            return {};
        return {{QStringLiteral("id"), c->id}, {QStringLiteral("name"), c->name}, {QStringLiteral("start"), c->start},
                {QStringLiteral("duration"), c->duration}};
    }
    Q_INVOKABLE QVariantMap sceneQuery(int, int, const QString &q, const QVariantMap &args)
    {
        HClip *c = current();
        if (!c)
            return {{QStringLiteral("ok"), false}};
        return harnessSceneQuery(c->doc, c->params, q, args);
    }
    Q_INVOKABLE QVariantMap sceneTool(int, int, const QString &tool, const QVariantMap &args)
    {
        HClip *c = current();
        if (!c)
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("not a scene")}};
        const auto o = drift::scene::tools::run(tool, QJsonObject::fromVariantMap(args), c->doc, c->params);
        if (!o.ok)
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), o.error}};
        c->doc = o.doc;
        snapshot();
        bump();
        return {{QStringLiteral("ok"), true}, {QStringLiteral("info"), o.info.toVariantMap()}};
    }
    Q_INVOKABLE QVariantList sceneParams(int, int)
    {
        HClip *c = current();
        if (!c)
            return {};
        const auto sc = drift::scene::loadScene(c->doc, c->params);
        return sc ? drift::scene::paramRows(*sc) : QVariantList{};
    }
    Q_INVOKABLE QVariantMap setSceneParam(int, int, const QString &id, const QVariant &v)
    {
        HClip *c = current();
        if (!c)
            return {};
        c->params.insert(id, QJsonValue::fromVariant(v));
        snapshot();
        bump();
        return {{QStringLiteral("ok"), true}};
    }
    Q_INVOKABLE QVariantList sceneTextSlots(int, int) { return {}; }
    Q_INVOKABLE bool resetSceneParams(int, int) { return true; }
    Q_INVOKABLE QVariantMap setSceneTextSlot(int, int, const QString &, const QString &) { return {}; }
    Q_INVOKABLE QVariantMap sceneDocument(int, int)
    {
        HClip *c = current();
        return {{QStringLiteral("ok"), c != nullptr}, {QStringLiteral("document"), c ? c->doc.toVariantMap() : QVariantMap{}}};
    }
    Q_INVOKABLE QStringList sceneOperatorPresets() const { return mg::starterPresets().isEmpty() ? QStringList{} : QStringList{QStringLiteral("radialBurst"), QStringLiteral("grid"), QStringLiteral("trail"), QStringLiteral("ripple")}; }
    Q_INVOKABLE void undo()
    {
        if (undoIndex <= 0)
            return;
        --undoIndex;
        main = undoStack[undoIndex].first;
        session = undoStack[undoIndex].second;
        bump();
    }
    Q_INVOKABLE void redo()
    {
        if (!redoAvailable())
            return;
        ++undoIndex;
        main = undoStack[undoIndex].first;
        session = undoStack[undoIndex].second;
        bump();
    }

signals:
    void selectionChanged();
    void tracksChanged();
    void playheadSecondsChanged();
};

class HarnessMg : public QObject, public mg::tools::Host
{
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString assetId READ assetId NOTIFY changed)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    Q_PROPERTY(bool editsClip READ editsClip NOTIFY changed)
    Q_PROPERTY(QVariantList controls READ controlsList NOTIFY changed)
    Q_PROPERTY(QVariantList pinnable READ pinnableList NOTIFY changed)
    Q_PROPERTY(QVariantList presets READ presets CONSTANT)
    Q_PROPERTY(QVariantList aspects READ aspects CONSTANT)
    Q_PROPERTY(QVariantList assets READ assets NOTIFY changed)
    Q_PROPERTY(QString justSavedId MEMBER justSaved NOTIFY changed)
    Q_PROPERTY(int pendingUses MEMBER pendingUses NOTIFY changed)
    Q_PROPERTY(QString lastError MEMBER lastError NOTIFY changed)
    Q_PROPERTY(QString mode MEMBER mode NOTIFY changed)
    Q_PROPERTY(bool showTips MEMBER showTips NOTIFY changed)
    Q_PROPERTY(QString previousLayout MEMBER previousLayout NOTIFY changed)
    Q_PROPERTY(bool previewBlur MEMBER previewBlur NOTIFY changed)

public:
    HarnessState *s;
    mg::AssetLibrary lib;
    QString originClip, justSaved, lastError, mode = QStringLiteral("simple"), previousLayout = QStringLiteral("filmora");
    QJsonObject savedDoc;
    int pendingUses = 0;
    bool showTips = true, previewBlur = false;

    HarnessMg(HarnessState *state, const QString &root)
        : s(state)
        , lib(root)
    {
        connect(s, &HarnessState::tracksChanged, this, &HarnessMg::changed);
    }
    bool isOpen() const { return s->inSession; }
    QString name() const { return isOpen() ? mg::assetInfo(s->session.doc).value(QStringLiteral("name")).toString() : QString(); }
    QString assetId() const { return isOpen() ? mg::assetInfo(s->session.doc).value(QStringLiteral("assetId")).toString() : QString(); }
    bool dirty() const { return isOpen() && s->session.doc != savedDoc; }
    bool editsClip() const { return isOpen() && !originClip.isEmpty(); }
    QVariantList controlsList() const { return isOpen() ? mg::controls(s->session.doc).toVariantList() : QVariantList{}; }
    QVariantList pinnableList() const { return isOpen() ? mg::pinnableProperties(s->session.doc).toVariantList() : QVariantList{}; }
    QVariantList presets() const { return mg::starterPresets().toVariantList(); }
    QVariantList aspects() const { return mg::aspectChoices().toVariantList(); }
    QVariantList assets() const
    {
        QVariantList out;
        for (const auto &e : lib.list()) {
            QVariantMap m = e.toJson().toVariantMap();
            m.insert(QStringLiteral("hasThumbnail"), QFile::exists(m.value(QStringLiteral("thumbnail")).toString()));
            m.insert(QStringLiteral("hasPreview"), false);
            m.insert(QStringLiteral("justSaved"), e.id == justSaved);
            out.append(m);
        }
        return out;
    }

    // Host
    mg::AssetLibrary &library() override { return lib; }
    bool sessionOpen() const override { return s->inSession; }
    QJsonObject sessionDocument() const override { return s->session.doc; }
    QString sessionOriginClip() const override { return originClip; }
    bool setSessionDocument(const QJsonObject &doc, const QString &) override
    {
        s->session.doc = doc;
        s->snapshot();
        s->bump();
        return true;
    }
    QString openSession(const QJsonObject &doc, const QString &origin) override
    {
        s->session = HClip{QStringLiteral("session"), mg::assetInfo(doc).value(QStringLiteral("name")).toString(), 0,
                           doc.value(QStringLiteral("timing")).toObject().value(QStringLiteral("duration")).toDouble(6), doc, {}};
        s->inSession = true;
        originClip = origin;
        savedDoc = doc;
        s->resetHistory();
        s->bump();
        emit s->selectionChanged();
        return QStringLiteral("session");
    }
    std::optional<mg::tools::ClipDoc> clipDocument(const QString &id) const override
    {
        for (const HClip &c : s->main)
            if (c.id == id)
                return mg::tools::ClipDoc{c.doc, c.params};
        return std::nullopt;
    }
    QStringList sceneClipIds() const override
    {
        QStringList ids;
        for (const HClip &c : s->main)
            ids << c.id;
        return ids;
    }
    QString addSceneClip(const QJsonObject &doc, const QJsonObject &params, double at, int, QString *) override
    {
        HClip c{QStringLiteral("clip%1").arg(s->main.size() + 1), mg::assetInfo(doc).value(QStringLiteral("name")).toString(), qMax(0.0, at),
                doc.value(QStringLiteral("timing")).toObject().value(QStringLiteral("duration")).toDouble(6), doc, params};
        s->main.append(c);
        s->bump();
        return c.id;
    }
    bool replaceSceneClip(const QString &id, const QJsonObject &doc, const QJsonObject &params, const QString &) override
    {
        for (HClip &c : s->main)
            if (c.id == id) {
                c.doc = doc;
                c.params = params;
                s->bump();
                return true;
            }
        return false;
    }
    mg::tools::Thumbnails renderThumbnails(const QJsonObject &doc) const override;

    Q_INVOKABLE QVariantMap run(const QString &tool, const QVariantMap &args)
    {
        const QVariantMap r = mg::tools::run(*this, tool, args);
        lastError = r.value(QStringLiteral("ok")).toBool() ? QString() : r.value(QStringLiteral("error")).toString();
        if (tool == QLatin1String("save_to_media") && r.value(QStringLiteral("ok")).toBool()) {
            justSaved = r.value(QStringLiteral("assetId")).toString();
            savedDoc = s->session.doc;
            pendingUses = r.value(QStringLiteral("uses")).toInt();
        }
        emit changed();
        return r;
    }
    Q_INVOKABLE QVariantMap newGraphic(const QString &p, double d, const QString &a, const QString &n)
    {
        return run(QStringLiteral("create_motion_graphic"), {{QStringLiteral("preset"), p}, {QStringLiteral("duration"), d},
                                                             {QStringLiteral("aspect"), a}, {QStringLiteral("name"), n}});
    }
    Q_INVOKABLE QVariantMap openClip(int, int c) { return run(QStringLiteral("open_in_workspace"), {{QStringLiteral("clip"), s->main.value(c).id}}); }
    Q_INVOKABLE QVariantMap pin(const QString &p, const QString &l) { return run(QStringLiteral("pin_property"), {{QStringLiteral("path"), p}, {QStringLiteral("label"), l}}); }
    Q_INVOKABLE QVariantMap unpin(const QString &p) { return run(QStringLiteral("pin_property"), {{QStringLiteral("path"), p}, {QStringLiteral("unpin"), true}}); }
    Q_INVOKABLE QVariantMap editControl(const QString &p, const QString &l, int i) { return run(QStringLiteral("pin_property"), {{QStringLiteral("path"), p}, {QStringLiteral("label"), l}, {QStringLiteral("index"), i}}); }
    Q_INVOKABLE QVariantMap saveToMedia(const QString &n = {}, bool asNew = false) { return run(QStringLiteral("save_to_media"), {{QStringLiteral("name"), n}, {QStringLiteral("as_new"), asNew}}); }
    Q_INVOKABLE QVariantMap updateAllUses() { pendingUses = 0; return run(QStringLiteral("update_asset_instances"), {{QStringLiteral("asset"), justSaved}}); }
    Q_INVOKABLE void dismissUsesPrompt() { pendingUses = 0; emit changed(); }
    Q_INVOKABLE QVariantMap insertAsset(const QString &id, double at, int t) { return run(QStringLiteral("insert_motion_graphic"), {{QStringLiteral("asset"), id}, {QStringLiteral("time"), at}, {QStringLiteral("track"), t}}); }
    Q_INVOKABLE bool renameAsset(const QString &id, const QString &n) { const bool ok = lib.rename(id, n); emit changed(); return ok; }
    Q_INVOKABLE bool removeAsset(const QString &id) { return lib.remove(id); }
    Q_INVOKABLE int usesOf(const QString &id) const { return mg::tools::countUses(*this, id); }
    Q_INVOKABLE QVariantMap close(bool) { s->inSession = false; emit changed(); return {{QStringLiteral("ok"), true}}; }
    Q_INVOKABLE QVariantList keyCurves() const { return isOpen() ? mg::keyCurves(s->session.doc).toVariantList() : QVariantList{}; }
    Q_INVOKABLE QString bezierEase(double a, double b, double c, double d) const { return mg::bezierEase(a, b, c, d); }
    EncodedImage loadImage(const QString &path) const override
    {
        QImage img(path);
        QByteArray bytes;
        QBuffer b(&bytes);
        b.open(QIODevice::WriteOnly);
        img.save(&b, "PNG");
        return {QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64()), {}, img.width(), img.height()};
    }
    Q_INVOKABLE void dismissTips() { showTips = false; emit changed(); }
    Q_INVOKABLE bool isMotionGraphicClip(int, int c) const { return mg::assetInfo(s->main.value(c).doc).value(QStringLiteral("assetId")).toString().size() > 0; }

signals:
    void changed();
};

QObject *HarnessState::mgObj() { return mgPtr; }

// A stand-in thumbnail: the scene's rectangles and texts at rest, flat (the app renders the real frame).
QImage standIn(const QJsonObject &doc, int width)
{
    const QJsonObject canvas = doc.value(QStringLiteral("canvas")).toObject();
    const double cw = canvas.value(QStringLiteral("width")).toDouble(1920), ch = canvas.value(QStringLiteral("height")).toDouble(1080);
    const double k = width / cw;
    QImage img(width, int(ch * k), QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(16, 20, 28));
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    const QJsonObject pal = doc.value(QStringLiteral("palette")).toObject();
    const auto col = [&](const QJsonValue &v) {
        QJsonArray a = v.isString() ? pal.value(v.toString()).toArray() : v.toArray();
        return a.size() >= 3 ? QColor(a[0].toInt(), a[1].toInt(), a[2].toInt(), a.size() > 3 ? a[3].toInt() : 255) : QColor(Qt::white);
    };
    for (const QJsonValue &av : doc.value(QStringLiteral("actors")).toArray()) {
        const QJsonObject a = av.toObject();
        const QString t = a.value(QStringLiteral("type")).toString();
        if (t == QLatin1String("rect")) {
            const QJsonArray b = a.value(QStringLiteral("box")).toArray();
            p.fillRect(QRectF(b[0].toDouble() * k, b[1].toDouble() * k, (b[2].toDouble() - b[0].toDouble()) * k, (b[3].toDouble() - b[1].toDouble()) * k), col(a.value(QStringLiteral("color"))));
        } else if (t == QLatin1String("text")) {
            const QJsonArray bl = a.value(QStringLiteral("at")).toObject().value(QStringLiteral("baseline")).toArray();
            QFont f(QStringLiteral("DejaVu Sans"));
            f.setPixelSize(qMax(4, int(a.value(QStringLiteral("size")).toDouble(48) * k)));
            f.setBold(a.value(QStringLiteral("font")).toString() == QLatin1String("semi"));
            p.setFont(f);
            p.setPen(col(a.value(QStringLiteral("color"))));
            p.drawText(QPointF(bl[0].toDouble() * k, bl[1].toDouble() * k), a.value(QStringLiteral("text")).toString());
        }
    }
    return img;
}

mg::tools::Thumbnails HarnessMg::renderThumbnails(const QJsonObject &doc) const
{
    mg::tools::Thumbnails t;
    QBuffer b(&t.thumbPng);
    b.open(QIODevice::WriteOnly);
    standIn(mg::openForEditing(doc).doc, 320).save(&b, "PNG");
    return t;
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    QGuiApplication app(argc, argv);
    const QString shot = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("workspace");
    const QString out = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QStringLiteral("/tmp/shot.png");
    QTemporaryDir lib;
    HarnessState state;
    HarnessMg mgc(&state, lib.path());
    state.mgPtr = &mgc;

    // The data of each shot comes from the real core.
    if (shot.startsWith(QLatin1String("workspace"))) {
        mgc.newGraphic(QStringLiteral("title-dolly"), 6.0, QStringLiteral("16:9"), QStringLiteral("Intro title"));
        mgc.pin(QStringLiteral("title.text"), QStringLiteral("Title text"));
        mgc.pin(QStringLiteral("accent.color"), QStringLiteral("Accent color"));
        mgc.pin(QStringLiteral("scene.speed"), QStringLiteral("Speed"));
        state.sceneTool(0, 0, QStringLiteral("add_null"), {{QStringLiteral("id"), QStringLiteral("rig")}});
        state.sceneTool(0, 0, QStringLiteral("set_parent"), {{QStringLiteral("child"), QStringLiteral("subtitle")}, {QStringLiteral("parent"), QStringLiteral("rig")}});
        state.preview.sceneTool = QStringLiteral("reframe");
        state.playhead = 2.4;
        if (shot == QLatin1String("workspace-graph")) {
            mgc.mode = QStringLiteral("pro");
            QImage pic(480, 320, QImage::Format_ARGB32);
            QPainter pp(&pic);
            QLinearGradient g(0, 0, 480, 320);
            g.setColorAt(0, QColor(255, 140, 60));
            g.setColorAt(1, QColor(90, 60, 200));
            pp.fillRect(pic.rect(), g);
            pp.setPen(Qt::white);
            pp.setFont(QFont(QStringLiteral("DejaVu Sans"), 40, QFont::Bold));
            pp.drawText(pic.rect(), Qt::AlignCenter, QStringLiteral("LOGO"));
            pp.end();
            pic.save(QDir::temp().filePath(QStringLiteral("mg_logo.png")));
            mgc.run(QStringLiteral("add_motion_graphic_layer"), {{QStringLiteral("kind"), QStringLiteral("image")}, {QStringLiteral("path"), QDir::temp().filePath(QStringLiteral("mg_logo.png"))}});
            state.sceneTool(0, 0, QStringLiteral("set_scene_key_feel"), {{QStringLiteral("target"), QStringLiteral("camera.position")}, {QStringLiteral("t"), 0},
                                                                         {QStringLiteral("ease"), mg::bezierEase(0.2, 0.0, 0.1, 1.25)}});
        }
    } else if (shot == QLatin1String("media")) {
        for (const char *p : {"lower-third-wipe", "title-zoom"}) {
            mgc.newGraphic(QString::fromLatin1(p), 6.0, QStringLiteral("16:9"), {});
            mgc.pin(QStringLiteral("title.text"), QStringLiteral("Title text"));
            mgc.saveToMedia(p == QLatin1String("title-zoom") ? QStringLiteral("Intro title") : QStringLiteral("Name strap"));
        }
        mgc.close(true);
    } else if (shot == QLatin1String("clip")) {
        QJsonObject doc = mg::newGraphic(QStringLiteral("title-zoom"), 6.0, QStringLiteral("16:9"), QStringLiteral("Intro title")).doc;
        doc = mg::pinProperty(doc, QStringLiteral("title.text"), QStringLiteral("Title text")).doc;
        doc = mg::pinProperty(doc, QStringLiteral("accent.color"), QStringLiteral("Accent color")).doc;
        doc = mg::pinProperty(doc, QStringLiteral("scene.speed"), QStringLiteral("Speed")).doc;
        const auto e = mgc.lib.save(doc, QStringLiteral("Intro title"));
        mgc.addSceneClip(*mgc.lib.load(e->id), {{QStringLiteral("mg_title_text"), QStringLiteral("Lucaci Films")}}, 2.0, 0, nullptr);
        state.selected = 0;
    }

    QQmlApplicationEngine engine;
    engine.addImportPath(QCoreApplication::applicationDirPath() + QStringLiteral("/.."));
    qmlRegisterSingletonInstance("Drift", 1, 0, "EditorState", &state);
    engine.rootContext()->setContextProperty(QStringLiteral("harnessShot"), shot);
    engine.load(QUrl::fromLocalFile(QCoreApplication::applicationDirPath() + QStringLiteral("/../Shot.qml")));
    if (engine.rootObjects().isEmpty())
        return 2;
    auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QTimer::singleShot(800, [&] {
        win->grabWindow().save(out);
        app.quit();
    });
    return app.exec();
}

#include "main.moc"
