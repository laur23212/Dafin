import QtQuick
import QtQuick.Effects
import Drift

// Dafin: the pointer side of the AI selection tools, laid over MaskAiOverlay's clip frame (so
// positions are clip-frame pixels and preview zoom and the clip's transform carry everything).
//
// Object Selection ("object"), as Photoshop's: hovering tints the object under the pointer with
// what a click there would select; a click selects it, Shift+click adds, Ctrl+click takes away;
// dragging a rectangle selects the object inside it (SAM2's box prompt).
//
// Quick Selection ("quick"): a brush whose circle is the cursor, at its real size. Painting turns
// the stroke into SAM2 include points (Ctrl-drag: exclude points) one radius apart, and the
// selection follows the object's edges while the button is down. [ and ] change the size.
Item {
    id: input

    required property var overlay // MaskAiOverlay

    anchors.fill: parent

    readonly property string tool: EditorState.preview.maskingTool
    readonly property bool objectTool: tool === "object"
    readonly property bool quickTool: tool === "quick"
    readonly property bool usable: overlay.aiActive && !!overlay.editorState.inside
                                   && !EditorState.segmentation.running
                                   && !EditorState.segmentation.encoding
                                   && EditorState.segmentation.backendUsesPoints

    readonly property real fw: Math.max(1, width)
    readonly property real fh: Math.max(1, height)

    function modeOf(modifiers) {
        if (modifiers & Qt.ControlModifier)
            return "subtract"
        if (modifiers & Qt.ShiftModifier)
            return "add"
        return "new"
    }

    // ---- Object Selection: the pink hover tint -------------------------------------------------

    Image {
        id: hoverMask
        anchors.fill: parent
        source: EditorState.segmentation.hoverMaskUrl.replace("/hover?", "/hoverAlpha?")
        cache: false
        fillMode: Image.Stretch
        visible: false
        layer.enabled: true
    }

    MultiEffect {
        anchors.fill: parent
        source: hoverMask
        visible: input.objectTool && input.usable && !objectArea.boxDragging
                 && EditorState.segmentation.hoverMaskUrl !== ""
        colorization: 1.0
        colorizationColor: Theme.c.maskAiOverlay.hoverTint
        opacity: 0.5
    }

    // Hover requests go out at most every 40 ms, newest wins; the controller coalesces the rest
    // and drops answers that went stale on the way.
    property var hoverWanted: null
    Timer {
        id: hoverTimer
        interval: 40
        repeat: false
        onTriggered: {
            const h = input.hoverWanted
            if (h && input.objectTool && input.usable)
                EditorState.segmentation.hoverAt(h.x, h.y, h.mode)
        }
    }

    function requestHover(x, y, modifiers) {
        hoverWanted = { x: x / fw, y: y / fh, mode: modeOf(modifiers) }
        if (!hoverTimer.running)
            hoverTimer.start()
    }

    function stopHover() {
        hoverWanted = null
        hoverTimer.stop()
        EditorState.segmentation.clearHover()
    }

    onObjectToolChanged: if (!objectTool) stopHover()

    ToolCursor {
        target: objectArea
        shape: EditorState.segmentation.previewBusy ? "busy"
                                                    : (objectArea.subtractHeld ? "aiExclude" : "aiInclude")
    }

    MouseArea {
        id: objectArea
        anchors.fill: parent
        enabled: input.objectTool && input.usable
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        preventStealing: true

        property point pressAt: Qt.point(0, 0)
        property point dragAt: Qt.point(0, 0)
        property bool boxDragging: false
        property bool subtractHeld: false
        onWheel: (wheel) => { wheel.accepted = false }

        onPositionChanged: (mouse) => {
            subtractHeld = (mouse.modifiers & Qt.ControlModifier) !== 0
            if (pressed) {
                dragAt = Qt.point(mouse.x, mouse.y)
                if (!boxDragging && Math.hypot(mouse.x - pressAt.x, mouse.y - pressAt.y) > 6) {
                    boxDragging = true
                    input.stopHover()
                }
                return
            }
            input.requestHover(mouse.x, mouse.y, mouse.modifiers)
        }
        onExited: input.stopHover()
        onPressed: (mouse) => {
            pressAt = Qt.point(mouse.x, mouse.y)
            dragAt = pressAt
            boxDragging = false
        }
        onReleased: (mouse) => {
            const mode = input.modeOf(mouse.modifiers)
            if (boxDragging) {
                boxDragging = false
                EditorState.segmentation.boxSelect(pressAt.x / input.fw, pressAt.y / input.fh,
                                                   mouse.x / input.fw, mouse.y / input.fh, mode)
            } else {
                EditorState.segmentation.clickSelect(mouse.x / input.fw, mouse.y / input.fh, mode)
            }
            // What is under the pointer now, against the new selection.
            input.requestHover(mouse.x, mouse.y, mouse.modifiers)
        }
        onCanceled: boxDragging = false
    }

    // The rectangle being dragged: a dark line under a light one, so it reads on any picture.
    Rectangle {
        visible: objectArea.boxDragging
        x: Math.min(objectArea.pressAt.x, objectArea.dragAt.x)
        y: Math.min(objectArea.pressAt.y, objectArea.dragAt.y)
        width: Math.abs(objectArea.dragAt.x - objectArea.pressAt.x)
        height: Math.abs(objectArea.dragAt.y - objectArea.pressAt.y)
        color: "transparent"
        border.color: Qt.rgba(0, 0, 0, 0.6)
        border.width: 3
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            color: Qt.alpha(Theme.c.maskAiOverlay.hoverTint, 0.12)
            border.color: Theme.c.maskAiOverlay.hoverTint
            border.width: 1
        }
    }

    // ---- Quick Selection: a brush that grows the selection along the object --------------------

    readonly property real ringDiameter: EditorState.masking.selectionBrushSize * fw
    property point ringAt: Qt.point(0, 0)
    property var stroke: []
    property bool strokeSubtract: false

    function pushStroke() {
        if (stroke.length > 0)
            EditorState.segmentation.strokeSelect(stroke, EditorState.masking.selectionBrushSize, strokeSubtract)
    }

    // The live matte is asked for at most every 60 ms while painting; the controller decodes the
    // newest prompt once the running decode lets go.
    Timer {
        id: strokeTimer
        interval: 60
        repeat: false
        onTriggered: input.pushStroke()
    }

    focus: quickTool
    onQuickToolChanged: if (quickTool) forceActiveFocus()
    Keys.onPressed: (event) => {
        if (!input.quickTool)
            return
        if (event.key === Qt.Key_BracketLeft) {
            EditorState.masking.selectionBrushSize = EditorState.masking.selectionBrushSize / 1.25
            event.accepted = true
        } else if (event.key === Qt.Key_BracketRight) {
            EditorState.masking.selectionBrushSize = EditorState.masking.selectionBrushSize * 1.25
            event.accepted = true
        }
    }

    MouseArea {
        id: quickArea
        anchors.fill: parent
        enabled: input.quickTool && input.usable
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        preventStealing: true
        // The ring is the cursor, as the mask brush's.
        cursorShape: enabled ? Qt.BlankCursor : Qt.ArrowCursor
        // Ctrl under the pointer, so the ring shows the minus before painting starts.
        property bool subtractHover: false
        onWheel: (wheel) => { wheel.accepted = false }

        onPositionChanged: (mouse) => {
            input.ringAt = Qt.point(mouse.x, mouse.y)
            subtractHover = (mouse.modifiers & Qt.ControlModifier) !== 0
            if (!pressed)
                return
            const last = input.stroke[input.stroke.length - 1]
            const nx = mouse.x / input.fw
            const ny = mouse.y / input.fh
            // A new sample every couple of screen pixels is plenty; SelectionPrompt spaces the points.
            if (last && Math.hypot((nx - last.x) * input.fw, (ny - last.y) * input.fh) < 2)
                return
            input.stroke = input.stroke.concat([{ x: nx, y: ny }])
            if (!strokeTimer.running)
                strokeTimer.start()
        }
        onPressed: (mouse) => {
            input.forceActiveFocus()
            input.ringAt = Qt.point(mouse.x, mouse.y)
            input.strokeSubtract = (mouse.modifiers & Qt.ControlModifier) !== 0
            input.stroke = [{ x: mouse.x / input.fw, y: mouse.y / input.fh }]
            EditorState.segmentation.beginStroke()
            input.pushStroke()
        }
        function finish() {
            strokeTimer.stop()
            input.pushStroke()
            EditorState.segmentation.endStroke()
            input.stroke = []
        }
        onReleased: finish()
        onCanceled: finish()
    }

    // The ring: dark under light so it shows on any picture, a centre dot, a minus while taking away.
    Rectangle {
        id: ring
        visible: input.quickTool && (quickArea.containsMouse || quickArea.pressed) && input.usable
        width: input.ringDiameter
        height: width
        radius: width / 2
        x: input.ringAt.x - width / 2
        y: input.ringAt.y - height / 2
        color: "transparent"
        border.color: Qt.rgba(0, 0, 0, 0.55)
        border.width: Theme.c.maskBrushOverlay.borderWidth + 2

        readonly property bool subtracting: quickArea.pressed ? input.strokeSubtract : quickArea.subtractHover
        readonly property color ink: subtracting ? Theme.c.maskAiOverlay.exclude : Theme.c.maskBrushOverlay.cursor

        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: width / 2
            color: "transparent"
            border.color: ring.ink
            border.width: Theme.c.maskBrushOverlay.borderWidth
        }
        Rectangle {
            visible: !ring.subtracting
            anchors.centerIn: parent
            width: 3
            height: 3
            radius: 1.5
            color: ring.ink
            border.color: Qt.rgba(0, 0, 0, 0.55)
            border.width: 0.5
        }
        Rectangle {
            visible: ring.subtracting
            anchors.centerIn: parent
            width: Math.min(11, Math.max(5, ring.width * 0.4))
            height: 3
            color: ring.ink
            border.color: Qt.rgba(0, 0, 0, 0.55)
            border.width: 0.5
        }
    }

}
