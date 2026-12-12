import QtQuick
import Drift

// Dafin: the Pilot keyframe camera's flight deck over the preview (docs/pilot-keyframe-camera.md).
// The preview tool while EditorState.preview.pilot is on; it spans the viewport and owns the
// pointer and the keyboard:
//   W/S forward and back (on the level heading: a helicopter without the wobble), A/D left and
//   right, E/Q (or Page Up/Down) straight up and down, Shift faster, Alt slower;
//   a click on an element picks it (the element tools then work on it), a click on empty space goes
//   back to the camera; drag on empty space looks around like a 360° video player;
//   drag on the picked element uses the chosen tool (1 Move across the view, 2 Depth: up pushes it
//   away, down pulls it near, 3 Turn, 4 Skew by the nearest edge, 5 Bend); Shift + drag turns it,
//   Ctrl + drag an edge skews it, right-drag bends it, Shift + right-drag twists it;
//   wheel over the element pulls it toward the camera (up) or pushes it away (down), elsewhere the
//   wheel zooms the lens; Ctrl+wheel sizes it, Alt+wheel sets the speed; [ and ] thin and thicken;
//   G then a click sticks it onto another element; F brings it in front of the camera;
//   K or Enter keys what is flown at the playhead and moves on, R reverts unkeyed moves, Tab flies
//   the selected clip (or back to the camera), H or ? shows every control, M opens Camera moves
//   (PilotMovesMenu.qml: preset orbit, dronie, dolly zoom, FPV... shots written as keys), Esc (or
//   Done) finishes, keeping the view.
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
    // Dafin: the element tools. What a drag on the picked element does, whether the next click
    // sticks it onto another element, and whether the full controls panel is open.
    property string tool: "move"
    property bool sticking: false
    property bool helpOpen: false
    // Dafin: Camera moves: what the next click in the picture picks for the open move ("subject",
    // "second", "route"), empty when a click does what it always does.
    property string movePick: ""
    readonly property bool movesOpen: movesMenu.open
    readonly property var tools: [
        { "id": "move", "key": "1", "glyph": "move-3d", "name": qsTr("Move"),
          "tip": qsTr("Drag the element across the view; it stays at its distance (1)") },
        { "id": "depth", "key": "2", "glyph": "zoom-in", "name": qsTr("Depth"),
          "tip": qsTr("Drag up to push it away, down to pull it toward the camera. The wheel over it does the same (2)") },
        { "id": "turn", "key": "3", "glyph": "rotate-3d", "name": qsTr("Turn"),
          "tip": qsTr("Drag to turn it in 3D; Shift + drag turns it with any tool (3)") },
        { "id": "skew", "key": "4", "glyph": "italic", "name": qsTr("Skew"),
          "tip": qsTr("Drag near an edge to slide that edge; the opposite edge stays. Ctrl + drag an edge skews with any tool (4)") },
        { "id": "bend", "key": "5", "glyph": "spline", "name": qsTr("Bend"),
          "tip": qsTr("Drag to bend it, Shift + drag to twist it. Right-drag bends with any tool (5)") }
    ]
    readonly property bool hasQuad: flyingClip && !!st.quad && st.quad.length === 4
    // The element's outline in this item's px.
    readonly property var quadPoints: {
        if (!hasQuad)
            return []
        const out = []
        for (let i = 0; i < 4; ++i)
            out.push(Qt.point(canvasRect.x + st.quad[i].x * perCanvas, canvasRect.y + st.quad[i].y * perCanvas))
        return out
    }
    function toCanvasX(x) { return (x - canvasRect.x) / perCanvas }
    function toCanvasY(y) { return (y - canvasRect.y) / perCanvas }
    function setTool(id) {
        tool = id
        sticking = false
        const entry = tools.find(t => t.id === id)
        if (entry)
            showToast(entry.tip)
    }
    function startSticking() {
        movePick = ""
        if (!flyingClip) {
            showToast(qsTr("Click the element to stick first, then Stick onto"))
            return
        }
        sticking = !sticking
        if (sticking)
            showToast(qsTr("Click the element to stick it onto (Esc cancels)"))
    }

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
                || key === Qt.Key_BracketRight || key === Qt.Key_G || key === Qt.Key_H
                || key === Qt.Key_Question || key === Qt.Key_F1
                || (key >= Qt.Key_1 && key <= Qt.Key_5)
                || key === Qt.Key_M || (key === Qt.Key_P && movesMenu.open)
                || ((key === Qt.Key_Delete || key === Qt.Key_Backspace) && movesMenu.pathEditing)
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
        // Dafin: any key but Space stops a camera-move preview; Esc and P do only that.
        if (pilot.st.movePreviewing && key !== Qt.Key_Space && !event.isAutoRepeat) {
            EditorState.preview.pilotMoveStopPreview()
            if (key === Qt.Key_Escape || key === Qt.Key_P) {
                event.accepted = true
                return
            }
        }
        if (key === Qt.Key_Escape) {
            // Esc closes what is open first: the controls panel, a stick or a pick waiting for its
            // click, the Camera moves menu.
            if (pilot.helpOpen)
                pilot.helpOpen = false
            else if (pilot.sticking)
                pilot.sticking = false
            else if (pilot.movePick !== "")
                pilot.movePick = ""
            else if (movesMenu.aiming)
                movesMenu.aiming = false
            else if (movesMenu.open)
                movesMenu.open = false
            else
                EditorState.preview.pilot = false
        } else if ((key === Qt.Key_Delete || key === Qt.Key_Backspace) && movesMenu.pathEditing) {
            if (!event.isAutoRepeat)
                EditorState.preview.pilotPathDelete(-1)
        } else if (key === Qt.Key_M) {
            if (!event.isAutoRepeat)
                movesMenu.open = !movesMenu.open
        } else if (key === Qt.Key_P && movesMenu.open) {
            if (!event.isAutoRepeat)
                movesMenu.preview()
        } else if (key === Qt.Key_H || key === Qt.Key_Question || key === Qt.Key_F1) {
            if (!event.isAutoRepeat)
                pilot.helpOpen = !pilot.helpOpen
        } else if (key === Qt.Key_G) {
            if (!event.isAutoRepeat)
                pilot.startSticking()
        } else if (key >= Qt.Key_1 && key <= Qt.Key_5) {
            if (!event.isAutoRepeat)
                pilot.setTool(pilot.tools[key - Qt.Key_1].id)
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
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        hoverEnabled: true
        property point last
        property point pressedAt
        property bool moved: false
        // What this press does: "look", "move", "depth", "turn", "skew", "bend" or "stick".
        property string mode: "look"
        // Dafin: a click (no drag) picks for the Camera moves menu.
        property bool pickPending: false
        // Dafin: Draw path: what the press does there ("drag", "stroke", "aim", "pending").
        property string pathMode: ""
        property int edge: -1
        // What the pointer is over while nothing is pressed: "", "element" or "edge".
        property string hover: ""
        // Dafin: Settings > Controls > Pilot look drag: drag, Alt + drag, or either.
        property bool lookAllowed: true

        cursorShape: {
            if (pressed)
                return mode === "move" ? Qt.SizeAllCursor : mode === "skew" ? Qt.SizeHorCursor : Qt.ClosedHandCursor
            if (pilot.sticking)
                return Qt.PointingHandCursor
            if (pilot.movePick !== "" || movesMenu.pathEditing)
                return Qt.CrossCursor
            if (hover === "edge")
                return Qt.SizeHorCursor
            if (hover === "element")
                return Qt.SizeAllCursor
            return Qt.OpenHandCursor
        }

        function edgeTolerance() {
            // About 18 px on screen, in canvas px.
            return 18 / Math.max(1e-6, pilot.perCanvas)
        }

        onPressed: (mouse) => {
            pilot.forceActiveFocus()
            last = Qt.point(mouse.x, mouse.y)
            pressedAt = last
            moved = false
            edge = -1
            pickPending = false
            // Dafin: a press stops a camera-move preview, and does nothing else.
            if (pilot.st.movePreviewing) {
                EditorState.preview.pilotMoveStopPreview()
                mode = "none"
                return
            }
            const cx = pilot.toCanvasX(mouse.x)
            const cy = pilot.toCanvasY(mouse.y)
            const shift = (mouse.modifiers & Qt.ShiftModifier) !== 0
            const ctrl = (mouse.modifiers & Qt.ControlModifier) !== 0
            const alt = (mouse.modifiers & Qt.AltModifier) !== 0
            const how = EditorState.preferences.controls.pilotLook
            lookAllowed = how === "both" || (how === "alt" ? alt : !alt)
            const onElement = pilot.flyingClip && EditorState.preview.pilotOnTarget(cx, cy)
            // The middle button always looks around, even when the picked element fills the view.
            if (mouse.button === Qt.MiddleButton) {
                mode = "look"
                lookAllowed = true
                return
            }
            if (mouse.button === Qt.RightButton) {
                mode = pilot.flyingClip ? "bend" : "look"
                return
            }
            if (pilot.sticking) {
                mode = "stick"
                return
            }
            // Dafin: Draw path: a press adds, drags, sketches or aims (the menu decides), unless a
            // subject pick is waiting for its click.
            if (movesMenu.pathEditing && pilot.movePick === "" && mouse.button === Qt.LeftButton) {
                mode = "path"
                pathMode = movesMenu.pathPress(cx, cy)
                return
            }
            // Dafin: picking for a camera move: a click picks, a drag still looks around.
            if (pilot.movePick !== "" && mouse.button === Qt.LeftButton) {
                mode = "look"
                pickPending = true
                return
            }
            if (pilot.flyingClip && ctrl) {
                // Ctrl + drag an edge skews, inside the element or just outside it.
                edge = EditorState.preview.pilotEdgeAt(cx, cy, onElement ? 0 : edgeTolerance())
                if (edge >= 0) {
                    mode = "skew"
                    return
                }
            }
            if (onElement) {
                mode = shift ? "turn" : pilot.tool
                if (mode === "skew")
                    edge = EditorState.preview.pilotEdgeAt(cx, cy, 0)
                return
            }
            mode = "look"
        }
        onPositionChanged: (mouse) => {
            if (!pressed) {
                // Hover: show what a press here would grab.
                if (!pilot.flyingClip) {
                    hover = ""
                    return
                }
                const cx = pilot.toCanvasX(mouse.x)
                const cy = pilot.toCanvasY(mouse.y)
                const ctrl = (mouse.modifiers & Qt.ControlModifier) !== 0
                if ((ctrl || pilot.tool === "skew") && EditorState.preview.pilotEdgeAt(cx, cy, edgeTolerance()) >= 0)
                    hover = "edge"
                else
                    hover = EditorState.preview.pilotOnTarget(cx, cy) ? "element" : ""
                return
            }
            const dx = mouse.x - last.x
            const dy = mouse.y - last.y
            last = Qt.point(mouse.x, mouse.y)
            if (!moved && Math.abs(mouse.x - pressedAt.x) + Math.abs(mouse.y - pressedAt.y) < 4)
                return
            moved = true
            const k = 1 / Math.max(1e-6, pilot.perCanvas)
            const h = pilot.canvasRect.height
            const shift = (mouse.modifiers & Qt.ShiftModifier) !== 0
            switch (mode) {
            case "path":
                movesMenu.pathMove(pathMode, pilot.toCanvasX(mouse.x), pilot.toCanvasY(mouse.y), dx * k, dy * k, dx, dy,
                                   shift, h)
                break
            case "move":
                EditorState.preview.pilotSlide(dx * k, dy * k)
                break
            case "depth":
                // Up pushes it away, down pulls it near: a step for every 30 px.
                EditorState.preview.pilotPush(-dy / 30)
                break
            case "turn":
                EditorState.preview.pilotTurn(dx, dy, h)
                break
            case "skew":
                EditorState.preview.pilotSkewEdge(edge, dx * k, dy * k)
                break
            case "bend":
                EditorState.preview.pilotBend(dx, dy, h, shift)
                break
            case "look":
                if (lookAllowed)
                    EditorState.preview.pilotLookAround(dx, dy, h)
                break
            }
        }
        onReleased: (mouse) => {
            if (mode === "path") {
                movesMenu.pathRelease(pathMode, pilot.toCanvasX(mouse.x), pilot.toCanvasY(mouse.y), moved)
                pathMode = ""
                mode = "look"
                return
            }
            if (moved || mouse.button !== Qt.LeftButton)
                return
            const cx = pilot.toCanvasX(mouse.x)
            const cy = pilot.toCanvasY(mouse.y)
            if (mode === "stick") {
                if (EditorState.preview.pilotStickAt(cx, cy))
                    pilot.sticking = false
                return
            }
            if (pickPending) {
                // Route points keep coming until Esc or the chip; a subject is one click.
                if (EditorState.preview.pilotMovePick(pilot.movePick, cx, cy) && pilot.movePick !== "route")
                    pilot.movePick = ""
                return
            }
            // A click (no drag) off the picked element picks what is under it, or the camera.
            if (mode === "look")
                EditorState.preview.pilotTargetAt(cx, cy)
        }
        onExited: hover = ""
        onWheel: (wheel) => {
            const steps = wheel.angleDelta.y / 120
            const cx = pilot.toCanvasX(wheel.x)
            const cy = pilot.toCanvasY(wheel.y)
            if (wheel.modifiers & Qt.ControlModifier)
                EditorState.preview.pilotScale(steps)
            else if (wheel.modifiers & Qt.AltModifier)
                EditorState.preview.pilotSpeedSteps(steps)
            else if (pilot.flyingClip && EditorState.preview.pilotOnTarget(cx, cy))
                EditorState.preview.pilotPush(-steps) // wheel up pulls it toward you
            else
                EditorState.preview.pilotZoom(steps)
            wheel.accepted = true
        }
    }

    // Dafin: the picked element's outline, its edges' middles (the skew grips) and what Ctrl or the
    // Skew tool would grab.
    Canvas {
        id: outline
        anchors.fill: parent
        visible: pilot.hasQuad
        readonly property var pts: pilot.quadPoints
        readonly property bool showGrips: pilot.tool === "skew" || lookArea.hover === "edge"
        onPtsChanged: requestPaint()
        onShowGripsChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            if (pts.length !== 4)
                return
            ctx.lineWidth = 1.5
            ctx.strokeStyle = String(pilot.sticking ? Theme.warning : Theme.accent)
            ctx.setLineDash([6, 4])
            ctx.beginPath()
            ctx.moveTo(pts[0].x, pts[0].y)
            for (let i = 1; i < 4; ++i)
                ctx.lineTo(pts[i].x, pts[i].y)
            ctx.closePath()
            ctx.stroke()
            ctx.setLineDash([])
            if (!showGrips)
                return
            ctx.fillStyle = String(Theme.accent)
            for (let e = 0; e < 4; ++e) {
                const a = pts[e]
                const b = pts[(e + 1) % 4]
                ctx.beginPath()
                ctx.arc((a.x + b.x) / 2, (a.y + b.y) / 2, 4.5, 0, Math.PI * 2)
                ctx.fill()
            }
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

    // Bottom: the element tools (when one is picked), the main controls, then a short line of keys.
    // Everything wraps to the picture's width, so nothing is cut off in a small preview.
    readonly property real barMaxWidth: Math.max(160, canvasRect.width - Theme.spacingMd * 2)
    function flowWidth(flow) {
        let w = 0
        let n = 0
        for (let i = 0; i < flow.children.length; ++i) {
            const c = flow.children[i]
            if (!c.visible || c.width <= 0)
                continue
            w += c.width
            ++n
        }
        return Math.min(pilot.barMaxWidth - Theme.spacingMd * 2, w + Math.max(0, n - 1) * flow.spacing)
    }

    Column {
        id: bottomDeck
        x: pilot.canvasRect.x + (pilot.canvasRect.width - width) / 2
        y: pilot.canvasRect.y + pilot.canvasRect.height - height - Theme.spacingMd
        spacing: Theme.spacingSm

        // The picked element: what a drag on it does, and what else can be done to it.
        HudBox {
            visible: pilot.flyingClip
            anchors.horizontalCenter: parent.horizontalCenter
            width: elementTools.width + Theme.spacingMd * 2
            height: elementTools.height + Theme.spacingSm * 2
            Flow {
                id: elementTools
                anchors.centerIn: parent
                width: pilot.flowWidth(elementTools)
                spacing: Theme.spacingSm

                HudText {
                    height: Theme.controlHeightSm
                    verticalAlignment: Text.AlignVCenter
                    font.weight: Font.Medium
                    text: qsTr("Drag it to:")
                }
                Repeater {
                    model: pilot.tools
                    delegate: ThemedChip {
                        required property var modelData
                        variant: "outline"
                        selected: pilot.tool === modelData.id && !pilot.sticking
                        text: modelData.key + " " + modelData.name
                        tooltip: modelData.tip
                        enabled: !(pilot.st.isModel && (modelData.id === "skew" || modelData.id === "bend"))
                        onClicked: { pilot.setTool(modelData.id); pilot.forceActiveFocus() }
                    }
                }
                IconButton {
                    glyph: "zoom-in"
                    tooltip: qsTr("Pull it toward the camera (wheel up over it)")
                    onClicked: { EditorState.preview.pilotPush(-1); pilot.forceActiveFocus() }
                }
                IconButton {
                    glyph: "zoom-out"
                    tooltip: qsTr("Push it away from the camera (wheel down over it)")
                    onClicked: { EditorState.preview.pilotPush(1); pilot.forceActiveFocus() }
                }
                ThemedChip {
                    variant: "outline"
                    selected: pilot.sticking
                    text: qsTr("Stick onto…")
                    tooltip: qsTr("Then click another title, picture or video: it lies flat on it where you click (G). K keys it there")
                    onClicked: { pilot.startSticking(); pilot.forceActiveFocus() }
                }
                ThemedChip {
                    variant: "outline"
                    visible: Math.abs(pilot.st.skewX || 0) > 0.05 || Math.abs(pilot.st.skewY || 0) > 0.05
                    text: qsTr("Unskew")
                    tooltip: qsTr("Square it again")
                    onClicked: {
                        EditorState.preview.pilotSkew(-(pilot.st.skewX || 0), -(pilot.st.skewY || 0))
                        pilot.forceActiveFocus()
                    }
                }
                ThemedChip {
                    variant: "outline"
                    text: qsTr("Back to camera")
                    tooltip: qsTr("Fly the camera again (Tab, or click empty space)")
                    onClicked: { EditorState.preview.pilotTarget("camera"); pilot.forceActiveFocus() }
                }
            }
        }

        // Several clips selected: lay them out round the camera.
        HudBox {
            visible: !pilot.flyingClip && (pilot.st.selectionCount || 0) >= 2
            anchors.horizontalCenter: parent.horizontalCenter
            width: arrangeRow.width + Theme.spacingMd * 2
            height: arrangeRow.height + Theme.spacingSm * 2
            Flow {
                id: arrangeRow
                anchors.centerIn: parent
                width: pilot.flowWidth(arrangeRow)
                spacing: Theme.spacingSm
                HudText {
                    height: Theme.controlHeightSm
                    verticalAlignment: Text.AlignVCenter
                    font.weight: Font.Medium
                    text: qsTr("Arrange the %n selected clips:", "", pilot.st.selectionCount || 0)
                }
                Repeater {
                    model: [
                        { "id": "tunnel", "name": qsTr("Tunnel"), "tip": qsTr("Line a tunnel ahead (left, right, ceiling, floor), then fly in with W") },
                        { "id": "ring", "name": qsTr("Ring"), "tip": qsTr("A circle round you, each facing you: turn to see them") },
                        { "id": "wall", "name": qsTr("Wall"), "tip": qsTr("A grid in front of you that fills the view") },
                        { "id": "row", "name": qsTr("Row"), "tip": qsTr("One behind the other, straight ahead: fly through them") }
                    ]
                    delegate: ThemedChip {
                        required property var modelData
                        variant: "outline"
                        text: modelData.name
                        tooltip: modelData.tip
                        onClicked: { EditorState.preview.pilotArrange(modelData.id); pilot.forceActiveFocus() }
                    }
                }
            }
        }

        HudBox {
            anchors.horizontalCenter: parent.horizontalCenter
            width: controls.width + Theme.spacingMd * 2
            height: controls.height + Theme.spacingSm * 2
            Flow {
                id: controls
                anchors.centerIn: parent
                width: pilot.flowWidth(controls)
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
                    tooltip: qsTr("Fly the selected title or clip instead of the camera (Tab). Or just click it in the picture")
                    onClicked: { EditorState.preview.pilotToggleTarget(); pilot.forceActiveFocus() }
                }
                IconButton {
                    glyph: "crosshair"
                    tooltip: qsTr("Bring here: the element in the middle of the view, facing you (F)")
                    onClicked: { EditorState.preview.pilotPinHere(); pilot.forceActiveFocus() }
                }
                ThemedChip {
                    objectName: "pilotMovesButton"
                    variant: "outline"
                    selected: movesMenu.open
                    text: qsTr("Camera moves")
                    tooltip: qsTr("Preset drone, FPV and handheld shots: orbit, dronie, parallax, dolly zoom, FPV route, ninja walk… written as keys you can adjust (M)")
                    onClicked: { movesMenu.open = !movesMenu.open; pilot.forceActiveFocus() }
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

        // The few keys that matter now; "?" opens all of them.
        HudBox {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(pilot.barMaxWidth, helpRow.implicitWidth + Theme.spacingLg * 2)
            height: helpRow.implicitHeight + Theme.spacingSm * 2
            Row {
                id: helpRow
                anchors.centerIn: parent
                spacing: Theme.spacingSm
                HudText {
                    id: help
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, pilot.barMaxWidth - Theme.spacingLg * 2 - helpButton.width - helpRow.spacing)
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                    font.pixelSize: Theme.fontSizeXs
                    text: pilot.sticking
                          ? qsTr("Click the element to stick it onto · Esc cancels")
                          : pilot.flyingClip
                            ? qsTr("Drag it · wheel over it: nearer / farther · W A S D E Q fly it · K key · Esc done")
                            : pilot.movePick !== ""
                              ? qsTr("Click in the picture to pick · drag still looks around · Esc stops picking")
                              : movesMenu.pathEditing
                                ? qsTr("Click: add a point · on the line: insert · drag a point (Shift: height) · Del delete · views in the menu")
                              : qsTr("W A S D move · E Q up/down · drag to look · click an element to pick it · M camera moves · K key · Esc done")
                }
                ThemedChip {
                    id: helpButton
                    anchors.verticalCenter: parent.verticalCenter
                    variant: "outline"
                    selected: pilot.helpOpen
                    text: qsTr("? All controls")
                    tooltip: qsTr("Every Pilot control, by what it does (H)")
                    onClicked: { pilot.helpOpen = !pilot.helpOpen; pilot.forceActiveFocus() }
                }
            }
        }
    }

    // Dafin: Camera moves (M): the menu, and the move's path drawn over the picture.
    PilotMovesMenu {
        id: movesMenu
        anchors.fill: parent
        pilot: pilot
    }

    // Dafin: every control in one place, in groups, sized to the picture and scrollable when it is
    // small. H, ? or F1 opens and closes it; Esc closes it.
    HudBox {
        id: helpPanel
        visible: pilot.helpOpen
        readonly property real maxW: Math.min(760, pilot.canvasRect.width - Theme.spacingMd * 2)
        readonly property real maxH: pilot.canvasRect.height - Theme.spacingMd * 2
        width: maxW
        height: Math.min(maxH, helpFlick.contentHeight + Theme.spacingLg * 2)
        x: pilot.canvasRect.x + (pilot.canvasRect.width - width) / 2
        y: pilot.canvasRect.y + (pilot.canvasRect.height - height) / 2
        z: 10

        // Clicks on the panel stay on the panel.
        MouseArea { anchors.fill: parent; onWheel: (wheel) => { wheel.accepted = true } }

        IconButton {
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: Theme.spacingSm
            z: 2
            glyph: "x"
            tooltip: qsTr("Close (Esc)")
            onClicked: { pilot.helpOpen = false; pilot.forceActiveFocus() }
        }

        Flickable {
            id: helpFlick
            anchors.fill: parent
            anchors.margins: Theme.spacingLg
            clip: true
            contentWidth: width
            contentHeight: helpColumns.height
            boundsBehavior: Flickable.StopAtBounds

            Flow {
                id: helpColumns
                width: helpFlick.width
                spacing: Theme.spacingLg

                Repeater {
                    model: [
                        { "title": qsTr("Fly the camera"), "rows": [
                            [qsTr("W / S"), qsTr("forward / back (level)")],
                            [qsTr("A / D"), qsTr("left / right")],
                            [qsTr("E / Q"), qsTr("up / down")],
                            [qsTr("Drag empty space"), qsTr("look around")],
                            [qsTr("Middle-drag"), qsTr("look around, even over an element")],
                            [qsTr("Wheel, + / −"), qsTr("zoom the lens")],
                            [qsTr("Shift / Alt held"), qsTr("4× faster / ¼ speed")],
                            [qsTr("Alt + wheel"), qsTr("cruising speed")] ] },
                        { "title": qsTr("Pick an element"), "rows": [
                            [qsTr("Click it"), qsTr("pick it (the tools below work on it)")],
                            [qsTr("Click empty space"), qsTr("back to the camera")],
                            [qsTr("Tab"), qsTr("the timeline's selected clip ⇄ camera")],
                            [qsTr("F"), qsTr("bring it in front of you")],
                            [qsTr("G, then click"), qsTr("stick it onto another element")] ] },
                        { "title": qsTr("Shape and place it"), "rows": [
                            [qsTr("Drag it"), qsTr("the chosen tool (1–5)")],
                            [qsTr("1 Move"), qsTr("across the view, same distance")],
                            [qsTr("2 Depth"), qsTr("drag up: away · down: nearer")],
                            [qsTr("Wheel over it"), qsTr("up: nearer · down: farther")],
                            [qsTr("3 Turn, Shift + drag"), qsTr("turn it in 3D")],
                            [qsTr("4 Skew, Ctrl + drag an edge"), qsTr("slide that edge")],
                            [qsTr("5 Bend, right-drag"), qsTr("bend · Shift: twist")],
                            [qsTr("Ctrl + wheel"), qsTr("bigger / smaller")],
                            [qsTr("[ ]"), qsTr("thinner / thicker")],
                            [qsTr("W A S D E Q"), qsTr("fly it like the camera")] ] },
                        { "title": qsTr("Keys and time"), "rows": [
                            [qsTr("K, Enter"), qsTr("key it at the playhead, then move on")],
                            [qsTr("R"), qsTr("undo the moves not keyed yet")],
                            [qsTr("Space"), qsTr("play / pause")],
                            [qsTr("● button"), qsTr("record a flight while playing")],
                            [qsTr("M, Camera moves"), qsTr("preset shots (orbit, dronie, dolly zoom, FPV…) as keys")],
                            [qsTr("P (moves open)"), qsTr("preview the move; any key or click stops it")],
                            [qsTr("Draw path"), qsTr("click: add · on the line: insert · drag a point · Shift: height · Del delete")],
                            [qsTr("Several clips selected"), qsTr("Arrange: tunnel, ring, wall, row")],
                            [qsTr("Esc, Done"), qsTr("finish: the view stays as flown")] ] }
                    ]
                    delegate: Column {
                        required property var modelData
                        width: helpColumns.width >= 560 ? (helpColumns.width - helpColumns.spacing) / 2 : helpColumns.width
                        spacing: 3
                        HudText {
                            text: modelData.title
                            font.weight: Font.DemiBold
                            color: Theme.accent
                            bottomPadding: 2
                        }
                        Repeater {
                            model: modelData.rows
                            delegate: Row {
                                required property var modelData
                                width: parent.width
                                spacing: Theme.spacingMd
                                HudText {
                                    width: Math.round(parent.width * 0.42)
                                    wrapMode: Text.WordWrap
                                    font.weight: Font.Medium
                                    text: modelData[0]
                                }
                                HudText {
                                    width: parent.width - Math.round(parent.width * 0.42) - parent.spacing
                                    wrapMode: Text.WordWrap
                                    opacity: 0.85
                                    text: modelData[1]
                                }
                            }
                        }
                    }
                }
            }
        }

        // More below: a fade and a word, so a small preview's panel is not taken for all of it.
        Rectangle {
            readonly property bool more: helpFlick.contentY + helpFlick.height < helpFlick.contentHeight - 2
            visible: more
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 1
            height: 34
            radius: Theme.c.preview3DFlyHint.radius
            gradient: Gradient {
                GradientStop { position: 0.0; color: "transparent" }
                GradientStop { position: 0.7; color: Theme.c.preview3DFlyHint.background }
            }
            HudText {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 4
                font.pixelSize: Theme.fontSizeXs
                text: qsTr("▾ scroll for more")
            }
        }
    }

    // What the last key, recording or refusal did.
    HudBox {
        visible: pilot.toast.length > 0
        x: pilot.canvasRect.x + (pilot.canvasRect.width - width) / 2
        y: pilot.canvasRect.y + Theme.spacingMd
        width: toastText.width + Theme.spacingLg * 2
        height: toastText.height + Theme.spacingSm * 2
        HudText {
            id: toastText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, pilot.barMaxWidth - Theme.spacingLg * 2)
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            text: pilot.toast
        }
    }
    Timer {
        id: toastTimer
        interval: 2600
        onTriggered: pilot.toast = ""
    }
}
