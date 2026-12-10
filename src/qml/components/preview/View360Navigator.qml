import QtQuick
import Drift

// Dafin: the 360° navigator (docs/pilot-keyframe-camera.md, "Looking around 360° video"). It shows
// itself in the preview's corner whenever there is 360° content at the playhead (a 360° or 180°
// project, or a 360° clip in a flat one); the picture itself stays an ordinary picture to edit on.
//   The map is the whole picture unrolled, front in the middle, with the view as a box: click or
//     drag on it to look there. The dots are the titles and clips; click one to face it.
//   The pad turns the view the way its knob is pushed, faster the further it goes.
//   The arrows turn 15° a click (hold to keep turning); the slider and its buttons zoom.
//   Front faces forward again; the fold button tucks it away to a small "360°" button.
// On the picture: drag empty picture to look (dragging a title still moves it), middle-drag looks
// from anywhere, the wheel zooms (TransformOverlay and Preview2DMode).
// What a look means is the controller's (view360.kind): your own view in a 360° project (never
// saved), the camera's turn in a flat project (one undo step a gesture), the Pilot's camera.
Item {
    id: nav

    // The picture, whose bottom-right corner this sits in.
    property Item canvas
    // The Pilot's deck is up: sit at the top right, clear of its controls along the bottom.
    property bool raised: false

    readonly property var v: EditorState.preview.view360
    readonly property bool available: !!v.available
    readonly property int span: v.span === 180 ? 180 : 360
    // A small preview starts folded; the "360°" button opens it anyway.
    readonly property bool compact: canvasRect.width < 440 || canvasRect.height < 300
    property bool folded: false
    property bool opened: false
    readonly property bool panelShown: !folded && (!compact || opened)
    // Looked once this session: the hint gives way to what a look does here.
    property bool learned: false
    property var markers: []
    property string hoverName: ""

    readonly property rect canvasRect: {
        void nav.width
        void nav.height
        if (!canvas)
            return Qt.rect(0, 0, width, height)
        void canvas.x
        void canvas.y
        void canvas.width
        void canvas.height
        return canvas.mapToItem(nav, 0, 0, canvas.width, canvas.height)
    }
    // The visible part of the picture (zoomed in, the canvas runs past the viewport).
    readonly property rect shownRect: {
        const x0 = Math.max(0, canvasRect.x)
        const y0 = Math.max(0, canvasRect.y)
        const x1 = Math.min(width, canvasRect.x + canvasRect.width)
        const y1 = Math.min(height, canvasRect.y + canvasRect.height)
        return Qt.rect(x0, y0, Math.max(0, x1 - x0), Math.max(0, y1 - y0))
    }

    function headingText(name) {
        switch (name) {
        case "right": return qsTr("Right")
        case "behind": return qsTr("Behind")
        case "left": return qsTr("Left")
        default: return qsTr("Front")
        }
    }
    function refreshMarkers() {
        markers = nav.available ? EditorState.preview.view360Markers() : []
    }
    // Started, never restarted: during playback the changes come every frame, and a restart each
    // time would hold the dots still until it stopped.
    function scheduleMarkers() {
        if (!markerTimer.running)
            markerTimer.start()
    }

    visible: available

    onVChanged: {
        if (v.moved)
            learned = true
        scheduleMarkers()
    }
    onAvailableChanged: refreshMarkers()
    Component.onCompleted: refreshMarkers()
    // The dots move with the playhead and with edits; at most eight refreshes a second.
    Timer {
        id: markerTimer
        interval: 120
        onTriggered: nav.refreshMarkers()
    }
    Connections {
        target: EditorState
        function onTracksChanged() { nav.scheduleMarkers() }
        function onSelectionChanged() { nav.scheduleMarkers() }
    }

    component NavText: Text {
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
        color: Theme.c.preview3DFlyHint.foreground
    }
    // Small buttons that never take the keyboard: while the Pilot flies, its keys stay with it.
    component NavButton: IconButton {
        buttonSize: 22
        iconSize: 14
        focusPolicy: Qt.NoFocus
    }
    // An arrow: turns a step a click and keeps turning while held.
    component Turn: NavButton {
        property real right: 0
        property real up: 0
        autoRepeat: true
        autoRepeatDelay: 350
        autoRepeatInterval: 110
        enabled: EditorState.preview.view360.lookLocked !== true && EditorState.preview.view360.canLook !== false
        onClicked: EditorState.preview.view360Look(right, up)
        onReleased: EditorState.preview.view360GestureEnd()
    }

    // ---- Folded: one small button ---------------------------------------------------------------
    Rectangle {
        id: foldedButton
        visible: !nav.panelShown
        width: foldedRow.implicitWidth + Theme.spacingMd * 2
        height: Theme.controlHeightSm
        x: nav.shownRect.x + nav.shownRect.width - width - Theme.spacingMd
        y: nav.raised ? nav.shownRect.y + Theme.spacingMd + 64
                      : nav.shownRect.y + nav.shownRect.height - height - Theme.spacingMd
        radius: height / 2
        color: Theme.c.preview3DFlyHint.background
        border.width: Theme.c.preview3DFlyHint.borderWidth
        border.color: foldedArea.containsMouse ? Theme.accent : Theme.c.preview3DFlyHint.border
        Row {
            id: foldedRow
            anchors.centerIn: parent
            spacing: Theme.spacingSm
            // The compass needle: where the view looks, as seen from above.
            Item {
                width: 14
                height: 14
                anchors.verticalCenter: parent.verticalCenter
                rotation: Number(nav.v.yaw || 0)
                Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: 0; width: 2; height: 7; radius: 1; color: Theme.accent }
                Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: 7; width: 2; height: 7; radius: 1; color: Theme.c.preview3DFlyHint.foreground; opacity: 0.5 }
            }
            NavText {
                anchors.verticalCenter: parent.verticalCenter
                font.weight: Font.Medium
                text: nav.span === 180 ? qsTr("180°") : qsTr("360°")
            }
        }
        MouseArea {
            id: foldedArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: { nav.folded = false; nav.opened = true }
        }
        ThemedToolTip {
            visible: foldedArea.containsMouse
            text: qsTr("Look around: open the 360° navigator. You can also drag the picture, middle-drag anywhere, and zoom with the wheel")
        }
    }

    // ---- The panel ------------------------------------------------------------------------------
    Rectangle {
        id: panel
        objectName: "view360Navigator"
        visible: nav.panelShown
        readonly property real inner: 220
        width: inner + Theme.spacingMd * 2
        height: body.implicitHeight + Theme.spacingMd * 2
        x: nav.shownRect.x + nav.shownRect.width - width - Theme.spacingMd
        y: nav.raised ? nav.shownRect.y + Theme.spacingMd + 64
                      : nav.shownRect.y + nav.shownRect.height - height - Theme.spacingMd
        radius: Theme.c.preview3DFlyHint.radius
        color: Theme.c.preview3DFlyHint.background
        border.width: Theme.c.preview3DFlyHint.borderWidth
        border.color: Theme.c.preview3DFlyHint.border

        // Presses on the panel stay on the panel (never a marquee or a deselect underneath).
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => {
                if (wheel.angleDelta.y !== 0)
                    EditorState.preview.view360Zoom(wheel.angleDelta.y / 120)
                wheel.accepted = true
            }
        }

        Column {
            id: body
            x: Theme.spacingMd
            y: Theme.spacingMd
            width: panel.inner
            spacing: Theme.spacingSm

            // Header: where the view looks, Front, fold.
            Item {
                width: parent.width
                height: 22
                NavText {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: headerButtons.left
                    anchors.rightMargin: Theme.spacingSm
                    elide: Text.ElideRight
                    font.pixelSize: Theme.fontSizeSm
                    font.weight: Font.Medium
                    text: nav.hoverName.length > 0
                          ? nav.hoverName
                          : qsTr("%1 · %2 · %3°").arg(nav.span === 180 ? qsTr("180°") : qsTr("360°"))
                                                   .arg(nav.headingText(nav.v.heading))
                                                   .arg(Math.round(Number(nav.v.fov || 0)))
                }
                Row {
                    id: headerButtons
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    NavButton {
                        objectName: "view360FrontButton"
                        glyph: "locate-fixed"
                        tooltip: nav.v.kind === "view" ? qsTr("Front: face forward, level, as the camera sees it")
                                                       : qsTr("Front: face forward, level")
                        onClicked: { EditorState.preview.view360Reset(); EditorState.preview.view360GestureEnd() }
                    }
                    NavButton {
                        glyph: "minimize"
                        tooltip: qsTr("Fold the navigator away (dragging the picture still looks around)")
                        onClicked: { nav.folded = true; nav.opened = false }
                    }
                }
            }

            // The map: the whole picture unrolled, with the view's box and the clips as dots.
            Rectangle {
                id: map
                objectName: "view360Map"
                width: parent.width
                height: 64
                radius: Theme.radiusSm
                color: Qt.rgba(0, 0, 0, 0.35)
                border.width: 1
                border.color: Theme.c.preview3DFlyHint.border
                clip: true

                // Quarter lines: behind, left, front, right (a 180° map: left, front, right).
                Repeater {
                    model: nav.span === 180 ? [0.0, 0.5, 1.0] : [0.0, 0.25, 0.5, 0.75, 1.0]
                    delegate: Rectangle {
                        required property real modelData
                        x: Math.round(modelData * (map.width - 1))
                        y: 0
                        width: 1
                        height: map.height
                        color: Theme.c.preview3DFlyHint.foreground
                        opacity: modelData === 0.5 ? 0.35 : 0.15
                    }
                }
                // The horizon.
                Rectangle {
                    x: 0
                    y: Math.round(map.height / 2)
                    width: map.width
                    height: 1
                    color: Theme.c.preview3DFlyHint.foreground
                    opacity: 0.15
                }
                Repeater {
                    model: nav.span === 180
                           ? [{ x: 0.0, t: qsTr("L") }, { x: 0.5, t: qsTr("Front") }, { x: 1.0, t: qsTr("R") }]
                           : [{ x: 0.0, t: qsTr("B") }, { x: 0.25, t: qsTr("Left") }, { x: 0.5, t: qsTr("Front") },
                              { x: 0.75, t: qsTr("Right") }, { x: 1.0, t: qsTr("B") }]
                    delegate: NavText {
                        required property var modelData
                        x: Math.max(2, Math.min(map.width - width - 2, modelData.x * map.width - width / 2))
                        y: map.height - height - 1
                        opacity: 0.6
                        font.pixelSize: Theme.fontSizeTiny
                        text: modelData.t
                    }
                }

                // The view's box; a 360° box running off one edge comes back in at the other.
                Repeater {
                    model: nav.span === 360 ? [-1, 0, 1] : [0]
                    delegate: Rectangle {
                        required property int modelData
                        readonly property real bw: Math.max(6, Number(nav.v.mapWidth || 0) * map.width)
                        readonly property real bh: Math.max(6, Number(nav.v.mapHeight || 0) * map.height)
                        x: (Number(nav.v.mapX || 0.5) + modelData) * map.width - bw / 2
                        y: Number(nav.v.mapY || 0.5) * map.height - bh / 2
                        width: bw
                        height: bh
                        radius: 2
                        color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.22)
                        border.width: 1.5
                        border.color: Theme.accent
                    }
                }

                // Click or drag: look there.
                MouseArea {
                    id: mapArea
                    anchors.fill: parent
                    cursorShape: Qt.CrossCursor
                    preventStealing: true
                    function aim(mouse) {
                        EditorState.preview.view360SetMap(Math.max(0, Math.min(1, mouse.x / width)),
                                                          Math.max(0, Math.min(1, mouse.y / height)))
                        nav.learned = true
                    }
                    onPressed: (mouse) => aim(mouse)
                    onPositionChanged: (mouse) => { if (pressed) aim(mouse) }
                    onReleased: EditorState.preview.view360GestureEnd()
                    onCanceled: EditorState.preview.view360GestureEnd()
                }

                // The titles and clips at the playhead.
                Repeater {
                    model: nav.markers
                    delegate: Rectangle {
                        id: dot
                        required property var modelData
                        x: modelData.x * map.width - width / 2
                        y: modelData.y * map.height - height / 2
                        width: modelData.selected ? 9 : 7
                        height: width
                        radius: width / 2
                        color: modelData.selected ? Theme.accent : Theme.c.preview3DFlyHint.foreground
                        opacity: modelData.outside ? 0.35 : 0.95
                        border.width: 1
                        border.color: Qt.rgba(0, 0, 0, 0.6)
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onContainsMouseChanged: nav.hoverName = containsMouse ? dot.modelData.name : ""
                            onClicked: {
                                EditorState.selectClip(dot.modelData.track, dot.modelData.clip)
                                EditorState.preview.view360Set(dot.modelData.yaw, dot.modelData.pitch)
                                EditorState.preview.view360GestureEnd()
                                nav.learned = true
                            }
                        }
                    }
                }
            }

            // The pad, the arrows and the zoom.
            Row {
                width: parent.width
                spacing: Theme.spacingMd

                Item {
                    id: pad
                    objectName: "view360Pad"
                    width: 48
                    height: 48
                    readonly property real reach: 16
                    property real kx: 0
                    property real ky: 0
                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: Qt.rgba(0, 0, 0, 0.35)
                        border.width: 1
                        border.color: padArea.pressed ? Theme.accent : Theme.c.preview3DFlyHint.border
                    }
                    // Faint ticks towards the four ways.
                    Repeater {
                        model: 4
                        delegate: Rectangle {
                            required property int index
                            width: 2
                            height: 4
                            radius: 1
                            color: Theme.c.preview3DFlyHint.foreground
                            opacity: 0.35
                            x: pad.width / 2 - 1 + [0, 19, 0, -19][index]
                            y: pad.height / 2 - 2 + [-19, 0, 19, 0][index]
                            rotation: index * 90
                        }
                    }
                    Rectangle {
                        width: 18
                        height: 18
                        radius: 9
                        x: pad.width / 2 - 9 + pad.kx
                        y: pad.height / 2 - 9 + pad.ky
                        color: padArea.pressed ? Theme.accent : Theme.c.preview3DFlyHint.foreground
                        opacity: padArea.pressed ? 1 : 0.8
                        Behavior on x { enabled: !padArea.pressed; NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                        Behavior on y { enabled: !padArea.pressed; NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                    }
                    MouseArea {
                        id: padArea
                        anchors.fill: parent
                        hoverEnabled: true
                        preventStealing: true
                        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                        function push(mouse) {
                            let dx = mouse.x - pad.width / 2
                            let dy = mouse.y - pad.height / 2
                            const d = Math.hypot(dx, dy)
                            if (d > pad.reach) {
                                dx *= pad.reach / d
                                dy *= pad.reach / d
                            }
                            pad.kx = dx
                            pad.ky = dy
                        }
                        onPressed: (mouse) => { push(mouse); nav.learned = true }
                        onPositionChanged: (mouse) => { if (pressed) push(mouse) }
                        onReleased: { pad.kx = 0; pad.ky = 0; EditorState.preview.view360GestureEnd() }
                        onCanceled: { pad.kx = 0; pad.ky = 0; EditorState.preview.view360GestureEnd() }
                    }
                    FrameAnimation {
                        running: padArea.pressed
                        onTriggered: EditorState.preview.view360Pad(pad.kx / pad.reach, -pad.ky / pad.reach, frameTime)
                    }
                    ThemedToolTip {
                        visible: padArea.containsMouse && !padArea.pressed
                        text: qsTr("Hold and push the knob to turn the view that way")
                    }
                }

                Column {
                    spacing: Theme.spacingXs
                    anchors.verticalCenter: parent.verticalCenter

                    Row {
                        spacing: 2
                        Turn { glyph: "chevron-left"; right: -15; tooltip: qsTr("Turn left 15° (hold to keep turning)") }
                        Turn { glyph: "chevron-up"; up: 15; tooltip: qsTr("Look up 15°") }
                        Turn { glyph: "chevron-down"; up: -15; tooltip: qsTr("Look down 15°") }
                        Turn { glyph: "chevron-right"; right: 15; tooltip: qsTr("Turn right 15° (hold to keep turning)") }
                    }

                    Row {
                        spacing: 2
                        NavButton {
                            glyph: "zoom-out"
                            autoRepeat: true
                            enabled: Number(nav.v.fov || 0) < Number(nav.v.maxFov || 140) - 0.5
                            tooltip: qsTr("Zoom out (wheel on the picture)")
                            onClicked: EditorState.preview.view360Zoom(-1)
                            onReleased: EditorState.preview.view360GestureEnd()
                        }
                        ThemedSlider {
                            id: zoomSlider
                            objectName: "view360Zoom"
                            width: 100
                            height: 22
                            // Left wide, right close: the field of view, narrowing as it zooms in.
                            from: Number(nav.v.maxFov || 140)
                            to: Number(nav.v.minFov || 10)
                            label: qsTr("Zoom (field of view)")
                            focusPolicy: Qt.NoFocus
                            valueFormatter: function (v) { return qsTr("%1° · %2 mm").arg(Math.round(v)).arg(Math.round(Number(nav.v.lensMm || 0))) }
                            onMoved: EditorState.preview.view360SetFov(value)
                            onPressedChanged: if (!pressed) EditorState.preview.view360GestureEnd()
                        }
                        Binding {
                            target: zoomSlider
                            property: "value"
                            value: Number(nav.v.fov || 60)
                            when: !zoomSlider.pressed
                            restoreMode: Binding.RestoreNone
                        }
                        NavButton {
                            glyph: "zoom-in"
                            autoRepeat: true
                            enabled: Number(nav.v.fov || 0) > Number(nav.v.minFov || 10) + 0.5
                            tooltip: qsTr("Zoom in (wheel on the picture)")
                            onClicked: EditorState.preview.view360Zoom(1)
                            onReleased: EditorState.preview.view360GestureEnd()
                        }
                    }
                }
            }

            // What a look does here (and, until the first look, how to look).
            NavText {
                width: parent.width
                wrapMode: Text.WordWrap
                color: (nav.v.lookLocked === true || nav.v.canLook === false) ? Theme.warning
                                                                               : Theme.c.preview3DFlyHint.foreground
                opacity: 0.85
                text: {
                    if (nav.v.lookLocked === true)
                        return qsTr("The camera aims at the clip it follows: only the zoom works here")
                    if (nav.v.canLook === false)
                        return qsTr("Pause playback to turn the camera")
                    if (!nav.learned)
                        return qsTr("Drag the picture to look around · drag a title to move it · wheel zooms")
                    if (nav.v.kind === "view")
                        return qsTr("Your view only: the 360° export keeps every direction")
                    if (nav.v.kind === "camera")
                        return qsTr("Turns the camera, so this is the shot · Ctrl+Z undoes a look")
                    return qsTr("Turns the Pilot's camera · K keys it")
                }
            }
        }
    }
}
