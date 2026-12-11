import QtQuick
import QtQuick.Shapes
import Drift

// Dafin: the Pen tool for masks, as in Photoshop. A click places a corner point; a click held and
// dragged pulls out the point's handles and makes a smooth curve (Ctrl while dragging moves only the
// outgoing handle, for a sharp turn). Clicking the first point, Enter or a double-click closes the
// shape into one Freeform mask with curves (MaskingController::addPenMask); Backspace or a right-click
// takes the last point back, Esc cancels. Points live in clip-frame pixels while drawing and are
// normalized to the frame on commit, like the Polygon tool's.
Item {
    id: root

    property bool interacting: false

    // Snapshot from PreviewController::maskingFrame(), and the selection's mask target, refreshed on
    // the same signals as the other mask overlays.
    property var editorState: ({})
    readonly property bool hasFrame: !!editorState.hasFrame
    property var target: ({ kind: "none" })
    readonly property bool active: EditorState.preview.maskingTool === "pen" && target.kind !== "none"

    readonly property real canvasW: Math.max(1, editorState.canvasWidth || 1)
    readonly property real canvasH: Math.max(1, editorState.canvasHeight || 1)
    readonly property real sx: root.width / canvasW
    readonly property real sy: root.height / canvasH

    // The draft: anchors [{x, y}] and, per anchor, its handles as offsets {ix, iy, ox, oy}, all in
    // clip-frame pixels.
    property var penPoints: []
    property var handles: []
    property point hover: Qt.point(0, 0)
    property bool hoverShown: false
    // The anchor whose handles the held button is pulling, or -1.
    property int dragIndex: -1
    property point pressPoint: Qt.point(0, 0)
    property bool pulled: false
    property bool closing: false
    readonly property int count: penPoints.length
    readonly property bool hoverNearFirst: count >= 2 && hoverShown && near(hover, penPoints[0], 8)

    function near(a, b, px) {
        return Math.hypot(a.x - b.x, a.y - b.y) <= px
    }

    function refresh() {
        if (!visible || interacting)
            return
        if (EditorState.playing)
            return
        editorState = EditorState.preview.maskingFrame()
        target = EditorState.masking.maskTarget()
    }

    function curved() {
        for (const h of handles) {
            if (h.ix !== 0 || h.iy !== 0 || h.ox !== 0 || h.oy !== 0)
                return true
        }
        return false
    }
    readonly property bool canClose: count >= 3 || (count >= 2 && curved())

    // An SVG path through the draft. Each edge is the cubic through the out-handle of its start
    // and the in-handle of its end, which is how the rasterizer draws the committed mask.
    function edge(i, j) {
        const a = penPoints[i], b = penPoints[j], ha = handles[i], hb = handles[j]
        return " C " + (a.x + ha.ox) + " " + (a.y + ha.oy) + " " + (b.x + hb.ix) + " " + (b.y + hb.iy)
               + " " + b.x + " " + b.y
    }
    function draftPath(closed) {
        if (count === 0)
            return ""
        let d = "M " + penPoints[0].x + " " + penPoints[0].y
        for (let i = 0; i + 1 < count; ++i)
            d += edge(i, i + 1)
        if (closed && count >= 2)
            d += edge(count - 1, 0) + " Z"
        return d
    }
    // The next edge, from the last anchor to the pointer (or the first anchor when closing).
    function rubberPath() {
        if (count === 0 || !hoverShown || dragIndex >= 0)
            return ""
        const a = penPoints[count - 1], ha = handles[count - 1]
        const end = hoverNearFirst ? penPoints[0] : hover
        const endIn = hoverNearFirst ? handles[0] : ({ ix: 0, iy: 0 })
        return "M " + a.x + " " + a.y + " C " + (a.x + ha.ox) + " " + (a.y + ha.oy) + " "
               + (end.x + endIn.ix) + " " + (end.y + endIn.iy) + " " + end.x + " " + end.y
    }

    // Shift keeps the new point on a multiple of 45° from the previous one, measured in canvas pixels.
    function constrained(p, modifiers) {
        if (!(modifiers & Qt.ShiftModifier) || count === 0)
            return p
        const last = penPoints[count - 1]
        const dx = (p.x - last.x) / root.sx
        const dy = (p.y - last.y) / root.sy
        const len = Math.hypot(dx, dy)
        const step = Math.PI / 4
        const angle = Math.round(Math.atan2(dy, dx) / step) * step
        return Qt.point(last.x + Math.cos(angle) * len * root.sx, last.y + Math.sin(angle) * len * root.sy)
    }

    function press(p, modifiers) {
        pressPoint = p
        pulled = false
        if (count >= 2 && near(p, penPoints[0], 8)) {
            // Closing: a drag from here still shapes the first point's curve.
            closing = true
            dragIndex = 0
            interacting = true
            return
        }
        const q = constrained(p, modifiers)
        penPoints = penPoints.concat([{ x: q.x, y: q.y }])
        handles = handles.concat([{ ix: 0, iy: 0, ox: 0, oy: 0 }])
        dragIndex = count - 1
        interacting = true
    }

    function pull(p, modifiers) {
        if (dragIndex < 0)
            return
        if (!pulled && Math.hypot(p.x - pressPoint.x, p.y - pressPoint.y) < 3)
            return
        pulled = true
        const a = penPoints[dragIndex]
        const next = handles.slice()
        const h = Object.assign({}, next[dragIndex])
        // Pulling the first point while closing sets the handle that arrives at it, as in Photoshop.
        const dx = p.x - a.x, dy = p.y - a.y
        if (closing) {
            h.ix = -dx
            h.iy = -dy
            if (!(modifiers & Qt.ControlModifier)) {
                h.ox = dx
                h.oy = dy
            }
        } else {
            h.ox = dx
            h.oy = dy
            if (!(modifiers & Qt.ControlModifier)) {
                h.ix = -dx
                h.iy = -dy
            }
        }
        next[dragIndex] = h
        handles = next
    }

    function release() {
        const wasClosing = closing
        dragIndex = -1
        closing = false
        interacting = false
        if (wasClosing)
            finish()
    }

    function undoLast() {
        if (count === 0)
            return
        penPoints = penPoints.slice(0, count - 1)
        handles = handles.slice(0, handles.length - 1)
    }

    function cancel() {
        penPoints = []
        handles = []
        dragIndex = -1
        closing = false
        interacting = false
    }

    function finish() {
        if (!canClose)
            return
        const t = EditorState.masking.maskTarget()
        if (t.kind === "none")
            return
        const fw = Math.max(1, clipFrame.width)
        const fh = Math.max(1, clipFrame.height)
        const pts = []
        const hs = []
        for (let i = 0; i < count; ++i) {
            pts.push({ x: penPoints[i].x / fw, y: penPoints[i].y / fh })
            hs.push({ x: handles[i].ix / fw, y: handles[i].iy / fh })
            hs.push({ x: handles[i].ox / fw, y: handles[i].oy / fh })
        }
        EditorState.masking.addPenMask(t.track, t.clip, pts, hs)
        cancel()
        // Back to select, so the new mask's points and handles can be edited.
        EditorState.preview.maskingTool = ""
    }

    onVisibleChanged: if (visible) refresh()
    Component.onCompleted: refresh()
    Component.onDestruction: ShellBridge.pendingPolygonPoints = 0
    onCountChanged: ShellBridge.pendingPolygonPoints = count

    // Escape from the Masking panel's shortcut handler, which runs before this item sees the key.
    Connections {
        target: ShellBridge
        function onMaskingCancelRequested() { root.cancel() }
    }

    focus: root.active
    onActiveChanged: {
        if (active)
            forceActiveFocus()
        else
            cancel()
    }

    Keys.onPressed: (event) => {
        switch (event.key) {
        case Qt.Key_Return:
        case Qt.Key_Enter:
            root.finish()
            event.accepted = true
            break
        case Qt.Key_Escape:
            if (root.count === 0)
                return
            root.cancel()
            event.accepted = true
            break
        case Qt.Key_Backspace:
        case Qt.Key_Delete:
            root.undoLast()
            event.accepted = true
            break
        }
    }

    Connections {
        target: EditorState
        function onTracksChanged() { root.refresh() }
        function onSelectionChanged() { root.refresh() }
        function onSelectedClipDataChanged() { root.refresh() }
        function onPlayheadSecondsChanged() {
            if (!EditorState.scrubbing)
                root.refresh()
        }
        function onScrubbingChanged() {
            if (!EditorState.scrubbing)
                root.refresh()
        }
        function onPlayingChanged() {
            if (!EditorState.playing)
                root.refresh()
        }
    }

    // The clip's destination rect on the canvas, rotated with it, as MaskOverlay places it.
    Item {
        id: clipFrame
        visible: root.hasFrame
        x: (root.editorState.x || 0) * root.sx
        y: (root.editorState.y || 0) * root.sy
        width: Math.max(1, (root.editorState.width || root.canvasW) * root.sx)
        height: Math.max(1, (root.editorState.height || root.canvasH) * root.sy)
        transformOrigin: Item.Center
        readonly property bool is3d: (root.editorState.rotationX || 0) !== 0
                                     || (root.editorState.rotationY || 0) !== 0
                                     || (root.editorState.z || 0) !== 0
                                     || root.editorState.anchorX !== undefined || root.editorState.anchorY !== undefined
        readonly property bool hasParent: root.editorState.parentActive === true
        rotation: is3d || hasParent ? 0 : (root.editorState.rotation || 0)
        transform: Matrix4x4 {
            matrix: clipFrame.is3d || clipFrame.hasParent
                    ? EditorState.preview.clipPoseMatrix(root.editorState, root.editorState.x || 0,
                                                        root.editorState.y || 0,
                                                        root.editorState.width || root.canvasW,
                                                        root.editorState.height || root.canvasH,
                                                        root.editorState.rotation || 0,
                                                        root.sx, root.sy)
                    : Qt.matrix4x4()
        }

        MaskOverlayClipBounds { }

        // The shape so far: a dark line under a light one, so it reads on any picture.
        Shape {
            anchors.fill: parent
            visible: root.active && root.count >= 2
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Qt.rgba(0, 0, 0, 0.6)
                strokeWidth: Theme.c.maskDrawOverlay.borderWidth + 2
                fillColor: "transparent"
                PathSvg { path: root.draftPath(false) }
            }
            ShapePath {
                strokeColor: Theme.c.maskDrawOverlay.stroke
                strokeWidth: Theme.c.maskDrawOverlay.borderWidth
                fillColor: Qt.alpha(Theme.c.maskDrawOverlay.fill, 0.12)
                PathSvg { path: root.draftPath(false) }
            }
        }

        // The edge the next click would make.
        Shape {
            anchors.fill: parent
            visible: root.active && root.count > 0 && root.hoverShown && root.dragIndex < 0
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Theme.c.maskDrawOverlay.stroke
                strokeWidth: Theme.c.maskDrawOverlay.borderWidth
                strokeStyle: ShapePath.DashLine
                dashPattern: [4, 3]
                fillColor: "transparent"
                PathSvg { path: root.rubberPath() }
            }
        }

        // Handles: a line from each curved point to its two handle knobs.
        Repeater {
            model: root.active ? root.count : 0

            delegate: Item {
                id: handleItem
                required property int index
                readonly property var a: root.penPoints[index] || ({ x: 0, y: 0 })
                readonly property var h: root.handles[index] || ({ ix: 0, iy: 0, ox: 0, oy: 0 })
                readonly property bool shown: h.ix !== 0 || h.iy !== 0 || h.ox !== 0 || h.oy !== 0
                anchors.fill: parent
                visible: shown

                Shape {
                    anchors.fill: parent
                    ShapePath {
                        strokeColor: Theme.c.maskDrawOverlay.stroke
                        strokeWidth: 1
                        fillColor: "transparent"
                        startX: handleItem.a.x + handleItem.h.ix
                        startY: handleItem.a.y + handleItem.h.iy
                        PathLine { x: handleItem.a.x; y: handleItem.a.y }
                        PathLine { x: handleItem.a.x + handleItem.h.ox; y: handleItem.a.y + handleItem.h.oy }
                    }
                }
                Repeater {
                    model: [{ dx: handleItem.h.ix, dy: handleItem.h.iy }, { dx: handleItem.h.ox, dy: handleItem.h.oy }]
                    delegate: Rectangle {
                        required property var modelData
                        width: 7
                        height: 7
                        radius: 3.5
                        x: handleItem.a.x + modelData.dx - width / 2
                        y: handleItem.a.y + modelData.dy - height / 2
                        color: Theme.c.maskDrawOverlay.hintBackground
                        border.color: Theme.c.maskDrawOverlay.stroke
                        border.width: 1
                    }
                }
            }
        }

        // The points; the first one grows and turns to the close colour when a click would close.
        Repeater {
            model: root.active ? root.count : 0

            delegate: Rectangle {
                required property int index
                readonly property var a: root.penPoints[index] || ({ x: 0, y: 0 })
                readonly property bool closingHint: index === 0 && root.hoverNearFirst
                readonly property real side: index === 0 ? 11 : 8
                x: a.x - side / 2
                y: a.y - side / 2
                width: side
                height: side
                color: closingHint ? Theme.c.maskDrawOverlay.closeHint
                                   : (index === root.count - 1 ? Theme.c.maskDrawOverlay.stroke
                                                               : Theme.c.maskDrawOverlay.hintBackground)
                border.color: Theme.c.maskDrawOverlay.stroke
                border.width: Theme.c.maskDrawOverlay.borderWidth
            }
        }
    }

    ToolCursor {
        target: penArea
        shape: root.hoverNearFirst ? "penClose" : "pen"
    }

    // Input on the whole overlay, so a shape can start off the clip; positions are mapped into
    // clip-frame pixels.
    MouseArea {
        id: penArea
        anchors.fill: parent
        enabled: root.active && root.hasFrame
        hoverEnabled: true
        preventStealing: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onWheel: (wheel) => { wheel.accepted = false }

        onEntered: root.hoverShown = true
        onExited: root.hoverShown = false
        onPositionChanged: (mouse) => {
            const p = clipFrame.mapFromItem(penArea, mouse.x, mouse.y)
            root.hoverShown = true
            if (root.dragIndex >= 0 && (mouse.buttons & Qt.LeftButton))
                root.pull(Qt.point(p.x, p.y), mouse.modifiers)
            else
                root.hover = root.constrained(Qt.point(p.x, p.y), mouse.modifiers)
        }
        onPressed: (mouse) => {
            root.forceActiveFocus()
            if (mouse.button === Qt.RightButton) {
                root.undoLast()
                return
            }
            const p = clipFrame.mapFromItem(penArea, mouse.x, mouse.y)
            root.press(Qt.point(p.x, p.y), mouse.modifiers)
        }
        onReleased: (mouse) => {
            if (mouse.button === Qt.LeftButton)
                root.release()
        }
        onCanceled: {
            root.dragIndex = -1
            root.closing = false
            root.interacting = false
        }
        // The double-click's second press added a point at the same spot; take it back and close.
        onDoubleClicked: (mouse) => {
            if (mouse.button !== Qt.LeftButton)
                return
            if (root.count >= 2 && root.near(root.penPoints[root.count - 1], root.penPoints[root.count - 2], 4))
                root.undoLast()
            root.finish()
        }
    }

    Rectangle {
        visible: root.target.kind === "none" || !root.editorState.inside
        anchors.centerIn: parent
        width: noTargetText.width + Theme.spacingLg * 2
        height: noTargetText.height + Theme.spacingMd * 2
        radius: Theme.c.maskDrawOverlay.radius
        color: Theme.c.maskDrawOverlay.hintBackground

        Text {
            id: noTargetText
            anchors.centerIn: parent
            text: root.target.kind === "none"
                  ? qsTr("Select a clip on the timeline to draw a mask")
                  : qsTr("Move the playhead over the selected clip")
            color: Theme.c.maskDrawOverlay.hintForeground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }

    Rectangle {
        visible: root.active && root.editorState.inside
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.spacingLg
        width: penHintText.width + Theme.spacingLg * 2
        height: penHintText.height + Theme.spacingMd * 2
        radius: Theme.c.maskDrawOverlay.radius
        color: Theme.c.maskDrawOverlay.hintBackground

        Text {
            id: penHintText
            anchors.centerIn: parent
            text: root.count === 0
                  ? qsTr("Pen: click for a corner, click and drag for a curve")
                  : qsTr("%n points · Drag for curves (Ctrl: one side) · Click the first point or Enter to close · Backspace to undo · Esc to cancel", "", root.count)
            color: Theme.c.maskDrawOverlay.hintForeground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }
}
