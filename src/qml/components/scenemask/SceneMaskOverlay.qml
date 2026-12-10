pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import Drift

// Dafin: the preview tools for the masks of a Scene Title layer (docs/scene-mask-ui.md).
//
// Draw (Rectangle, Ellipse, Pen): drag a shape out on the picture, or draw a freehand line. A rectangle or
// ellipse can be dragged from its centre (Alt) or kept square / round (Shift). A freehand line is simplified
// into a path of at most 512 points and closes itself. The new mask becomes the selected one and the tool
// switches to Edit, so its handles are right there.
//
// Edit: the selected mask's outline, the edge it really cuts at (when it is grown or shrunk), and the
// feather as a dotted outline that many pixels outside the edge. Drag a point of a path to move it,
// double-click an edge to add a point, Delete removes the selected point. Drag inside the shape to move
// all of it. Drag the round handle on the right to soften the edge: outward is softer.
// A change made at another time than the start, or on a mask that already has keys, makes a keyframe (the
// toolbar says "Recording"). A drag shows its result live and is committed on release as ONE undo step.
// Esc cancels a drag.
Item {
    id: root

    readonly property string tool: EditorState.preview.sceneTool
    readonly property bool drawing: tool === "maskRect" || tool === "maskEllipse" || tool === "maskPath"
    readonly property bool interacting: drawArea.pressed || featherDrag.active || bodyDrag.active || root.pointGrab >= 0

    SceneContext { id: ctx }

    readonly property real sx: width / ctx.canvasW
    function pt(a) { return Qt.point(a[0] * sx, a[1] * sx) }
    function poly(points, close) {
        const out = (points || []).map(a => root.pt(a))
        if (close && out.length) out.push(out[0])
        return out
    }

    // ---- which layer and which mask ----
    readonly property var layers: {
        void ctx.rev
        return (ctx.ask("layerRows", { t: ctx.t }) || []).filter(r => r.kind === "actor" && r.indent === 0)
    }
    readonly property string actor: {
        const picked = EditorState.preview.sceneMaskActor
        if (picked && layers.some(l => l.id === picked)) return picked
        return layers.length ? layers[0].id : ""
    }
    readonly property var masks: { void ctx.rev; return actor ? (ctx.ask("maskRows", { actor: actor, t: ctx.t }) || []) : [] }
    readonly property string maskId: {
        const picked = EditorState.preview.sceneMaskId
        if (picked && masks.some(m => m.id === picked)) return picked
        return masks.length ? masks[0].id : ""
    }
    readonly property var gizmo: {
        void ctx.rev
        if (!actor || !maskId) return null
        const g = ctx.ask("maskGizmo", { actor: actor, mask: maskId, t: ctx.t })
        return g && g.ok ? g : null
    }

    // ---- the layer's own homography (a camera or parent moves the layer; mask points live in its own space) ----
    readonly property var layerH: {
        void ctx.rev
        const d = ctx.ask("describe", { t: ctx.t }) || ({})
        const row = d.matrices && d.matrices.length ? (d.matrices[0].actors || ({}))[actor] : null
        return row && row.H ? row.H : [1, 0, 0, 0, 1, 0, 0, 0, 1]
    }
    function through(h, x, y) {
        const w = h[6] * x + h[7] * y + h[8]
        return [(h[0] * x + h[1] * y + h[2]) / w, (h[3] * x + h[4] * y + h[5]) / w]
    }
    function inverse(h) {
        const a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7], i = h[8]
        const det = a * (e * i - f * hh) - b * (d * i - f * g) + c * (d * hh - e * g)
        if (Math.abs(det) < 1e-12) return [1, 0, 0, 0, 1, 0, 0, 0, 1]
        return [(e * i - f * hh) / det, (c * hh - b * i) / det, (b * f - c * e) / det,
                (f * g - d * i) / det, (a * i - c * g) / det, (c * d - a * f) / det,
                (d * hh - e * g) / det, (b * g - a * hh) / det, (a * e - b * d) / det]
    }
    // Pointer (item px) -> the layer's own design px, and back.
    function toLayer(p) { const q = through(inverse(layerH), p.x / sx, p.y / sx); return [q[0], q[1]] }
    function toScreen(a) { return through(layerH, a[0], a[1]) }
    function screenPoly(points, close) { return poly((points || []).map(a => root.toScreen(a)), close) }

    // ---- gestures in progress ----
    property var ghost: null          // { shape, a: [x, y], b: [x, y], alt, shift } while a shape is dragged out
    property var stroke: []           // freehand points, layer px
    property int pointGrab: -1        // path point being dragged
    property var pointLive: null      // [x, y] of that point now
    property real featherLive: -1     // feather while its handle is dragged
    property var bodyDelta: [0, 0]    // layer px moved so far
    property int selectedPoint: -1
    function cancel() { ghost = null; stroke = []; pointGrab = -1; pointLive = null; featherLive = -1; bodyDelta = [0, 0] }
    focus: true
    Keys.onEscapePressed: cancel()
    Keys.onDeletePressed: {
        if (gizmo && selectedPoint >= 0 && ctx.run("edit_scene_mask_point", { actor: actor, mask: maskId, op: "delete", index: selectedPoint }))
            selectedPoint = -1
    }

    function committed(ok) {
        if (ok && ctx.lastInfo.mask) {
            EditorState.preview.sceneMaskActor = actor
            EditorState.preview.sceneMaskId = ctx.lastInfo.mask
            EditorState.preview.sceneTool = "maskEdit"
        }
        cancel()
    }

    // ---- Draw ----
    MouseArea {
        id: drawArea
        anchors.fill: parent
        enabled: root.drawing && root.actor !== ""
        visible: enabled
        hoverEnabled: true
        cursorShape: Qt.CrossCursor
        acceptedButtons: Qt.LeftButton
        onPressed: mouse => {
            const a = root.toLayer(Qt.point(mouse.x, mouse.y))
            if (root.tool === "maskPath") root.stroke = [a]
            else root.ghost = { shape: root.tool === "maskEllipse" ? "ellipse" : "rect", a: a, b: a, alt: false, shift: false }
        }
        onPositionChanged: mouse => {
            if (!pressed) return
            const b = root.toLayer(Qt.point(mouse.x, mouse.y))
            if (root.tool === "maskPath") root.stroke = root.stroke.concat([b])
            else if (root.ghost) root.ghost = { shape: root.ghost.shape, a: root.ghost.a, b: b,
                                                alt: !!(mouse.modifiers & Qt.AltModifier), shift: !!(mouse.modifiers & Qt.ShiftModifier) }
        }
        onReleased: {
            if (root.tool === "maskPath") {
                if (root.stroke.length >= 3)
                    root.committed(ctx.run("add_scene_mask", { actor: root.actor, shape: "path", stroke: root.stroke }))
                else root.cancel()
            } else if (root.ghost) {
                const g = root.ghost
                root.committed(ctx.run("add_scene_mask", { actor: root.actor, shape: g.shape, drag: [g.a[0], g.a[1], g.b[0], g.b[1]],
                                                           from_center: g.alt, square: g.shift }))
            }
        }
    }
    // What is being drawn: a dashed outline.
    Shape {
        anchors.fill: parent
        visible: root.ghost !== null || root.stroke.length > 1
        ShapePath {
            strokeColor: Theme.accent; strokeWidth: 2; strokeStyle: ShapePath.DashLine; fillColor: Qt.rgba(1, 1, 1, 0.08)
            PathPolyline {
                path: {
                    if (root.stroke.length > 1) return root.screenPoly(root.stroke, true)
                    const g = root.ghost
                    if (!g) return []
                    let x0 = g.a[0], y0 = g.a[1], x1 = g.b[0], y1 = g.b[1]
                    if (g.shift) { const s = Math.max(Math.abs(x1 - x0), Math.abs(y1 - y0)); x1 = x0 + (x1 < x0 ? -s : s); y1 = y0 + (y1 < y0 ? -s : s) }
                    if (g.alt) { x0 = 2 * g.a[0] - x1; y0 = 2 * g.a[1] - y1 }
                    const lx = Math.min(x0, x1), rx = Math.max(x0, x1), ty = Math.min(y0, y1), by = Math.max(y0, y1)
                    if (g.shape === "ellipse") {
                        const pts = []
                        for (let i = 0; i < 64; ++i) { const a = i * Math.PI / 32; pts.push([(lx + rx) / 2 + (rx - lx) / 2 * Math.cos(a), (ty + by) / 2 + (by - ty) / 2 * Math.sin(a)]) }
                        return root.screenPoly(pts, true)
                    }
                    return root.screenPoly([[lx, ty], [rx, ty], [rx, by], [lx, by]], true)
                }
            }
        }
    }
    ThemedLabel {
        x: Theme.spacingLg; y: root.height - height - Theme.spacingLg
        visible: root.drawing && root.layers.length === 0
        text: qsTr("There is nothing to mask yet. Add a layer to this title first.")
    }
    ThemedLabel {
        x: Theme.spacingLg; y: root.height - height - Theme.spacingLg
        visible: root.drawing && root.layers.length > 0 && root.ghost === null && root.stroke.length === 0
        text: root.tool === "maskPath" ? qsTr("Draw around what should stay visible. Release to close the shape.")
                                       : qsTr("Drag to draw. Hold Alt to draw from the centre, Shift to keep it square.")
    }

    // ---- Edit ----
    readonly property real featherPx: featherLive >= 0 ? featherLive : (gizmo ? gizmo.feather : 0)
    Shape {
        anchors.fill: parent
        visible: root.tool === "maskEdit" && root.gizmo !== null
        ShapePath { // what the mask cuts at after growing or shrinking
            strokeColor: Qt.rgba(1, 1, 1, 0.8); strokeWidth: 1; fillColor: "transparent"
            PathPolyline { path: root.gizmo ? root.screenPoly(root.gizmo.edge, true) : [] }
        }
        ShapePath { // the shape you drew
            strokeColor: Theme.accent; strokeWidth: 2; fillColor: "transparent"
            PathPolyline { path: root.gizmo ? root.screenPoly(root.gizmo.outline, true) : [] }
        }
        ShapePath { // the feather: a dotted outline that far outside the edge
            strokeColor: Theme.accent; strokeWidth: 2; strokeStyle: ShapePath.DashLine; dashPattern: [1, 3]; capStyle: ShapePath.RoundCap
            fillColor: "transparent"
            PathPolyline { path: root.gizmo ? root.screenPoly(root.gizmo.featherOutline, true) : [] }
        }
    }
    // Drag inside the shape to move all of it.
    MouseArea {
        id: body
        anchors.fill: parent
        enabled: root.tool === "maskEdit" && root.gizmo !== null
        visible: enabled
        acceptedButtons: Qt.NoButton
        hoverEnabled: true
        cursorShape: Qt.SizeAllCursor
        onDoubleClicked: mouse => {
            // A point on the nearest edge of a path.
            if (!root.gizmo || root.gizmo.geometry.shape !== "path") return
            const p = root.toLayer(Qt.point(mouse.x, mouse.y)), pts = root.gizmo.geometry.points
            let best = 0, bestD = 1e18
            for (let i = 0; i < pts.length; ++i) {
                const a = pts[i], b = pts[(i + 1) % pts.length]
                const dx = b[0] - a[0], dy = b[1] - a[1], l2 = dx * dx + dy * dy || 1
                const u = Math.max(0, Math.min(1, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / l2))
                const d = Math.hypot(p[0] - (a[0] + u * dx), p[1] - (a[1] + u * dy))
                if (d < bestD) { bestD = d; best = i }
            }
            ctx.run("edit_scene_mask_point", { actor: root.actor, mask: root.maskId, op: "insert", index: best, x: p[0], y: p[1] })
        }
    }
    DragHandler {
        id: bodyDrag
        enabled: root.tool === "maskEdit" && root.gizmo !== null && root.pointGrab < 0
        target: null
        onActiveChanged: {
            if (!active) {
                const d = root.bodyDelta
                if (root.gizmo && (d[0] !== 0 || d[1] !== 0)) root.moveShape(d)
                root.bodyDelta = [0, 0]
            }
        }
        onTranslationChanged: root.bodyDelta = [translation.x / root.sx, translation.y / root.sx]
    }
    function moveShape(d) {
        const g = gizmo.geometry
        const key = ctx.keying
        if (g.shape === "rect")
            ctx.run("set_scene_mask", { actor: actor, mask: maskId, property: "box", value: [g.box[0] + d[0], g.box[1] + d[1], g.box[2] + d[0], g.box[3] + d[1]], t: ctx.t, key: key })
        else if (g.shape === "ellipse")
            ctx.run("set_scene_mask", { actor: actor, mask: maskId, property: "center", value: [g.center[0] + d[0], g.center[1] + d[1]], t: ctx.t, key: key })
        else
            ctx.run("set_scene_mask", { actor: actor, mask: maskId, property: "points", value: g.points.map(p => [p[0] + d[0], p[1] + d[1]]), t: ctx.t, key: key })
    }

    // Points of a path.
    Repeater {
        model: root.tool === "maskEdit" && root.gizmo && root.gizmo.geometry.shape === "path" ? root.gizmo.geometry.points.length : 0
        delegate: Rectangle {
            id: dot
            required property int index
            readonly property var live: root.pointGrab === index && root.pointLive ? root.pointLive : root.gizmo.geometry.points[index]
            readonly property point s: root.pt(root.toScreen(live))
            x: s.x - width / 2; y: s.y - height / 2
            width: 12; height: 12; radius: 2
            color: root.selectedPoint === index ? Theme.accent : "white"
            border.width: 2; border.color: Theme.accent
            DragHandler {
                target: null
                onActiveChanged: {
                    if (active) { root.pointGrab = dot.index; root.selectedPoint = dot.index; root.pointLive = root.gizmo.geometry.points[dot.index] }
                    else {
                        const p = root.pointLive
                        root.pointGrab = -1; root.pointLive = null
                        if (p) ctx.run("edit_scene_mask_point", { actor: root.actor, mask: root.maskId, op: "move", index: dot.index, x: p[0], y: p[1], t: ctx.t, key: ctx.keying })
                    }
                }
                onCentroidChanged: if (active) root.pointLive = root.toLayer(Qt.point(dot.x + dot.width / 2 + centroid.position.x - centroid.pressPosition.x,
                                                                                       dot.y + dot.height / 2 + centroid.position.y - centroid.pressPosition.y))
            }
            HoverHandler { id: dotHover }
            ThemedToolTip { visible: dotHover.hovered; text: qsTr("Drag to move this point. Double-click an edge to add one; Delete removes the selected point.") }
        }
    }

    // The feather handle: drag outward to soften the edge. It sits on the right of the edge, feather px away.
    Rectangle {
        id: featherHandle
        visible: root.tool === "maskEdit" && root.gizmo !== null
        readonly property var h: {
            if (!root.gizmo) return null
            for (const x of root.gizmo.handles) if (x.kind === "feather") return x
            return null
        }
        readonly property point s: h ? root.pt(root.toScreen([h.edgeX + root.featherPx, h.y])) : Qt.point(0, 0)
        x: s.x - width / 2; y: s.y - height / 2
        width: 14; height: 14; radius: 7
        color: Theme.panelBackground; border.width: 2; border.color: Theme.accent
        DragHandler {
            id: featherDrag
            target: null
            property real startFeather: 0
            onActiveChanged: {
                if (active) { startFeather = root.gizmo.feather; root.featherLive = startFeather }
                else {
                    const f = root.featherLive
                    root.featherLive = -1
                    if (f >= 0) ctx.run("set_scene_mask", { actor: root.actor, mask: root.maskId, property: "feather", value: f, t: ctx.t, key: ctx.keying })
                }
            }
            onTranslationChanged: if (active) root.featherLive = ctx.ask("featherFromDrag", { start: startFeather, drag: translation.x / root.sx })
        }
        HoverHandler { id: fh }
        ThemedToolTip {
            visible: fh.hovered
            text: qsTr("Drag to soften the edge. The dotted line shows how far the softness reaches. %1 px").arg(Math.round(root.featherPx * 10) / 10)
        }
    }
}
