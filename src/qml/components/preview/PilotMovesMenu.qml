pragma ComponentBehavior: Bound
import QtQuick
import Drift

// Dafin: the Pilot's Camera moves menu (docs/pilot-keyframe-camera.md, "Camera moves"). Preset
// drone, FPV and handheld shots (orbit, dronie, parallax, dolly zoom, FPV route, ninja walk...): pick
// one, pick what it is about in the picture, set how far and how long, preview it, and add it. It
// is written as ordinary camera keys from the playhead (one undo step), so every key can be moved
// afterwards like any other. Spans the Pilot overlay: the path is drawn over the picture, the panel
// sits on the picture's right.
Item {
    id: menu

    // The Pilot overlay: its picture rect, toasts, focus and the picking mode its clicks follow.
    property Item pilot
    property bool open: false

    readonly property var catalogue: EditorState.preview.pilotMoveCatalogue()
    property string group: "drone"
    property string moveId: "orbit"
    // Per move: the values the user set ({key: value, ease: name}); the rest are the defaults.
    property var values: ({})
    property var plan: ({})
    readonly property bool previewing: !!(pilot && pilot.st.movePreviewing)
    // An FPV route with points flies through them: its subject and swoop direction then do nothing.
    readonly property bool routed: !!move.route && (plan.routeCount || 0) > 0

    readonly property var move: {
        for (let i = 0; i < catalogue.length; ++i) {
            if (catalogue[i].id === moveId)
                return catalogue[i]
        }
        return catalogue.length > 0 ? catalogue[0] : ({ "params": [] })
    }
    readonly property var groups: [
        { "id": "drone", "name": qsTr("Drone") },
        { "id": "fpv", "name": qsTr("FPV") },
        { "id": "handheld", "name": qsTr("Handheld") }
    ]
    readonly property var eases: [
        { "id": "smooth", "name": qsTr("Smooth"), "tip": qsTr("Eases in and out, as a pilot feathers the sticks") },
        { "id": "linear", "name": qsTr("Steady"), "tip": qsTr("The same speed all the way") },
        { "id": "in", "name": qsTr("Ease in"), "tip": qsTr("Starts slow, ends at speed") },
        { "id": "out", "name": qsTr("Ease out"), "tip": qsTr("Starts at speed, ends slow") }
    ]

    function valueOf(key) {
        const own = values[moveId]
        if (own && own[key] !== undefined)
            return own[key]
        if (key === "ease")
            return move.ease
        for (let i = 0; i < move.params.length; ++i) {
            if (move.params[i].key === key)
                return move.params[i].value
        }
        return 0
    }
    function setValue(key, value) {
        const next = Object.assign({}, values)
        next[moveId] = Object.assign({}, next[moveId] || {})
        next[moveId][key] = value
        values = next
    }
    function resetMove() {
        const next = Object.assign({}, values)
        delete next[moveId]
        values = next
    }
    function settings() {
        const out = { "ease": valueOf("ease") }
        for (let i = 0; i < move.params.length; ++i)
            out[move.params[i].key] = valueOf(move.params[i].key)
        return out
    }
    function chooseMove(id) {
        if (pilot.movePick === "second" || pilot.movePick === "route")
            pilot.movePick = ""
        moveId = id
        pilot.forceActiveFocus()
    }
    function chooseGroup(id) {
        group = id
        for (let i = 0; i < catalogue.length; ++i) {
            if (catalogue[i].group === id) {
                chooseMove(catalogue[i].id)
                return
            }
        }
    }
    function startPick(what) {
        pilot.movePick = pilot.movePick === what ? "" : what
        if (pilot.movePick === "subject")
            pilot.showToast(qsTr("Click the subject: a title, video, picture, model or a spot in the picture"))
        else if (pilot.movePick === "second")
            pilot.showToast(qsTr("Click the second subject the orbit hands off to"))
        else if (pilot.movePick === "route")
            pilot.showToast(qsTr("Click the points to fly through, in order. Drag still looks around"))
        pilot.forceActiveFocus()
    }
    function refresh() {
        if (!open || previewing)
            return
        plan = EditorState.preview.pilotMovePlan(moveId, settings())
    }
    function preview() {
        if (previewing)
            EditorState.preview.pilotMoveStopPreview()
        else
            EditorState.preview.pilotMovePreview(moveId, settings())
        pilot.forceActiveFocus()
    }
    function apply() {
        pilot.movePick = ""
        const done = EditorState.preview.pilotMoveApply(moveId, settings())
        pilot.forceActiveFocus()
        if (done.ok)
            refreshTimer.restart()
    }
    // What a slider's value means in the scene: "× the distance" is shown in metres too.
    function describe(param, value) {
        if (param.unit === "×") {
            const m = (plan.distanceM || 0) * value
            return Number(value).toFixed(2) + "×" + (m > 0 ? "  ≈ " + (m < 10 ? m.toFixed(1) : Math.round(m)) + " m" : "")
        }
        if (param.unit === "x")
            return Number(value).toFixed(2) + "×"
        if (param.unit === "°")
            return Math.round(value) + "°"
        if (param.unit === "s")
            return Number(value).toFixed(1) + " s"
        if (param.unit === "m")
            return Number(value).toFixed(1) + " m"
        return Number(value).toFixed(2)
    }

    onOpenChanged: {
        if (!open) {
            if (pilot && pilot.movePick !== "")
                pilot.movePick = ""
            if (previewing)
                EditorState.preview.pilotMoveStopPreview()
        }
        refreshTimer.restart()
    }
    onMoveIdChanged: refreshTimer.restart()
    onValuesChanged: refreshTimer.restart()
    onPreviewingChanged: refreshTimer.restart()

    Timer {
        id: refreshTimer
        interval: 40
        onTriggered: menu.refresh()
    }
    Connections {
        target: EditorState.preview
        function onPilotChanged() { if (menu.open) refreshTimer.restart() }
    }
    Connections {
        target: EditorState
        function onPlayheadSecondsChanged() { if (menu.open) refreshTimer.restart() }
    }

    // ---- The path over the picture ------------------------------------------------------------
    Canvas {
        id: pathCanvas
        anchors.fill: parent
        visible: menu.open && !menu.previewing
        readonly property var planData: menu.plan
        readonly property rect area: menu.pilot ? menu.pilot.canvasRect : Qt.rect(0, 0, 0, 0)
        readonly property real k: menu.pilot ? menu.pilot.perCanvas : 1
        onPlanDataChanged: requestPaint()
        onAreaChanged: requestPaint()
        onVisibleChanged: requestPaint()
        function px(p) { return Qt.point(area.x + p.x * k, area.y + p.y * k) }
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const data = planData
            if (!visible || !data)
                return
            ctx.save()
            ctx.beginPath()
            ctx.rect(area.x, area.y, area.width, area.height)
            ctx.clip()
            // The flight path: a bright line with a dark edge, so it reads on any picture.
            const path = data.path || []
            for (const pass of [{ "w": 5, "c": "rgba(0,0,0,0.45)" }, { "w": 2.2, "c": String(Theme.accent) }]) {
                ctx.lineWidth = pass.w
                ctx.strokeStyle = pass.c
                ctx.lineJoin = "round"
                ctx.beginPath()
                let pen = false
                for (let i = 0; i < path.length; ++i) {
                    if (path[i].behind) {
                        pen = false
                        continue
                    }
                    const q = px(path[i])
                    if (pen)
                        ctx.lineTo(q.x, q.y)
                    else
                        ctx.moveTo(q.x, q.y)
                    pen = true
                }
                ctx.stroke()
            }
            // Where the keys go.
            ctx.fillStyle = "white"
            ctx.strokeStyle = String(Theme.accent)
            ctx.lineWidth = 1.5
            for (const d of (data.keyDots || [])) {
                if (d.behind)
                    continue
                const q = px(d)
                ctx.beginPath()
                ctx.arc(q.x, q.y, 3, 0, Math.PI * 2)
                ctx.fill()
                ctx.stroke()
            }
            // The end of the move: an arrowhead-free ring, filled.
            for (let i = path.length - 1; i >= 0; --i) {
                if (path[i].behind)
                    continue
                const q = px(path[i])
                ctx.fillStyle = String(Theme.accent)
                ctx.beginPath()
                ctx.arc(q.x, q.y, 6, 0, Math.PI * 2)
                ctx.fill()
                break
            }
            // The subjects: a target ring with a cross.
            const target = (p, colour, label) => {
                if (!p || p.behind)
                    return
                const q = px(p)
                ctx.strokeStyle = "rgba(0,0,0,0.5)"
                ctx.lineWidth = 4
                ctx.beginPath()
                ctx.arc(q.x, q.y, 13, 0, Math.PI * 2)
                ctx.stroke()
                ctx.strokeStyle = colour
                ctx.lineWidth = 2
                ctx.beginPath()
                ctx.arc(q.x, q.y, 13, 0, Math.PI * 2)
                ctx.moveTo(q.x - 20, q.y)
                ctx.lineTo(q.x - 6, q.y)
                ctx.moveTo(q.x + 6, q.y)
                ctx.lineTo(q.x + 20, q.y)
                ctx.moveTo(q.x, q.y - 20)
                ctx.lineTo(q.x, q.y - 6)
                ctx.moveTo(q.x, q.y + 6)
                ctx.lineTo(q.x, q.y + 20)
                ctx.stroke()
                if (label) {
                    ctx.font = "bold 12px sans-serif"
                    ctx.fillStyle = colour
                    ctx.fillText(label, q.x + 16, q.y - 14)
                }
            }
            if (menu.move.subject && !menu.routed)
                target(data.subject, String(Theme.warning), menu.move.second ? "1" : "")
            if (menu.move.second)
                target(data.second, String(Theme.warning), "2")
            // Route points, numbered.
            if (menu.move.route) {
                const route = data.route || []
                for (let i = 0; i < route.length; ++i) {
                    if (route[i].behind)
                        continue
                    const q = px(route[i])
                    ctx.fillStyle = String(Theme.accent)
                    ctx.beginPath()
                    ctx.arc(q.x, q.y, 9, 0, Math.PI * 2)
                    ctx.fill()
                    ctx.fillStyle = "white"
                    ctx.font = "bold 11px sans-serif"
                    ctx.textAlign = "center"
                    ctx.textBaseline = "middle"
                    ctx.fillText(String(i + 1), q.x, q.y)
                }
            }
            ctx.restore()
        }
    }

    // ---- The panel ----------------------------------------------------------------------------
    Rectangle {
        id: panel
        visible: menu.open
        readonly property rect area: menu.pilot ? menu.pilot.canvasRect : Qt.rect(0, 0, menu.width, menu.height)
        width: Math.min(330, Math.max(240, area.width * 0.4))
        height: Math.min(area.height - Theme.spacingMd * 2, body.implicitHeight + Theme.spacingMd * 2)
        x: area.x + area.width - width - Theme.spacingMd
        y: area.y + Theme.spacingMd
        z: 5
        radius: Theme.c.preview3DFlyHint.radius
        color: Theme.c.preview3DFlyHint.background
        border.width: Theme.c.preview3DFlyHint.borderWidth
        border.color: Theme.c.preview3DFlyHint.border

        // Clicks and the wheel stay on the panel.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => { wheel.accepted = true }
        }

        Flickable {
            id: scroller
            anchors.fill: parent
            anchors.margins: Theme.spacingMd
            clip: true
            contentWidth: width
            contentHeight: body.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height

            Column {
                id: body
                width: scroller.width
                spacing: Theme.spacingSm

                // Title and close.
                Item {
                    width: parent.width
                    height: Math.max(titleText.implicitHeight, closeButton.height)
                    MenuText {
                        id: titleText
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Camera moves")
                        font.weight: Font.DemiBold
                        font.pixelSize: Theme.fontSizeBase
                    }
                    IconButton {
                        id: closeButton
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        glyph: "x"
                        tooltip: qsTr("Close (M or Esc)")
                        onClicked: { menu.open = false; menu.pilot.forceActiveFocus() }
                    }
                }

                // Drone / FPV / Handheld.
                Row {
                    spacing: Theme.spacingXs
                    Repeater {
                        model: menu.groups
                        delegate: ThemedChip {
                            required property var modelData
                            variant: "outline"
                            selected: menu.group === modelData.id
                            text: modelData.name
                            onClicked: menu.chooseGroup(modelData.id)
                        }
                    }
                }

                // The moves in the group.
                Flow {
                    width: parent.width
                    spacing: Theme.spacingXs
                    Repeater {
                        model: menu.catalogue.filter(m => m.group === menu.group)
                        delegate: ThemedChip {
                            required property var modelData
                            variant: "outline"
                            selected: menu.moveId === modelData.id
                            text: modelData.name
                            tooltip: modelData.blurb
                            onClicked: menu.chooseMove(modelData.id)
                        }
                    }
                }

                MenuText {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    opacity: 0.85
                    font.pixelSize: Theme.fontSizeXs
                    text: menu.move.blurb || ""
                }

                // The move seen from above and from the side, so it reads however the camera looks.
                Row {
                    width: parent.width
                    spacing: Theme.spacingSm
                    visible: !!menu.plan.map
                    MapView {
                        width: (parent.width - parent.spacing) / 2
                        height: width * 0.72
                        view: menu.plan.map ? menu.plan.map.top : null
                        kinds: menu.plan.map ? menu.plan.map.markKinds : []
                        side: false
                        caption: qsTr("From above")
                    }
                    MapView {
                        width: (parent.width - parent.spacing) / 2
                        height: width * 0.72
                        view: menu.plan.map ? menu.plan.map.side : null
                        kinds: menu.plan.map ? menu.plan.map.markKinds : []
                        side: true
                        caption: qsTr("From the side")
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.c.preview3DFlyHint.border; opacity: 0.6 }

                // What the move is about.
                PickRow {
                    width: body.width
                    visible: !!menu.move.subject && !menu.routed
                    label: menu.move.second ? qsTr("First subject") : qsTr("Subject")
                    value: menu.plan.subjectName || qsTr("Middle of the view")
                    picking: menu.pilot && menu.pilot.movePick === "subject"
                    clearable: !!menu.plan.subjectPicked
                    pickTip: qsTr("Click a title, video, picture, model or a spot in the picture. Without a pick the move is about the selected clip, or the middle of the view")
                    onPick: menu.startPick("subject")
                    onClear: { EditorState.preview.pilotMoveClear("subject"); menu.pilot.forceActiveFocus() }
                }
                PickRow {
                    width: body.width
                    visible: !!menu.move.second
                    label: qsTr("Second subject")
                    value: menu.plan.secondName || qsTr("Not picked")
                    warn: !menu.plan.secondName
                    picking: menu.pilot && menu.pilot.movePick === "second"
                    clearable: !!menu.plan.secondName
                    pickTip: qsTr("Click what the orbit flows on to")
                    onPick: menu.startPick("second")
                    onClear: { EditorState.preview.pilotMoveClear("second"); menu.pilot.forceActiveFocus() }
                }
                PickRow {
                    width: body.width
                    visible: !!menu.move.route
                    label: qsTr("Route")
                    value: (menu.plan.routeCount || 0) > 0 ? qsTr("%1 points").arg(menu.plan.routeCount)
                                                           : qsTr("Past the subject")
                    picking: menu.pilot && menu.pilot.movePick === "route"
                    pickText: qsTr("Add points")
                    clearable: (menu.plan.routeCount || 0) > 0
                    pickTip: qsTr("Click points in the picture to fly through, in order (on a clip: that spot; elsewhere: on the ground plane). Fly the camera elsewhere to place points out of view")
                    onPick: menu.startPick("route")
                    onClear: { EditorState.preview.pilotMoveClear("route"); menu.pilot.forceActiveFocus() }
                }

                // The move's settings.
                Repeater {
                    model: menu.move.params
                    delegate: Column {
                        id: paramRow
                        required property var modelData
                        width: body.width
                        visible: !(menu.routed && modelData.key === "side")
                        spacing: 2
                        readonly property real current: menu.valueOf(modelData.key)

                        Item {
                            width: parent.width
                            height: paramLabel.implicitHeight
                            MenuText {
                                id: paramLabel
                                text: paramRow.modelData.label
                                font.pixelSize: Theme.fontSizeXs
                            }
                            MenuText {
                                anchors.right: parent.right
                                visible: paramRow.modelData.key !== "side"
                                text: menu.describe(paramRow.modelData, paramRow.current)
                                font.pixelSize: Theme.fontSizeXs
                                opacity: 0.85
                            }
                        }
                        // Direction: two chips.
                        Row {
                            visible: paramRow.modelData.key === "side"
                            spacing: Theme.spacingXs
                            ThemedChip {
                                variant: "outline"
                                selected: paramRow.current < 0
                                text: paramRow.modelData.sideMinus || ""
                                onClicked: { menu.setValue("side", -1); menu.pilot.forceActiveFocus() }
                            }
                            ThemedChip {
                                variant: "outline"
                                selected: paramRow.current >= 0
                                text: paramRow.modelData.sidePlus || ""
                                onClicked: { menu.setValue("side", 1); menu.pilot.forceActiveFocus() }
                            }
                        }
                        ThemedSlider {
                            visible: paramRow.modelData.key !== "side"
                            width: parent.width
                            label: paramRow.modelData.label
                            from: paramRow.modelData.min
                            to: paramRow.modelData.max
                            stepSize: paramRow.modelData.step
                            value: paramRow.current
                            defaultValue: paramRow.modelData.value
                            valueFormatter: (v) => menu.describe(paramRow.modelData, v)
                            onMoved: menu.setValue(paramRow.modelData.key, value)
                            onDefaultRestored: (v) => menu.setValue(paramRow.modelData.key, v)
                            onPressedChanged: if (!pressed) menu.pilot.forceActiveFocus()
                        }
                    }
                }

                // Feel.
                MenuText {
                    text: qsTr("Feel")
                    font.pixelSize: Theme.fontSizeXs
                }
                Flow {
                    width: parent.width
                    spacing: Theme.spacingXs
                    Repeater {
                        model: menu.eases
                        delegate: ThemedChip {
                            required property var modelData
                            variant: "outline"
                            selected: menu.valueOf("ease") === modelData.id
                            text: modelData.name
                            tooltip: modelData.tip
                            onClicked: { menu.setValue("ease", modelData.id); menu.pilot.forceActiveFocus() }
                        }
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.c.preview3DFlyHint.border; opacity: 0.6 }

                // What it will write, or why it cannot.
                MenuText {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    font.pixelSize: Theme.fontSizeXs
                    color: menu.plan.ok === false && menu.plan.error ? Theme.warning : Theme.c.preview3DFlyHint.foreground
                    text: menu.previewing
                          ? qsTr("Previewing… any key or click stops it")
                          : menu.plan.ok
                            ? (menu.move.subject && !menu.routed
                               ? qsTr("Keys: %1 over %2 s from the playhead · subject %3 m away")
                                     .arg(menu.plan.keys || 0)
                                     .arg(Number(menu.plan.seconds || 0).toFixed(1))
                                     .arg(Number(menu.plan.distanceM || 0).toFixed(1))
                               : qsTr("Keys: %1 over %2 s from the playhead")
                                     .arg(menu.plan.keys || 0)
                                     .arg(Number(menu.plan.seconds || 0).toFixed(1)))
                            : (menu.plan.error || "")
                }

                Row {
                    spacing: Theme.spacingSm
                    ThemedButton {
                        variant: "secondary"
                        glyph: menu.previewing ? "square" : "play"
                        text: menu.previewing ? qsTr("Stop") : qsTr("Preview")
                        tooltip: qsTr("Fly the move in the preview (P). Nothing is written")
                        enabled: menu.previewing || !!menu.plan.ok
                        onClicked: menu.preview()
                    }
                    ThemedButton {
                        objectName: "pilotMoveApplyButton"
                        variant: "primary"
                        glyph: "diamond-plus"
                        text: qsTr("Add move")
                        tooltip: qsTr("Write the move as camera keys from the playhead. One undo step; every key can be moved afterwards")
                        enabled: !!menu.plan.ok && !menu.previewing
                        onClicked: menu.apply()
                    }
                    IconButton {
                        glyph: "undo"
                        tooltip: qsTr("This move's settings back to how it comes")
                        onClicked: { menu.resetMove(); menu.pilot.forceActiveFocus() }
                    }
                }

                MenuText {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    opacity: 0.7
                    font.pixelSize: Theme.fontSizeXs
                    text: qsTr("The move starts where the camera is now: fly there first, then add it.")
                }
            }
        }
    }

    // One small view of the move: the path, its keys, the subjects (rings) and route points, and a
    // triangle where the camera starts, pointing along its heading (up from above, right from the
    // side).
    component MapView: Rectangle {
        id: mapView
        property var view: null
        property var kinds: []
        property bool side: false
        property string caption
        radius: 4
        color: Qt.rgba(0, 0, 0, 0.28)
        border.width: 1
        border.color: Theme.c.preview3DFlyHint.border

        Canvas {
            id: mapCanvas
            anchors.fill: parent
            readonly property var v: mapView.view
            onVChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                const v = mapView.view
                if (!v)
                    return
                // Fit the unit square into the box, keeping the shape.
                const s = Math.min(width, height)
                const ox = (width - s) / 2
                const oy = (height - s) / 2
                const at = (p) => Qt.point(ox + p.x * s, oy + p.y * s)
                // The ground line from the side.
                if (mapView.side) {
                    ctx.strokeStyle = "rgba(255,255,255,0.12)"
                    ctx.lineWidth = 1
                    const st = at(v.start)
                    ctx.beginPath()
                    ctx.moveTo(0, st.y)
                    ctx.lineTo(width, st.y)
                    ctx.stroke()
                }
                ctx.strokeStyle = String(Theme.accent)
                ctx.lineWidth = 2
                ctx.lineJoin = "round"
                ctx.beginPath()
                for (let i = 0; i < v.path.length; ++i) {
                    const q = at(v.path[i])
                    if (i === 0)
                        ctx.moveTo(q.x, q.y)
                    else
                        ctx.lineTo(q.x, q.y)
                }
                ctx.stroke()
                ctx.fillStyle = "white"
                for (const k of v.keys) {
                    const q = at(k)
                    ctx.beginPath()
                    ctx.arc(q.x, q.y, 1.6, 0, Math.PI * 2)
                    ctx.fill()
                }
                if (v.path.length > 0) {
                    const end = at(v.path[v.path.length - 1])
                    ctx.fillStyle = String(Theme.accent)
                    ctx.beginPath()
                    ctx.arc(end.x, end.y, 3.5, 0, Math.PI * 2)
                    ctx.fill()
                }
                let route = 0
                for (let i = 0; i < v.marks.length; ++i) {
                    const q = at(v.marks[i])
                    const kind = mapView.kinds[i] || "subject"
                    if (kind === "route") {
                        route += 1
                        ctx.fillStyle = String(Theme.accent)
                        ctx.beginPath()
                        ctx.arc(q.x, q.y, 6, 0, Math.PI * 2)
                        ctx.fill()
                        ctx.fillStyle = "white"
                        ctx.font = "bold 8px sans-serif"
                        ctx.textAlign = "center"
                        ctx.textBaseline = "middle"
                        ctx.fillText(String(route), q.x, q.y)
                    } else {
                        ctx.strokeStyle = String(Theme.warning)
                        ctx.lineWidth = 1.5
                        ctx.beginPath()
                        ctx.arc(q.x, q.y, 5, 0, Math.PI * 2)
                        ctx.moveTo(q.x - 8, q.y)
                        ctx.lineTo(q.x + 8, q.y)
                        ctx.moveTo(q.x, q.y - 8)
                        ctx.lineTo(q.x, q.y + 8)
                        ctx.stroke()
                    }
                }
                // The camera at the start.
                const c = at(v.start)
                ctx.fillStyle = "white"
                ctx.strokeStyle = "rgba(0,0,0,0.6)"
                ctx.lineWidth = 1
                ctx.beginPath()
                if (mapView.side) {
                    ctx.moveTo(c.x + 7, c.y)
                    ctx.lineTo(c.x - 4, c.y - 5)
                    ctx.lineTo(c.x - 4, c.y + 5)
                } else {
                    ctx.moveTo(c.x, c.y - 7)
                    ctx.lineTo(c.x - 5, c.y + 4)
                    ctx.lineTo(c.x + 5, c.y + 4)
                }
                ctx.closePath()
                ctx.fill()
                ctx.stroke()
            }
        }
        MenuText {
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 3
            font.pixelSize: Theme.fontSizeXs - 1
            opacity: 0.7
            text: mapView.caption
        }
    }

    component MenuText: Text {
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeSm
        color: Theme.c.preview3DFlyHint.foreground
    }

    // A "Subject: name [Pick] [x]" line.
    component PickRow: Item {
        id: row
        property string label
        property string value
        property bool warn: false
        property bool picking: false
        property bool clearable: false
        property string pickText: qsTr("Pick")
        property string pickTip
        signal pick()
        signal clear()
        height: Math.max(rowText.implicitHeight, pickChip.height)

        MenuText {
            id: rowText
            anchors.left: parent.left
            anchors.right: buttons.left
            anchors.rightMargin: Theme.spacingSm
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight
            font.pixelSize: Theme.fontSizeXs
            textFormat: Text.PlainText
            text: row.label + ": " + row.value
            color: row.warn ? Theme.warning : Theme.c.preview3DFlyHint.foreground
        }
        Row {
            id: buttons
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.spacingXs
            ThemedChip {
                id: pickChip
                variant: "outline"
                selected: row.picking
                text: row.picking ? qsTr("Click in the picture…") : row.pickText
                tooltip: row.pickTip
                onClicked: row.pick()
            }
            IconButton {
                visible: row.clearable
                glyph: "x"
                tooltip: qsTr("Forget it")
                onClicked: row.clear()
            }
        }
    }
}
