#pragma once

#include "core/scene/MotionGraphicsTools.h"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class AppController;

// Dafin: the Motion Graphics workspace (docs/motion-graphics-workspace.md). Reached from QML as
// EditorState.motionGraphics; the MCP tools reach the same functions through run().
//
// A graphic is edited on a timeline workspace of its own (WorkspaceController), holding one Scene
// clip. That gives the workspace its own undo history for free (undo there never reaches the main
// timeline, tst_workspaces::undoNeverReachesAnotherWorkspace), and every camera, mask, motion and
// shape panel works on it unchanged, since they edit "the selected Scene clip". Closing switches back
// to the timeline it came from, at the playhead it had, and applies the graphic to the clip it came
// from as one undo step of that timeline. The panel layout is the "motion-graphics" preset of the
// existing WorkspaceStore; QML switches it when `open` changes.
class MotionGraphicsController : public QObject, public drift::scene::mg::tools::Host
{
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString assetId READ assetId NOTIFY changed)
    // True when the graphic differs from what was opened or last saved ("Unsaved changes").
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    // True when the graphic came from a clip on the main timeline (Close applies to that clip).
    Q_PROPERTY(bool editsClip READ editsClip NOTIFY changed)
    Q_PROPERTY(QVariantList controls READ controlsList NOTIFY changed)
    Q_PROPERTY(QVariantList pinnable READ pinnableList NOTIFY changed)
    Q_PROPERTY(QVariantList presets READ presets CONSTANT)
    Q_PROPERTY(QVariantList aspects READ aspects CONSTANT)
    // Media > Motion Graphics, newest first: {id, name, revision, duration, width, height, thumbnail, preview}.
    Q_PROPERTY(QVariantList assets READ assets NOTIFY assetsChanged)
    // The asset saved last in this run of the app (the "Just saved" badge).
    Q_PROPERTY(QString justSavedId READ justSavedId NOTIFY assetsChanged)
    // After a save of an asset with uses: how many, asked once ("Update all N uses?"). 0 = nothing to ask.
    Q_PROPERTY(int pendingUses READ pendingUses NOTIFY changed)
    Q_PROPERTY(QString lastError READ lastError NOTIFY changed)
    // "simple" (default) or "pro"; remembered per user.
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)
    // The first-run tip strip (Add camera move, Add motion, Pin controls, Save to Media).
    Q_PROPERTY(bool showTips READ showTips NOTIFY modeChanged)
    // Whether the paused preview draws Scene Title motion blur (half size). Off by default: blur off in the
    // preview, on in export. Remembered per user.
    Q_PROPERTY(bool previewBlur READ previewBlur WRITE setPreviewBlur NOTIFY modeChanged)
    // The panel layout to go back to on close.
    Q_PROPERTY(QString previousLayout READ previousLayout WRITE setPreviousLayout NOTIFY changed)

public:
    explicit MotionGraphicsController(AppController *app, QObject *parent = nullptr);

    bool isOpen() const { return sessionOpen(); }
    QString name() const;
    QString assetId() const;
    bool dirty() const;
    bool editsClip() const { return isOpen() && !m_originClip.isEmpty(); }
    QVariantList controlsList() const;
    QVariantList pinnableList() const;
    QVariantList presets() const;
    QVariantList aspects() const;
    QVariantList assets() const;
    QString justSavedId() const { return m_justSaved; }
    int pendingUses() const { return m_pendingUses; }
    QString lastError() const { return m_lastError; }
    QString mode() const;
    void setMode(const QString &mode);
    bool showTips() const;
    bool previewBlur() const;
    void setPreviewBlur(bool on);
    QString previousLayout() const { return m_previousLayout; }
    void setPreviousLayout(const QString &id);

    // The workspace's buttons. Each returns {ok, error?, ...} like the MCP tool of the same job.
    Q_INVOKABLE QVariantMap newGraphic(const QString &preset, double duration, const QString &aspect, const QString &name = {});
    Q_INVOKABLE QVariantMap openClip(int trackIndex, int clipIndex);
    Q_INVOKABLE QVariantMap pin(const QString &path, const QString &label = {});
    Q_INVOKABLE QVariantMap unpin(const QString &path);
    Q_INVOKABLE QVariantMap editControl(const QString &path, const QString &label, int index = -1);
    Q_INVOKABLE QVariantMap saveToMedia(const QString &name = {}, bool asNew = false);
    Q_INVOKABLE QVariantMap updateAllUses();
    Q_INVOKABLE void dismissUsesPrompt();
    Q_INVOKABLE QVariantMap insertAsset(const QString &assetId, double atSeconds = -1.0, int track = -1);
    Q_INVOKABLE bool renameAsset(const QString &assetId, const QString &name);
    Q_INVOKABLE bool removeAsset(const QString &assetId);
    Q_INVOKABLE int usesOf(const QString &assetId) const;
    // Leaves the workspace: back to the timeline it came from, at its playhead. apply: the graphic goes
    // into the clip it came from (one undo step there); false keeps the clip as it was.
    Q_INVOKABLE QVariantMap close(bool apply = true);
    Q_INVOKABLE void dismissTips();
    // True when the clip at (track, clip) is a motion graphic (the "MG" badge, the reduced inspector).
    Q_INVOKABLE bool isMotionGraphicClip(int trackIndex, int clipIndex) const;

    // The Pro graph editor: every animated property's keys and segment curves (core keyCurves), and the
    // ease string a handle drag writes (set with sceneTool set_scene_key_feel).
    Q_INVOKABLE QVariantList keyCurves() const;
    Q_INVOKABLE QString bezierEase(double x1, double y1, double x2, double y2) const;

    // MCP: the same functions as the buttons.
    Q_INVOKABLE QVariantMap run(const QString &tool, const QVariantMap &args);

    // Host (core/scene/MotionGraphicsTools.h).
    drift::scene::mg::AssetLibrary &library() override { return m_library; }
    bool sessionOpen() const override;
    QJsonObject sessionDocument() const override;
    QString sessionOriginClip() const override { return m_originClip; }
    bool setSessionDocument(const QJsonObject &doc, const QString &undoText) override;
    QString openSession(const QJsonObject &doc, const QString &originClipId) override;
    std::optional<drift::scene::mg::tools::ClipDoc> clipDocument(const QString &clipId) const override;
    QStringList sceneClipIds() const override;
    QString addSceneClip(const QJsonObject &doc, const QJsonObject &params, double at, int track, QString *error) override;
    bool replaceSceneClip(const QString &clipId, const QJsonObject &doc, const QJsonObject &params, const QString &undoText) override;
    drift::scene::mg::tools::Thumbnails renderThumbnails(const QJsonObject &doc) const override;
    EncodedImage loadImage(const QString &pathOrUrl) const override;
    // One undo step per timeline: the open one (with its composites) at once, each other timeline workspace
    // in its own history (switched to, edited, switched back).
    int replaceSceneClips(const QList<ClipChange> &changes, const QString &undoText) override;

    // A project was opened or a new one made: any open session belonged to the old one.
    void forgetSession();

signals:
    void changed();
    void assetsChanged();
    void modeChanged();

private:
    QVariantMap remember(const QVariantMap &result);
    bool switchToSession();
    bool switchToOrigin();

    AppController *m_app = nullptr;
    drift::scene::mg::AssetLibrary m_library;
    QString m_sessionWorkspace;  // the timeline workspace that holds the graphic
    QString m_sessionClip;       // the graphic's clip id there
    QString m_originWorkspace;   // where Close goes back to
    QString m_originClip;        // the main-timeline clip being edited; empty for a new graphic
    QJsonObject m_savedDoc;      // the document as opened / last saved, for `dirty`
    QString m_justSaved;
    QString m_pendingAsset;
    int m_pendingUses = 0;
    QString m_lastError;
    QString m_previousLayout;
};
