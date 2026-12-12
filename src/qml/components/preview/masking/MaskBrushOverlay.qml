import QtQuick
import QtQuick.Shapes
import Drift

// Paints a raster matte on the target clip's frame. A stroke is collected by EditorState.masking
// (strokeBegin/Add/End) in clip-frame pixels, drawn live by BrushStrokeItem and committed on release
// as one undo step: left paints (or erases when the Paint/Erase toggle says so), right erases.
Item {
    id: root

    property bool interacting: false

    // Snapshot from PreviewController::maskingFrame(): the selection's frame, and whether it is under the
    // playhead. Nothing is placed or accepted while it is not.
    property var editorState: ({})
    readonly property bool hasFrame: !!editorState.hasFrame
    // The selection's mask target (MaskingController::maskTarget). Assigned, not bound, so it
    // refreshes on the same signals as editorState.
    property var target: ({ kind: "none" })
    readonly property bool clipTarget: target.kind === "clip"

    readonly property real canvasW: Math.max(1, editorState.canvasWidth || 1)
    readonly property real canvasH: Math.max(1, editorState.canvasHeight || 1)
    readonly property real sx: root.width / canvasW
    readonly property real sy: root.height / canvasH

    property bool strokeErase: false
    // A passive handler keeps reporting the pointer whatever the paint area grabs or loses, so the ring
    // cannot stay behind where a stroke ended.
    readonly property bool hovering: (brushHover.hovered || paintArea.pressed) && paintArea.enabled
    // Dafin: the ring is shown whenever the pointer is over the preview and a stroke could start.
    readonly property bool ringShown: (hovering || paintArea.containsMouse) && clipTarget && hasFrame
    // A touch stroke waits briefly (or for 6 px of movement) so the first finger of a pinch does not
    // leave a dab; this is where it started.
    property bool touchWaiting: false
    property bool touchStroke: false
    property point touchStart: Qt.point(0, 0)
    property point hoverPoint: Qt.point(0, 0)
    // Brush diameter in clip-frame pixels; the size is a fraction of the frame width.
    readonly property real brushDiameter: EditorState.masking.brushSize * clipFrame.width
    // Dafin: the ring is the tip, so a squashed or square tip shows as what it will stamp. A very
    // flat nib reads as a capsule rather than a true ellipse, which is close enough to aim with.
    readonly property real brushThickness: root.brushDiameter * EditorState.masking.brushRoundness
    readonly property bool squareTip: EditorState.masking.brushTip === "square"
    readonly property bool eraseNow: interacting ? strokeErase : EditorState.masking.brushErase
    // Shift-drag resizes the brush instead of painting.
    property bool resizing: false
    property real resizeStartX: 0
    property real resizeStartSize: 0
    property bool sizeLabelShown: false

    function refresh() {
        // Hidden: onVisibleChanged catches up when shown.
        if (!visible || interacting)
            return
        // Playhead ticks ~60 Hz; the frame and target are only needed when a stroke starts.
        if (EditorState.playing)
            return
        editorState = EditorState.preview.maskingFrame()
        target = EditorState.masking.maskTarget()
    }

    function beginStroke(p, erase, pressure) {
        const t = EditorState.masking.maskTarget()
        const id = t.kind === "clip" ? EditorState.masking.clipIdAt(t.track, t.clip) : ""
        if (id === "" || !EditorState.masking.strokeBegin(id, p.x, p.y, clipFrame.width, clipFrame.height,
                                                          erase, pressure))
            return false
        root.strokeErase = erase
        root.interacting = true
        return true
    }

    function endStroke() {
        root.touchWaiting = false
        touchDelay.stop()
        if (!root.interacting)
            return
        root.interacting = false
        EditorState.masking.strokeEnd()
    }

    function cancelStroke() {
        root.touchWaiting = false
        touchDelay.stop()
        root.resizing = false
        if (root.interacting)
            EditorState.masking.strokeCancel()
        root.interacting = false
    }

    onVisibleChanged: {
        if (visible)
            refresh()
        else
            EditorState.masking.clearStrokePreview()
    }
    Component.onCompleted: refresh()
    Component.onDestruction: {
        if (interacting)
            endStroke()
        ShellBridge.brushStrokeActive = false
        EditorState.masking.clearStrokePreview()
    }
    onInteractingChanged: ShellBridge.brushStrokeActive = interacting

    Timer {
        id: touchDelay
        interval: 60
        onTriggered: {
            if (root.touchWaiting) {
                root.touchWaiting = false
                root.beginStroke(root.touchStart, root.strokeErase, 1)
            }
        }
    }

    Timer {
        id: sizeLabelTimer
        interval: 800
        onTriggered: root.sizeLabelShown = false
    }

    Connections {
        target: EditorState.masking
        function onBrushSettingsChanged() {
            root.sizeLabelShown = true
            sizeLabelTimer.restart()
        }
    }

    Connections {
        target: EditorState
        function onTracksChanged() { root.refresh() }
        function onClipPropertiesPreviewed(trackIndex, clipIndex, keys) {
            for (const k of keys) {
                if (k.startsWith("mask.") || k === "x" || k === "y" || k === "width"
                        || k === "height" || k === "rotation" || k === "rotationX"
                        || k === "rotationY" || k === "z" || k === "perspective") {
                    root.refresh()
                    return
                }
            }
        }
        function onSelectionChanged() { root.refresh() }
        function onSelectedClipDataChanged() { root.refresh() }
        // A scrub moves the playhead per scroll event; catch up once when it ends.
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

    HoverHandler {
        id: brushHover
        onPointChanged: {
            if (!paintArea.pressed) {
                const p = clipFrame.mapFromItem(root, point.position.x, point.position.y)
                root.hoverPoint = Qt.point(p.x, p.y)
            }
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
        // A tilted clip frame goes through the clip's perspective instead of the flat spin.
        readonly property bool is3d: (root.editorState.rotationX || 0) !== 0
                                     || (root.editorState.rotationY || 0) !== 0
                                     || (root.editorState.z || 0) !== 0
                                     || root.editorState.anchorX !== undefined || root.editorState.anchorY !== undefined
        // Moved by a transform layer: composed through that parent as well, flat or not.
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

        Repeater {
            model: EditorState.masking.pendingStrokeCount

            delegate: BrushStrokeItem {
                required property int index
                anchors.fill: parent
                masking: EditorState.masking
                strokeIndex: index
                color: erase ? Theme.c.maskBrushOverlay.eraseStroke : Theme.c.maskBrushOverlay.stroke
                opacity: strokeOpacity
                layer.enabled: true
                layer.samples: 4
            }
        }

        BrushStrokeItem {
            anchors.fill: parent
            masking: EditorState.masking
            strokeIndex: -1
            color: erase ? Theme.c.maskBrushOverlay.eraseStroke : Theme.c.maskBrushOverlay.stroke
            opacity: strokeOpacity
            layer.enabled: true
            layer.samples: 4
        }

        // Dafin: the circle IS the cursor (the system pointer is hidden over the preview, as in
        // Photoshop), drawn at the dab's real size on screen: it is laid out in the clip's frame,
        // so preview zoom and the clip's scale carry it. A dark ring under a light one keeps it
        // visible on bright and dark pictures; the inner one marks where the falloff starts.
        Rectangle {
            id: brushRing
            visible: root.ringShown
            width: root.brushDiameter
            height: Math.max(1, root.brushThickness)
            radius: root.squareTip ? 0 : Math.min(width, height) / 2
            rotation: EditorState.masking.brushAngle
            transformOrigin: Item.Center
            x: root.hoverPoint.x - width / 2
            y: root.hoverPoint.y - height / 2
            color: "transparent"
            border.color: Qt.rgba(0, 0, 0, 0.55)
            border.width: Theme.c.maskBrushOverlay.borderWidth + 2

            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                radius: root.squareTip ? 0 : Math.min(width, height) / 2
                color: "transparent"
                border.color: root.eraseNow ? Theme.c.maskBrushOverlay.eraseStroke : Theme.c.maskBrushOverlay.cursor
                border.width: Theme.c.maskBrushOverlay.borderWidth
            }

            // The centre: a dot, or a small cross when the brush is too small to see as a circle.
            Rectangle {
                visible: brushRing.width >= 10 && brushRing.height >= 10
                anchors.centerIn: parent
                width: 3
                height: 3
                radius: 1.5
                color: root.eraseNow ? Theme.c.maskBrushOverlay.eraseStroke : Theme.c.maskBrushOverlay.cursor
                border.color: Qt.rgba(0, 0, 0, 0.55)
                border.width: 0.5
            }
            Item {
                visible: brushRing.width < 10 || brushRing.height < 10
                anchors.centerIn: parent
                width: 13
                height: 13
                Rectangle { anchors.centerIn: parent; width: 13; height: 3; color: Qt.rgba(0, 0, 0, 0.55) }
                Rectangle { anchors.centerIn: parent; width: 3; height: 13; color: Qt.rgba(0, 0, 0, 0.55) }
                Rectangle { anchors.centerIn: parent; width: 11; height: 1; color: Theme.c.maskBrushOverlay.cursor }
                Rectangle { anchors.centerIn: parent; width: 1; height: 11; color: Theme.c.maskBrushOverlay.cursor }
            }

            Text {
                visible: root.eraseNow
                anchors.centerIn: parent
                text: "−"
                color: Theme.c.maskBrushOverlay.eraseStroke
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
                font.bold: true
            }

            Text {
                visible: root.sizeLabelShown
                anchors.left: parent.right
                anchors.leftMargin: Theme.spacingXs
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("%1 %").arg((EditorState.masking.brushSize * 100).toFixed(1))
                color: Theme.c.maskBrushOverlay.cursor
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }
        }

        Rectangle {
            visible: root.ringShown && width >= 6 && height >= 4
            width: root.brushDiameter * EditorState.masking.brushHardness
            height: Math.max(1, root.brushThickness * EditorState.masking.brushHardness)
            rotation: EditorState.masking.brushAngle
            transformOrigin: Item.Center
            radius: root.squareTip ? 0 : Math.min(width, height) / 2
            x: root.hoverPoint.x - width / 2
            y: root.hoverPoint.y - height / 2
            color: "transparent"
            border.color: Qt.alpha(Theme.c.maskBrushOverlay.cursorInner, 0.5)
            border.width: Theme.c.maskBrushOverlay.borderWidth
        }
    }

    // Fills the whole overlay rather than the clip frame, so a stroke can start outside the frame
    // and the cursor ring survives the pointer leaving it mid-stroke. Positions are mapped into
    // clip-frame pixels, the frame mask coordinates are normalized to.
    MouseArea {
        id: paintArea
        anchors.fill: parent
        enabled: root.clipTarget && root.hasFrame
        hoverEnabled: true
        // Dafin: the ring is the cursor; the system pointer would sit on top of it and hide the centre.
        cursorShape: enabled ? Qt.BlankCursor : Qt.ArrowCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        // A touch stroke can be taken over by the viewport's pinch.
        preventStealing: !root.touchStroke
        onWheel: (wheel) => { wheel.accepted = false }

        // Only a pen reports pressure; a mouse or finger paints at full size.
        PointHandler {
            id: penHandler
            acceptedDevices: PointerDevice.Stylus | PointerDevice.Airbrush
            target: null
        }

        function pressure() {
            return penHandler.active ? penHandler.point.pressure : 1
        }

        onPositionChanged: (mouse) => {
            const p = clipFrame.mapFromItem(paintArea, mouse.x, mouse.y)
            root.hoverPoint = Qt.point(p.x, p.y)
            if (root.resizing) {
                const size = root.resizeStartSize + (p.x - root.resizeStartX) / Math.max(1, clipFrame.width)
                EditorState.masking.brushSize = Math.max(0.002, Math.min(0.5, size))
                return
            }
            if (root.touchWaiting) {
                if (Math.hypot(p.x - root.touchStart.x, p.y - root.touchStart.y) < 6)
                    return
                root.touchWaiting = false
                touchDelay.stop()
                if (!root.beginStroke(root.touchStart, root.strokeErase, 1))
                    return
            }
            if (root.interacting)
                EditorState.masking.strokeAdd(p.x, p.y, pressure())
        }
        onPressed: (mouse) => {
            const p = clipFrame.mapFromItem(paintArea, mouse.x, mouse.y)
            if (mouse.button === Qt.LeftButton && (mouse.modifiers & Qt.ShiftModifier)) {
                root.resizing = true
                root.resizeStartX = p.x
                root.resizeStartSize = EditorState.masking.brushSize
                return
            }
            const erase = mouse.button === Qt.RightButton || EditorState.masking.brushErase
            root.touchStroke = !penHandler.active && mouse.source !== Qt.MouseEventNotSynthesized
            if (root.touchStroke) {
                root.strokeErase = erase
                root.touchStart = Qt.point(p.x, p.y)
                root.touchWaiting = true
                touchDelay.restart()
                return
            }
            root.beginStroke(Qt.point(p.x, p.y), erase, pressure())
        }
        onReleased: {
            if (root.resizing) {
                root.resizing = false
                return
            }
            if (root.touchWaiting) {
                root.touchWaiting = false
                touchDelay.stop()
                if (!root.beginStroke(root.touchStart, root.strokeErase, 1))
                    return
            }
            root.endStroke()
            Qt.callLater(root.refresh)
        }
        onCanceled: root.cancelStroke()
    }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.spacingLg
        width: hintText.width + Theme.spacingLg * 2
        height: hintText.height + Theme.spacingMd * 2
        radius: Theme.c.maskDrawOverlay.radius
        color: Theme.c.maskDrawOverlay.hintBackground

        Text {
            id: hintText
            anchors.centerIn: parent
            text: !root.clipTarget
                  ? qsTr("Select a video or image clip to paint a mask")
                  : root.editorState.inside
                    ? (EditorState.masking.brushErase
                       ? qsTr("Eraser: drag over what to discard · %1 back to the brush · [ ] or Shift-drag to resize · Ctrl+scroll to zoom").arg(EditorState.shortcutFor("maskingBrushToggleErase"))
                       : qsTr("Paint to add · Right-drag or %1 to erase · [ ] or Shift-drag to resize · Ctrl+scroll to zoom").arg(EditorState.shortcutFor("maskingBrushToggleErase")))
                    : qsTr("Move the playhead over the selected clip")
            color: Theme.c.maskDrawOverlay.hintForeground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }
}
