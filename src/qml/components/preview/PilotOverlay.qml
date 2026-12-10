import QtQuick
import Drift

// Dafin: the Pilot keyframe camera's flight deck over the preview (docs/pilot-keyframe-camera.md).
// The preview tool while EditorState.preview.pilot is on; it spans the viewport and owns the
// pointer and the keyboard:
//   W/S forward and back (on the level heading: a helicopter without the wobble), A/D left and
//   right, E/Q (or Page Up/Down) straight up and down, Shift faster, Alt slower;
//   drag looks around like a 360° video player (a clip being flown turns instead), right-drag
//   bends a clip, Shift+right-drag twists it; wheel zooms the lens, Ctrl+wheel sizes a clip,
//   Alt+wheel sets the speed; [ and ] thin and thicken a clip;
//   K or Enter keys what is flown at the playhead and moves on, R reverts unkeyed moves, Tab flies
//   the selected clip (or back to the camera), double-click flies the clip under the pointer,
//   F pins it in the middle of the view, Esc (or the helicopter button) finishes, keeping the view.
// Space still plays, so a recorded flight can be flown while the timeline runs.
Item {
    id: pilot

    property Item canvas
    readonly property bool interacting: lookArea.pressed
    readonly property var st: EditorState.preview.pilotState
    readonly property bool flyingClip: st.target !== undefined && st.target !== "camera"
    readonly property int projectWidth: Math.max(1, EditorState.projectFile.projectWidth())
    // Where the picture is, in this item.
    readonly property rect canvasRect: {
        void pilot.width
        void pilot.height
        if (!canvas)
            return Qt.rect(0, 0, width, height)
        void canvas.x
        void canvas.y
        void canvas.width
        void canvas.height
        return canvas.mapToItem(pilot, 0, 0, canvas.width, canvas.height)
    }
    readonly property real perCanvas: canvasRect.width / projectWidth

    property var held: ({})
    property string toast: ""
    property var markers: []

    function refreshMarkers() {
        markers = EditorState.preview.pilotPathMarkers()
    }
    function isPilotKey(key) {
        return key === Qt.Key_W || key === Qt.Key_A || key === Qt.Key_S || key === Qt.Key_D
                || key === Qt.Key_Q || key === Qt.Key_E || key === Qt.Key_C || key === Qt.Key_PageUp
                || key === Qt.Key_PageDown || key === Qt.Key_Shift || key === Qt.Key_Alt
                || key === Qt.Key_K || key === Qt.Key_Return || key === Qt.Key_Enter || key === Qt.Key_R
                || key === Qt.Key_Tab || key === Qt.Key_F || key === Qt.Key_Escape || key === Qt.Key_Plus
                || key === Qt.Key_Equal || key === Qt.Key_Minus || key === Qt.Key_BracketLeft
                || key === Qt.Key_BracketRight
    }
    function setHeld(key, down) {
        const next = Object.assign({}, held)
        next[key] = down
        held = next
    }
    function axis(plus, minus) {
        return (plus ? 1 : 0) - (minus ? 1 : 0)
    }
    function step(dt) {
        const forward = axis(held[Qt.Key_W], held[Qt.Key_S])
        const right = axis(held[Qt.Key_D], held[Qt.Key_A])
        const up = axis(held[Qt.Key_E] || held[Qt.Key_PageUp], held[Qt.Key_Q] || held[Qt.Key_C] || held[Qt.Key_PageDown])
        EditorState.preview.pilotStep(dt, forward, right, up, !!held[Qt.Key_Shift], !!held[Qt.Key_Alt])
    }
    function showToast(text) {
        toast = text
        toastTimer.restart()
    }

    Component.onCompleted: {
        forceActiveFocus()
        refreshMarkers()
    }
    onActiveFocusChanged: {
        if (!activeFocus)
            held = {}
    }

    Keys.onShortcutOverride: (event) => {
        if (pilot.isPilotKey(event.key))
            event.accepted = true
    }
    Keys.onPressed: (event) => {
        const key = event.key
        if (key === Qt.Key_Escape) {
            EditorState.preview.pilot = false
        } else if (key === Qt.Key_K || key === Qt.Key_Return || key === Qt.Key_Enter) {
            if (!event.isAutoRepeat)
                EditorState.preview.pilotKey()
        } else if (key === Qt.Key_R) {
            if (!event.isAutoRepeat)
                EditorState.preview.pilotRevert()
        } else if (key === Qt.Key_Tab) {
            if (!event.isAutoRepeat)
                EditorState.preview.pilotToggleTarget()
        } else if (key === Qt.Key_F) {
            if (!event.isAutoRepeat)
                EditorState.preview.pilotPinHere()
        } else if (key === Qt.Key_Plus || key === Qt.Key_Equal) {
            EditorState.preview.pilotZoom(1)
        } else if (key === Qt.Key_Minus) {
            EditorState.preview.pilotZoom(-1)
        } else if (key === Qt.Key_BracketRight) {
            EditorState.preview.pilotThickness(1)
        } else if (key === Qt.Key_BracketLeft) {
            EditorState.preview.pilotThickness(-1)
        } else if (pilot.isPilotKey(key)) {
            if (!event.isAutoRepeat)
                pilot.setHeld(key, true)
        } else {
            return
        }
        event.accepted = true
    }
    Keys.onReleased: (event) => {
        if (!pilot.isPilotKey(event.key) || event.isAutoRepeat)
            return
        pilot.setHeld(event.key, false)
        event.accepted = true
    }

    FrameAnimation {
        running: EditorState.preview.pilot
        onTriggered: pilot.step(Math.min(frameTime, 0.1))
    }

    Connections {
        target: EditorState.preview
        function onPilotMessage(text) { pilot.showToast(text) }
        function onPilotChanged() { pilot.refreshMarkers() }
    }
    // A recording becomes keys when the playback stops.
    Connections {
        target: EditorState
        function onPlayingChanged() {
            if (!EditorState.playing && EditorState.preview.pilotRecording)
                EditorState.preview.pilotFinishRecording()
        }
    }

    MouseArea {
        id: lookArea
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: false
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        property point last
        property bool bending: false
        // Dafin: Settings > Controls > Pilot look drag: drag, Alt + drag, or either.
        property bool lookAllowed: true

        onPressed: (mouse) => {
            pilot.forceActiveFocus()
            last = Qt.point(mouse.x, mouse.y)
            bending = mouse.button === Qt.RightButton
            const how = EditorState.preferences.controls.pilotLook
            const alt = (mouse.modifiers & Qt.AltModifier) !== 0
            lookAllowed = how === "both" || (how === "alt" ? alt : !alt)
        }
        onPositionChanged: (mouse) => {
            const dx = mouse.x - last.x
            const dy = mouse.y - last.y
            last = Qt.point(mouse.x, mouse.y)
            if (!bending && !lookAllowed)
                return
            if (bending)
                EditorState.preview.pilotBend(dx, dy, pilot.canvasRect.height, (mouse.modifiers & Qt.ShiftModifier) !== 0)
            else
                EditorState.preview.pilotLook(dx, dy, pilot.canvasRect.height)
        }
        onDoubleClicked: (mouse) => {
            if (mouse.button !== Qt.LeftButton)
                return
            EditorState.preview.pilotTargetAt((mouse.x - pilot.canvasRect.x) / pilot.perCanvas,
                                              (mouse.y - pilot.canvasRect.y) / pilot.perCanvas)
        }
        onWheel: (wheel) => {
            const steps = wheel.angleDelta.y / 120
            if (wheel.modifiers & Qt.ControlModifier)
                EditorState.preview.pilotScale(steps)
            else if (wheel.modifiers & Qt.AltModifier)
                EditorState.preview.pilotSpeedSteps(steps)
            else
                EditorState.preview.pilotZoom(steps)
            wheel.accepted = true
        }
    }

    // The picture's frame in the pilot's colour, so the mode is never mistaken for the 2D preview.
    Rectangle {
        x: pilot.canvasRect.x - 2
        y: pilot.canvasRect.y - 2
        width: pilot.canvasRect.width + 4
        height: pilot.canvasRect.height + 4
        color: "transparent"
        border.width: 2
        border.color: EditorState.preview.pilotRecording ? "#e5484d" : Theme.accent
        radius: 2
    }

    // The keyed camera positions ahead and behind, seen from where the pilot is.
    Repeater {
        model: pilot.markers
        delegate: Rectangle {
            required property var modelData
            visible: !modelData.behind
            width: modelData.current ? 12 : 9
            height: width
            rotation: 45
            x: pilot.canvasRect.x + modelData.x * pilot.perCanvas - width / 2
            y: pilot.canvasRect.y + modelData.y * pilot.perCanvas - height / 2
            color: modelData.current ? Theme.accent : "transparent"
            border.width: 1.5
            border.color: Theme.accent
            opacity: 0.9
        }
    }

    // Crosshair in the middle of the picture: where F pins a clip and W flies to.
    Item {
        x: pilot.canvasRect.x + pilot.canvasRect.width / 2
        y: pilot.canvasRect.y + pilot.canvasRect.height / 2
        Rectangle { x: -9; y: -0.75; width: 6; height: 1.5; color: Theme.accent }
        Rectangle { x: 3; y: -0.75; width: 6; height: 1.5; color: Theme.accent }
        Rectangle { x: -0.75; y: -9; width: 1.5; height: 6; color: Theme.accent }
        Rectangle { x: -0.75; y: 3; width: 1.5; height: 6; color: Theme.accent }
    }

    // ---- Heads-up display ----------------------------------------------------------------------
    component HudBox: Rectangle {
        radius: Theme.c.preview3DFlyHint.radius
        color: Theme.c.preview3DFlyHint.background
        border.width: Theme.c.preview3DFlyHint.borderWidth
        border.color: Theme.c.preview3DFlyHint.border
    }
    component HudText: Text {
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeSm
        color: Theme.c.preview3DFlyHint.foreground
    }

    // Top left: what is flown, and whether it has moves that are not keyed yet.
    HudBox {
        x: pilot.canvasRect.x + Theme.spacingMd
        y: pilot.canvasRect.y + Theme.spacingMd
        width: topLeft.implicitWidth + Theme.spacingLg * 2
        height: topLeft.implicitHeight + Theme.spacingSm * 2
        Row {
            id: topLeft
            anchors.centerIn: parent
            spacing: Theme.spacingMd
            IconGlyph { glyph: "helicopter"; iconSize: 16; anchors.verticalCenter: parent.verticalCenter }
            HudText {
                anchors.verticalCenter: parent.verticalCenter
                font.weight: Font.Medium
                text: qsTr("Pilot · %1").arg(pilot.st.targetName || qsTr("Camera"))
            }
            HudText {
                anchors.verticalCenter: parent.verticalCenter
                visible: !!pilot.st.dirty
                color: Theme.warning
                text: qsTr("not keyed — K keys it, R reverts")
            }
            HudText {
                anchors.verticalCenter: parent.verticalCenter
                visible: !!pilot.st.recording
                color: "#e5484d"
                text: qsTr("● REC %1").arg(pilot.st.samples || 0)
            }
        }
    }

    // Top right: the numbers.
    HudBox {
        x: pilot.canvasRect.x + pilot.canvasRect.width - width - Theme.spacingMd
        y: pilot.canvasRect.y + Theme.spacingMd
        width: readout.implicitWidth + Theme.spacingLg * 2
        height: readout.implicitHeight + Theme.spacingSm * 2
        Column {
            id: readout
            anchors.centerIn: parent
            spacing: 2
            HudText {
                text: qsTr("%1 mm · turn %2° · tilt %3° · speed ×%4")
                      .arg(Number(pilot.st.lensMm || 0).toFixed(0))
                      .arg(Number(pilot.st.yaw || 0).toFixed(0))
                      .arg(Number(pilot.st.pitch || 0).toFixed(0))
                      .arg(Number(pilot.st.speed || 1).toFixed(2))
            }
            HudText {
                visible: pilot.flyingClip
                color: pilot.st.tooClose ? Theme.warning : Theme.c.preview3DFlyHint.foreground
                text: qsTr("%1 m away%2 · bend %3° / %4° · twist %5° · thickness %6 px")
                      .arg(Number(pilot.st.distanceM || 0).toFixed(2))
                      .arg(pilot.st.tooClose ? qsTr(" — too close for VR comfort") : "")
                      .arg(Number(pilot.st.bendH || 0).toFixed(0))
                      .arg(Number(pilot.st.bendV || 0).toFixed(0))
                      .arg(Number(pilot.st.twist || 0).toFixed(0))
                      .arg(Number(pilot.st.thickness || 0).toFixed(0))
            }
        }
    }

    // Bottom: the controls, then the keys.
    Column {
        x: pilot.canvasRect.x + (pilot.canvasRect.width - width) / 2
        y: pilot.canvasRect.y + pilot.canvasRect.height - height - Theme.spacingMd
        spacing: Theme.spacingSm

        HudBox {
            anchors.horizontalCenter: parent.horizontalCenter
            width: controls.implicitWidth + Theme.spacingMd * 2
            height: controls.implicitHeight + Theme.spacingSm * 2
            Row {
                id: controls
                anchors.centerIn: parent
                spacing: Theme.spacingSm

                ThemedButton {
                    objectName: "pilotKeyButton"
                    variant: "primary"
                    glyph: "diamond-plus"
                    text: qsTr("Key")
                    tooltip: qsTr("Key what you are flying at the playhead (K), then move the playhead on")
                    onClicked: { EditorState.preview.pilotKey(); pilot.forceActiveFocus() }
                }
                IconButton {
                    glyph: "undo"
                    tooltip: qsTr("Revert the moves that are not keyed (R)")
                    enabled: !!pilot.st.dirty
                    onClicked: { EditorState.preview.pilotRevert(); pilot.forceActiveFocus() }
                }
                ThemedComboBox {
                    implicitHeight: Theme.controlHeightSm
                    font.pixelSize: Theme.fontSizeXs
                    readonly property var values: [0, 0.5, 1, 2, 5]
                    model: [qsTr("After a key: stay"), qsTr("After a key: +0.5 s"), qsTr("After a key: +1 s"),
                            qsTr("After a key: +2 s"), qsTr("After a key: +5 s")]
                    width: Math.max(implicitWidth, widestContentWidth + leftPadding + rightPadding)
                    tooltip: qsTr("How far the playhead moves on after each key, so key, fly, key makes a move")
                    currentIndex: Math.max(0, values.indexOf(EditorState.preview.pilotAdvance))
                    onActivated: { EditorState.preview.pilotAdvance = values[currentIndex]; pilot.forceActiveFocus() }
                }
                ThemedComboBox {
                    implicitHeight: Theme.controlHeightSm
                    font.pixelSize: Theme.fontSizeXs
                    readonly property var values: ["helicopter", "free"]
                    model: [qsTr("Helicopter (level)"), qsTr("Free (follow the look)")]
                    width: Math.max(implicitWidth, widestContentWidth + leftPadding + rightPadding)
                    tooltip: qsTr("Helicopter: W/S stay level whatever you look at. Free: W/S fly where you look")
                    currentIndex: Math.max(0, values.indexOf(EditorState.preview.pilotMode))
                    onActivated: { EditorState.preview.pilotMode = values[currentIndex]; pilot.forceActiveFocus() }
                }
                ThemedChip {
                    variant: "outline"
                    selected: pilot.flyingClip
                    text: pilot.flyingClip ? qsTr("Flying: %1").arg(pilot.st.targetName) : qsTr("Fly selected clip")
                    tooltip: qsTr("Fly the selected title or clip instead of the camera (Tab). Double-click a clip to fly it")
                    onClicked: { EditorState.preview.pilotToggleTarget(); pilot.forceActiveFocus() }
                }
                IconButton {
                    glyph: "crosshair"
                    tooltip: qsTr("Pin the clip in the middle of the view, facing you (F)")
                    onClicked: { EditorState.preview.pilotPinHere(); pilot.forceActiveFocus() }
                }
                IconButton {
                    glyph: "circle-dot-dashed"
                    active: EditorState.preview.pilotRecording
                    tooltip: qsTr("Record flight: press Space to play and fly; the flight becomes keys when it stops")
                    onClicked: { EditorState.preview.pilotRecording = !EditorState.preview.pilotRecording; pilot.forceActiveFocus() }
                }
                ThemedComboBox {
                    visible: !!pilot.st.vr
                    implicitHeight: Theme.controlHeightSm
                    font.pixelSize: Theme.fontSizeXs
                    readonly property var values: [0, 3, 4]
                    model: [qsTr("VR: merged"), qsTr("VR: both eyes"), qsTr("VR: red/cyan")]
                    width: Math.max(implicitWidth, widestContentWidth + leftPadding + rightPadding)
                    tooltip: qsTr("Check the stereo depth: each eye renders the whole scene, titles included")
                    currentIndex: Math.max(0, values.indexOf(EditorState.preview.stereoPreview))
                    onActivated: { EditorState.preview.stereoPreview = values[currentIndex]; pilot.forceActiveFocus() }
                }
                ThemedChip {
                    visible: (pilot.st.panorama || 0) !== 0
                    variant: "outline"
                    selected: EditorState.preview.panoramaFrame
                    text: qsTr("Flat 360° frame")
                    tooltip: qsTr("Show the equirectangular frame the export writes instead of the 360° player view")
                    onClicked: { EditorState.preview.panoramaFrame = !EditorState.preview.panoramaFrame; pilot.forceActiveFocus() }
                }
                ThemedButton {
                    variant: "secondary"
                    glyph: "check"
                    text: qsTr("Done")
                    tooltip: qsTr("Finish piloting (Esc): the view stays where you flew")
                    onClicked: EditorState.preview.pilot = false
                }
            }
        }

        HudBox {
            anchors.horizontalCenter: parent.horizontalCenter
            width: help.implicitWidth + Theme.spacingLg * 2
            height: help.implicitHeight + Theme.spacingSm * 2
            HudText {
                id: help
                anchors.centerIn: parent
                font.pixelSize: Theme.fontSizeXs
                text: pilot.flyingClip
                      ? qsTr("W/S nearer–farther · A/D left–right · E/Q up–down · drag turns · right-drag bends, Shift twists · Ctrl+wheel size · [ ] thickness · K key · Tab camera · Esc done")
                      : qsTr("W/S forward–back · A/D left–right · E/Q up–down · drag to look · wheel zoom · Shift faster, Alt slower · K key · Tab fly the selected clip · Esc done")
            }
        }
    }

    // What the last key, recording or refusal did.
    HudBox {
        visible: pilot.toast.length > 0
        x: pilot.canvasRect.x + (pilot.canvasRect.width - width) / 2
        y: pilot.canvasRect.y + Theme.spacingMd
        width: toastText.implicitWidth + Theme.spacingLg * 2
        height: toastText.implicitHeight + Theme.spacingSm * 2
        HudText {
            id: toastText
            anchors.centerIn: parent
            text: pilot.toast
        }
    }
    Timer {
        id: toastTimer
        interval: 2600
        onTriggered: pilot.toast = ""
    }
}
