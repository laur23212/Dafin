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
// On the picture: drag empty picture to look (dragging a title still moves it), Alt + drag looks
// from anywhere, middle-drag too, the wheel or Alt + wheel zooms (TransformOverlay, Preview2DMode).
// So they can be found: a hint across the top of the picture names them until each has been used
// (or its × is clicked; Settings › Preview brings it back), and "?" opens the full sheet of controls.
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
    // The sheet of every control, from "?" or the hint's "All controls".
    property bool helpOpen: false
    // The hint's × this session (it also turns the preference off).
    property bool hintClosed: false
    readonly property var used: EditorState.preview.view360Learned
    readonly property bool usedDrag: used.indexOf("drag") >= 0
    readonly property bool usedAltDrag: used.indexOf("altdrag") >= 0 || used.indexOf("middle") >= 0
    readonly property bool usedZoom: used.indexOf("zoom") >= 0
    readonly property bool hintShown: available && !raised && !hintClosed
                                      && EditorState.preferences.view360HintVisible
    readonly property string altKey: Theme.platformShortcutText("Alt")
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
    onUsedChanged: if (used.length > 0) learned = true
    // Every way has been used: the hint has done its job, for good.
    readonly property bool allUsed: usedDrag && usedAltDrag && usedZoom
    onAllUsedChanged: if (allUsed && EditorState.preferences.view360HintVisible) retireHint.restart()
    Timer {
        id: retireHint
        interval: 1500
        onTriggered: EditorState.preferences.view360HintVisible = false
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
    // A key or gesture, drawn as a key cap.
    component KeyCap: Rectangle {
        property alias text: capText.text
        implicitWidth: capText.implicitWidth + 10
        implicitHeight: 18
        radius: 4
        color: Qt.rgba(1, 1, 1, 0.10)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.28)
        Text {
            id: capText
            anchors.centerIn: parent
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.Medium
            color: Theme.c.preview3DFlyHint.foreground
        }
    }
    // A gesture spelled as key caps: ["Alt", "+", "Drag"] (a "+" is drawn plain, between caps).
    component KeyRow: Row {
        id: keysRow
        property var keys: []
        spacing: 3
        Repeater {
            model: keysRow.keys
            delegate: Item {
                id: keyItem
                required property string modelData
                readonly property bool plus: modelData === "+"
                width: plus ? plusText.implicitWidth : cap.implicitWidth
                height: 18
                KeyCap {
                    id: cap
                    visible: !keyItem.plus
                    text: keyItem.modelData
                }
                Text {
                    id: plusText
                    visible: keyItem.plus
                    anchors.verticalCenter: parent.verticalCenter
                    text: "+"
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.c.preview3DFlyHint.foreground
                    opacity: 0.7
                }
            }
        }
    }
    // One way of looking in the hint: its keys and what it does, dimmed once it has been used.
    component HintItem: Row {
        property alias keys: hintKeys.keys
        property alias text: hintText.text
        property bool done: false
        spacing: Theme.spacingSm
        height: 22
        opacity: done ? 0.45 : 1
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationSlow }
        }
        KeyRow {
            id: hintKeys
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            id: hintText
            anchors.verticalCenter: parent.verticalCenter
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            color: Theme.c.cropOverlayHint.foreground
        }
    }
    // An arrow: turns a step a click and keeps turning while held.
    component Turn: NavButton {
        property real turnRight: 0
        property real turnUp: 0
        autoRepeat: true
        autoRepeatDelay: 350
        autoRepeatInterval: 110
        enabled: EditorState.preview.view360.lookLocked !== true && EditorState.preview.view360.canLook !== false
        onClicked: EditorState.preview.view360Look(turnRight, turnUp)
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
            text: qsTr("Look around: open the 360° navigator. On the picture: drag to look, %1 + drag even over a title, scroll to zoom").arg(nav.altKey)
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
                const d = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.angleDelta.x
                if (d !== 0)
                    EditorState.preview.view360Zoom(d / 120)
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
                        objectName: "view360HelpButton"
                        glyph: "circle-help"
                        active: nav.helpOpen
                        tooltip: qsTr("All the ways to look around")
                        onClicked: nav.helpOpen = !nav.helpOpen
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
                        Turn { glyph: "chevron-left"; turnRight: -15; tooltip: qsTr("Turn left 15° (hold to keep turning)") }
                        Turn { glyph: "chevron-up"; turnUp: 15; tooltip: qsTr("Look up 15°") }
                        Turn { glyph: "chevron-down"; turnUp: -15; tooltip: qsTr("Look down 15°") }
                        Turn { glyph: "chevron-right"; turnRight: 15; tooltip: qsTr("Turn right 15° (hold to keep turning)") }
                    }

                    Row {
                        spacing: 2
                        NavButton {
                            glyph: "zoom-out"
                            autoRepeat: true
                            enabled: Number(nav.v.fov || 0) < Number(nav.v.maxFov || 140) - 0.5
                            tooltip: qsTr("Zoom out (or scroll on the picture)")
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
                            tooltip: qsTr("Zoom in (or scroll on the picture)")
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
                        return qsTr("Drag the picture to look around (%1 + drag over a title) · drag a title to move it · scroll zooms").arg(nav.altKey)
                    if (nav.v.kind === "view")
                        return qsTr("Your view only: the 360° export keeps every direction")
                    if (nav.v.kind === "camera")
                        return qsTr("Turns the camera, so this is the shot · Ctrl+Z undoes a look")
                    return qsTr("Turns the Pilot's camera · K keys it")
                }
            }
        }
    }

    // ---- The hint across the top of the picture ---------------------------------------------------
    // The ways to look, each dimmed once it has been used; gone for good when all have been (or from
    // its ×; Settings › Preview brings it back). Hidden while the Pilot flies (it has its own help).
    Rectangle {
        id: hint
        objectName: "view360Hint"
        readonly property real maxWidth: Math.max(180, nav.shownRect.width - Theme.spacingLg * 2)
        opacity: nav.hintShown ? 1 : 0
        visible: opacity > 0
        Behavior on opacity {
            NumberAnimation { duration: Theme.durationSlow; easing.type: Theme.easing }
        }
        width: Math.min(maxWidth, hintFlow.implicitWidth + Theme.spacingLg + Theme.spacingSm)
        height: hintFlow.implicitHeight + Theme.spacingSm * 2
        x: nav.shownRect.x + (nav.shownRect.width - width) / 2
        y: nav.shownRect.y + Theme.spacingLg
        radius: Theme.c.cropOverlayHint.radius
        color: Theme.c.cropOverlayHint.background
        border.width: Theme.c.cropOverlayHint.borderWidth
        border.color: Theme.c.cropOverlayHint.border

        // Presses on the hint stay on it.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        Flow {
            id: hintFlow
            x: Theme.spacingLg
            y: Theme.spacingSm
            width: hint.maxWidth - Theme.spacingLg - Theme.spacingSm
            spacing: Theme.spacingLg

            HintItem {
                keys: [qsTr("Drag")]
                text: qsTr("the picture to look around")
                done: nav.usedDrag
            }
            HintItem {
                keys: [nav.altKey, "+", qsTr("Drag")]
                text: qsTr("to look, even over a title")
                done: nav.usedAltDrag
            }
            HintItem {
                keys: [qsTr("Scroll")]
                text: qsTr("to zoom")
                done: nav.usedZoom
            }
            Row {
                height: 22
                spacing: Theme.spacingXs
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("All controls")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                    font.underline: allControlsArea.containsMouse
                    color: Theme.accent
                    MouseArea {
                        id: allControlsArea
                        anchors.fill: parent
                        anchors.margins: -4
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: nav.helpOpen = true
                    }
                }
                NavButton {
                    anchors.verticalCenter: parent.verticalCenter
                    glyph: "x"
                    buttonSize: 20
                    iconSize: 12
                    tooltip: qsTr("Hide this hint (Settings › Preview brings it back)")
                    onClicked: {
                        nav.hintClosed = true
                        EditorState.preferences.view360HintVisible = false
                    }
                }
            }
        }
    }

    // ---- Every control ------------------------------------------------------------------------------
    Rectangle {
        id: help
        objectName: "view360Help"
        visible: nav.helpOpen && nav.available
        readonly property real inner: 300
        readonly property real keysWidth: 112
        // Beside the navigator: above it, or below it while it sits at the top (the Pilot's deck).
        readonly property Item anchorItem: nav.panelShown ? panel : foldedButton
        width: inner + Theme.spacingMd * 2
        height: helpBody.implicitHeight + Theme.spacingMd * 2
        x: Math.max(nav.shownRect.x + Theme.spacingMd, anchorItem.x + anchorItem.width - width)
        y: nav.raised ? anchorItem.y + anchorItem.height + Theme.spacingSm
                      : Math.max(nav.shownRect.y + Theme.spacingMd, anchorItem.y - height - Theme.spacingSm)
        radius: Theme.c.preview3DFlyHint.radius
        color: Theme.c.preview3DFlyHint.background
        border.width: Theme.c.preview3DFlyHint.borderWidth
        border.color: Theme.c.preview3DFlyHint.border

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        Column {
            id: helpBody
            x: Theme.spacingMd
            y: Theme.spacingMd
            width: help.inner
            spacing: Theme.spacingSm

            Item {
                width: parent.width
                height: 22
                NavText {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    font.pixelSize: Theme.fontSizeSm
                    font.weight: Font.Medium
                    text: qsTr("Looking around 360°")
                }
                NavButton {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    glyph: "x"
                    tooltip: qsTr("Close")
                    onClicked: nav.helpOpen = false
                }
            }

            Repeater {
                model: [
                    { keys: [qsTr("Drag")], text: qsTr("Look around: the picture follows the pointer") },
                    { keys: [nav.altKey, "+", qsTr("Drag")], text: qsTr("Look, even with the pointer on a title") },
                    { keys: [qsTr("Middle-drag")], text: qsTr("Look too (pans instead while the preview is zoomed in)") },
                    { keys: [qsTr("Scroll")], text: qsTr("Zoom the view (%1 + scroll too)").arg(nav.altKey) },
                    { keys: [qsTr("Drag a title")], text: qsTr("Move it, as in any video") },
                    { keys: [Theme.platformShortcutText("Shift"), "+", qsTr("Drag")], text: qsTr("Select several clips") },
                    { keys: [Theme.platformShortcutText("Ctrl"), "+", qsTr("Scroll")], text: qsTr("Zoom the preview itself") },
                    { keys: [qsTr("Map")], text: qsTr("Click or drag to look there. The dots are titles: click one to face it") },
                    { keys: [qsTr("Pad"), qsTr("Arrows")], text: qsTr("Turn that way; hold to keep turning") },
                    { keys: [qsTr("Front")], text: qsTr("Face forward again") }
                ]
                delegate: Row {
                    id: helpRow
                    required property var modelData
                    spacing: Theme.spacingSm
                    Item {
                        width: help.keysWidth
                        height: Math.max(rowKeys.height, rowText.height)
                        KeyRow {
                            id: rowKeys
                            keys: helpRow.modelData.keys
                        }
                    }
                    NavText {
                        id: rowText
                        width: help.inner - help.keysWidth - Theme.spacingSm
                        wrapMode: Text.WordWrap
                        text: helpRow.modelData.text
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: Theme.c.preview3DFlyHint.border
            }

            // What a look does in this project.
            NavText {
                width: parent.width
                wrapMode: Text.WordWrap
                opacity: 0.85
                text: {
                    if (nav.v.kind === "view")
                        return qsTr("In a 360° project the view is yours alone: it is never saved, adds nothing to Undo and never changes the export. Titles go where you look.")
                    if (nav.v.kind === "camera")
                        return Theme.platformShortcutText(qsTr("Here a look turns the camera, so it is the shot. Each look is one step: Ctrl+Z undoes it."))
                    return qsTr("While the Pilot flies, looking turns its camera. K keys it.")
                }
            }
            // Many Linux desktops move the window on Alt + drag before the app ever sees it.
            NavText {
                visible: Qt.platform.os === "linux"
                width: parent.width
                wrapMode: Text.WordWrap
                opacity: 0.7
                text: qsTr("If %1 + drag moves the window instead, your desktop keeps %1 for itself: use middle-drag, or change that key in the desktop's settings.").arg(nav.altKey)
            }
        }
    }
}
