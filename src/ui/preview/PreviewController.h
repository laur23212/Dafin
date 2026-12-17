#pragma once

#include "engine/render3d/scene/EditorView3d.h"
#include "engine/render3d/scene/CameraMoves.h"
#include "engine/render3d/scene/PilotFlight.h"
#include "engine/render3d/scene/SceneCamera3d.h"

#include "core/base/Time.h"

#include <QMatrix4x4>
#include <QObject>
#include <functional>
#include <QPointF>
#include <QPolygonF>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class AppController;
class Outliner3dModel;
class QTimer;

namespace drift {
struct ModelAsset;
}

namespace drift::snap {
struct PlacedClip;
}
namespace drift::gizmo {
struct View;
}

// The preview area's editor state and the maths its overlays run on: the free 3D viewpoint of the
// editor viewport (the Camera viewport always shows the scene camera and has none of its own), the gizmo, snapping, drops, and which interaction tool owns the pointer. Session
// state, never saved with the project (guidesEnabled aside, which AppController saves for it).
// Reached from QML as EditorState.preview. Clip edits still go through AppController's
// previewSet* / beginPreviewDrag / commitPreviewDrag transaction.
class PreviewController : public QObject
{
    Q_OBJECT

    // The cameras, models and 3D layers under the playhead, for the 3D Outliner.
    Q_PROPERTY(Outliner3dModel *outliner READ outliner CONSTANT)

    // Whether a 3D viewport is showing. The panel sets it while it is visible; MCP can ask for it.
    Q_PROPERTY(bool viewport3dOpen READ viewport3dOpen WRITE setViewport3dOpen NOTIFY viewport3dOpenChanged)
    // In the editor viewport: looking through the scene camera rather than from the free viewpoint.
    Q_PROPERTY(bool lookThrough READ lookThrough NOTIFY viewChanged)
    // In the editor viewport: Blender-style fly navigation owns the pointer and the keyboard.
    Q_PROPERTY(bool flying READ flying WRITE setFlying NOTIFY flyingChanged)
    // Bumped whenever the 3D viewpoint moves, so overlays drawn through it re-read their geometry.
    Q_PROPERTY(int viewRevision READ viewRevision NOTIFY viewChanged)
    // The 3D gizmo on a clip that is a 3D layer: which tool ("move", "rotate", "scale") and which axes
    // its handles follow: "world" (the scene's), "local" (the object's own) or "view" (the screen's).
    // Scale always follows the object's own edges whatever this says.
    Q_PROPERTY(QString gizmoTool READ gizmoTool WRITE setGizmoTool NOTIFY gizmoChanged)
    Q_PROPERTY(QString gizmoOrientation READ gizmoOrientation WRITE setGizmoOrientation NOTIFY gizmoChanged)
    // Editor viewport projection and lens: orthographic (Numpad 5) and the vertical field of view in
    // degrees, 10 to 120 (the default is 32).
    Q_PROPERTY(bool orthographic READ orthographic WRITE setOrthographic NOTIFY viewChanged)
    Q_PROPERTY(double editorFov READ editorFov WRITE setEditorFov NOTIFY viewChanged)
    // The editor viewport's floor grid (its spacing in px, 0 for automatic) and the gizmo's snap steps:
    // moves by translateSnap px (0 for none) and turns by rotationSnap degrees. A drag snaps unless
    // Ctrl is held.
    Q_PROPERTY(bool showGrid READ showGrid WRITE setShowGrid NOTIFY viewChanged)
    Q_PROPERTY(double gridSize READ gridSize WRITE setGridSize NOTIFY viewChanged)
    Q_PROPERTY(double translateSnap READ translateSnap WRITE setTranslateSnap NOTIFY gizmoChanged)
    Q_PROPERTY(double rotationSnap READ rotationSnap WRITE setRotationSnap NOTIFY gizmoChanged)
    // Navigation: "blender" (middle-drag orbits, Shift pans, Ctrl dollies) or "maya" (Alt with the
    // left, middle or right button orbits, pans or dollies); the wheel zooms toward the pointer in both.
    Q_PROPERTY(QString navigationScheme READ navigationScheme WRITE setNavigationScheme NOTIFY navigationChanged)
    // Orbit about the selection's centre when something is selected, else about the view's target.
    Q_PROPERTY(bool orbitAroundSelection READ orbitAroundSelection WRITE setOrbitAroundSelection NOTIFY navigationChanged)
    // While looking through the scene camera, orbit/pan/dolly move the camera clip rather than
    // dropping out of look-through.
    Q_PROPERTY(bool lockCameraToView READ lockCameraToView WRITE setLockCameraToView NOTIFY navigationChanged)
    Q_PROPERTY(bool guidesEnabled READ guidesEnabled WRITE setGuidesEnabled NOTIFY guidesEnabledChanged)
    // Library set whose guides are being dragged on the preview; empty when not editing.
    Q_PROPERTY(QString guideEditSetId READ guideEditSetId WRITE setGuideEditSetId NOTIFY guideEditSetIdChanged)
    Q_PROPERTY(bool canvasCropMode READ canvasCropMode WRITE setCanvasCropMode NOTIFY canvasCropModeChanged)
    // Phone crop page: the selected clip's source frame is edited on the preview. Exclusive with canvasCropMode.
    Q_PROPERTY(bool clipCropMode READ clipCropMode WRITE setClipCropMode NOTIFY clipCropModeChanged)
    // "off", "overlay" (cut-away part tinted), "matte"; Dafin: "whole" (the clip without its masks).
    Q_PROPERTY(QString maskViewMode READ maskViewMode WRITE setMaskViewMode NOTIFY maskViewModeChanged)
    // The masking workspace's drawing tool: "" (none), "rect", "ellipse", "polygon", "brush", "ai"
    // or "tracker"; Dafin adds "pen", "object" (Object Selection) and
    // "quick" (Quick Selection). Session state, like the rest of this class.
    Q_PROPERTY(QString maskingTool READ maskingTool WRITE setMaskingTool NOTIFY maskingToolChanged)
    Q_PROPERTY(bool maskEditMode READ maskEditMode WRITE setMaskEditMode NOTIFY maskEditModeChanged)
    // Whether the preview should be showing mask handles right now. Selecting a mask clip is
    // itself a request to edit it, so the toggle is only needed to keep the handles up while some
    // *other* clip is selected.
    Q_PROPERTY(bool maskEditActive READ maskEditActive NOTIFY maskEditActiveChanged)
    // The one tool that owns the preview's pointer: "crop", "clipCrop", "guideEdit", "maskDraw", "maskPen", "maskBrush"
    // (the mask brush and, Dafin, a brush effect being painted),
    // "maskAi", "tracker", "mask" or "transform", in that order of precedence. The masking tools
    // and the mask editor are 2D tools, so the editor viewport falls through to "transform".
    Q_PROPERTY(QString activeTool READ activeTool NOTIFY activeToolChanged)
    // Dafin: the Scene Title tool picked in the preview toolbar: "select" (the ordinary transform tool),
    // "reframe" (drag a subject, the camera follows) or "camera" (the camera's own handles). While one
    // of the last two is picked and the selected clip is a Scene Title, activeTool is "sceneReframe" or
    // "sceneCamera". Falls back to "select" when the selection is not a Scene Title.
    Q_PROPERTY(QString sceneTool READ sceneTool WRITE setSceneTool NOTIFY sceneToolChanged)
    // Dafin: the mask the preview and the Masks panel both work on (docs/scene-mask-ui.md): a Scene Title layer
    // and one of its masks. Empty when none is picked. sceneTool also takes maskRect, maskEllipse, maskPath
    // (draw a new mask) and maskEdit (move its points, drag its feather).
    Q_PROPERTY(QString sceneMaskActor READ sceneMaskActor WRITE setSceneMaskActor NOTIFY sceneMaskChanged)
    Q_PROPERTY(QString sceneMaskId READ sceneMaskId WRITE setSceneMaskId NOTIFY sceneMaskChanged)
    // Dafin: the camera preset the pointer is over in the preset picker (toolbar or Camera tab), "" for none,
    // and the intensity it would apply with. The preview draws a ghost of where the picture would end up;
    // nothing is changed until the preset is clicked.
    Q_PROPERTY(QString sceneHoverPreset READ sceneHoverPreset WRITE setSceneHoverPreset NOTIFY sceneHoverChanged)
    Q_PROPERTY(double sceneHoverIntensity READ sceneHoverIntensity WRITE setSceneHoverIntensity NOTIFY sceneHoverChanged)
    // Grips are drawn only while the picture holds still and there is a canvas to put them on.
    Q_PROPERTY(bool handlesVisible READ handlesVisible NOTIFY handlesVisibleChanged)

    // Dafin: editing a 3D model like a decorating game. With objectTools on, a selected 3D model in
    // the Edit preview shows the 3D gizmo (gizmoTool) on itself instead of the flat box, and a
    // drag of its body slides it across the floor (applyFloorDrag). The 3D viewport always works
    // that way. poseMode is "" (off), "pose" (drag the rig's joints to pose the model) or "rig"
    // (move the joints of a rig Auto-rig made). poseReach bends two joints per drag (a whole arm
    // or leg) instead of one; poseShowFine shows finger and toe joints; rigMirror moves a joint's
    // partner on the other side with it.
    Q_PROPERTY(bool objectTools READ objectTools WRITE setObjectTools NOTIFY objectToolsChanged)
    Q_PROPERTY(QString poseMode READ poseMode WRITE setPoseMode NOTIFY poseChanged)
    Q_PROPERTY(bool poseReach READ poseReach WRITE setPoseReach NOTIFY poseChanged)
    Q_PROPERTY(bool poseShowFine READ poseShowFine WRITE setPoseShowFine NOTIFY poseChanged)
    Q_PROPERTY(bool rigMirror READ rigMirror WRITE setRigMirror NOTIFY poseChanged)

    // Dafin: the Pilot keyframe camera (docs/pilot-keyframe-camera.md). While `pilot` is on, the main
    // preview is a 3D flight: W/S/A/D/E/Q move the target, a drag looks (the camera) or turns (a
    // clip), keys are set with pilotKey. The target is the scene camera, or a clip (pilotTarget).
    // Unkeyed moves show only in the preview (RenderOptions::Pilot); switching the pilot off keeps
    // them, as keys where the value is animated and as the value where it is not, in one undo step.
    // pilotState is everything the HUD shows: {on, target ("camera" or a clip id), targetName,
    // dirty, cameraDirty, objectDirty, recording, mode, speed, advance, eye {x,y,z}, yaw, pitch,
    // lensMm, fov, distanceM, tooClose, panorama, hasSky, hasCamera}.
    Q_PROPERTY(bool pilot READ pilot WRITE setPilot NOTIFY pilotChanged)
    Q_PROPERTY(QVariantMap pilotState READ pilotState NOTIFY pilotChanged)
    // "helicopter" (W/S along the level heading, the default) or "free" (W/S where the camera looks).
    Q_PROPERTY(QString pilotMode READ pilotMode WRITE setPilotMode NOTIFY pilotChanged)
    // Seconds the playhead moves on after each key (0 stays), so key, fly, key builds a move.
    Q_PROPERTY(double pilotAdvance READ pilotAdvance WRITE setPilotAdvance NOTIFY pilotChanged)
    // Speed factor on the cruising speed (a third of the frame height per second).
    Q_PROPERTY(double pilotSpeed READ pilotSpeed WRITE setPilotSpeed NOTIFY pilotChanged)
    // Record flight: while on and the timeline plays, the camera's flight is sampled every frame
    // and becomes keys (the fewest that reproduce it within a pixel) when the playback stops.
    Q_PROPERTY(bool pilotRecording READ pilotRecording WRITE setPilotRecording NOTIFY pilotChanged)
    // Drag direction for looking: false grabs the picture like a 360° video player (the default),
    // true turns the way the pointer goes, like a game.
    Q_PROPERTY(bool pilotInvertLook READ pilotInvertLook WRITE setPilotInvertLook NOTIFY pilotChanged)
    // Dafin: 360° / VR preview: show the flat equirectangular frame a 360° project exports instead of
    // the camera's view; the stereo check (0 off, 3 both eyes, 4 red / cyan).
    Q_PROPERTY(bool panoramaFrame READ panoramaFrame WRITE setPanoramaFrame NOTIFY pilotChanged)
    Q_PROPERTY(int stereoPreview READ stereoPreview WRITE setStereoPreview NOTIFY pilotChanged)
    // Dafin: the 360° navigator in the preview's corner (docs/pilot-keyframe-camera.md, "Looking
    // around"): {available, kind ("view" in a 360° project: preview only, never saved; "camera" in a
    // flat project with a 360° clip: turns the scene camera, one undo step per gesture; "pilot":
    // turns the Pilot's camera), yaw, pitch (degrees), fov, hfov (degrees), lensMm, heading ("front",
    // "right", "behind", "left"), span (360 or 180), mapX, mapY (the view's centre on the map, 0..1),
    // mapWidth, mapHeight (its box), moved (differs from the scene camera), atFront, lookLocked (the
    // camera aims at a clip it follows, so only the lens changes), canLook (false while a flat
    // project plays: its camera turns are edits, written with the playhead still)}.
    Q_PROPERTY(QVariantMap view360 READ view360 NOTIFY view360Changed)
    // Dafin: the ways of looking used this session ("drag", "altdrag", "middle", "zoom"), so the
    // 360° hint can dim each one once it has been tried.
    Q_PROPERTY(QStringList view360Learned READ view360Learned NOTIFY view360LearnedChanged)

public:
    explicit PreviewController(AppController &app, QObject *parent = nullptr);
    ~PreviewController() override;

    // Viewport ids, the same numbers as PreviewStream: 0 is the Camera viewport, 1 the Editor's.
    static constexpr int kCameraViewport = 0;
    static constexpr int kEditorViewport = 1;

    Outliner3dModel *outliner() const { return m_outliner; }
    bool viewport3dOpen() const { return m_viewport3dOpen; }
    void setViewport3dOpen(bool open);
    // Marks it open and asks the shell to show a workspace that has one (viewport3dRequested).
    Q_INVOKABLE void requestViewport3d();
    bool lookThrough() const { return m_editor.view.lookThrough; }
    bool flying() const { return m_editor.flying; }
    void setFlying(bool flying);
    // The editor viewport's viewpoint, or the overview it starts from when it was never placed.
    drift::EditorView3d currentView() const;
    // Settles the never-placed viewpoint onto the overview, so navigation starts from it.
    void placeView();
    int viewRevision() const { return int(m_editor.serial + m_view.revision); }
    QString gizmoTool() const { return m_gizmoTool; }
    void setGizmoTool(const QString &tool);
    QString gizmoOrientation() const { return m_gizmoOrientation; }
    void setGizmoOrientation(const QString &orientation);
    bool orthographic() const { return m_editor.view.ortho; }
    void setOrthographic(bool ortho);
    double editorFov() const { return m_editor.view.fovY; }
    void setEditorFov(double degrees);
    bool showGrid() const { return m_showGrid; }
    void setShowGrid(bool on);
    double gridSize() const { return m_gridSize; }
    void setGridSize(double px);
    double translateSnap() const { return m_translateSnap; }
    void setTranslateSnap(double px);
    double rotationSnap() const { return m_rotationSnap; }
    void setRotationSnap(double degrees);
    QString navigationScheme() const { return m_navigationScheme; }
    void setNavigationScheme(const QString &scheme);
    bool orbitAroundSelection() const { return m_orbitAroundSelection; }
    void setOrbitAroundSelection(bool on);
    bool lockCameraToView() const { return m_lockCameraToView; }
    void setLockCameraToView(bool on);
    bool guidesEnabled() const { return m_guidesEnabled; }
    void setGuidesEnabled(bool enabled);
    // A loaded project's saved value: neither dirties the project nor becomes the app default.
    void restoreGuidesEnabled(bool enabled);
    QString guideEditSetId() const { return m_guideEditSetId; }
    void setGuideEditSetId(const QString &id);
    bool canvasCropMode() const { return m_canvasCropMode; }
    void setCanvasCropMode(bool active);
    bool clipCropMode() const { return m_clipCropMode; }
    void setClipCropMode(bool active);
    QString maskViewMode() const { return m_maskViewMode; }
    void setMaskViewMode(const QString &mode);
    bool maskEditMode() const { return m_maskEditMode; }
    void setMaskEditMode(bool active);
    QString maskingTool() const { return m_maskingTool; }
    QString sceneTool() const { return m_sceneTool; }
    void setSceneTool(const QString &tool);
    QString sceneMaskActor() const { return m_sceneMaskActor; }
    QString sceneMaskId() const { return m_sceneMaskId; }
    void setSceneMaskActor(const QString &id);
    void setSceneMaskId(const QString &id);
    QString sceneHoverPreset() const { return m_sceneHoverPreset; }
    void setSceneHoverPreset(const QString &preset)
    {
        if (preset == m_sceneHoverPreset)
            return;
        m_sceneHoverPreset = preset;
        emit sceneHoverChanged();
    }
    double sceneHoverIntensity() const { return m_sceneHoverIntensity; }
    void setSceneHoverIntensity(double intensity)
    {
        if (qFuzzyCompare(intensity, m_sceneHoverIntensity))
            return;
        m_sceneHoverIntensity = intensity;
        emit sceneHoverChanged();
    }
    void setMaskingTool(const QString &tool);
    bool maskEditActive() const;
    QString activeTool() const { return m_activeTool; }
    bool handlesVisible() const { return m_handlesVisible; }

    // Editor viewport navigation. Orbit is in degrees; pan in canvas px of pointer travel; dolly in wheel
    // steps (+ toward the target). Each re-renders the preview.
    Q_INVOKABLE void orbit(double dxDeg, double dyDeg);
    Q_INVOKABLE void pan(double dxCanvas, double dyCanvas);
    Q_INVOKABLE void dolly(double steps);
    // dolly that keeps the point under the pointer in place; (ndcX, ndcY) is the pointer in the
    // viewport, -1..1 with y up, and aspect its width / height.
    Q_INVOKABLE void zoomAt(double steps, double ndcX, double ndcY, double aspect);
    Q_INVOKABLE void toggleOrthographic() { setOrthographic(!orthographic()); }
    // Writes the editor view's eye and aim into the scene camera at the playhead (roll 0), keyed as
    // other camera writes are. False when no camera clip covers the playhead; one undo step.
    Q_INVOKABLE bool alignCameraToView();
    // Frames every clip at the playhead, the stage and the camera.
    Q_INVOKABLE void frameAll();
    // Fly mode step: turn in degrees (+right, +up), then move along the view's forward, its screen
    // right and the world's up, each in multiples of the view's distance to its target. Looking
    // through an active scene camera, the camera clip flies instead (in multiples of its lens),
    // keyed like a gizmo drag; one flight is one undo step.
    Q_INVOKABLE void fly(double turnRightDeg, double turnUpDeg, double forward, double right, double up);
    // Frames the selected clip (or the whole stage when nothing is selected).
    Q_INVOKABLE void frameSelection();
    // "front", "back", "left", "right", "top" or "bottom", looking exactly along that axis at the
    // current target.
    Q_INVOKABLE void setAxisView(const QString &axis);
    Q_INVOKABLE void toggleLookThrough();
    Q_INVOKABLE void resetView();
    // True while the pointer is orbiting, panning or dollying: the preview renders lighter.
    Q_INVOKABLE void setNavigating(bool navigating);
    // A viewport changed size: the editor view's frame, which fills it, changed with it.
    Q_INVOKABLE void notifyResized(int viewport);
    // For the corner axis widget: [{axis: "x"|"y"|"z", x, y, depth}] — each world axis's direction
    // on screen (y down) and how far it points toward the viewer, as unit-ish values.
    Q_INVOKABLE QVariantList axes() const;
    // In the editor viewport, selects the camera clip when (canvasX, canvasY) is on its drawn body, within
    // `tolerance` canvas px of its eye. False when it is not there.
    Q_INVOKABLE bool pickCamera(double canvasX, double canvasY, double tolerance);
    // In the editor viewport, the scene camera as a gizmo box (kind "camera"): a point at the eye
    // turned as the camera is, which gizmoGeometry/Pick/applyGizmoDrag move and turn. Empty for the
    // Camera viewport.
    Q_INVOKABLE QVariantMap cameraBox(int viewport) const;
    // True while a camera clip covers the playhead: the grips have to be drawn through the camera
    // rather than straight onto the canvas.
    Q_INVOKABLE bool cameraActive() const;
    // Whether any camera clip exists in the project, at any time: with one the scene has one eye.
    Q_INVOKABLE bool projectHasCamera() const;
    // The selected 3D layer's anchor point at the playhead: {localX/Y/Z} in its own frame, {worldX/Y/Z}
    // through the transform layers over it. Empty when it is not under the playhead.
    Q_INVOKABLE QVariantMap selectionPositions() const;
    // Every camera clip, in track order: {track, clip, name, start (s), active (under the playhead)}.
    Q_INVOKABLE QVariantList sceneCameras() const;
    // Puts a camera clip back at rest: no pan, dolly or turn, so it frames the canvas head on again.
    // The lens is kept. Without indexes, the camera covering the playhead. One undo step; false
    // when there is no such camera.
    Q_INVOKABLE bool resetSceneCamera(int trackIndex = -1, int clipIndex = -1);

    // The 3D gizmo for a clipsAtPlayhead box (or a live pose of the same shape), in overlay px at
    // `scale` overlay px per canvas px. `size` enlarges the handles for touch. Every call below
    // that takes `viewport` measures through that viewport's view (0 camera, 1 editor).
    // Geometry: {valid, origin:{x,y}, handles:[{id, kind, front:[[{x,y}…]…], back:[…], head:[…]}]}.
    Q_INVOKABLE QVariantMap gizmoGeometry(const QVariantMap &box, double scale, double size, int viewport = 0) const;
    Q_INVOKABLE QString gizmoPick(const QVariantMap &box, double scale, double size, double x,
                                  double y, double tolerance, int viewport = 0) const;
    // Drags `handle` from press to now (overlay px) starting at `start`, writes the result to the
    // clip the way the other preview setters do, and returns the new pose in the box's shape.
    Q_INVOKABLE QVariantMap applyGizmoDrag(const QVariantMap &start, const QString &handle,
                                           double pressX, double pressY, double nowX, double nowY,
                                           bool snap, double scale, int viewport = 0);
    // The 3D gizmo's frame for several 3D layers: a box (kind "group") at the centroid of their
    // centres in world space, unturned. Empty when none of the boxes can take part.
    Q_INVOKABLE QVariantMap groupGizmoPivot(const QVariantList &boxes, int viewport = 0) const;
    // applyGizmoDrag for the frame from groupGizmoPivot: the drag moves, turns or scales the
    // members as one body about the pivot, each from its box at the grab (startBoxes), and the
    // frame's new pose is returned. Scale handles all grow the group uniformly.
    Q_INVOKABLE QVariantMap applyGroupGizmoDrag(const QVariantMap &pivot, const QVariantList &startBoxes,
                                                const QString &handle, double pressX, double pressY,
                                                double nowX, double nowY, bool snap, double scale, int viewport = 0);
    // For a clipsAtPlayhead box with a 3D pose: the QtQuick transform of an item laid out at
    // (x, y, w, h) * scale in overlay px, placing its content where the clip renders.
    Q_INVOKABLE QMatrix4x4 clipPoseMatrix(const QVariantMap &box, double x, double y, double w,
                                          double h, double rotation, double scaleX,
                                          double scaleY, int viewport = 0) const;

    // A body drag of a clipsAtPlayhead box from press to now (canvas px), through its pose,
    // parents and the camera, so the grabbed point stays under the pointer. With `snap`, the
    // projected edges and centre pull to the canvas edges, centre lines and visible guides within
    // `tolerance` canvas px. Returns {valid, x, y, guideX, guideY} with the box's new rect origin;
    // guides are canvas px, -1 when not engaged. Dafin: `extra` adds lines the overlay works out
    // from the other clips on screen, canvas px: {x, y} for every edge and the centre, and
    // {x0, xc, x1, y0, yc, y1} for the left/top edge, the centre or the right/bottom edge alone.
    Q_INVOKABLE QVariantMap snapMove(const QVariantMap &box, double pressX, double pressY,
                                     double nowX, double nowY, double tolerance, bool snap,
                                     int viewport = 0, const QVariantMap &extra = {}) const;
    // A resize of the box (its rect as it stood at the grab) to `width` x `height`, with the moving
    // edges along `dxSign`/`dySign` (-1 left/top, +1 right/bottom, 0 fixed). `centrePivot` says the
    // rect grows about its centre rather than the opposite edge. Returns {width, height, guideX,
    // guideY, distX, distY}: each axis snapped on its own, with how far it was pulled (-1 if not).
    // Dafin: `extra` as for snapMove; only its {x, y} lines apply to a resize.
    Q_INVOKABLE QVariantMap snapResize(const QVariantMap &box, double width, double height,
                                       int dxSign, int dySign, bool centrePivot,
                                       double tolerance, int viewport = 0,
                                       const QVariantMap &extra = {}) const;
    // Moves several clips as one body from where they stood at the grab (clipsAtPlayhead boxes), all
    // in canvas px: each clip's centre goes to pivot + R(rotationDeg) * S(scaleX, scaleY) * (centre -
    // pivot) + (dx, dy), its size follows the scale and its angle the rotation. Written through the
    // single-clip preview setters, so keyframing and blocked-transform notices behave the same.
    Q_INVOKABLE void applyGroupTransform(const QVariantList &startBoxes, double pivotX, double pivotY,
                                         double scaleX, double scaleY, double rotationDeg, double dx,
                                         double dy);
    Q_INVOKABLE QVariantList clipsAtPlayhead(int viewport = 0) const;
    // Dafin: {from, until} seconds around the playhead in which no clip with a picture begins or
    // ends, so clipsAtPlayhead lists the same clips throughout.
    Q_INVOKABLE QVariantMap boxSpan() const;
    // Topmost visible clip under a canvas point at the playhead, rotation-aware; empty if none.
    Q_INVOKABLE QVariantMap clipAtCanvasPoint(double canvasX, double canvasY, int viewport = 0) const;
    // Dafin: the clip a click at this canvas point means, Filmora style: the topmost clip whose
    // drawn pixels are under it (a title's letters, a sticker's shape, an image's opaque part),
    // so a sliver of a bottom layer showing between the ones above is still one click away.
    // Clips whose pixels can't be read cheaply (video, 3D…) count as solid boxes. With nothing
    // drawn under the point, the topmost box; empty if no box has it.
    Q_INVOKABLE QVariantMap visibleClipAtCanvasPoint(double canvasX, double canvasY, int viewport = 0) const;
    // Canvas px ↔ the box's own (child) canvas px, through its parent.
    Q_INVOKABLE QPointF mapToClipSpace(const QVariantMap &box, double x, double y) const;
    Q_INVOKABLE QPointF mapFromClipSpace(const QVariantMap &box, double x, double y) const;
    // The parent as an overlay-px to overlay-px matrix at `scale` overlay px per canvas px.
    Q_INVOKABLE QMatrix4x4 parentOverlayMatrix(const QVariantMap &box, double scale) const;

    // Asset drops on the preview, the counterpart of AppController's planAssetDrop/dropAsset:
    // plan only says what a drop would do, drop does exactly that.
    Q_INVOKABLE QVariantMap planDrop(const QString &kind, const QString &payload, double canvasX,
                                     double canvasY) const;
    Q_INVOKABLE QVariantMap dropAsset(const QString &kind, const QString &payload,
                                      const QString &label, double canvasX, double canvasY);

    // Everything the mask editor needs, resolved in one call so QML cannot get the three lookups
    // out of step: the host clip's rect at the playhead, and the mask layers on that track
    // covering it. Empty when the selection names no maskable track.
    Q_INVOKABLE QVariantMap maskEditorState() const;
    // The frame the masking overlays place against: the selection's mask target, with `inside`
    // telling whether that target is under the playhead (hasFrame follows it).
    Q_INVOKABLE QVariantMap maskingFrame() const;
    // maskingFrame for a given media clip rather than the selection: the frame trackers work in when
    // an adjustment layer is selected. Empty (hasFrame false) for an invalid clip.
    Q_INVOKABLE QVariantMap trackerFrameOf(int trackIndex, int clipIndex) const;
    // What the depth handles need, as one snapshot: the selected media clip's frame on the canvas
    // and every enabled depth effect with a handle (relight, depth of field) on its stack, with
    // parameters resolved at the playhead. Empty when there is nothing to show.
    Q_INVOKABLE QVariantMap depthEffectEditorState() const;

    // The selected clip's lights as the 3D view stands them, in canvas px: a model clip's own
    // lights, or 3D Relight's over a clip's relief. One {effect, light, prefix, x, y, z, zMin, zMax,
    // spot, aimX, aimY, color} per enabled light: `effect` is the Relight's index on the stack (-1
    // for a model's lights), `prefix` the keyframe key its parameters sit under ("fx.2.light1_",
    // "model3d.light1_"), and z the light's own near/far parameter within [zMin, zMax]. Empty
    // outside the editor viewport or when the clip has nothing to light.
    Q_INVOKABLE QVariantList depthLights3d() const;
    // A light dragged to canvas (x, y), kept at the distance from the view it was at, as the
    // light's {x, y, z} parameters. Empty when the light cannot be found.
    Q_INVOKABLE QVariantMap moveDepthLight3d(int effectIndex, int light, double canvasX, double canvasY) const;
    // Where a spot aimed at canvas (x, y) points, as its {aimX, aimY}: on the relief under the
    // pointer, or for a model on the plane through its centre. Empty when the pointer is off it.
    Q_INVOKABLE QVariantMap aimDepthLight3d(int effectIndex, double canvasX, double canvasY) const;

    // The viewpoint every preview overlay is drawn through, world -> homogeneous canvas px at
    // project scale: the free view for the editor viewport, else the scene camera when one covers
    // the playhead. False for the plain per-clip eye.
    bool viewProjection(QMatrix4x4 *view, int viewport) const;

    // ---- Dafin: decorating and posing 3D models (PreviewControllerModels.cpp) ----------------
    bool objectTools() const { return m_objectTools; }
    void setObjectTools(bool on);
    QString poseMode() const { return m_poseMode; }
    void setPoseMode(const QString &mode);
    bool poseReach() const { return m_poseReach; }
    void setPoseReach(bool on);
    bool poseShowFine() const { return m_poseShowFine; }
    void setPoseShowFine(bool on);
    bool rigMirror() const { return m_rigMirror; }
    void setRigMirror(bool on);

    // A body drag of a 3D layer, game style (FloorDrag.h): across the floor under the pointer, or
    // up and down with `shift`; where the floor is seen edge-on, across the screen, or nearer and
    // farther with `shift`. `start` is the clipsAtPlayhead box as the press found it, press and now
    // in canvas px. Snaps to the move snap (translateSnap) unless `snap` is false. Writes the clip
    // like a gizmo drag (inside the preview drag transaction) and returns the moved box, with
    // valid:false when the drag cannot be done this way (a clip inside a transform layer, or the
    // pointer above the horizon), so the caller keeps its flat move.
    Q_INVOKABLE QVariantMap applyFloorDrag(const QVariantMap &start, double pressX, double pressY, double nowX,
                                           double nowY, bool shift, bool snap, int viewport = 0);
    // One keyboard step on the selected 3D layer, inside the preview drag transaction:
    // "turnLeft"/"turnRight" (45° about the vertical, 15° with `fine`; the , and . keys), "bigger"/"smaller" (10%,
    // 2% fine), "up"/"down" (the move snap or 10 px, 1 px fine), "left"/"right"/"forward"/"back"
    // (across the floor as the view faces). False when nothing changed.
    Q_INVOKABLE bool nudgeSelected3d(const QString &action, bool fine, int viewport = 0);
    // The selected model clip's joints where they are drawn now, for the pose overlay:
    // {ok, track, clip, mode, joints:[{key, parent, name, x, y, fine, end, mirror}]} in canvas px,
    // or {ok:false, reason: "none" | "norig" | "noautorig" | "hidden" | "view", canAutoRig}. In
    // "rig" mode the joints are the auto-rig's, at rest.
    Q_INVOKABLE QVariantMap poseJoints(int viewport = 0) const;
    // Pose mode: drags joint `key` (a poseJoints key) to canvas (x, y), bending the rig per
    // poseReach. Written into the pose at the playhead (the key there when the pose is keyed).
    Q_INVOKABLE bool dragPoseJoint(const QString &key, double canvasX, double canvasY, int viewport = 0);
    // Pose mode: turns joint `key` about its own bone (a wrist, the head) by `degrees`.
    Q_INVOKABLE bool twistPoseJoint(const QString &key, double degrees, int viewport = 0);
    // Rig mode: moves auto-rig joint `key` to canvas (x, y) at its depth (and its partner, mirrored,
    // with rigMirror).
    Q_INVOKABLE bool dragRigJoint(const QString &key, double canvasX, double canvasY, int viewport = 0);

    // ---- Dafin: Pilot keyframe camera (PreviewControllerPilot.cpp) ------------------------------
    bool pilot() const { return m_pilot.on; }
    void setPilot(bool on);
    QVariantMap pilotState() const;
    QString pilotMode() const;
    void setPilotMode(const QString &mode);
    double pilotAdvance() const { return m_pilot.advanceSeconds; }
    void setPilotAdvance(double seconds);
    double pilotSpeed() const { return m_pilot.speedFactor; }
    void setPilotSpeed(double factor);
    bool pilotRecording() const { return m_pilot.recording; }
    void setPilotRecording(bool on);
    bool pilotInvertLook() const { return m_pilot.invertLook; }
    void setPilotInvertLook(bool on);
    bool panoramaFrame() const;
    void setPanoramaFrame(bool on);
    int stereoPreview() const;
    void setStereoPreview(int view);
    // One frame of flight: movement axes in -1..1 (forward W/S, right D/A, up E/Q) over `dtSeconds`,
    // Shift `fast` (x4), Alt `slow` (x1/4). Moves the target; nothing is keyed.
    Q_INVOKABLE void pilotStep(double dtSeconds, double forward, double right, double up, bool fast, bool slow);
    // A drag of (dx, dy) px over a viewport `viewportHeight` px tall: the camera looks, a clip turns.
    Q_INVOKABLE void pilotLook(double dxPx, double dyPx, double viewportHeight);
    // A right-drag bends the clip (dx: across, dy: along its height), with `twist` it twists it.
    Q_INVOKABLE void pilotBend(double dxPx, double dyPx, double viewportHeight, bool twist);
    // An exact move for MCP and tests: forward / right / up in px (as the pilot's W, D, E move), then
    // lookRight / lookUp in degrees (a camera looks; a clip turns). Returns pilotState.
    Q_INVOKABLE QVariantMap pilotMove(double forwardPx, double rightPx, double upPx, double lookRightDeg,
                                      double lookUpDeg);
    // Wheel steps: + zooms the camera's lens in (the 360° player's zoom).
    Q_INVOKABLE void pilotZoom(double steps);
    // Wheel steps on a clip: + makes it bigger about its centre.
    Q_INVOKABLE void pilotScale(double steps);
    // Thickness of the clip (Clip::thickness), + thicker by `steps` x 4 px.
    Q_INVOKABLE void pilotThickness(double steps);
    // Wheel steps on the speed: + faster.
    Q_INVOKABLE void pilotSpeedSteps(double steps);
    // Keys the target at the playhead (every channel it flies, forced), then moves the playhead on
    // by pilotAdvance. A camera is made when the playhead has none. One undo step. {ok, keyedAt,
    // movedTo, createdCamera, error}.
    Q_INVOKABLE QVariantMap pilotKey();
    // Drops the target's unkeyed moves: back to what its keys say at the playhead.
    Q_INVOKABLE void pilotRevert();
    // Pilots "camera", "selected" (the selected clip) or a clip id. False when there is no such
    // visual clip under the playhead.
    Q_INVOKABLE bool pilotTarget(const QString &target);
    // Tab: the camera <-> the selected clip.
    Q_INVOKABLE void pilotToggleTarget();
    // Double-click: pilots the clip drawn under the canvas point (project px), else the camera.
    Q_INVOKABLE bool pilotTargetAt(double canvasX, double canvasY);
    // F: the target clip (or the selected one) put in the middle of the view, facing the camera, as
    // far away as the canvas is (so it keeps its size on screen). Unkeyed until K or leaving.
    Q_INVOKABLE bool pilotPinHere();
    // The camera clip's keyed eye positions seen from the pilot: [{x, y (project px), behind, time
    // (s), current}], for the path dots on the preview.
    Q_INVOKABLE QVariantList pilotPathMarkers() const;
    // Playback stopped: a recording becomes keys (one undo step).
    Q_INVOKABLE void pilotFinishRecording();

    // Dafin: the Pilot's element tools (PreviewControllerPilot.cpp, "Element tools"). Canvas points
    // and drags are in project px of the frame on screen. All of them move the flown clip only, and
    // nothing is keyed until K (Arrange is the exception: it writes, as one undo step).
    // Whether the point is on the flown clip as the preview shows it.
    Q_INVOKABLE bool pilotOnTarget(double canvasX, double canvasY) const;
    // The flown clip's edge nearest the point within `tolerance` px (0 top, 1 right, 2 bottom,
    // 3 left), -1 for none; a tolerance of 0 or less takes the nearest edge at any distance.
    Q_INVOKABLE int pilotEdgeAt(double canvasX, double canvasY, double tolerance) const;
    // A drag turns the camera to look around, whatever is flown.
    Q_INVOKABLE void pilotLookAround(double dxPx, double dyPx, double viewportHeight);
    // A drag turns the flown clip (drag right turns its face right).
    Q_INVOKABLE void pilotTurn(double dxPx, double dyPx, double viewportHeight);
    // A drag slides the flown clip across the view at its own depth, so it stays under the pointer.
    Q_INVOKABLE void pilotSlide(double dxCanvas, double dyCanvas);
    // Pushes the flown clip away (+ steps) or pulls it toward the camera (-), along the line of
    // sight, so it stays where it is on screen and only looks farther or nearer.
    Q_INVOKABLE void pilotPush(double steps);
    // Ctrl + drag on an edge: that edge slides along itself and the opposite one holds (a skew).
    Q_INVOKABLE void pilotSkewEdge(int edge, double dxCanvas, double dyCanvas);
    // Skew added in degrees (MCP and tests).
    Q_INVOKABLE void pilotSkew(double dSkewXDeg, double dSkewYDeg);
    // Sticks the flown clip onto the element under the point: its turn, on its face where clicked.
    Q_INVOKABLE bool pilotStickAt(double canvasX, double canvasY);
    // Lays the selected clips out round the camera: "tunnel", "ring", "wall" or "row". Written as one
    // undo step (values, or keys where animated). {ok, count, error}.
    Q_INVOKABLE QVariantMap pilotArrange(const QString &shape);
    // A clip just added while a camera shows the scene from elsewhere (the Pilot, or a camera clip):
    // put it in front of that camera, under the canvas point, facing it. False when nothing moved.
    bool placeNewClipInView(int trackIndex, int clipIndex, double canvasX, double canvasY);

    // Dafin: the Pilot's camera moves (PreviewControllerPilotMoves.cpp, docs/pilot-keyframe-camera.md
    // "Camera moves"): preset shots (orbit, dronie, dolly zoom, FPV route, ninja walk...) written as
    // ordinary camera keys from the playhead, one undo step, editable afterwards like any keys.
    // `settings` holds seconds, angle, travel, rise, tilt, side, amount, metres and ease ("smooth",
    // "linear", "in", "out"); what is missing takes the move's default.
    // The moves, grouped, as the menu shows them: [{id, name, group, blurb, subject, second, route,
    // ease, params [{key, label, min, max, value, step, unit, sideMinus, sidePlus}]}].
    Q_INVOKABLE QVariantList pilotMoveCatalogue() const;
    // Picks what a move is about from a click on the picture (canvas px): "subject", "second" (the
    // orbit hand-off's next subject) or "route" (adds an FPV route point). A click on a title,
    // picture, video or model takes it (and follows it if it moves); elsewhere, the point on the
    // canvas plane under the click. False when nothing could be picked.
    Q_INVOKABLE bool pilotMovePick(const QString &what, double canvasX, double canvasY);
    // The same with a clip id ("subject" or "second"), for MCP.
    Q_INVOKABLE bool pilotMovePickClip(const QString &what, const QString &clipId);
    // A route point in world px (MCP).
    Q_INVOKABLE void pilotMoveAddRoutePoint(double x, double y, double z);
    // Forgets "subject", "second", "route" or "all" (the subject then is automatic again).
    Q_INVOKABLE void pilotMoveClear(const QString &what);
    // The move from the playhead as it would be written, without writing it: {ok, error, keys,
    // seconds, fitted, distanceM, subjectName, secondName, routeCount, path [{x, y, behind}],
    // keyDots [{x, y, behind}], subject {x, y, behind}, second {...}, route [{x, y, behind}]}, the
    // points in canvas px as the Pilot's camera sees them.
    Q_INVOKABLE QVariantMap pilotMovePlan(const QString &id, const QVariantMap &settings) const;
    // Flies the move in the preview in real time (the playhead runs with it), then puts the view and
    // the playhead back. Nothing is written. Any other Pilot action stops it.
    Q_INVOKABLE void pilotMovePreview(const QString &id, const QVariantMap &settings);
    Q_INVOKABLE void pilotMoveStopPreview();
    // Writes the move as camera keys from the playhead, starting from where the Pilot's camera is
    // (flown or keyed). Keys already on those channels within the move's time are replaced. One undo
    // step. {ok, error, keys, seconds, fitted, start, end (seconds), createdCamera}.
    Q_INVOKABLE QVariantMap pilotMoveApply(const QString &id, const QVariantMap &settings);

    // Dafin: Draw path, the "path" camera move (PreviewControllerPilotPath.cpp): the user's own path,
    // drawn in the picture from the shot or from another view, written by pilotMoveApply("path").
    // Canvas points are project px of the frame on screen; pilotMovePlan("path") adds `pathEdit`
    // {view, look, selected, points [{x, y, behind, selected, own, tipX, tipY, tipBehind, heightM,
    // yaw, pitch}], start {x, y, behind}, startTip {...}} as the view shows them.
    // The editor is open: other views and the path's clicks are live (closing goes back to the shot).
    Q_INVOKABLE void pilotPathSetEditing(bool on);
    // The view drawn from: "shot" (the camera itself, where the path starts), "top", "side",
    // "front" (framed round the path) or "free" (flown with W A S D and the mouse). Only the preview
    // changes: the shot's camera stays where it is.
    Q_INVOKABLE void pilotPathSetView(const QString &view);
    // Frames the path, its start and the subject in the current view (top, side, front).
    Q_INVOKABLE void pilotPathFrame();
    Q_INVOKABLE void pilotPathPanView(double dxCanvas, double dyCanvas);
    Q_INVOKABLE void pilotPathZoomView(double steps);
    // The point drawn within `tolerance` canvas px of a canvas point, or -1.
    Q_INVOKABLE int pilotPathHandleAt(double canvasX, double canvasY, double tolerance) const;
    // A click: on the path's line (within `tolerance`) inserts a point there, elsewhere one is added
    // at the end. Returns its index (selected), -1 when none could be placed.
    Q_INVOKABLE int pilotPathClickAt(double canvasX, double canvasY, double tolerance);
    // A point in world px at the end (MCP), optionally with its own look; returns its index.
    Q_INVOKABLE int pilotPathAddWorld(double x, double y, double z);
    Q_INVOKABLE void pilotPathSelect(int index);
    // Deletes a point (-1: the selected one).
    Q_INVOKABLE void pilotPathDelete(int index);
    Q_INVOKABLE void pilotPathClear();
    // Dragging a point: across the view's work plane, or `vertical` (Shift) straight up and down.
    Q_INVOKABLE void pilotPathBeginDrag(int index, double canvasX, double canvasY);
    Q_INVOKABLE void pilotPathDragTo(double canvasX, double canvasY, bool vertical);
    Q_INVOKABLE void pilotPathEndDrag();
    // A freehand stroke (canvas points, in order) added at the end as the few points that keep its
    // shape. Returns how many points were added.
    Q_INVOKABLE int pilotPathStroke(const QVariantList &canvasPoints);
    // Where the camera looks along the path: "along", "subject", "fixed" or "point".
    Q_INVOKABLE void pilotPathSetLook(const QString &look);
    // A point's own look (degrees), and back to the path's.
    Q_INVOKABLE void pilotPathSetPointLook(int index, double yaw, double pitch);
    Q_INVOKABLE void pilotPathClearPointLook(int index);
    // The selected point looks at what is under the canvas point (switches the look to per point).
    Q_INVOKABLE bool pilotPathAimAt(double canvasX, double canvasY);
    // A point's height, metres above the start (Dafin's 100 px a metre).
    Q_INVOKABLE void pilotPathSetHeight(int index, double metresAboveStart);

    // Dafin: the 360° navigator. Every call does nothing when view360.available is false.
    QVariantMap view360() const;
    // Turns the view by degrees (+ right, + up): the look pad and the arrows.
    Q_INVOKABLE void view360Look(double rightDeg, double upDeg);
    // Grabs the picture as a 360° player does: drag right and the view turns left.
    Q_INVOKABLE void view360Drag(double dxPx, double dyPx, double viewportHeight);
    // The look pad, once a frame while held: the knob pushed (-1..1 right, -1..1 up) turns the view
    // that way for `dtSeconds`, faster the further it is pushed (slower when zoomed in).
    Q_INVOKABLE void view360Pad(double deflectRight, double deflectUp, double dtSeconds);
    // Points the view at a heading and pitch (degrees); NaN keeps that angle.
    Q_INVOKABLE void view360Set(double yawDeg, double pitchDeg);
    // Points the view at a spot on the map (0..1 across, 0..1 down).
    Q_INVOKABLE void view360SetMap(double x, double y);
    // Wheel steps (+ zooms in) and the zoom slider (vertical field of view, degrees).
    Q_INVOKABLE void view360Zoom(double steps);
    Q_INVOKABLE void view360SetFov(double fovDeg);
    // Looks to the front, level; in a 360° project also back to the scene camera's lens.
    Q_INVOKABLE void view360Reset();
    // A look gesture ended: a camera turn in a flat project is written now, as one undo step.
    Q_INVOKABLE void view360GestureEnd();
    QStringList view360Learned() const { return m_view360Learned; }
    // A gesture site reports which way of looking it saw ("drag", "altdrag", "middle", "zoom").
    Q_INVOKABLE void view360Learn(const QString &how);
    // The titles and clips at the playhead as dots on the map: [{x, y (0..1), yaw, pitch, track,
    // clip, name, selected, outside (behind a 180° picture)}]. Click one to look at it.
    Q_INVOKABLE QVariantList view360Markers() const;

signals:
    void viewport3dOpenChanged();
    // MCP or another non-UI caller wants a 3D viewport on screen.
    void viewport3dRequested();
    void flyingChanged();
    void viewChanged();
    void gizmoChanged();
    void navigationChanged();
    void guidesEnabledChanged();
    void guideEditSetIdChanged();
    void canvasCropModeChanged();
    void clipCropModeChanged();
    void maskEditModeChanged();
    void maskViewModeChanged();
    void maskingToolChanged();
    void maskEditActiveChanged();
    void activeToolChanged();
    void sceneToolChanged();
    void sceneMaskChanged();
    void sceneHoverChanged();
    void handlesVisibleChanged();
    void objectToolsChanged();
    void poseChanged();
    void pilotChanged();
    // Dafin: a short line for the HUD (what was keyed, a camera made, a refusal).
    void pilotMessage(const QString &text);
    void view360Changed();
    void view360LearnedChanged();

private:
    // ---- Dafin: Pilot keyframe camera ------------------------------------------------------------
    struct PilotState
    {
        bool on = false;
        QString targetClipId; // empty: the scene camera
        drift::pilot::CameraPose camera;
        drift::pilot::ObjectPose object;
        bool objectSized = false;
        bool cameraDirty = false;
        bool objectDirty = false;
        bool recording = false;
        bool invertLook = false;
        std::vector<drift::pilot::Sample> samples;
        QString recordClipId;
        drift::pilot::FlightMode mode = drift::pilot::FlightMode::Helicopter;
        double speedFactor = 1.0;
        double advanceSeconds = 1.0;
        quint64 serial = 0;
    };
    // The camera clip covering `atUs`, by indices; false when there is none.
    bool pilotCameraClip(drift::TimeUs atUs, int *trackIndex, int *clipIndex) const;
    // The scene camera at the playhead as the pilot flies it (the camera at rest without a clip).
    drift::pilot::CameraPose pilotCameraFromProject() const;
    // The target clip at the playhead as the pilot moves it; false when it is gone or not under it.
    bool pilotObjectFromProject(const QString &clipId, drift::pilot::ObjectPose *out) const;
    drift::SceneCamera3d pilotSceneCamera(const drift::pilot::CameraPose &pose) const;
    // Re-reads whatever is not dirty from the project (at a new playhead, after an undo).
    void pilotSync();
    // Hands the unkeyed poses to the camera stream.
    void pushPilot();
    // Writes the camera (or the clip) into the project: `force` keys every channel at the playhead,
    // otherwise as an edit would (keys where animated, values where not). Inside the caller's step.
    // `lookOnly` (the 360° navigator) leaves the eye alone and writes only the turn and lens that
    // changed, so a look never drops position keys on an animated camera.
    bool pilotWriteCamera(drift::TimeUs atUs, const drift::pilot::CameraPose &pose, bool force,
                          bool *createdCamera, bool lookOnly = false);
    bool pilotWriteObject(bool force);
    // Dafin: any clip's pose written the same way (`sized`: its width and height too).
    bool pilotWritePose(const QString &clipId, const drift::pilot::ObjectPose &pose, bool force, bool sized);
    bool pilotTargetIsModel() const;
    // The flown pose's unit quad -> homogeneous canvas px through the pilot's camera, and its four
    // corners (empty when one is behind the eye).
    QMatrix4x4 pilotObjectToCanvas(const drift::pilot::ObjectPose &pose) const;
    QPolygonF pilotObjectQuad(const drift::pilot::ObjectPose &pose) const;
    // A camera clip covering `atUs`, made when there is none: over the whole timeline on a new
    // camera track, or the gap it falls in on the existing one. Returns its indices.
    bool pilotEnsureCamera(drift::TimeUs atUs, int *trackIndex, int *clipIndex);
    // Keeps the unkeyed moves (as an edit would write them) in one undo step; `text` names it.
    void pilotKeep(const QString &text);
    QString pilotTargetName() const;

    PilotState m_pilot;

    // Dafin: the camera moves' picks and their preview (PreviewControllerPilotMoves.cpp).
    struct MoveTarget
    {
        enum class Kind { None, Clip, Point };
        Kind kind = Kind::None;
        QString clipId;                  // Clip: followed through time
        drift::pilot::Vec3 offset;       // Clip: the picked spot less the clip's centre at the pick
        drift::pilot::Vec3 point;        // Point: a fixed world point
        QString name;
    };
    struct MovesState
    {
        MoveTarget subject;
        MoveTarget second;
        std::vector<drift::pilot::Vec3> route;
        bool previewing = false;
        QTimer *timer = nullptr;
        std::vector<drift::pilot::Sample> samples;
        qint64 startedMs = 0;
        drift::TimeUs fromUs = 0;
        drift::pilot::CameraPose savedCamera;
        bool savedDirty = false;
    };
    MovesState m_moves;

    // Dafin: Draw path's points, look and the view it is drawn from (PreviewControllerPilotPath.cpp).
    struct PathState
    {
        bool editing = false;
        QString view = QStringLiteral("shot");
        bool viewing = false; // a view other than the shot is on screen
        drift::pilot::CameraPose viewCamera;
        drift::pilot::Vec3 viewCentre;
        double viewDistance = 0.0;
        std::vector<drift::pilot::PathPoint> points;
        int look = 0; // drift::pilot::PathLook
        int selected = -1;
        int dragIndex = -1;
        drift::pilot::Vec3 dragRef;
        QPointF dragLast;
    };
    PathState m_path;
    // The camera the preview shows: the path editor's view, else where the move starts.
    drift::pilot::CameraPose pilotDisplayCamera() const;
    // The world point under a canvas point on the view's work plane through `ref` (top: level;
    // otherwise square to the view), or at `ref`'s depth when the plane is out of reach.
    drift::pilot::Vec3 pilotPathPlanePoint(double canvasX, double canvasY, const drift::pilot::Vec3 &ref) const;
    // The point new points are drawn level with: the selected one, the last one, or a lens-length
    // ahead of the start.
    drift::pilot::Vec3 pilotPathReference() const;
    // The view's camera framed round the path (top, side, front).
    void pilotPathFrameView();
    // The world point under a canvas point as the Pilot sees it, and the clip it is on (if any).
    bool pilotWorldPointAt(double canvasX, double canvasY, drift::pilot::Vec3 *point, QString *clipId) const;
    // A pick as a position through time from `startUs` (seconds into the move); empty for None.
    std::function<drift::pilot::Vec3(double)> pilotMoveTargetFn(const MoveTarget &target, drift::TimeUs startUs) const;
    // The subject when none is picked: the flown clip, else the selected clip under the playhead.
    MoveTarget pilotMoveAutoSubject() const;
    // The move planned from the playhead: `seconds` replaces the settings' length when > 0.
    // `error` says why there is no plan.
    bool pilotMovePlanAt(const QString &id, const QVariantMap &settings, double seconds,
                         drift::pilot::MovePlan *plan, QString *error) const;
    // Where the Pilot's camera starts a move: where it is flown to, or where the keys have it.
    drift::pilot::CameraPose pilotMoveStart() const;

    // Dafin: the 360° navigator's view (PreviewControllerPilot.cpp).
    enum class View360Kind { None, View, Camera, Pilot };
    struct View360State
    {
        // A 360° project: the view differs from the scene camera and is shown in its place.
        bool moved = false;
        // A flat project: the scene camera has turned and is written when the gesture settles.
        bool pending = false;
        drift::TimeUs pendingAtUs = 0;
        drift::pilot::CameraPose pose;
        QTimer *commit = nullptr;
        quint64 revision = 0;
    };
    View360State m_view;
    QStringList m_view360Learned;
    View360Kind view360Kind() const;
    // 360, or 180 for a 180° project or 180° clip; 0 when there is nothing to look round.
    int view360Span() const;
    // What the navigator shows and turns from.
    drift::pilot::CameraPose view360Pose() const;
    // A flat project whose camera aims at a clip it follows: it has no heading of its own to turn
    // (the lens still zooms).
    bool view360LookLocked() const;
    // The scene camera as the pilot starts from it: in a 360° project, looking where the view looks.
    drift::pilot::CameraPose pilotStartPose() const;
    void view360Apply(drift::pilot::CameraPose pose);
    void view360Commit();
    // A new playhead or an edit: a pending camera turn is written, and the view ends when the
    // project stops being a 360° one (its eye follows the camera's keys in the compositor).
    void view360Sync();
    // The scene camera as the project keys it, without the 360° view or the pilot's unkeyed pose:
    // what the 3D view's camera gizmo stands for.
    drift::SceneCamera3d projectSceneCamera(bool *active = nullptr) const;

    // Dafin: the selected model clip at the playhead as the compositor draws it.
    struct SelectedModel;
    bool selectedModel(SelectedModel *out, int viewport) const;
    // The selected clip's id, empty with none.
    QString selectedClipId() const;
    // World -> homogeneous canvas px for a clip: the viewport's view, else the clip's own eye.
    QMatrix4x4 clipViewProjection(double perspective, int viewport) const;
    // Writes a 3D layer's x, y, z (and with `turn`/`size` its turn about the vertical or its box)
    // as a gizmo drag does. False when the keys refuse (auto keyframes off on keyed values).
    bool writeClip3d(int trackIndex, int clipIndex, const QVariantMap &values, const QString &undoText);

    // Whether a clipsAtPlayhead box covers a canvas point (pose, rotation, parent and camera aware).
    bool boxContainsCanvasPoint(const QVariantMap &box, double canvasX, double canvasY) const;
    // Dafin: whether a canvas point is on one of a Scene Title clip's texts or keys (sceneTextSlots).
    bool sceneTextHit(const QVariantMap &box, int track, int clip, double canvasX, double canvasY) const;
    // The scene camera at the playhead in canvas pixels (renderScale 1, which is the space the
    // overlay measures in). `active` reports whether a camera clip covers the playhead at all;
    // when it does not, the camera comes back at rest and every caller keeps its old path.
    // Dafin: the camera the preview shows, so the 360° view and the pilot's unkeyed pose count
    // (handles and clicks then follow what is on screen).
    drift::SceneCamera3d sceneCamera(bool *active = nullptr) const;
    QSizeF projectSize() const;
    // A clipsAtPlayhead box as the snapping maths needs it, in canvas px.
    drift::snap::PlacedClip placedClip(const QVariantMap &box, int viewport) const;
    // The viewpoint the gizmo is drawn and solved from: the scene camera when one covers the
    // playhead, otherwise none (each clip's own eye).
    drift::gizmo::View gizmoView(int viewport) const;
    // A clip's frame at the playhead: rect, rotation and pose with keyframes evaluated, and its parent transform.
    QVariantMap clipFrameMap(int trackIndex, int clipIndex) const;
    // The selected clip's relief in 3D mode, as the compositor lays it out. False when there is none.
    struct SelectedRelief;
    bool selectedRelief(SelectedRelief *out, int viewport = kEditorViewport) const;
    // The selected model clip's lights in 3D mode, as the compositor places them.
    struct SelectedModelLights;
    bool selectedModelLights(SelectedModelLights *out, int viewport = kEditorViewport) const;
    // Hands the editor viewport's viewpoint to the Editor stream's renderer.
    void pushView();
    void pushMaskView();
    // Looking through the camera with it locked to the view: runs `step` on the camera as a view and
    // writes the result into the camera clip. False when that is not the case (or nothing to write).
    bool navigateCamera(const std::function<drift::EditorView3d(const drift::EditorView3d &)> &step);
    bool writeSceneCamera(int trackIndex, int clipIndex, const drift::SceneCamera3d &next, const QString &undoText);
    // The selection's centre and a radius around it, in world px. False with nothing selected.
    bool selectionSphere(QVector3D *centre, double *radius) const;
    drift::EditorView3d overviewView() const;
    void flyCamera(int trackIndex, int clipIndex, double turnRightDeg, double turnUpDeg, double forward,
                   double right, double up);
    void setView(const drift::EditorView3d &view);
    void updateActiveTool();
    void updateHandlesVisible();
    void refreshOutliner();

    AppController &m_app;
    // The editor viewport's own state; the Camera viewport has none, it is the scene camera.
    struct ViewportState {
        drift::EditorView3d view;
        bool placed = false;
        quint64 serial = 0;
        bool navigating = false;
        bool flying = false;
    };
    ViewportState m_editor;
    Outliner3dModel *m_outliner = nullptr;
    bool m_viewport3dOpen = false;
    // This flight has written the camera clip (so landing commits it), or was refused a write
    // (so the "turn on auto keyframes" notice shows once, not every frame).
    bool m_flyEdited = false;
    bool m_flyBlocked = false;
    QString m_navigationScheme = QStringLiteral("blender");
    bool m_orbitAroundSelection = true;
    bool m_lockCameraToView = false;
    double m_editorFov = 32.0;
    bool m_showGrid = true;
    double m_gridSize = 0.0;
    double m_translateSnap = 0.0;
    double m_rotationSnap = 15.0;
    QString m_gizmoTool = QStringLiteral("move");
    QString m_gizmoOrientation = QStringLiteral("world");
    bool m_guidesEnabled = false;
    QString m_guideEditSetId;
    bool m_canvasCropMode = false;
    bool m_clipCropMode = false;
    bool m_maskEditMode = false;
    QString m_maskViewMode = QStringLiteral("off");
    QString m_maskingTool;
    QString m_activeTool = QStringLiteral("transform");
    QString m_sceneTool = QStringLiteral("select");
    QString m_sceneMaskActor, m_sceneMaskId;
    QString m_sceneHoverPreset;
    double m_sceneHoverIntensity = 1.0;
    bool selectedIsSceneTitle() const;
    bool m_handlesVisible = false;
    bool m_objectTools = true;
    QString m_poseMode;
    QString m_poseClipId; // the clip pose mode was started on
    bool m_poseReach = true;
    bool m_poseShowFine = false;
    bool m_rigMirror = true;
};
