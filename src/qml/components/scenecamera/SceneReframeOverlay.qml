pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import Drift

// Dafin: the preview tool for a Scene Title's camera, in two modes (docs/scene-camera-ui.md).
//
// Reframe: drag something and the camera follows it, so it stays under the pointer at its own depth
// (a near thing needs a smaller camera move than a far one; that is the spec's formula, in core). The
// wheel zooms. Camera: the crosshair is what the camera looks at (drag to pan), the ring rolls the
// horizon, and the handle at the bottom moves the camera closer or farther (dolly).
//
// Always drawn: the safe-frame rectangle (what the camera sees now), the look-at crosshair, the camera's
// path and ghosts of its first and last frame. A drag shows its result live as a ghost and is committed
// on release as ONE undo step. Moving at a time other than the start, or on a camera that already has
// keys, makes keyframes; the red "Recording" line in the toolbar says so. Esc cancels a drag.
Item {
    id: root

    property bool cameraMode: false
    readonly property bool interacting: area.pressed || ringDrag.active || lookDrag.active || dollyDrag.active

    SceneContext { id: ctx }

    readonly property real sx: width / ctx.canvasW
    function pt(p) { return Qt.point(p.x * sx, p.y * sx) }
    function poly(region) {
        const pts = (region || []).map(p => root.pt(p))
        if (pts.length) pts.push(pts[0])
        return pts
    }

    readonly property var region: { void ctx.rev; return ctx.ask("visibleRegion", { t: ctx.t }) || [] }
    readonly property var lane: { void ctx.rev; return ctx.ask("cameraLane", ({})) || ({}) }
    readonly property var path: { void ctx.rev; return ctx.ask("cameraPath", { t0: 0, t1: ctx.duration }) || ({ points: [] }) }
    readonly property var startRegion: lane.times && lane.times.length > 1 ? (ctx.ask("visibleRegion", { t: lane.times[0] }) || []) : []
    readonly property var endRegion: lane.times && lane.times.length > 1 ? (ctx.ask("visibleRegion", { t: lane.times[lane.times.length - 1] }) || []) : []
    readonly property var cam: ctx.camera
    function v3(name) { return Array.isArray(cam[name]) ? cam[name] : (cam[name] && Array.isArray(cam[name].value) ? cam[name].value : [0, 0, 0]) }
    function num(name, fb) { const v = cam[name]; return typeof v === "number" ? v : (v && typeof v.value === "number" ? v.value : fb) }

    // ---- what is under the pointer ----
    function applyH(h, x, y) {
        const w = h[6] * x + h[7] * y + h[8]
        return Qt.point((h[0] * x + h[1] * y + h[2]) / w, (h[3] * x + h[4] * y + h[5]) / w)
    }
    function inside(poly4, p) {
        let c = false
        for (let i = 0, j = poly4.length - 1; i < poly4.length; j = i++) {
            if ((poly4[i].y > p.y) !== (poly4[j].y > p.y)
                    && p.x < (poly4[j].x - poly4[i].x) * (p.y - poly4[i].y) / (poly4[j].y - poly4[i].y) + poly4[i].x)
                c = !c
        }
        return c
    }
    // The actor whose picture covers the design point `p` (the topmost one), with its on-screen corners and
    // rest centre; null when nothing does (then the bottom actor is used, so dragging empty space still works).
    function subjectAt(p) {
        const boxes = ctx.ask("actorBoxes", ({})) || ({})
        const d = ctx.ask("describe", { t: ctx.t }) || ({})
        const hs = (d.matrices && d.matrices.length) ? d.matrices[0].actors || ({}) : ({})
        const rows = (ctx.ask("layerRows", { t: ctx.t }) || []).filter(r => r.kind === "actor" && r.indent === 0 && !r.hidden && boxes[r.id])
        let found = null
        for (const r of rows) {
            const b = boxes[r.id]
            const h = hs[r.id] && hs[r.id].H
            if (!h) continue
            const quad = [[b[0], b[1]], [b[0] + b[2], b[1]], [b[0] + b[2], b[1] + b[3]], [b[0], b[1] + b[3]]].map(c => root.applyH(h, c[0], c[1]))
            if (root.inside(quad, p))
                found = { id: r.id, quad: quad, center: Qt.point(b[0] + b[2] / 2, b[1] + b[3] / 2) }
        }
        if (!found && rows.length) {
            const r = rows[0], b = boxes[r.id], h = hs[r.id] && hs[r.id].H
            if (h) found = { id: r.id, quad: [[b[0], b[1]], [b[0] + b[2], b[1]], [b[0] + b[2], b[1] + b[3]], [b[0], b[1] + b[3]]].map(c => root.applyH(h, c[0], c[1])), center: Qt.point(b[0] + b[2] / 2, b[1] + b[3] / 2) }
        }
        return found
    }

    // ---- the drag in progress (Reframe) ----
    property var grab: null          // { id, quad, center, from }
    property point drag: Qt.point(0, 0) // design px
    property string note: ""
    function cancel() { grab = null; drag = Qt.point(0, 0); note = ""; wheelTimer.stop(); wheelFactor = 1 }

    // ---- always-drawn overlays ----
    Shape {
        anchors.fill: parent
        ShapePath { // where the camera was looking at the start / will look at the end
            strokeColor: Qt.rgba(1, 1, 1, 0.45); strokeWidth: 1; strokeStyle: ShapePath.DashLine; fillColor: "transparent"
            PathPolyline { path: root.poly(root.startRegion) }
        }
        ShapePath {
            strokeColor: Qt.rgba(1, 1, 1, 0.45); strokeWidth: 1; strokeStyle: ShapePath.DashLine; fillColor: "transparent"
            PathPolyline { path: root.poly(root.endRegion) }
        }
        ShapePath { // the camera's path on the picture plane
            strokeColor: Theme.accent; strokeWidth: 2; fillColor: "transparent"
            PathPolyline { path: (root.path.points || []).map(p => root.pt(p)) }
        }
        ShapePath { // the safe frame: what the camera sees now
            strokeColor: Theme.accent; strokeWidth: 2; strokeStyle: ShapePath.DashLine; fillColor: "transparent"
            PathPolyline { path: root.poly(root.region) }
        }
        ShapePath { // the dragged subject, where it will be
            strokeColor: Theme.constructive; strokeWidth: 2; fillColor: Qt.rgba(Theme.constructive.r, Theme.constructive.g, Theme.constructive.b, 0.15)
            PathPolyline {
                path: root.grab ? root.grab.quad.concat([root.grab.quad[0]]).map(p => root.pt(Qt.point(p.x + root.drag.x, p.y + root.drag.y))) : []
            }
        }
    }

    // The look-at crosshair (the picture's centre, where the camera aims).
    Item {
        id: cross
        x: root.width / 2 - 10 + root.lookShift.x
        y: root.height / 2 - 10 + root.lookShift.y
        width: 20; height: 20
        Rectangle { anchors.centerIn: parent; width: 20; height: 2; color: Theme.accent }
        Rectangle { anchors.centerIn: parent; width: 2; height: 20; color: Theme.accent }
        Rectangle { anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: "transparent"; border.width: 2; border.color: Theme.accent }
        DragHandler {
            id: lookDrag
            enabled: root.cameraMode && ctx.hasCamera
            target: null
            cursorShape: Qt.SizeAllCursor
            onActiveChanged: {
                if (active) { root.lookStart = Qt.point(root.width / 2, root.height / 2) }
                else {
                    const dx = root.lookShift.x / root.sx, dy = root.lookShift.y / root.sx
                    root.lookShift = Qt.point(0, 0)
                    // Looking right means the anchor moves right; the picture slides the other way.
                    const a = root.v3("anchorWorld")
                    ctx.run("set_camera_keyframe", { property: "anchorWorld", t: ctx.t, value: [a[0] + dx, a[1] + dy, a[2]], key: ctx.keying })
                }
            }
            onTranslationChanged: if (active) root.lookShift = Qt.point(translation.x, translation.y)
        }
        ThemedToolTip { visible: lookHover.hovered && root.cameraMode; text: qsTr("What the camera looks at. Drag to pan.") }
        HoverHandler { id: lookHover }
    }
    property point lookShift: Qt.point(0, 0)
    property point lookStart: Qt.point(0, 0)

    // The roll ring (Camera mode): drag the knob round the circle.
    Item {
        visible: root.cameraMode && ctx.hasCamera
        anchors.centerIn: parent
        width: Math.min(root.width, root.height) * 0.84
        height: width
        Rectangle { anchors.fill: parent; radius: width / 2; color: "transparent"; border.width: 1; border.color: Qt.rgba(1, 1, 1, 0.4) }
        Rectangle {
            id: knob
            readonly property real angle: (root.rollLive !== null ? root.rollLive : root.v3("rotationDeg")[2]) * Math.PI / 180
            width: 16; height: 16; radius: 8
            color: Theme.accent
            x: parent.width / 2 + Math.sin(angle) * parent.width / 2 - 8
            y: parent.height / 2 - Math.cos(angle) * parent.width / 2 - 8
            DragHandler {
                id: ringDrag
                target: null
                cursorShape: Qt.PointingHandCursor
                onCentroidChanged: {
                    if (!active) return
                    const p = knob.parent.mapFromItem(knob, centroid.position.x, centroid.position.y)
                    root.rollLive = Math.round(Math.atan2(p.x - knob.parent.width / 2, -(p.y - knob.parent.height / 2)) * 1800 / Math.PI) / 10
                }
                onActiveChanged: {
                    if (active || root.rollLive === null) return
                    const r = root.v3("rotationDeg"), live = root.rollLive
                    root.rollLive = null
                    ctx.run("set_camera_keyframe", { property: "rotationDeg", t: ctx.t, value: [r[0], r[1], live], key: ctx.keying })
                }
            }
            ThemedToolTip { visible: ringHover.hovered; text: qsTr("Roll the horizon. Drag round the ring.") }
            HoverHandler { id: ringHover }
        }
    }
    property var rollLive: null

    // The dolly handle (Camera mode): drag up to move the camera closer, down to move it back.
    Rectangle {
        id: dolly
        visible: root.cameraMode && ctx.hasCamera
        width: 28; height: 28; radius: 14
        x: root.width / 2 - 14
        y: root.height - 44 + root.dollyShift
        color: Theme.panelBackground
        border.width: 2
        border.color: Theme.accent
        IconGlyph { anchors.centerIn: parent; glyph: Theme.icons.video; iconSize: 14 }
        DragHandler {
            id: dollyDrag
            target: null
            yAxis.enabled: true
            xAxis.enabled: false
            cursorShape: Qt.SizeVerCursor
            onTranslationChanged: if (active) root.dollyShift = translation.y
            onActiveChanged: {
                if (active) return
                const dy = root.dollyShift / root.sx   // design px, up is negative
                root.dollyShift = 0
                const p = root.v3("position")
                // Up (negative dy) moves the camera closer: z (negative, away from the picture) grows towards 0.
                const z = Math.min(-10, p[2] - dy * 2)
                ctx.run("set_camera_keyframe", { property: "position", t: ctx.t, value: [p[0], p[1], z], key: ctx.keying })
            }
        }
        ThemedToolTip { visible: dollyHover.hovered; text: qsTr("Dolly: drag up to move the camera closer, down to move it back. Near things change more than far ones.") }
        HoverHandler { id: dollyHover }
    }
    property real dollyShift: 0

    // ---- Reframe: drag a subject, wheel to zoom ----
    MouseArea {
        id: area
        anchors.fill: parent
        enabled: !root.cameraMode && ctx.hasCamera
        hoverEnabled: true
        cursorShape: root.grab ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        property point pressAt
        onPressed: mouse => {
            pressAt = Qt.point(mouse.x / root.sx, mouse.y / root.sx)
            root.grab = root.subjectAt(pressAt)
            root.drag = Qt.point(0, 0)
            root.note = root.grab ? qsTr("Dragging %1: the camera follows it.").arg(root.grab.id) : qsTr("Nothing here to drag.")
            root.forceActiveFocus()
        }
        onPositionChanged: mouse => {
            if (pressed && root.grab) root.drag = Qt.point(mouse.x / root.sx - pressAt.x, mouse.y / root.sx - pressAt.y)
        }
        onReleased: {
            const g = root.grab, d = root.drag
            root.grab = null
            root.drag = Qt.point(0, 0)
            if (g && (Math.abs(d.x) > 0.5 || Math.abs(d.y) > 0.5))
                ctx.run("reframe_camera", { subject: g.id, center_x: g.center.x, center_y: g.center.y, dx: d.x, dy: d.y, t: ctx.t, key: ctx.keying })
            root.note = ""
        }
        onCanceled: root.cancel()
        onWheel: wheel => {
            // Scroll up zooms in. Several notches in a row become one undo step.
            root.wheelFactor *= Math.pow(1.0015, wheel.angleDelta.y)
            wheelTimer.restart()
            wheel.accepted = true
        }
    }
    property real wheelFactor: 1
    Timer {
        id: wheelTimer
        interval: 300
        onTriggered: {
            const f = root.wheelFactor
            root.wheelFactor = 1
            if (Math.abs(f - 1) > 1e-6)
                ctx.run("set_camera_keyframe", { property: "zoom", t: ctx.t, value: Math.max(0.1, Math.min(20, root.num("zoom", 1) * f)), key: ctx.keying })
        }
    }
    Keys.onEscapePressed: root.cancel()
    focus: true

    // The camera's own sentence about its move, and the drag's note, at the bottom of the picture.
    Rectangle {
        visible: ctx.hasCamera && label.text.length > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 8
        width: label.implicitWidth + 16
        height: label.implicitHeight + 8
        radius: Theme.radiusSm
        color: Theme.panelBackground
        ThemedLabel {
            id: label
            anchors.centerIn: parent
            tone: "default"
            text: root.note.length ? root.note : (root.path.text || "")
        }
    }
    ThemedLabel {
        anchors.centerIn: parent
        visible: !ctx.hasCamera
        tone: "default"
        text: qsTr("Add a camera first (Add Camera in the toolbar).")
    }
}
