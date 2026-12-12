#pragma once

#include "app/editor/sessions/MaskEditSession.h"
#include "core/base/Time.h"

#include <QImage>
#include <QObject>
#include <QPair>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QSize>
#include <QString>
#include <QThreadPool>
#include <QVariant>
#include <QVariantList>
#include <QVector>

class AppController;
class MaskStackModel;

// A stroke as the overlay shows it before the matte holds it: points normalized to the clip frame,
// one pressure (0..1) per point.
struct BrushPreviewStroke
{
    quint64 seq = 0;
    QVector<QPointF> points;
    QVector<double> pressures;
    bool erase = false;
    bool pressureSize = false;
    double size = 0.05;
    double hardness = 0.7;
    double opacity = 1.0;
};

// The share of the brush radius a dab keeps at `pressure`.
inline double brushPressureScale(double pressure, bool pressureSize)
{
    return pressureSize ? 0.3 + 0.7 * qBound(0.0, pressure, 1.0) : 1.0;
}

namespace drift {
struct Effect;
struct Mask;
struct MediaAsset;
}

// "Use as mask" for the media bin and the timeline, reached from QML as EditorState.masking. A bin
// asset flagged as a matte source becomes a media mask when dropped on a clip or on a track's empty
// space; a timeline picture clip can be converted into a matte for the video track below it. Every
// op is one undo step.
class MaskingController : public QObject
{
    Q_OBJECT

    // Brush settings for the session; not saved with the project.
    // Size is the diameter as a fraction of the frame width.
    Q_PROPERTY(double brushSize READ brushSize WRITE setBrushSize NOTIFY brushSettingsChanged)
    Q_PROPERTY(double brushHardness READ brushHardness WRITE setBrushHardness NOTIFY brushSettingsChanged)
    Q_PROPERTY(double brushOpacity READ brushOpacity WRITE setBrushOpacity NOTIFY brushSettingsChanged)
    Q_PROPERTY(bool brushErase READ brushErase WRITE setBrushErase NOTIFY brushSettingsChanged)
    // Whether a pen's pressure scales the dab radius (0.3..1 of the brush size).
    Q_PROPERTY(bool brushPressureSize READ brushPressureSize WRITE setBrushPressureSize NOTIFY brushSettingsChanged)
    // Dafin: the Video tab's Draw Mask. While on, strokes paint into the clip's own mask (the first
    // mask pinned to it, the one the Video tab shows), turning a shape mask there into the painted
    // one, and the media clip stays selected instead of the new mask. Off: Drift's Masking panel rules.
    Q_PROPERTY(bool brushOnHost READ brushOnHost WRITE setBrushOnHost NOTIFY brushSettingsChanged)
    // Dafin: the Video tab's Pen. While on, a finished Pen shape replaces the clip's own mask (as
    // brushOnHost does for the brush) and the media clip stays selected.
    Q_PROPERTY(bool penOnHost READ penOnHost WRITE setPenOnHost NOTIFY penOnHostChanged)
    // Dafin: the Quick Selection brush's diameter as a share of the frame's width (as brushSize),
    // its own so switching tools keeps each size. [ and ] change it.
    Q_PROPERTY(double selectionBrushSize READ selectionBrushSize WRITE setSelectionBrushSize NOTIFY selectionBrushSizeChanged)
    // Dafin: the Effects panel's brush effects (Blur / Lighten / Darken Brush) paint a matte of
    // their own — an "image" parameter of that one effect — instead of a mask, so several of them
    // can sit on one clip with a different painted area each. While this is on, every stroke the
    // brush overlay sends goes into that matte; the brush settings and the overlay are the mask
    // brush's, so the two feel the same.
    Q_PROPERTY(bool effectPaint READ effectPaint NOTIFY effectPaintChanged)
    // The index in the stack of the effect being painted, or -1.
    Q_PROPERTY(int effectPaintIndex READ effectPaintIndex NOTIFY effectPaintChanged)
    Q_PROPERTY(bool strokeActive READ strokeActive NOTIFY strokePreviewChanged)
    // Strokes released whose matte has not landed yet; BrushStrokeItem index 0.. draws them.
    Q_PROPERTY(int pendingStrokeCount READ pendingStrokeCount NOTIFY strokePreviewChanged)
    // True while a stroke's matte is still being written; undo waits for it so the stroke cannot land afterwards.
    Q_PROPERTY(bool brushSaving READ brushSaving NOTIFY brushSavingChanged)
    // Live state of a handle drag in the mask overlay.
    Q_PROPERTY(MaskEditSession *editSession READ editSession CONSTANT)
    Q_PROPERTY(MaskStackModel *stackModel READ stackModel CONSTANT)

public:
    explicit MaskingController(AppController *app, QObject *parent = nullptr);
    ~MaskingController() override;

    double brushSize() const { return m_brushSize; }
    void setBrushSize(double size);
    double brushHardness() const { return m_brushHardness; }
    void setBrushHardness(double hardness);
    double brushOpacity() const { return m_brushOpacity; }
    void setBrushOpacity(double opacity);
    bool brushErase() const { return m_brushErase; }
    void setBrushErase(bool erase);
    bool brushOnHost() const { return m_brushOnHost; }
    void setBrushOnHost(bool on);
    bool penOnHost() const { return m_penOnHost; }
    void setPenOnHost(bool on);
    double selectionBrushSize() const { return m_selectionBrushSize; }
    void setSelectionBrushSize(double size);
    bool brushPressureSize() const { return m_brushPressureSize; }
    void setBrushPressureSize(bool on);
    bool effectPaint() const { return m_effectPaint; }
    int effectPaintIndex() const { return m_effectPaint ? m_effectIndex : -1; }
    bool strokeActive() const { return m_stroke.active; }
    int pendingStrokeCount() const { return m_pendingStrokes.size(); }
    // The stroke being painted (index -1) or the index-th released one, else null.
    const BrushPreviewStroke *previewStroke(int index) const;
    bool brushSaving() const { return m_brushSavesInFlight > 0; }
    MaskEditSession *editSession() const { return m_editSession; }
    MaskStackModel *stackModel() const { return m_stackModel; }

    Q_INVOKABLE QString assetMaskRole(int assetIndex) const;
    Q_INVOKABLE void setAssetMaskRole(int assetIndex, const QString &role);

    Q_INVOKABLE void addAssetMaskToClip(int trackIndex, int clipIndex, int assetIndex);
    Q_INVOKABLE void addAssetLaneMask(int trackIndex, int assetIndex, double atSeconds);
    Q_INVOKABLE bool canConvertClipToMask(int trackIndex, int clipIndex) const;
    // Why canConvertClipToMask is false for a video or image clip; empty when it is allowed or the clip is no candidate.
    Q_INVOKABLE QString convertClipToMaskBlocker(int trackIndex, int clipIndex) const;
    Q_INVOKABLE void convertClipToMask(int trackIndex, int clipIndex);

    // How long a lane matte from this asset lasts: a video's own length, else a still's default.
    drift::TimeUs assetMaskDurationUs(int assetIndex) const;

    // What the Masking panel edits for the current selection:
    // {"kind": "clip"|"adjustment"|"none", "track": int, "clip": int, "name": QString}
    // - selected media (non-adjustment) clip -> kind "clip", itself
    // - selected Mask-kind adjustment on a lane -> kind "clip": if it has linkedClipId, the clip with that id
    //   (search the parent track = adjustmentLaneParentIndex); otherwise the parent track's non-adjustment
    //   clip under the playhead (m_app->m_playheadUs, Clip::containsTime); "none" if there is none
    // - selected adjustment on a standalone adjustment track (Mask or VideoEffects kind) -> kind "adjustment", itself
    // - anything else / no selection -> kind "none"
    Q_INVOKABLE QVariantMap maskTarget() const;

    // The masks that apply to the target, in stack order. For kind "clip": every Mask-kind adjustment
    // on the clip's track's lanes that is either pinned to it (linkedClipId == clip.id) or unpinned and
    // overlapping the clip's [timelineStart, timelineEnd). For kind "adjustment": the clip itself if its
    // mask.shape != None. Each entry: {track, clip, id, name, shape, op, invert, enabled, feather,
    // mediaChannel, isMedia, pinned, pathAnimated (mask.pathKeys non-empty), pathKeyCount, selected (== current selection)}.
    Q_INVOKABLE QVariantList maskStack(int trackIndex, int clipIndex) const;

    // "Blur this area": gives the pinned (non-cutout) mask adjustment `maskAdjustmentId` a standalone
    // effects layer carrying `effectId` (a catalog id) over its host clip's span, directly above the
    // host's track. The shape moves onto that layer's mask, converted from the host's frame to the
    // canvas (static values, mask keyframes and polygon keys), trackers that drove the pinned mask
    // drive the layer's mask instead (their keys are regenerated), and the pinned adjustment goes.
    // One undo step tr("Blur area"). Returns the new layer's id, or empty (with a message for a
    // cutout) when nothing changed.
    Q_INVOKABLE QString moveMaskToEffectLayer(const QString &maskAdjustmentId, const QString &effectId);

    // Draws a new parametric mask on the target. kind "clip": addLinkedMask, then select the new
    // adjustment (m_app->selectClipById). kind "adjustment": replace its mask via writeClipMask
    // (keep the adjustment selected). shape: "rectangle" | "ellipse". w/h clamped to >= 0.01.
    // One undo step tr("Draw mask").
    Q_INVOKABLE void addShapeMask(int trackIndex, int clipIndex, const QString &shape, double x, double y,
                                  double w, double h);

    // Creates a Freeform mask from >= 3 normalized vertices (QVariantList of {x, y} maps) on the
    // target, exactly like addShapeMask does for kinds "clip" / "adjustment" (clip: addLinkedMask +
    // select new adjustment; adjustment: assign its mask directly). Undo text tr("Draw polygon mask").
    Q_INVOKABLE void addPolygonMask(int trackIndex, int clipIndex, const QVariantList &points);
    // Dafin (Pen tool): a Freeform mask with curves. `handles` holds two {x, y} offsets per point (in
    // then out, normalized to the frame, see Mask::handles); all zero makes it a polygon (>= 3
    // points), any curve allows two points. Same target rules and selection as addPolygonMask.
    // Undo text tr("Draw pen mask").
    Q_INVOKABLE void addPenMask(int trackIndex, int clipIndex, const QVariantList &points,
                                const QVariantList &handles);
    // The curve handles of the Freeform mask adjustment (track, clip), two per point. One undo step
    // tr("Edit mask curve"); the preview form is a live drag committed by EditorState.commitPreviewDrag().
    Q_INVOKABLE void setMaskHandles(int trackIndex, int clipIndex, const QVariantList &handles);
    Q_INVOKABLE void previewSetMaskHandles(int trackIndex, int clipIndex, const QVariantList &handles);

    // Dafin: start painting effect `effectIndex` of the stack that (trackIndex, clipIndex) carries.
    // The pair may be the media clip or the VideoEffects adjustment pinned to it; the effect must
    // be one that paints ("paints" in its package). Turns the preview's brush on and selects the
    // adjustment, so the Effects tab stays open. False when there is no such effect.
    Q_INVOKABLE bool beginEffectPaint(int trackIndex, int clipIndex, int effectIndex);
    // Stops painting (the Paint switch, another tool taking the preview, the selection moving off).
    Q_INVOKABLE void endEffectPaint();
    // Whether `effectIndex` of the selected stack is the effect being painted.
    Q_INVOKABLE bool paintingEffect(int effectIndex) const;
    // Fills the painted area of the effect being painted (coverage 1) or clears it (0). One undo
    // step, tr("Fill painted area") / tr("Clear painted area").
    Q_INVOKABLE void effectBrushFill(bool clear);

    // Paints one stroke (normalized {x,y} points in the target clip's frame) into the target's brush
    // matte and saves it. `erase` true removes coverage (right-button strokes pass true regardless of
    // brushErase). Target kind must be "clip" (a media clip); otherwise no-op.
    // If the currently SELECTED clip is a Mask adjustment pinned to this clip whose mask isMedia() and
    // whose mediaPath ends with ".png" and lies inside matteCacheDir(), the stroke paints into that
    // mask (its image is the starting point). Otherwise the first stroke creates a new mask:
    // fullFrameMediaMask(newPath), name tr("Brush"), added with addLinkedMask, and the new
    // adjustment gets selected. Updating an existing brush mask sets its mediaPath to the new file.
    // One undo step per stroke: tr("Brush stroke").
    Q_INVOKABLE void brushStroke(int trackIndex, int clipIndex, const QVariantList &points, bool erase);
    // Live strokes, addressed by the clip's id so a track inserted mid-stroke cannot redirect the paint.
    // x/y are clip-frame pixels and frameW/frameH the frame's size; pressure is 0..1 (1 for a mouse).
    // strokeBegin false when the clip is not a media clip. strokeAdd drops points under 2 px from the last.
    // strokeEnd paints and saves like brushStroke (one undo step) into the clip found by id at that moment;
    // strokeCancel discards. The brush size, hardness and opacity are those at strokeBegin.
    Q_INVOKABLE bool strokeBegin(const QString &clipId, double x, double y, double frameW, double frameH,
                                 bool erase, double pressure = 1.0);
    Q_INVOKABLE void strokeAdd(double x, double y, double pressure = 1.0);
    Q_INVOKABLE void strokeEnd();
    Q_INVOKABLE void strokeCancel();
    // Forgets released strokes still waiting for their matte (the overlay went away).
    Q_INVOKABLE void clearStrokePreview();
    // Id of the clip at (track, clip), empty if out of range.
    Q_INVOKABLE QString clipIdAt(int trackIndex, int clipIndex) const;
    // Whether a brush mask pinned to this clip is the current selection, i.e. what brushStroke would paint into.
    Q_INVOKABLE bool hasSelectedBrushMask(int trackIndex, int clipIndex) const;
    // Fill the selected brush mask entirely (coverage 1) or clear it (0); same target rules. Fill creates
    // the mask if needed; clear does nothing without one. Undo tr("Fill mask") / tr("Clear mask").
    Q_INVOKABLE void brushFill(int trackIndex, int clipIndex, bool clear);
    // Test hook: waits until every queued brush save has been applied to the project.
    bool waitForBrushSaves(int timeoutMs = 5000);
    QSet<QString> &sessionBrushMattes() { return m_sessionBrushMattes; }

    // Whether the selected mask pinned to this clip is an AI cutout (object or people), which brush
    // strokes then fix one frame at a time instead of painting a new matte.
    Q_INVOKABLE bool hasSelectedCutoutMask(int trackIndex, int clipIndex) const;
    // Whether the cutout mask adjustment `maskClipId` carries a fix for the frame at the playhead.
    Q_INVOKABLE bool hasCutoutPatchAtPlayhead(const QString &maskClipId) const;
    // Drops that fix. One undo step tr("Clear cutout fix").
    Q_INVOKABLE void clearCutoutPatch(const QString &maskClipId);
    // The media time (the key into Mask::mediaPatches) the compositor reads a cutout's matte at for
    // the playhead.
    drift::TimeUs cutoutMediaUs(const QString &maskClipId) const;

    // Path keys of the mask on adjustment clip (track, clip), as seconds on the TIMELINE
    // (adjustment.timelineStart + key time), ascending.
    Q_INVOKABLE QVariantList maskPathKeyTimes(int trackIndex, int clipIndex) const;

    // Turns shape animation on: adds the first key at the playhead holding the mask's current
    // points (resolved at the playhead). Off: clears pathKeys and keeps the points resolved at the
    // playhead as the static shape. One undo step each (tr("Animate mask shape") / tr("Stop animating mask shape")).
    Q_INVOKABLE void setMaskPathAnimated(int trackIndex, int clipIndex, bool animated);

    // Writes the vertex list as a key at timeline time `atSeconds` (converted to mask time =
    // secondsToUs(atSeconds) - adjustment.timelineStart). If an existing key lies within half a frame,
    // that key is replaced instead of adding a new one. Also sets mask.points to the same list when the
    // mask has only that one key (so the static shape and the single key agree).
    Q_INVOKABLE void setMaskPathKey(int trackIndex, int clipIndex, double atSeconds, const QVariantList &points);
    // Same, as a live drag: preview edit pattern, committed by EditorState.commitPreviewDrag().
    Q_INVOKABLE void previewSetMaskPathKey(int trackIndex, int clipIndex, double atSeconds,
                                           const QVariantList &points);
    // Removes the key within half a frame of atSeconds.
    Q_INVOKABLE void removeMaskPathKey(int trackIndex, int clipIndex, double atSeconds);
    // Removes the shape key at the playhead of the freeform mask adjustment `clipId`, or adds one holding
    // the shape resolved there.
    Q_INVOKABLE void toggleMaskPathKeyAtPlayhead(const QString &clipId);

    // Edits one property of the mask on adjustment clip (track, clip). key is one of {"name","op","invert",
    // "enabled","feather","mediaChannel"}; anything else is ignored. One undo step tr("Edit mask").
    Q_INVOKABLE void setMaskProperty(int trackIndex, int clipIndex, const QString &key, const QVariant &value);
    // Same, as a live drag (feather slider): begins a preview drag if none is active, writes, emits a
    // preview frame. QML calls EditorState.commitPreviewDrag() on release.
    Q_INVOKABLE void previewSetMaskProperty(int trackIndex, int clipIndex, const QString &key, const QVariant &value);

    // Mask-kind adjustment: removes the clip (one undo step tr("Delete mask")). VideoEffects
    // adjustment: sets its mask shape to None via writeClipMask.
    Q_INVOKABLE void removeMask(int trackIndex, int clipIndex);

    // The transform inspector's Shape picker. clipShape is one of drift::clipShapeIds() ("original" when
    // the clip has no shape mask). setClipShape replaces the clip's shape mask (one per clip) and
    // keeps its framing; "original" removes only that mask. Undo text tr("Set clip shape").
    Q_INVOKABLE QString clipShape(int trackIndex, int clipIndex) const;
    Q_INVOKABLE void setClipShape(int trackIndex, int clipIndex, const QString &shape);

    // "Content inside shape": the source window moves while the clip's on-screen box and the shape stay
    // put. {zoom (1 = whole frame, up to 8), x, y (content position, 0..1, 0.5 centred)}.
    Q_INVOKABLE QVariantMap reframe(int trackIndex, int clipIndex) const;
    // Live drag: begins a preview drag if none is active; QML calls EditorState.commitPreviewDrag() on
    // release. NaN x/y keeps the window centre (zoom changes).
    Q_INVOKABLE void previewReframe(int trackIndex, int clipIndex, double zoom, double x, double y);
    // One undo step tr("Reframe clip"): the same, for buttons and typed values.
    Q_INVOKABLE void setReframe(int trackIndex, int clipIndex, double zoom, double x, double y);
    // Moves the content by dx/dy of the window size (positive = right/down).
    Q_INVOKABLE void nudgeReframe(int trackIndex, int clipIndex, double dx, double dy);
    // Centres the content keeping the zoom.
    Q_INVOKABLE void centerReframe(int trackIndex, int clipIndex);
    // Clears the source crop but keeps the shape (re-fitted to the restored frame).
    Q_INVOKABLE void showWholeVideo(int trackIndex, int clipIndex);

signals:
    void brushSettingsChanged();
    void effectPaintChanged();
    void penOnHostChanged();
    void selectionBrushSizeChanged();
    void brushSavingChanged();
    void strokePreviewChanged();
    // One per brush save, in stroke order, whether it succeeded or not.
    void brushApplied(const QString &clipId);

private:
    bool isFramedClip(int trackIndex, int clipIndex) const;
    // Writes the reframed source window onto the clip in place; false when nothing changed.
    bool writeReframe(int trackIndex, int clipIndex, double zoom, double x, double y);
    const drift::MediaAsset *assetAt(int assetIndex) const;
    // The brush matte's pixel size for a clip: its asset's size (else the canvas), longest side <= 2048.
    QSize brushMatteSize(int trackIndex, int clipIndex) const;
    // Dafin: the clip's frame (transform box) in canvas pixels at the playhead, the space strokes
    // are normalized to.
    QSizeF brushFrameSize(int trackIndex, int clipIndex) const;
    // The (track, clip) of the selected brush mask pinned to the target, or {-1, -1}.
    // In brushOnHost mode the clip's own first mask comes first, when it is a brush matte.
    QPair<int, int> selectedBrushMask(int trackIndex, int clipIndex) const;
    // The first mask pinned to the clip when it is a brush matte, else {-1, -1}.
    QPair<int, int> hostBrushMask(int trackIndex, int clipIndex) const;
    // The matte to paint on: the selected brush mask's image, else a black one of the matte's size.
    // `fromMemory` is set when the copy still waiting for its save (m_brushImage) was returned.
    QImage brushImage(int trackIndex, int clipIndex, bool *fromMemory = nullptr) const;
    // Saves `image` as a new matte file on m_brushPool and then points the selected brush mask at it, or
    // creates the mask (finishBrushSave). `resetGeometry`: the image is in the clip's full frame, so the
    // mask's own rect goes back to the whole frame when the save lands (Dafin: a brush matte whose rect
    // had been shrunk or moved used to take strokes away from the cursor).
    void commitBrushMatte(int trackIndex, int clipIndex, const QImage &image, const QString &undoText,
                          quint64 strokeSeq = 0, bool resetGeometry = false);
    // `onHost` is brushOnHost as it was when the stroke was committed, so turning Draw Mask off
    // while a save is in flight cannot send that stroke into a new mask.
    void finishBrushSave(bool ok, const QString &path, const QString &clipId, const QString &undoText,
                         quint64 strokeSeq, bool onHost = false, bool resetGeometry = false);
    void paintStroke(int trackIndex, int clipIndex, const BrushPreviewStroke &stroke, quint64 strokeSeq);
    bool isBrushTarget(int trackIndex, int clipIndex) const;

    // Dafin, effect paint. The clip carrying the stack (a VideoEffects adjustment, or the clip
    // itself) and the media clip whose frame the matte covers, resolved from the ids now: an edit
    // that shifts indices mid-stroke cannot redirect the paint.
    // Forgets a released stroke whose matte will never land, so its preview leaves the screen.
    void dropPendingStroke(quint64 strokeSeq);
    QPair<int, int> effectPaintHost() const;
    QPair<int, int> effectPaintClip() const;
    // The effect being painted, or null.
    const drift::Effect *paintedEffect() const;
    // The key of its "image" parameter the brush paints into ("paints"), or empty.
    QString paintedMatteKey() const;
    // The matte to paint on: the copy still waiting for its save, else the parameter's file, else
    // a black one of the clip's matte size.
    QImage effectMatte(int trackIndex, int clipIndex) const;
    void paintEffectStroke(int trackIndex, int clipIndex, const BrushPreviewStroke &stroke,
                           quint64 strokeSeq);
    // Saves `image` as a new matte file on m_brushPool, then points the effect's parameter at it.
    void commitEffectMatte(int trackIndex, int clipIndex, const QImage &image, const QString &undoText,
                           quint64 strokeSeq);
    void finishEffectSave(bool ok, const QString &path, const QString &undoText, quint64 strokeSeq);
    // The (track, clip) of the selected AI cutout mask pinned to the target, or {-1, -1}.
    QPair<int, int> selectedCutoutMask(int trackIndex, int clipIndex) const;
    // Paints `stroke` into the cutout's fix for the playhead frame and saves it as a new PNG.
    void paintCutoutPatch(const QString &maskClipId, const BrushPreviewStroke &stroke, quint64 strokeSeq);
    void finishPatchSave(bool ok, const QString &path, const QString &maskClipId, drift::TimeUs mediaUs,
                         quint64 strokeSeq);
    void setBrushSavesInFlight(int count);
    // The mask label: its own name, else a human label for its shape.
    QString maskLabel(const drift::Mask &mask) const;
    bool canEditMask(int trackIndex, int clipIndex, const QString &key) const;
    void applyMaskProperty(int trackIndex, int clipIndex, const QString &key, const QVariant &value);
    // An adjustment whose mask is a Freeform: the only thing the polygon operations act on.
    bool isPolygonAdjustment(int trackIndex, int clipIndex) const;
    // Writes the handles in place; false when nothing changed or they do not fit the points.
    bool writeMaskHandles(int trackIndex, int clipIndex, const QVariantList &handles);
    // Half a frame at the project rate: the tolerance for "the same key".
    drift::TimeUs halfFrameUs() const;

    AppController *m_app = nullptr;
    MaskEditSession *m_editSession = nullptr;
    MaskStackModel *m_stackModel = nullptr;

    double m_brushSize = 0.05;
    double m_brushHardness = 0.7;
    double m_brushOpacity = 1.0;
    bool m_brushErase = false;
    bool m_brushPressureSize = true;
    bool m_brushOnHost = false;
    bool m_penOnHost = false;
    double m_selectionBrushSize = 0.06;
    // Dafin, effect paint: the stack's clip and the media clip under it, by id, plus the effect's
    // index in that stack. m_fxImage is the matte painted so far while its save is in flight (the
    // project still names the older file), keyed by m_fxKey so a different effect starts clean.
    bool m_effectPaint = false;
    QString m_effectHostId;
    QString m_effectClipId;
    int m_effectIndex = -1;
    // Effects have no id of their own, so the index is the only handle: the catalog id it was
    // started on is kept as a check, and painting stops rather than landing on another effect
    // when the stack is reordered or the effect removed under it.
    QString m_effectCatalogId;
    QImage m_fxImage;
    QString m_fxPendingPath;
    QString m_fxKey;
    int m_fxSavesInFlight = 0;
    // The newest save failed: m_fxImage holds strokes no file has, and the next stroke retries them.
    bool m_fxSaveFailed = false;
    struct LiveStroke
    {
        bool active = false;
        QString clipId;
        double frameW = 1;
        double frameH = 1;
        BrushPreviewStroke preview;
    };
    LiveStroke m_stroke;
    QList<BrushPreviewStroke> m_pendingStrokes;
    quint64 m_nextStrokeSeq = 1;
    // The matte last painted or loaded, and the file it was (or is being) saved to. Mattes are never
    // rewritten in place, so a path match means the image is still current. While saves are in flight
    // the project lags m_brushImage, so brushImage() trusts m_brushImage for m_brushClipId instead.
    QImage m_brushImage;
    QString m_brushPendingPath;
    QSet<QString> m_sessionBrushMattes;
    QString m_brushClipId;
    int m_brushSavesInFlight = 0;
    // The frame fix last painted, like m_brushImage: while its saves are in flight the project still
    // names the older file, so the next stroke on the same frame starts from this copy.
    QImage m_patchImage;
    QString m_patchPendingPath;
    QString m_patchMaskId;
    drift::TimeUs m_patchMediaUs = -1;
    bool m_patchSaveFailed = false;
    // The newest save failed: m_brushImage holds strokes no file has, and the next stroke's save retries them.
    bool m_brushSaveFailed = false;
    // m_brushImage is in the clip's full frame and a save in flight will put the mask's rect back to
    // the whole frame; until it lands the project still has the old rect, which must not be used.
    bool m_brushResetPending = false;
    // Single thread: saves finish in stroke order, so the first commit creates the mask and later ones update it.
    QThreadPool m_brushPool;
};

namespace drift::masking {

// Stamps a stroke of round dabs onto `image`: white paints, black erases. `hardness` is the fraction
// of the radius that stays fully opaque.
void paintBrushStroke(QImage &image, const QVector<QPointF> &pixelPoints, double radiusPx, double hardness,
                      double opacity, bool erase);

// Same with a radius per point; dabs between two points take the radius interpolated along the segment.
void paintBrushStroke(QImage &image, const QVector<QPointF> &pixelPoints, const QVector<double> &radiiPx,
                      double hardness, double opacity, bool erase);

// Dafin: where a media mask's pixels sit in its clip's frame. The mask's rect (x, y, w, h,
// normalized to the frame) holds the media, fitted by mediaFit, turned by rotation about the
// rect's centre: the same placement as the compositor's maskMediaRect.
struct MatteSpace
{
    QSizeF frame;   // the clip's frame, px
    QSizeF matte;   // the media's pixel size
    QRectF rect;    // the media's rect in the frame, px, before rotation
    double rotation = 0.0;

    static MatteSpace of(const drift::Mask &mask, const QSizeF &frame, const QSizeF &matte);
    // The whole frame: what a new brush matte covers.
    static MatteSpace fullFrame(const QSizeF &frame, const QSizeF &matte);
    // A point normalized to the frame, in matte pixels.
    QPointF toMatte(const QPointF &frameNormalized) const;
    // Matte pixels per frame pixel (the mean of both axes).
    double matteScale() const;
    // The media covers the frame exactly, unturned: strokes map straight across.
    bool coversFrame() const;
};

// `matte` redrawn into a frame-sized image (`out`, the frame's aspect) where `space` puts it:
// black outside its rect.
QImage matteInFullFrame(const QImage &matte, const MatteSpace &space, const QSize &out);

} // namespace drift::masking
