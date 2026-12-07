pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import Drift

// Dafin AI Fill "Mark area in preview". While the AI Fill card is open (TimelineAiFillCard), the
// preview shows where the animation should go: a box the main element stays inside and/or a point
// an arrow or callout aims at, both in canvas pixels (ShellBridge.aiFillTarget). The card's
// buttons arm a mode (ShellBridge.aiFillMarkMode): "area" — the next drag on the picture draws
// the box; "point" — the next click places the point. Esc (or a right click) leaves the mode and
// keeps what was there. Afterwards the box can be moved and resized, and the point dragged; the
// rest of the preview works as usual. The target is sent with the request and kept with the
// version it makes, so switching versions brings that version's target back.
Item {
    id: root

    // The canvas rect inside the viewport this overlay fills (PreviewViewport.canvas).
    property Item canvas

    readonly property bool shown: ShellBridge.aiFillCardOpen && !!canvas
    readonly property string mode: shown ? ShellBridge.aiFillMarkMode : ""
    readonly property var target: shown ? ShellBridge.aiFillTarget : null
    readonly property var area: target && target.area ? target.area : null
    readonly property var point: target && target.point ? target.point : null

    readonly property int projW: { void EditorState.tracksRevision; return Math.max(1, EditorState.projectFile.projectWidth()) }
    readonly property int projH: { void EditorState.tracksRevision; return Math.max(1, EditorState.projectFile.projectHeight()) }
    // Screen pixels per canvas pixel.
    readonly property real s: canvas ? Math.max(0.0001, canvas.width / projW) : 1
    readonly property real minSide: 8 // canvas pixels

    visible: shown && (mode !== "" || !!area || !!point)

    // ---- Canvas pixels <-> this item -------------------------------------------------------
    function canvasX(x) { return Math.max(0, Math.min(projW, (x - canvas.x) / s)) }
    function canvasY(y) { return Math.max(0, Math.min(projH, (y - canvas.y) / s)) }
    function screenX(cx) { return canvas.x + cx * s }
    function screenY(cy) { return canvas.y + cy * s }

    function setArea(x, y, w, h) {
        const t = ShellBridge.aiFillTarget
        ShellBridge.setAiFillTarget({ x: Math.round(x), y: Math.round(y), w: Math.round(w), h: Math.round(h) },
                                    t ? t.point : null)
    }
    function setPoint(x, y) {
        const t = ShellBridge.aiFillTarget
        ShellBridge.setAiFillTarget(t ? t.area : null, { x: Math.round(x), y: Math.round(y) })
    }

    // ---- Drawing a new box / placing the point ----------------------------------------------
    property bool drafting: false
    property real draftX0: 0
    property real draftY0: 0
    property real draftX1: 0
    property real draftY1: 0
    readonly property real draftX: Math.min(draftX0, draftX1)
    readonly property real draftY: Math.min(draftY0, draftY1)
    readonly property real draftW: Math.abs(draftX1 - draftX0)
    readonly property real draftH: Math.abs(draftY1 - draftY0)

    onModeChanged: drafting = false

    MouseArea {
        id: markArea
        anchors.fill: parent
        z: 10
        enabled: root.mode !== ""
        hoverEnabled: true
        preventStealing: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.CrossCursor
        onWheel: (wheel) => { wheel.accepted = false }
        onPressed: (mouse) => {
            if (mouse.button === Qt.RightButton) {
                ShellBridge.aiFillMarkMode = ""
                return
            }
            root.draftX0 = root.canvasX(mouse.x)
            root.draftY0 = root.canvasY(mouse.y)
            root.draftX1 = root.draftX0
            root.draftY1 = root.draftY0
            root.drafting = root.mode === "area"
        }
        onPositionChanged: (mouse) => {
            if (!root.drafting)
                return
            root.draftX1 = root.canvasX(mouse.x)
            root.draftY1 = root.canvasY(mouse.y)
        }
        onReleased: (mouse) => {
            if (mouse.button !== Qt.LeftButton)
                return
            if (root.mode === "point" || root.mode === "pick") {
                ShellBridge.aiFillPointRole = root.mode === "pick" ? "subject" : "arrow"
                root.setPoint(root.canvasX(mouse.x), root.canvasY(mouse.y))
                ShellBridge.aiFillMarkMode = ""
                return
            }
            if (!root.drafting)
                return
            root.drafting = false
            // A click (or a sliver) is not a box: stay in the mode so the drag can be tried again.
            if (root.draftW < root.minSide || root.draftH < root.minSide)
                return
            root.setArea(root.draftX, root.draftY, root.draftW, root.draftH)
            ShellBridge.aiFillMarkMode = ""
        }
        onCanceled: root.drafting = false
    }

    // ---- The box -------------------------------------------------------------------------
    Item {
        id: box
        readonly property bool live: root.drafting
        visible: live || !!root.area
        readonly property real cx: live ? root.draftX : (root.area ? root.area.x : 0)
        readonly property real cy: live ? root.draftY : (root.area ? root.area.y : 0)
        readonly property real cw: live ? root.draftW : (root.area ? root.area.w : 0)
        readonly property real ch: live ? root.draftH : (root.area ? root.area.h : 0)
        x: root.canvas ? root.screenX(cx) : 0
        y: root.canvas ? root.screenY(cy) : 0
        width: Math.max(1, cw * root.s)
        height: Math.max(1, ch * root.s)

        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.12)
        }
        // Dashed, moving outline, like the marked space on the timeline.
        Shape {
            anchors.fill: parent
            ShapePath {
                strokeColor: Theme.accent
                strokeWidth: 1.5
                fillColor: "transparent"
                strokeStyle: ShapePath.DashLine
                dashPattern: [4, 3]
                startX: 0.5; startY: 0.5
                PathLine { x: box.width - 0.5; y: 0.5 }
                PathLine { x: box.width - 0.5; y: box.height - 0.5 }
                PathLine { x: 0.5; y: box.height - 0.5 }
                PathLine { x: 0.5; y: 0.5 }
                NumberAnimation on dashOffset {
                    running: box.visible
                    loops: Animation.Infinite
                    from: 0
                    to: -14
                    duration: 900
                }
            }
        }
        // What it is, and its size in canvas pixels, on the top-left corner.
        Rectangle {
            x: 0
            y: box.y - height - 2 >= 0 ? -height - 2 : 2
            width: boxLabel.implicitWidth + Theme.spacingSm * 2
            height: boxLabel.implicitHeight + 4
            radius: Theme.radiusSm
            color: Theme.accent
            Text {
                id: boxLabel
                anchors.centerIn: parent
                color: Theme.accentForeground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
                text: qsTr("AI Fill area · %1×%2").arg(Math.round(box.cw)).arg(Math.round(box.ch))
            }
        }

        // Drag inside to move it (kept on the canvas).
        MouseArea {
            id: moveArea
            anchors.fill: parent
            enabled: root.mode === "" && !!root.area
            hoverEnabled: true
            preventStealing: true
            acceptedButtons: Qt.LeftButton
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.SizeAllCursor
            property real startX: 0
            property real startY: 0
            property var startArea: null
            onWheel: (wheel) => { wheel.accepted = false }
            onPressed: (mouse) => {
                const p = mapToItem(root, mouse.x, mouse.y)
                startX = p.x
                startY = p.y
                startArea = root.area
            }
            onPositionChanged: (mouse) => {
                if (!pressed || !startArea)
                    return
                const p = mapToItem(root, mouse.x, mouse.y)
                const nx = Math.max(0, Math.min(root.projW - startArea.w, startArea.x + (p.x - startX) / root.s))
                const ny = Math.max(0, Math.min(root.projH - startArea.h, startArea.y + (p.y - startY) / root.s))
                root.setArea(nx, ny, startArea.w, startArea.h)
            }
            onReleased: startArea = null
            onCanceled: startArea = null
        }

        // Corner grips: drag to resize, the opposite corner stays put.
        Repeater {
            model: root.mode === "" && !!root.area ? 4 : 0
            delegate: MouseArea {
                id: grip
                required property int index
                readonly property bool atRight: index === 1 || index === 2
                readonly property bool atBottom: index >= 2
                width: 14
                height: 14
                x: (atRight ? box.width : 0) - width / 2
                y: (atBottom ? box.height : 0) - height / 2
                hoverEnabled: true
                preventStealing: true
                acceptedButtons: Qt.LeftButton
                cursorShape: atRight === atBottom ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                property var startArea: null
                onWheel: (wheel) => { wheel.accepted = false }
                onPressed: startArea = root.area
                onPositionChanged: (mouse) => {
                    if (!pressed || !startArea)
                        return
                    const p = mapToItem(root, mouse.x, mouse.y)
                    const px = root.canvasX(p.x)
                    const py = root.canvasY(p.y)
                    // The fixed corner, then the dragged one kept at least minSide away from it.
                    const fx = atRight ? startArea.x : startArea.x + startArea.w
                    const fy = atBottom ? startArea.y : startArea.y + startArea.h
                    const mx = atRight ? Math.max(px, fx + root.minSide) : Math.min(px, fx - root.minSide)
                    const my = atBottom ? Math.max(py, fy + root.minSide) : Math.min(py, fy - root.minSide)
                    root.setArea(Math.min(fx, mx), Math.min(fy, my), Math.abs(mx - fx), Math.abs(my - fy))
                }
                onReleased: startArea = null
                onCanceled: startArea = null
                Rectangle {
                    anchors.centerIn: parent
                    width: 9
                    height: 9
                    radius: 2
                    color: Theme.panelBackground
                    border.color: Theme.accent
                    border.width: 1.5
                    opacity: grip.containsMouse || grip.pressed ? 1.0 : 0.85
                }
            }
        }
    }

    // ---- The point -----------------------------------------------------------------------
    Item {
        id: pointMark
        visible: !!root.point
        width: 26
        height: 26
        x: root.point && root.canvas ? root.screenX(root.point.x) - width / 2 : 0
        y: root.point && root.canvas ? root.screenY(root.point.y) - height / 2 : 0

        Rectangle {
            anchors.centerIn: parent
            width: 18
            height: 18
            radius: width / 2
            color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.18)
            border.color: Theme.accent
            border.width: 1.5
        }
        Rectangle { anchors.centerIn: parent; width: parent.width; height: 1.5; color: Theme.accent }
        Rectangle { anchors.centerIn: parent; width: 1.5; height: parent.height; color: Theme.accent }
        Rectangle {
            anchors.centerIn: parent
            width: 5
            height: 5
            radius: 2.5
            color: Theme.accentForeground
            border.color: Theme.accent
        }

        // Drag to move it.
        MouseArea {
            id: pointDrag
            anchors.fill: parent
            enabled: root.mode === ""
            hoverEnabled: true
            preventStealing: true
            acceptedButtons: Qt.LeftButton
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            onWheel: (wheel) => { wheel.accepted = false }
            onPositionChanged: (mouse) => {
                if (!pressed)
                    return
                const p = mapToItem(root, mouse.x, mouse.y)
                root.setPoint(root.canvasX(p.x), root.canvasY(p.y))
            }
        }
    }

    // ---- What to do now, while a mode is armed ---------------------------------------------
    Rectangle {
        visible: root.mode !== ""
        z: 11
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.spacingLg
        width: Math.min(parent.width - Theme.spacingLg * 2, hintLabel.implicitWidth + Theme.spacingLg * 2)
        height: hintLabel.height + Theme.spacingMd * 2
        radius: Theme.c.maskDrawOverlay.radius
        color: Theme.c.maskDrawOverlay.hintBackground

        Text {
            id: hintLabel
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width - Theme.spacingLg * 2)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: root.mode === "pick"
                  ? qsTr("AI Fill: click the face, person or object the request is about · Esc cancels")
                  : root.mode === "point"
                  ? qsTr("AI Fill: click the spot an arrow or callout should point at · Esc cancels")
                  : qsTr("AI Fill: drag a box where the animation should go · Esc cancels")
            color: Theme.c.maskDrawOverlay.hintForeground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }
}
