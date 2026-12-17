import QtQuick
import Drift

// Transform overlay: resize/rotate grips for the clips visible at the playhead.
// Sits outside the (clipped) canvas rect,
// mirroring its geometry, so grips on a clip that runs past a canvas edge stay
// drawn and grabbable instead of being cut away with the frame. Geometry
// and visibility are driven by PreviewToolHost.
Item {
    id: root

    // The preview canvas this overlay mirrors; the overlay itself spans the whole viewport.
    property Item canvas
    readonly property alias stage: stage

    property var overlayClips: []
    // True while a handle is being dragged. Rebuilding the model
    // mid-drag would destroy the delegate that owns the active
    // grab, so refreshes are suppressed until the drag ends.
    property bool interacting: false

    // A text clip was double-clicked: the panel opens its inline editor. Dafin: scenePos is
    // where the click landed (the caret goes there), selectAll for a double-click (Filmora).
    // selectWord: the double-click chose "select the word" (Settings > Controls).
    signal textEditRequested(int track, int clip, point scenePos, bool selectAll, bool selectWord)
    // Dafin: Settings > Controls (EditorState.preferences.controls), Filmora by default.
    readonly property var controlPrefs: EditorState.preferences.controls
    // Dafin: a click on a selected Lottie clip; the preview offers its text slot, if it has one.
    signal vectorTextEditRequested(int track, int clip)
    // Dafin: a Scene Title's words or keys, edited on the preview (SceneTextEditor).
    signal sceneTextEditRequested(int track, int clip, point scenePos)

    // Dafin: the last tap on a box, so a double-click still counts when the first click selected the
    // clip and its box was rebuilt in between (a new TapHandler starts counting from one).
    property string _lastTapKey: ""
    property real _lastTapTime: 0
    property point _lastTapPos: Qt.point(0, 0)
    function isDoubleTap(track, clip, scenePos, tapCount) {
        const key = track + ":" + clip
        const now = Date.now()
        const again = key === _lastTapKey && now - _lastTapTime <= Qt.styleHints.mouseDoubleClickInterval
                      && Math.hypot(scenePos.x - _lastTapPos.x, scenePos.y - _lastTapPos.y)
                         <= Qt.styleHints.startDragDistance * 2
        // A double-click ends the pair: the next click starts counting afresh.
        _lastTapKey = (tapCount >= 2 || again) ? "" : key
        _lastTapTime = now
        _lastTapPos = scenePos
        return tapCount >= 2 || again
    }

    // In 3D mode the scene camera, as a gizmo box at its eye (see previewCameraBox).
    property var cameraBox: null

    // The two views edit differently: the camera output takes the flat grips (move, resize,
    // rotate) on every clip, the 3D scene only the 3D gizmo, and only on 3D layers and the camera.
    // The host says which viewport this overlay is on: 0 the camera's, 1 the editor's.
    property int viewport: 0
    readonly property bool mode3d: viewport === 1
    // Dafin: 360° content at the playhead (docs/pilot-keyframe-camera.md, "Looking around"): the
    // canvas is the 360° picture, so a drag across it looks around instead of box-selecting, and
    // Alt + drag looks from anywhere, a title included.
    readonly property bool lookAround: !mode3d && EditorState.preview.view360.available === true
                                       && EditorState.preview.view360.canLook !== false

    // Dafin: editing 3D like a decorating game. In the Edit preview a selected 3D model takes the
    // 3D gizmo on itself, and a drag of its body slides it across the floor, while the toolbar's
    // Move & size box is on a 3D tool (EditorState.preview.objectTools); the 3D view always does.
    // While posing, the joints own the pointer and the model stays put.
    readonly property bool posing: EditorState.preview.poseMode !== ""
    // Dafin: a look drag starts at scene point `sp` ("drag" on empty picture, "altdrag" anywhere).
    // It is never a click: a release over a title does not select it.
    function beginLook(sp, how) {
        root._pressMoved = true
        pressDrag.started = false
        pressDrag.looking = true
        pressDrag.lastLook = sp
        EditorState.preview.view360Learn(how)
        root.lookStep()
    }
    // Dafin: one step of a look drag across the 360° picture: the pointer's travel since the last
    // step turns the view, the picture following the pointer as in a 360° player.
    function lookStep() {
        const q = pressDrag.centroid.scenePosition
        EditorState.preview.view360Drag(q.x - pressDrag.lastLook.x, q.y - pressDrag.lastLook.y,
                                        Math.max(1, stage.height))
        pressDrag.lastLook = q
    }
    // Whether a press at scene point (sx, sy) is the overlay's own (a gizmo handle), so a
    // navigation that also starts on the left button (the 3D view's Game scheme) leaves it alone.
    function ownsScenePoint(sx, sy) {
        if (!gizmo.visible)
            return false
        const p = gizmo.mapFromItem(null, sx, sy)
        return gizmo.pickAt(p.x, p.y) !== ""
    }
    function objectBox(b) {
        return !!b && b.kind === "model3d" && b.parentActive !== true
    }
    function isGameKey(event) {
        if (event.modifiers & Qt.ControlModifier)
            return false
        return event.key === Qt.Key_Comma || event.key === Qt.Key_Period || event.key === Qt.Key_BracketLeft
                || event.key === Qt.Key_BracketRight || event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown
    }
    function gameMoves(b) {
        if (!b || posing)
            return false
        return mode3d ? !!b.layer3d && b.kind !== "camera" && b.kind !== "transform"
                      : EditorState.preview.objectTools && objectBox(b)
    }

    // The selected clip's gizmo, when it is a 3D layer, and its pose while a handle is dragged.
    readonly property var gizmoBox: {
        if (posing)
            return null
        if (!mode3d) {
            if (!EditorState.preview.objectTools)
                return null
            for (const b of overlayClips) {
                if (objectBox(b) && b.track === EditorState.selectedTrack && b.clip === EditorState.selectedClip)
                    return b
            }
            return null
        }
        if (group3dBoxes.length >= 2)
            return groupPivot
        if (cameraBox && cameraBox.track === EditorState.selectedTrack
                && cameraBox.clip === EditorState.selectedClip)
            return cameraBox
        for (const b of overlayClips) {
            if (b.layer3d
                    && b.track === EditorState.selectedTrack
                    && b.clip === EditorState.selectedClip)
                return b
        }
        return null
    }
    readonly property var gizmoLive: gizmo.livePose

    // Several 3D layers selected: one gizmo at their centroid moves, turns and scales them together.
    // Global axes only, since a group has no frame of its own to be "local" to. Cameras and lights
    // are not members.
    readonly property var group3dBoxes: {
        void EditorState.selectionRevision
        if (!mode3d)
            return []
        const out = []
        for (const b of overlayClips) {
            if (b.layer3d && b.kind !== "transform" && b.kind !== "camera"
                    && EditorState.selectionContains(b.track, b.clip))
                out.push(b)
        }
        return out
    }
    readonly property var groupPivot: group3dBoxes.length >= 2
        ? EditorState.preview.groupGizmoPivot(group3dBoxes, viewport) : null
    readonly property bool groupDragging: !!gizmoLive && !!gizmoBox && gizmoBox.kind === "group"

    // A transform layer being moved: the clips under it are drawn from a model that is not
    // rebuilt mid-drag, so their outlines would hang in the old place and are hidden meanwhile.
    property int movingLayerTrack: -1
    readonly property int hiddenChildrenOf: movingLayerTrack >= 0 ? movingLayerTrack
        : (gizmoLive && gizmoBox && gizmoBox.kind === "transform" ? gizmoBox.track : -1)

    // Several clips selected in the flat view: one frame moves, scales and turns them together.
    // The transform layers' own boxes are not members; their children are picked individually.
    readonly property var groupBoxes: {
        void EditorState.selectionRevision
        if (mode3d)
            return []
        const out = []
        for (const b of overlayClips) {
            if (b.kind !== "transform" && EditorState.selectionContains(b.track, b.clip))
                out.push(b)
        }
        return out
    }
    readonly property bool groupMode: groupBoxes.length >= 2

    // The selected clip's box, and the transform clip over it (innermost) when there is one.
    readonly property var selectedBox: {
        for (const b of overlayClips) {
            if (b.track === EditorState.selectedTrack && b.clip === EditorState.selectedClip)
                return b
        }
        return null
    }
    readonly property var parentFrameBox: {
        const sel = selectedBox
        if (!sel || sel.kind === "transform" || !sel.parents || sel.parents.length === 0)
            return null
        const p = sel.parents[0]
        for (const b of overlayClips) {
            if (b.kind === "transform" && b.track === p.track && b.clip === p.clip)
                return b
        }
        return null
    }

    // True when two overlay models describe the same boxes. Text/name
    // updates still reach delegates via liveStyle, so rebuilding
    // for every keystroke is unnecessary — and recreating a selected
    // handle with focus:true steals focus from the properties panel.
    function clipsOverlayEqual(a, b) {
        if (!a || !b || a.length !== b.length)
            return false
        for (let i = 0; i < a.length; ++i) {
            const x = a[i]
            const y = b[i]
            if (x.track !== y.track || x.clip !== y.clip || x.kind !== y.kind
                    || x.x !== y.x || x.y !== y.y
                    || x.width !== y.width || x.height !== y.height
                    || x.rotation !== y.rotation
                    || x.layer3d !== y.layer3d
                    || x.cameraActive !== y.cameraActive
                    || x.rotationX !== y.rotationX || x.rotationY !== y.rotationY
                    || x.z !== y.z || x.perspective !== y.perspective
                    || x.anchorX !== y.anchorX || x.anchorY !== y.anchorY || x.anchorZ !== y.anchorZ
                    || x.canvasWidth !== y.canvasWidth
                    || x.canvasHeight !== y.canvasHeight
                    || x.parentSig !== y.parentSig)
                return false
        }
        return true
    }

    function sameOverlayClips(a, b) {
        if (!a || !b || a.length !== b.length)
            return false
        for (let i = 0; i < a.length; ++i) {
            if (a[i].track !== b[i].track || a[i].clip !== b[i].clip || a[i].kind !== b[i].kind)
                return false
        }
        return true
    }

    // Dafin: while playing or dragging the playhead the boxes are not rebuilt on every move, which
    // left a title's frame on the picture after the title, around the next one's text. They are
    // rebuilt when the playhead reaches the next clip's start or end (boxSpan), once for each.
    property real _boxesFrom: 0
    property real _boxesUntil: 0
    function followPlayhead() {
        if (interacting)
            return
        const now = EditorState.playheadSeconds
        if (now >= _boxesFrom && now < _boxesUntil)
            return
        rebuildBoxes()
        followText()
    }

    // Dafin: the frame of a selected title goes on to the title the playhead reaches next, fitted to
    // its text, as if that one had been clicked. Only from a title that was selected and on screen:
    // a clip selected elsewhere on the timeline stays selected.
    property bool _followsText: false
    function noteSelectedText() {
        // Not selectedBox: this runs on selectionChanged, possibly before that binding has.
        const b = boxFor(EditorState.selectedTrack, EditorState.selectedClip)
        _followsText = b !== null && b.kind === "text" && EditorState.selectionCount === 1
    }
    function followText() {
        if (boxFor(EditorState.selectedTrack, EditorState.selectedClip) !== null) {
            noteSelectedText()
            return
        }
        if (!_followsText || EditorState.inlineTextEditing)
            return
        let next = null
        for (const b of overlayClips) {
            if (b.kind === "text" && (next === null || b.track === EditorState.selectedTrack))
                next = b
        }
        if (next !== null)
            EditorState.selectClip(next.track, next.clip)
    }

    function refreshOverlay() {
        if (interacting)
            return
        // Playhead ticks ~60 Hz; rebuilding grips every tick during playback
        // is wasted work and stalls the UI on long timelines.
        if (EditorState.playing)
            return
        rebuildBoxes()
    }

    function rebuildBoxes() {
        const span = EditorState.preview.boxSpan()
        _boxesFrom = span.from
        _boxesUntil = span.until
        const camera = EditorState.preview.cameraBox(viewport)
        cameraBox = camera && camera.kind === "camera" ? camera : null
        const next = EditorState.preview.clipsAtPlayhead(viewport)
        if (clipsOverlayEqual(overlayClips, next))
            return
        const sameClips = sameOverlayClips(overlayClips, next)
        overlayClips = next
        // Only geometry moved (a slider or another handle dragging this clip): the delegates
        // follow through `box`, and recreating them would drop a selected handle's focus.
        if (sameClips)
            return
        // Set model imperatively. Binding `model: overlayClips` re-enters when
        // tracksChanged fires during delegate setup (binding loop on model).
        clipRepeater.model = next
    }

    // Marquee on empty canvas, in overlay px.
    property bool marqueeActive: false
    property rect marqueeRect: Qt.rect(0, 0, 0, 0)

    function pointInQuad(q, x, y) {
        let sign = 0
        for (let i = 0; i < 4; ++i) {
            const a = q[i]
            const b = q[(i + 1) % 4]
            const cross = (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x)
            if (cross !== 0) {
                if (sign !== 0 && (cross > 0) !== (sign > 0))
                    return false
                sign = cross
            }
        }
        return true
    }

    // Dafin: which box a click at this canvas point belongs to. A TapHandler only takes a
    // passive grab, so every box under the pointer sees the same click and the last one to
    // select used to win: a title over a full-frame background flipped between the two on each
    // click. Now only the owner acts: a selected group frame, else what is drawn under the
    // pointer (Filmora style: the letters of a title, a sliver of a bottom layer showing between
    // the ones above), else the box on top. Null when no box has the point. Every box asks at
    // the same press, so the answer is kept for that point.
    property string _ownerKey: ""
    property var _owner: null
    function tapOwner(cx, cy) {
        const key = cx.toFixed(2) + "," + cy.toFixed(2)
        if (key === _ownerKey)
            return _owner
        let owner = null
        for (const b of overlayClips) {
            if (b.kind === "transform" && b.track === EditorState.selectedTrack
                    && b.clip === EditorState.selectedClip && b.quad && b.quad.length === 4
                    && pointInQuad(b.quad, cx, cy)) {
                owner = b
                break
            }
        }
        if (!owner) {
            const hit = EditorState.preview.visibleClipAtCanvasPoint(cx, cy, viewport)
            owner = hit && hit.track !== undefined ? hit : null
        }
        _ownerKey = key
        _owner = owner
        // Only the boxes of this one press share it; the next click asks afresh.
        Qt.callLater(() => { root._ownerKey = "" })
        return owner
    }

    // True when a press at this canvas point lands on a clip box or the group frame, which own it.
    function pressHitsBox(cx, cy) {
        if (groupMode) {
            for (const b of groupBoxes) {
                if (b.quad && b.quad.length === 4 && pointInQuad(b.quad, cx, cy))
                    return true
            }
        }
        for (const b of overlayClips) {
            if (b.kind === "transform" && !(b.track === EditorState.selectedTrack && b.clip === EditorState.selectedClip))
                continue
            if (b.quad && b.quad.length === 4 && pointInQuad(b.quad, cx, cy))
                return true
        }
        return false
    }

    function quadHitsRect(q, r) {
        let l = Infinity, t = Infinity, rr = -Infinity, bb = -Infinity
        for (const p of q) {
            l = Math.min(l, p.x); rr = Math.max(rr, p.x)
            t = Math.min(t, p.y); bb = Math.max(bb, p.y)
        }
        if (rr < r.x || l > r.x + r.width || bb < r.y || t > r.y + r.height)
            return false
        // Bounding boxes meet: a corner of either shape inside the other, or crossing edges.
        const rc = [{x: r.x, y: r.y}, {x: r.x + r.width, y: r.y},
                    {x: r.x + r.width, y: r.y + r.height}, {x: r.x, y: r.y + r.height}]
        for (const p of q) {
            if (p.x >= r.x && p.x <= r.x + r.width && p.y >= r.y && p.y <= r.y + r.height)
                return true
        }
        for (const p of rc) {
            if (pointInQuad(q, p.x, p.y))
                return true
        }
        const cross = (a, b, c) => (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)
        for (let i = 0; i < 4; ++i) {
            const a = q[i], b = q[(i + 1) % 4]
            for (let j = 0; j < 4; ++j) {
                const c = rc[j], d = rc[(j + 1) % 4]
                if (cross(a, b, c) * cross(a, b, d) < 0 && cross(c, d, a) * cross(c, d, b) < 0)
                    return true
            }
        }
        return false
    }

    function finishMarquee(additive) {
        const pairs = []
        const r = Qt.rect(marqueeRect.x, marqueeRect.y, marqueeRect.width, marqueeRect.height)
        for (const b of overlayClips) {
            if (b.kind === "transform" || !b.quad || b.quad.length !== 4)
                continue
            const sx = width / Math.max(1, b.canvasWidth)
            const sy = height / Math.max(1, b.canvasHeight)
            const cr = Qt.rect(r.x / sx, r.y / sy, r.width / sx, r.height / sy)
            if (quadHitsRect(b.quad, cr))
                pairs.push({ track: b.track, clip: b.clip })
        }
        if (additive) {
            for (const p of EditorState.selection) {
                if (!pairs.some(q => q.track === p.track && q.clip === p.clip))
                    pairs.unshift(p)
            }
        }
        if (pairs.length > 0)
            EditorState.setSelection(pairs)
        else if (!additive)
            EditorState.setSelection([])
    }

    // Shift or Ctrl+click: the clip joins the selection, or leaves it when it is already in.
    function toggleSelected(track, clip) {
        if (!EditorState.selectionContains(track, clip)) {
            EditorState.addToSelection(track, clip)
            return
        }
        const rest = EditorState.selection.filter(p => !(p.track === track && p.clip === clip))
        EditorState.setSelection(rest)
    }

    function endInteraction() {
        EditorState.commitPreviewDrag()
        interacting = false
        movingLayerTrack = -1
        clearGuides()
        _moveOthers = []
        _moveStartBounds = null
        _spacing = []
        Qt.callLater(refreshOverlay)
    }

    // Stickiness: while a clip is moved or resized its edges and centre pull to
    // the canvas edges, centre lines and visible guides, and (Dafin, as in Filmora) to the edges
    // and centres of the other clips on screen and to equal spacing between them. The tolerance
    // is a screen distance, so the pull feels the same whatever the project resolution or zoom:
    // enough to feel the click, not so much that a clip cannot sit a few px off a line.
    readonly property real snapTolPx: 7

    // Guide lines to draw, in overlay px (the overlay mirrors the canvas rect): every line the
    // moved clip's edges or centre sit on, each spanning the whole canvas. Empty when nothing lines up.
    property var snapGuidesX: []
    property var snapGuidesY: []
    // Equal-spacing marks: gaps of the same size, drawn as short dimension lines. Each is
    // {h (horizontal gap), from, to, at}, overlay px.
    property var spacingMarks: []

    function clearGuides() {
        if (snapGuidesX.length > 0)
            snapGuidesX = []
        if (snapGuidesY.length > 0)
            snapGuidesY = []
        if (spacingMarks.length > 0)
            spacingMarks = []
    }

    // Dafin: a press that turned into a move, so the click it started does not also select or
    // open the text editor when the button comes up.
    property bool _pressMoved: false

    // Dafin: Filmora-style moving. Holding the button on any clip in the preview moves that clip
    // with the pointer, selected or not; the press does not have to select it first.
    function boxFor(track, clip) {
        for (const b of overlayClips) {
            if (b.track === track && b.clip === clip)
                return b
        }
        return null
    }

    function handleFor(box) {
        for (let i = 0; i < clipRepeater.count; ++i) {
            const item = clipRepeater.itemAt(i)
            if (item && item.box && item.box.track === box.track && item.box.clip === box.clip)
                return item
        }
        return null
    }

    // Titles are what a press on their words means to move, even over another selected clip.
    function isTitleKind(kind) {
        return kind === "text" || kind === "scene" || kind === "vector" || kind === "subtitle"
    }

    // Which clip a drag that began at this canvas point moves. What is drawn under the pointer
    // (tapOwner: the title's words, a sticker's shape, the layer on top), except that a press
    // inside the selected clip's box keeps moving the selected clip when what is drawn there is
    // not a title: a clip picked on the timeline under a full-frame layer stays draggable.
    function moveTargetAt(cx, cy) {
        if (mode3d)
            return null
        const sel = selectedBox
        const selContains = !!sel && !!sel.quad && sel.quad.length === 4 && pointInQuad(sel.quad, cx, cy)
        const owner = tapOwner(cx, cy)
        const ownerBox = owner ? boxFor(owner.track, owner.clip) : null
        if (!ownerBox)
            return selContains ? sel : null
        if (sel && ownerBox.track === sel.track && ownerBox.clip === sel.clip)
            return sel
        if (selContains && !isTitleKind(ownerBox.kind))
            return sel
        return ownerBox
    }

    // Axis-aligned bounds of a canvas-px quad.
    function quadBounds(q) {
        let l = Infinity, t = Infinity, r = -Infinity, b = -Infinity
        for (const p of q) {
            l = Math.min(l, p.x); r = Math.max(r, p.x)
            t = Math.min(t, p.y); b = Math.max(b, p.y)
        }
        return { l: l, t: t, r: r, b: b, cx: (l + r) / 2, cy: (t + b) / 2 }
    }

    function shiftedBounds(m, dx, dy) {
        return { l: m.l + dx, t: m.t + dy, r: m.r + dx, b: m.b + dy,
                 cx: m.cx + dx, cy: m.cy + dy }
    }

    // The clips a moved or resized clip lines up with: everything else on screen, except a
    // transform layer's frame, the clips that ride on the moved one, and full-frame clips (their
    // edges and centre are the canvas's own lines). Canvas px bounds.
    function otherClipBounds(moving) {
        const out = []
        const cw = moving.canvasWidth
        const ch = moving.canvasHeight
        for (const b of overlayClips) {
            if (b.track === moving.track && b.clip === moving.clip)
                continue
            if (b.kind === "transform" || !b.quad || b.quad.length !== 4)
                continue
            if ((b.parents || []).some(p => p.track === moving.track && p.clip === moving.clip))
                continue
            const r = quadBounds(b.quad)
            if (!isFinite(r.l) || r.r - r.l < 1 || r.b - r.t < 1)
                continue
            if (r.r <= 0 || r.l >= cw || r.b <= 0 || r.t >= ch)
                continue
            if (r.l <= 1 && r.t <= 1 && r.r >= cw - 1 && r.b >= ch - 1)
                continue
            out.push(r)
        }
        return out
    }

    // The other clips' edges and centres, as snapMove / snapResize `extra` lines.
    function clipLines(others) {
        const out = { x: [], y: [] }
        for (const o of others) {
            out.x.push(o.l, o.cx, o.r)
            out.y.push(o.t, o.cy, o.b)
        }
        return out
    }

    // State of the move in progress (set by the box being moved, read by the snap and guides).
    property var _moveOthers: []
    property var _moveStartBounds: null
    property bool _moveFlat: false
    // The equal-spacing lines offered for the current pointer position, with what they stand for.
    property var _spacing: []

    // Equal spacing along one axis (`h`: left-right), between clips that share a row (column)
    // with the moved one `m`: its centre midway between two clips, or the gap between two clips
    // repeated past either of them. Adds the lines to `out` and their meaning to _spacing.
    function addSpacingLines(h, m, others, out, spacing) {
        const lo = h ? "l" : "t", hi = h ? "r" : "b"
        const alo = h ? "t" : "l", ahi = h ? "b" : "r"
        const size = m[hi] - m[lo]
        const row = others.filter(o => o[ahi] > m[alo] && o[alo] < m[ahi])
        for (const a of row) {
            for (const b of row) {
                if (a === b || a[hi] > b[lo])
                    continue
                const gap = b[lo] - a[hi]
                if (gap < 1)
                    continue
                if (gap > size + 2) {
                    const c = (a[hi] + b[lo]) / 2
                    out[h ? "xc" : "yc"].push(c)
                    spacing.push({ h: h, part: 1, at: c, kind: "between", a: a, b: b })
                }
                const after = b[hi] + gap
                out[h ? "x0" : "y0"].push(after)
                spacing.push({ h: h, part: 0, at: after, kind: "after", a: a, b: b })
                const before = a[lo] - gap
                out[h ? "x1" : "y1"].push(before)
                spacing.push({ h: h, part: 2, at: before, kind: "before", a: a, b: b })
            }
        }
    }

    // The `extra` lines for a move whose pointer has gone (dx, dy) canvas px from the press.
    function moveSnapLines(dx, dy) {
        const out = clipLines(_moveOthers)
        out.x0 = []; out.xc = []; out.x1 = []
        out.y0 = []; out.yc = []; out.y1 = []
        const spacing = []
        // Spacing is measured on the clip's bounds, which a pointer delta moves exactly only when
        // the clip lies flat on the canvas (no tilt, parent or camera).
        if (_moveFlat && _moveStartBounds) {
            const m = shiftedBounds(_moveStartBounds, dx, dy)
            addSpacingLines(true, m, _moveOthers, out, spacing)
            addSpacingLines(false, m, _moveOthers, out, spacing)
        }
        _spacing = spacing
        return out
    }

    function partOf(bounds, h, part) {
        return part === 0 ? (h ? bounds.l : bounds.t)
             : part === 1 ? (h ? bounds.cx : bounds.cy)
             : (h ? bounds.r : bounds.b)
    }

    // The two equal gaps an engaged spacing line stands for, as dimension marks (canvas px).
    function spacingMarksFor(s, m) {
        const h = s.h
        const lo = h ? "l" : "t", hi = h ? "r" : "b"
        const alo = h ? "t" : "l", ahi = h ? "b" : "r"
        // Across the gap, midway through the stretch the two clips share.
        const across = (p, q) => (Math.max(p[alo], q[alo]) + Math.min(p[ahi], q[ahi])) / 2
        const mark = (from, to, at) => ({ h: h, from: from, to: to, at: at })
        if (s.kind === "between")
            return [mark(s.a[hi], m[lo], across(s.a, m)), mark(m[hi], s.b[lo], across(m, s.b))]
        if (s.kind === "after")
            return [mark(s.a[hi], s.b[lo], across(s.a, s.b)), mark(s.b[hi], m[lo], across(s.b, m))]
        return [mark(m[hi], s.a[lo], across(m, s.a)), mark(s.a[hi], s.b[lo], across(s.a, s.b))]
    }

    // Publishes what a move landed on: the engaged lines, every other line the clip's edges or
    // centre now sit on (two clips the same width line up on both sides), and spacing marks.
    function showMoveGuides(handle, moved, snapped) {
        if (!snapped) {
            clearGuides()
            return
        }
        const sx = handle.sx
        const sy = handle.sy
        const gx = []
        const gy = []
        const marks = []
        const addLine = (list, v) => {
            if (!list.some(u => Math.abs(u - v) < 0.5))
                list.push(v)
        }
        // Where the clip stands now, when that is a plain shift of where it started.
        const fb = _moveFlat && _moveStartBounds
            ? shiftedBounds(_moveStartBounds, moved.x - handle.moveStartBox.x, moved.y - handle.moveStartBox.y)
            : null
        const engage = (h, value, lines) => {
            if (value < 0)
                return
            if (fb) {
                const s = _spacing.find(e => e.h === h && Math.abs(e.at - value) < 0.01
                                             && Math.abs(partOf(fb, h, e.part) - value) < 0.5)
                if (s) {
                    for (const mk of spacingMarksFor(s, fb))
                        marks.push(mk)
                    return
                }
            }
            addLine(lines, value)
        }
        engage(true, moved.guideX, gx)
        engage(false, moved.guideY, gy)
        if (fb) {
            const cw = handle.box.canvasWidth
            const ch = handle.box.canvasHeight
            const linesX = [0, cw / 2, cw]
            const linesY = [0, ch / 2, ch]
            for (const o of _moveOthers) {
                linesX.push(o.l, o.cx, o.r)
                linesY.push(o.t, o.cy, o.b)
            }
            for (const v of [fb.l, fb.cx, fb.r]) {
                for (const t of linesX) {
                    if (Math.abs(v - t) < 0.5)
                        addLine(gx, t)
                }
            }
            for (const v of [fb.t, fb.cy, fb.b]) {
                for (const t of linesY) {
                    if (Math.abs(v - t) < 0.5)
                        addLine(gy, t)
                }
            }
        }
        // Assigned only when they change: a new list rebuilds the guide items on every pointer move.
        const nextX = gx.map(v => v * sx)
        const nextY = gy.map(v => v * sy)
        const nextMarks = marks.map(mk => ({ h: mk.h, from: mk.from * (mk.h ? sx : sy),
                                             to: mk.to * (mk.h ? sx : sy), at: mk.at * (mk.h ? sy : sx) }))
        if (JSON.stringify(nextX) !== JSON.stringify(snapGuidesX))
            snapGuidesX = nextX
        if (JSON.stringify(nextY) !== JSON.stringify(snapGuidesY))
            snapGuidesY = nextY
        if (JSON.stringify(nextMarks) !== JSON.stringify(spacingMarks))
            spacingMarks = nextMarks
    }

    // Rotation sticks to each 15° step as it passes. The tolerance is in degrees,
    // so the pull feels the same whatever the preview zoom. Ctrl passes straight
    // through, as it does for the move and resize snaps above.
    readonly property real rotateSnapStepDeg: 15
    readonly property real rotateSnapTolDeg: 5

    // Angles are written back into the same (-180, 180] range the inspector's
    // rotation slider and setClipRotationSnap use.
    function normalizeDeg(deg) {
        let d = deg % 360
        if (d > 180)
            d -= 360
        if (d <= -180)
            d += 360
        return d
    }

    function snapAngle(deg) {
        const nearest = Math.round(deg / rotateSnapStepDeg) * rotateSnapStepDeg
        return Math.abs(nearest - deg) <= rotateSnapTolDeg ? normalizeDeg(nearest) : deg
    }

    Component.onCompleted: refreshOverlay()

    Connections {
        target: EditorState
        function onTracksChanged() {
            root._boxesUntil = 0 // rebuilt on the next move when playing
            root.refreshOverlay()
            root.noteSelectedText()
        }
        function onClipPropertiesPreviewed(trackIndex, clipIndex, keys) {
            for (const k of keys) {
                if (k === "x" || k === "y" || k === "width" || k === "height" || k === "rotation"
                        || k === "rotationX" || k === "rotationY" || k === "z" || k === "perspective") {
                    root.refreshOverlay()
                    return
                }
            }
        }
        function onSelectionChanged() {
            root.refreshOverlay()
            root.noteSelectedText()
        }
        // A scrub moves the playhead per scroll event; catch up once when it ends.
        function onPlayheadSecondsChanged() {
            if (EditorState.scrubbing || EditorState.playing) {
                root.followPlayhead()
                return
            }
            root.refreshOverlay()
            root.followText()
        }
        function onScrubbingChanged() {
            if (!EditorState.scrubbing)
                root.refreshOverlay()
        }
        function onPlayingChanged() {
            if (!EditorState.playing)
                root.refreshOverlay()
        }
    }

    Connections {
        target: EditorState.preview
        function onViewChanged() { root.refreshOverlay() }
    }

    // The canvas rect, inside a viewport-sized root: grips and handles of a clip that runs past
    // an edge stay inside the root, and so inside the area that takes the pointer.
    Item {
        id: stage
        x: root.canvas ? root.canvas.x : 0
        y: root.canvas ? root.canvas.y : 0
        width: root.canvas ? root.canvas.width : root.width
        height: root.canvas ? root.canvas.height : root.height

        // Dafin: over a 360° picture an open hand says "drag to look"; each clip's own move cursor
        // still shows over it (the clips are the stage's children, so theirs wins).
        HoverHandler {
            enabled: root.lookAround
            cursorShape: Qt.OpenHandCursor
        }

        // Presses that no grip, rotate handle or group frame takes. Below every box handler.
        // Dafin: a press on a clip that is then dragged moves that clip, selected or not, from the
        // very point that was grabbed (Filmora); a drag across empty canvas box-selects.
        DragHandler {
            id: pressDrag
            target: null
            // Stays on through its own drag: the move it starts sets `interacting`.
            // Dafin: in the 3D view too, where it moves 3D layers game style and never box-selects.
            enabled: !root.posing && (!root.interacting || pressDrag.active)
            // A few px, not the platform's ~10: past this the clip jumps onto the pointer, so a
            // big threshold would read as a lurch, and a click still stays a click.
            dragThreshold: 4
            property point press: Qt.point(0, 0)
            property bool started: false
            // The box delegate being moved, or null.
            property var mover: null
            // Dafin: looking around a 360° picture (lookAround), from this scene point.
            property bool looking: false
            property point lastLook: Qt.point(0, 0)
            // A closed hand while looking; otherwise whatever is under the pointer shows.
            cursorShape: pressDrag.looking ? Qt.ClosedHandCursor : undefined

            onActiveChanged: {
                if (active) {
                    const sp = pressDrag.centroid.scenePressPosition
                    const p = stage.mapFromItem(null, sp.x, sp.y)
                    const c = root.overlayClips.length > 0 ? root.overlayClips[0] : null
                    const sx = c ? stage.width / Math.max(1, c.canvasWidth) : 1
                    const sy = c ? stage.height / Math.max(1, c.canvasHeight) : 1
                    const hitsBox = root.pressHitsBox(p.x / sx, p.y / sy)
                    // A press in the group frame belongs to the frame's own handlers; one outside
                    // it on another clip moves that clip (and the selection becomes that clip).
                    const inGroupFrame = root.groupMode
                                         && groupBox.contains(groupBox.mapFromItem(stage, p.x, p.y))
                    // Dafin: Alt + drag on a 360° picture looks, even with the pointer on a title.
                    if (root.lookAround && (pressDrag.centroid.modifiers & Qt.AltModifier) !== 0
                            && root.controlPrefs.look360 !== "drag") {
                        root.beginLook(sp, "altdrag")
                        return
                    }
                    let target = null
                    if (root.mode3d) {
                        const owner = hitsBox ? root.tapOwner(p.x / sx, p.y / sy) : null
                        const ownerBox = owner ? root.boxFor(owner.track, owner.clip) : null
                        target = root.gameMoves(ownerBox) ? ownerBox : null
                    } else {
                        target = hitsBox && !inGroupFrame ? root.moveTargetAt(p.x / sx, p.y / sy) : null
                    }
                    const item = target ? root.handleFor(target) : null
                    if (item) {
                        root._pressMoved = true
                        pressDrag.mover = item
                        item.beginMove(sp)
                        item.moveTo(pressDrag.centroid.scenePosition, pressDrag.centroid.modifiers)
                        return
                    }
                    pressDrag.press = p
                    if (root.mode3d) {
                        pressDrag.started = false
                        return
                    }
                    // Dafin: empty 360° picture: grab it and look (Shift or Ctrl still box-selects).
                    if (root.lookAround && !hitsBox && !inGroupFrame && root.controlPrefs.look360 !== "alt"
                            && (pressDrag.centroid.modifiers & (Qt.ShiftModifier | Qt.ControlModifier)) === 0) {
                        root.beginLook(sp, "drag")
                        return
                    }
                    pressDrag.started = !hitsBox
                    root.marqueeActive = pressDrag.started
                    root.marqueeRect = Qt.rect(p.x, p.y, 0, 0)
                } else if (pressDrag.mover) {
                    const item = pressDrag.mover
                    pressDrag.mover = null
                    item.endMove()
                } else if (pressDrag.looking) {
                    pressDrag.looking = false
                    EditorState.preview.view360GestureEnd()
                } else if (pressDrag.started) {
                    pressDrag.started = false
                    root.marqueeActive = false
                    root.finishMarquee((pressDrag.centroid.modifiers & (Qt.ShiftModifier | Qt.ControlModifier)) !== 0)
                }
            }
            onCentroidChanged: {
                if (!active)
                    return
                if (pressDrag.mover) {
                    pressDrag.mover.moveTo(pressDrag.centroid.scenePosition, pressDrag.centroid.modifiers)
                    return
                }
                if (pressDrag.looking) {
                    root.lookStep()
                    return
                }
                if (!pressDrag.started)
                    return
                const p = stage.mapFromItem(null, pressDrag.centroid.scenePosition.x,
                                           pressDrag.centroid.scenePosition.y)
                root.marqueeRect = Qt.rect(Math.min(p.x, pressDrag.press.x), Math.min(p.y, pressDrag.press.y),
                                           Math.abs(p.x - pressDrag.press.x), Math.abs(p.y - pressDrag.press.y))
            }
        }

        // Dafin: the wheel turns a 3D model while it is held, as in a decorating game.
        WheelHandler {
            enabled: !!pressDrag.mover && root.gameMoves(pressDrag.mover.box)
            onWheel: (event) => {
                if (event.angleDelta.y !== 0)
                    EditorState.preview.nudgeSelected3d(event.angleDelta.y > 0 ? "turnLeft" : "turnRight", true,
                                                        root.viewport)
                event.accepted = true
            }
        }

        Repeater {
            id: clipRepeater

            delegate: Item {
                id: handle
                required property var modelData
                required property int index
                // Latest geometry; the model itself is only swapped when the set of clips changes.
                readonly property var box: root.overlayClips[index] || modelData

                readonly property bool selected: EditorState.selectedTrack === box.track
                                                        && EditorState.selectedClip === box.clip
                // A transform layer's own box: the group's frame. Only there while it is selected;
                // the rest of the time picking goes straight through it to the clips it moves.
                readonly property bool isTransform: box.kind === "transform"
                // Moved by a transform layer: drawn and read through that parent.
                readonly property bool hasParent: box.parentActive === true
                readonly property var parentInverse: hasParent
                    ? EditorState.preview.parentOverlayMatrix(box, handle.sx).inverted() : null
                // Overlay point (in the parented frame) -> the box's own overlay frame.
                function toParentLocal(p) {
                    if (!handle.hasParent)
                        return p
                    const v = handle.parentInverse.times(Qt.vector4d(p.x, p.y, 0, 1))
                    return Qt.point(v.x / v.w, v.y / v.w)
                }
                // Covered by the transform clip that is selected: outlined in its colour.
                readonly property bool coveredBySelectedLayer: {
                    const parents = box.parents || []
                    for (const p of parents) {
                        if (p.track === EditorState.selectedTrack && p.clip === EditorState.selectedClip)
                            return true
                    }
                    return false
                }
                readonly property bool childOfMovingLayer: {
                    if (root.hiddenChildrenOf < 0)
                        return false
                    for (const p of (box.parents || [])) {
                        if (p.track === root.hiddenChildrenOf)
                            return true
                    }
                    return false
                }
                // A member of the multi-selection: outlined as selected, moved through the group frame.
                readonly property bool inGroup: root.groupMode && !isTransform
                                                && EditorState.selectionContains(box.track, box.clip)
                // Dragged with the 3D group gizmo: the model is not rebuilt mid-drag, so it would hang behind.
                readonly property bool movedByGroupGizmo: root.groupDragging && box.layer3d === true
                                                          && !isTransform
                                                          && EditorState.selectionContains(box.track, box.clip)
                visible: (!isTransform || selected) && !childOfMovingLayer && !movedByGroupGizmo
                enabled: visible
                readonly property bool isText: box.kind === "text"
                // The gizmo's live pose while it drags this clip: the model is not rebuilt mid-drag.
                readonly property var gizmoPose: root.gizmoLive && root.gizmoLive.track === box.track
                                                 && root.gizmoLive.clip === box.clip ? root.gizmoLive : null
                readonly property real poseRotX: gizmoPose ? gizmoPose.rotationX : (box.rotationX || 0)
                readonly property real poseRotY: gizmoPose ? gizmoPose.rotationY : (box.rotationY || 0)
                readonly property real poseZ: gizmoPose ? gizmoPose.z : (box.z || 0)
                readonly property real posePerspective: box.perspective || 2000
                // Tilted or pushed in depth: the box is drawn through the clip's perspective
                // transform, so its outline and grips land on the rendered quad.
                readonly property bool is3d: (poseRotX !== 0 || poseRotY !== 0 || poseZ !== 0
                                              || box.anchorX !== undefined || box.anchorY !== undefined
                                              || box.skewX !== undefined || box.skewY !== undefined)
                // A camera reframes every box, flat ones included, so the outline and grips have to go
                // through the pose matrix rather than straight onto the canvas.
                readonly property bool viaCamera: box.cameraActive === true

                readonly property real canvasW: Math.max(1, box.canvasWidth)
                readonly property real canvasH: Math.max(1, box.canvasHeight)
                readonly property real sx: parent.width / canvasW
                readonly property real sy: parent.height / canvasH

                // Live overrides applied during a drag so the box tracks
                // the cursor without rebuilding the (stale) model.
                property real liveX: -1e12
                property real liveY: -1e12
                property real liveW: -1
                property real liveH: -1
                property real liveRotation: 1e9

                readonly property real layoutX: gizmoPose ? gizmoPose.x : liveX > -1e11 ? liveX : box.x
                readonly property real layoutY: gizmoPose ? gizmoPose.y : liveY > -1e11 ? liveY : box.y
                readonly property real layoutW: gizmoPose ? gizmoPose.width : liveW >= 0 ? liveW : box.width
                readonly property real layoutH: gizmoPose ? gizmoPose.height : liveH >= 0 ? liveH : box.height
                readonly property real centerX: (layoutX + layoutW * 0.5) * sx
                readonly property real centerY: (layoutY + layoutH * 0.5) * sy

                x: layoutX * sx
                y: layoutY * sy
                width: Math.max(24, layoutW * sx)
                height: Math.max(24, layoutH * sy)
                // Front-most track (lowest index) sits on top so it
                // wins click hit-testing over boxes behind it. The clip
                // selected on the timeline is raised above all of them, so a
                // box that lies under a full-frame clip on an upper track is
                // still the one the pointer reaches.
                z: handle.selected ? 900 : -box.track
                transformOrigin: Item.Center
                readonly property real layoutRotation: gizmoPose ? gizmoPose.rotation
                                                       : liveRotation < 1e8 ? liveRotation : box.rotation
                rotation: is3d || hasParent || viaCamera ? 0 : layoutRotation
                transform: Matrix4x4 {
                    id: poseTransform
                    matrix: (void EditorState.preview.viewRevision, handle.is3d || handle.hasParent || handle.viaCamera)
                            ? EditorState.preview.clipPoseMatrix({
                                                                    "canvasWidth": handle.box.canvasWidth,
                                                                    "canvasHeight": handle.box.canvasHeight,
                                                                    "rotationX": handle.poseRotX,
                                                                    "rotationY": handle.poseRotY,
                                                                    "z": handle.poseZ,
                                                                    "perspective": handle.posePerspective,
                                                                    "anchorX": handle.box.anchorX,
                                                                    "anchorY": handle.box.anchorY,
                                                                    "anchorZ": handle.box.anchorZ,
                                                                    "parentActive": handle.box.parentActive,
                                                                    "parent": handle.box.parent
                                                                }, handle.layoutX, handle.layoutY,
                                                                handle.layoutW, handle.layoutH,
                                                                handle.layoutRotation, handle.sx, handle.sy, root.viewport)
                            : Qt.matrix4x4()
                }

                // Overlay point -> this box's own (untilted) layout px, through the pose as it stands
                // now. Taken at a grab and reused for the whole drag, since the pose follows the drag.
                function overlayToLocalMapper() {
                    const m = Qt.matrix4x4(1, 0, 0, handle.x, 0, 1, 0, handle.y, 0, 0, 1, 0, 0, 0, 0, 1)
                            .times(poseTransform.matrix).inverted()
                    return function(px, py) {
                        const v = m.times(Qt.vector4d(px, py, 0, 1))
                        return Qt.point(v.x / v.w, v.y / v.w)
                    }
                }

                property real dragStartX: 0
                property real dragStartY: 0
                property real dragStartW: 1
                property real dragStartH: 1
                property int dragStartPixelSize: 64
                // True while a resize grip is held, for the size readout.
                property bool resizing: false
                // True while the rotate grip is held, for the angle readout.
                property bool rotating: false
                // Clip angle minus pointer angle when the rotate grip was taken.
                property real rotateGrabOffset: 0

                // A rotated box has no axis-aligned edges to stick with, so it does
                // not snap — pulling its bounding box would move it sideways. Tilts, parents and
                // the camera are fine: the snap works on the projected edges, and skips any that
                // do not run along the screen axes.
                // The 3D view's screen is not the canvas, so there is nothing there to snap to.
                readonly property bool canSnap: Math.abs(handle.layoutRotation) < 0.01
                                                && !root.mode3d

                // The box as it stood at the grab, in the shape the snapping calls take.
                function grabBox() {
                    return Object.assign({}, handle.box, {
                        "x": handle.dragStartX, "y": handle.dragStartY,
                        "width": handle.dragStartW, "height": handle.dragStartH,
                        "rotation": handle.layoutRotation,
                        "rotationX": handle.poseRotX, "rotationY": handle.poseRotY, "z": handle.poseZ
                    })
                }

                // Guides are published in overlay px so they can be drawn once, at
                // root level, spanning the whole canvas rather than the clip box.
                function publishGuides(gx, gy) {
                    root.snapGuidesX = gx >= 0 ? [gx * handle.sx] : []
                    root.snapGuidesY = gy >= 0 ? [gy * handle.sy] : []
                    if (root.spacingMarks.length > 0)
                        root.spacingMarks = []
                }

                // Dafin: moving the box, driven by the overlay's press handler (pressDrag), which
                // picks the clip under the press whether it is selected or not.
                property bool moving: false
                // Press point in canvas px. The box rides the cursor as it moves, so the drag is
                // solved against the overlay, which stands still.
                property real movePressPx: 0
                property real movePressPy: 0
                property var moveStartBox: null

                // `pressScene`: where the button went down (scene px). The grabbed point is that
                // one, not where the drag threshold was crossed, so the clip sits under the
                // pointer exactly as it was taken, as in Filmora.
                function beginMove(pressScene) {
                    root.interacting = true
                    if (handle.isTransform)
                        root.movingLayerTrack = handle.box.track
                    const p = stage.mapFromItem(null, pressScene.x, pressScene.y)
                    handle.movePressPx = p.x / handle.sx
                    handle.movePressPy = p.y / handle.sy
                    handle.dragStartX = handle.box.x
                    handle.dragStartY = handle.box.y
                    handle.dragStartW = handle.layoutW
                    handle.dragStartH = handle.layoutH
                    handle.moveStartBox = handle.grabBox()
                    handle.liveX = handle.dragStartX
                    handle.liveY = handle.dragStartY
                    root._moveOthers = root.otherClipBounds(handle.box)
                    root._moveStartBounds = handle.box.quad && handle.box.quad.length === 4
                                            ? root.quadBounds(handle.box.quad) : null
                    root._moveFlat = !handle.is3d && !handle.hasParent && !handle.viaCamera
                    handle.moving = true
                    if (!handle.selected)
                        EditorState.selectClip(handle.box.track, handle.box.clip)
                    handle.forceActiveFocus()
                    EditorState.beginPreviewDrag()
                }

                function moveTo(scenePos, modifiers) {
                    if (!handle.moving)
                        return
                    const p = stage.mapFromItem(null, scenePos.x, scenePos.y)
                    const nowX = p.x / handle.sx
                    const nowY = p.y / handle.sy
                    // Dafin: a 3D model slides across the floor under the pointer, or up and down
                    // with Shift, as in a decorating game. Where that cannot be done (a parented
                    // clip, the pointer above the horizon) the flat move below takes over.
                    if (root.gameMoves(handle.box)) {
                        const slid = EditorState.preview.applyFloorDrag(
                                          handle.moveStartBox, handle.movePressPx, handle.movePressPy, nowX, nowY,
                                          (modifiers & Qt.ShiftModifier) !== 0, !(modifiers & Qt.ControlModifier),
                                          root.viewport)
                        if (slid.valid) {
                            root.clearGuides()
                            handle.liveX = slid.x
                            handle.liveY = slid.y
                            return
                        }
                        if (root.mode3d)
                            return
                    }
                    // Solved through the box's pose, parents and the camera, so the grabbed point
                    // stays under the pointer. Both edges and the centre stick, so a clip can be
                    // landed flush against a canvas edge, dead-centre or in line with another clip
                    // by feel. Ctrl passes straight through (Alt is the window drag on most Linux
                    // desktops, so it is not usable here).
                    const snap = handle.canSnap && ((modifiers & Qt.ControlModifier) !== 0) === (root.controlPrefs.moveSnap === "off")
                    const extra = snap ? root.moveSnapLines(nowX - handle.movePressPx, nowY - handle.movePressPy)
                                       : ({})
                    const moved = EditorState.preview.snapMove(handle.moveStartBox, handle.movePressPx,
                                                              handle.movePressPy, nowX, nowY,
                                                              root.snapTolPx / handle.sx, snap,
                                                              root.viewport, extra)
                    // Seen edge-on, the plane has no point under the pointer: hold still.
                    if (!moved.valid)
                        return
                    root.showMoveGuides(handle, moved, snap)
                    handle.liveX = moved.x
                    handle.liveY = moved.y
                    EditorState.previewSetClipPosition(handle.box.track, handle.box.clip, moved.x, moved.y)
                }

                function endMove() {
                    if (!handle.moving)
                        return
                    handle.moving = false
                    handle.liveX = -1e12
                    handle.liveY = -1e12
                    root.endInteraction()
                }

                // Arrow keys move the selected clip; Shift makes the step coarse.
                // Do not bind `focus` to selection — recreating this delegate after a
                // tracksChanged refresh would steal focus from property-panel fields.
                // Focus is taken explicitly when the user clicks or drags the box.
                // Dafin: those keys are app shortcuts too ([ and ] size the mask brush); while a 3D
                // model has the keyboard they are its.
                Keys.onShortcutOverride: function(event) {
                    if (handle.selected && root.gameMoves(handle.box) && root.isGameKey(event))
                        event.accepted = true
                }
                Keys.onPressed: function(event) {
                    // Dafin: game keys on a 3D model: , and . turn it (as in The Sims; Alt finer),
                    // [ and ] shrink and grow it, Page Up/Down raise and lower it, the arrows step it
                    // across the floor as the view faces.
                    if (handle.selected && root.gameMoves(handle.box)) {
                        const fine = (event.modifiers & Qt.AltModifier) !== 0
                        let action = ""
                        switch (event.key) {
                        case Qt.Key_Comma: action = "turnLeft"; break
                        case Qt.Key_Period: action = "turnRight"; break
                        case Qt.Key_BracketLeft: action = "smaller"; break
                        case Qt.Key_BracketRight: action = "bigger"; break
                        case Qt.Key_PageUp: action = "up"; break
                        case Qt.Key_PageDown: action = "down"; break
                        case Qt.Key_Left: action = "left"; break
                        case Qt.Key_Right: action = "right"; break
                        case Qt.Key_Up: action = "forward"; break
                        case Qt.Key_Down: action = "back"; break
                        default: break
                        }
                        if (action !== "" && !(event.modifiers & Qt.ControlModifier)) {
                            EditorState.beginPreviewDrag()
                            EditorState.preview.nudgeSelected3d(action, fine, root.viewport)
                            EditorState.commitPreviewDrag()
                            event.accepted = true
                            return
                        }
                    }
                    // Dafin: Delete removes what is selected in the preview, as it does on the
                    // timeline (Backspace too: a MacBook's Delete key sends it). It acts on the
                    // selection, so a group of selected boxes goes together, and it works in the
                    // 3D view as well. While words are being typed into a title, the text editor
                    // holds the keyboard, so this never sees those keys.
                    if ((event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace)
                            && root.controlPrefs.previewDelete !== "off"
                            && (handle.selected || handle.inGroup)
                            && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
                        EditorState.deleteSelectedClip()
                        event.accepted = true
                        return
                    }
                    if (!(handle.selected || handle.inGroup) || root.mode3d)
                        return
                    const base = parseInt(root.controlPrefs.nudgeStep) || 1
                    const step = (event.modifiers & Qt.ShiftModifier) ? base * 10 : base
                    let dx = 0
                    let dy = 0
                    switch (event.key) {
                    case Qt.Key_Left:  dx = -step; break
                    case Qt.Key_Right: dx = step; break
                    case Qt.Key_Up:    dy = -step; break
                    case Qt.Key_Down:  dy = step; break
                    default: return
                    }
                    EditorState.beginPreviewDrag()
                    if (root.groupMode) {
                        EditorState.preview.applyGroupTransform(root.groupBoxes, 0, 0, 1, 1, 0, dx, dy)
                    } else {
                        EditorState.previewSetClipPosition(
                            handle.box.track,
                            handle.box.clip,
                            handle.box.x + dx,
                            handle.box.y + dy)
                    }
                    EditorState.commitPreviewDrag()
                    event.accepted = true
                }

                TransformOverlayBoxBorder {
                    selected: handle.selected || handle.inGroup
                    transformClip: handle.isTransform
                    coveredBySelectedLayer: handle.coveredBySelectedLayer
                }

                // Dafin: every clip can be grabbed and moved, so each shows the move cursor.
                HoverHandler {
                    enabled: !root.posing && (!root.mode3d || root.gameMoves(handle.box))
                             && (!handle.isTransform || handle.selected) && !pressDrag.looking
                    // Dafin: an open hand over a 3D model that slides along the floor.
                    cursorShape: root.gameMoves(handle.box) ? Qt.OpenHandCursor : Qt.SizeAllCursor
                }

                TapHandler {
                    id: boxTap
                    property int pressMods: 0
                    // Dafin: whether the clip was already the selection when this press began, so
                    // a click on a selected title edits it (Filmora/PowerPoint style) while the
                    // first click only selects.
                    property bool pressedSelected: false
                    // Dafin: decided at the press, before any box's tap changes the selection.
                    property bool ownsTap: true
                    onPressedChanged: {
                        if (pressed) {
                            root._pressMoved = false
                            boxTap.pressMods = boxTap.point.modifiers
                            boxTap.pressedSelected = handle.selected && !root.groupMode
                            const sp = boxTap.point.scenePressPosition
                            const p = stage.mapFromItem(null, sp.x, sp.y)
                            const owner = root.tapOwner(p.x / handle.sx, p.y / handle.sy)
                            boxTap.ownsTap = !owner || (owner.track === handle.box.track
                                                        && owner.clip === handle.box.clip)
                        }
                    }
                    onTapped: (eventPoint) => {
                        // Dafin: the press moved the clip; letting go is not a click.
                        if (!boxTap.ownsTap || root._pressMoved)
                            return
                        if (!handle.isTransform && (boxTap.pressMods & (Qt.ShiftModifier | Qt.ControlModifier))) {
                            root.toggleSelected(handle.box.track, handle.box.clip)
                            handle.forceActiveFocus()
                            return
                        }
                        // Tapping inside a selected layer's frame picks the clip under the pointer,
                        // so the group's children stay one tap away.
                        if (handle.isTransform) {
                            const p = stage.mapFromItem(null, eventPoint.scenePosition.x,
                                                       eventPoint.scenePosition.y)
                            const hit = EditorState.preview.visibleClipAtCanvasPoint(p.x / handle.sx, p.y / handle.sy, root.viewport)
                            if (hit && hit.track !== undefined) {
                                EditorState.selectClip(hit.track, hit.clip)
                                return
                            }
                        }
                        const doubleTap = root.isDoubleTap(handle.box.track, handle.box.clip,
                                                           eventPoint.scenePosition, tapCount)
                        EditorState.selectClip(handle.box.track, handle.box.clip)
                        handle.forceActiveFocus()
                        // Dafin: a double-click edits at once, selected or not, with all the words
                        // selected (Filmora), so typing replaces them and a click then puts the caret
                        // where it lands. A click on the title that is already selected edits with
                        // the caret where it landed; a quick second click there completes a
                        // double-click and selects all (InlineTextEditor, `_openTapTime`).
                        // Settings > Controls: Filmora leaves a click on a selected title at that (the
                        // box stays selected; a drag moves it) and a double-click selects all.
                        const dbl = root.controlPrefs.textDoubleClick
                        const editGesture = doubleTap
                                            || (tapCount === 1 && boxTap.pressedSelected
                                                && root.controlPrefs.textClickSelected === "caret")
                        if (editGesture && handle.isText && !root.mode3d)
                            root.textEditRequested(handle.box.track, handle.box.clip,
                                                   eventPoint.scenePosition,
                                                   doubleTap && dbl === "all",
                                                   doubleTap && dbl === "word")
                        // Dafin: a Lottie title's words (its text slot) are edited the same way.
                        else if (editGesture && handle.box.kind === "vector" && !root.mode3d)
                            root.vectorTextEditRequested(handle.box.track, handle.box.clip)
                        // Dafin: a Scene Title's words and keys (keyboard shortcut titles included).
                        else if (editGesture && handle.box.kind === "scene" && !root.mode3d)
                            root.sceneTextEditRequested(handle.box.track, handle.box.clip,
                                                        eventPoint.scenePosition)
                    }
                }

                // "Name · n clips" over a selected layer's frame.
                TransformOverlayLayerChip {
                    visible: handle.isTransform && handle.selected
                    clipName: handle.box.name || ""
                    childCount: handle.box.childCount || 0
                }

                // Resize grips: 4 edges then 4 corners, the same frame the canvas
                // crop tool uses. `dx`/`dy` say which edges each grip moves
                // (-1 = left/top, +1 = right/bottom, 0 = stays put). The opposite
                // edge or corner is the anchor and does not move.
                Repeater {
                    // Dafin: not while the box is moved, so the guides read clearly (Filmora).
                    model: (handle.selected && !root.mode3d && !root.groupMode && !handle.moving
                            && !root.gameMoves(handle.box) && !root.posing)
                           ? [
                               { dx: -1, dy:  0, cursor: Qt.SizeHorCursor },
                               { dx:  1, dy:  0, cursor: Qt.SizeHorCursor },
                               { dx:  0, dy: -1, cursor: Qt.SizeVerCursor },
                               { dx:  0, dy:  1, cursor: Qt.SizeVerCursor },
                               { dx: -1, dy: -1, cursor: Qt.SizeFDiagCursor },
                               { dx:  1, dy:  1, cursor: Qt.SizeFDiagCursor },
                               { dx:  1, dy: -1, cursor: Qt.SizeBDiagCursor },
                               { dx: -1, dy:  1, cursor: Qt.SizeBDiagCursor }
                           ]
                           : []

                    delegate: TransformOverlayResizeGrip {
                        target: handle
                        overlay: root
                    }
                }

                TransformOverlaySizeReadout {
                    resizing: handle.resizing
                    rotating: handle.rotating
                    layoutRotation: handle.layoutRotation
                    layoutW: handle.layoutW
                    layoutH: handle.layoutH
                    spin: handle.rotation
                }

                // Rotation handle above the box (a 3D layer turns with the gizmo's rings instead)
                TransformOverlayRotateHandle {
                    target: handle
                    overlay: root
                }
            }
        }

        TransformOverlayGroupBox {
            id: groupBox
            visible: root.groupMode
            enabled: root.groupMode
            z: 890
            overlay: root
            boxes: root.groupBoxes
        }

        Rectangle {
            visible: root.marqueeActive && (root.marqueeRect.width > 2 || root.marqueeRect.height > 2)
            x: root.marqueeRect.x
            y: root.marqueeRect.y
            width: root.marqueeRect.width
            height: root.marqueeRect.height
            z: 890
            color: Qt.rgba(Theme.c.timelineMarqueeRect.background.r, Theme.c.timelineMarqueeRect.background.g, Theme.c.timelineMarqueeRect.background.b, 0.12)
            border.width: Theme.c.timelineMarqueeRect.borderWidth
            border.color: Theme.c.timelineMarqueeRect.border
        }

        // With a clip inside a transform layer selected: the layer's frame, dashed, and a chip that
        // selects it (Shift+G does the same). Alt+click is not used: Alt drags the window on Linux.
        Item {
            id: parentFrame
            anchors.fill: parent
            z: 880
            visible: root.parentFrameBox !== null && !root.interacting
            readonly property var quad: root.parentFrameBox ? (root.parentFrameBox.quad || []) : []
            readonly property real qsx: stage.width / Math.max(1, root.parentFrameBox ? root.parentFrameBox.canvasWidth : 1)
            readonly property real qsy: stage.height / Math.max(1, root.parentFrameBox ? root.parentFrameBox.canvasHeight : 1)
            function corner(i) {
                const q = parentFrame.quad[i]
                return q ? Qt.point(q.x * qsx, q.y * qsy) : Qt.point(0, 0)
            }

            TransformOverlayParentOutline {
                frame: parentFrame
            }

            TransformOverlayParentChip {
                frame: parentFrame
                layerName: root.parentFrameBox ? (root.parentFrameBox.name || "") : ""
            }
        }

        TransformGizmo {
            id: gizmo
            viewport: root.viewport
            anchors.fill: parent
            z: 950
            sx: stage.width / Math.max(1, root.gizmoBox ? root.gizmoBox.canvasWidth : 1)
            // Hidden while the box itself is dragged, which it would not follow.
            box: root.interacting && dragging === "" ? null : root.gizmoBox
            groupBoxes: root.group3dBoxes
            onDragStarted: {
                root.interacting = true
                // A group keeps its selection; picking one member would collapse it.
                if (box.kind !== "group")
                    EditorState.selectClip(box.track, box.clip)
            }
            onDragFinished: root.endInteraction()
        }

        // Alignment guides: every line the moved clip sits on (the canvas centre and edges, other
        // clips' edges and centres). Drawn once at root level so a guide spans the whole canvas,
        // not just the clip box, as in Filmora.
        Repeater {
            model: root.snapGuidesX
            delegate: TransformOverlaySnapGuide {
                required property var modelData
                alongX: true
                position: modelData
            }
        }
        Repeater {
            model: root.snapGuidesY
            delegate: TransformOverlaySnapGuide {
                required property var modelData
                alongX: false
                position: modelData
            }
        }

        // Dafin: equal spacing, as two dimension marks of the same length (the gaps on either
        // side of a clip centred between two others, or a gap repeated past a pair).
        Repeater {
            model: root.spacingMarks
            delegate: TransformOverlaySpacingMark {
                required property var modelData
                horizontal: modelData.h
                from: modelData.from
                to: modelData.to
                at: modelData.at
            }
        }
    }
}
