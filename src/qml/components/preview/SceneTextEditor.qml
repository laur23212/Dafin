pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import Drift

// Dafin: editing a Scene Title's words in place on the preview — its title and other texts, fixed
// words such as "WINDOWS", and each key of a keyboard shortcut title. A double-click on a text (or a
// click on a selected title) opens it with the caret where the click landed; the native painter
// keeps drawing the words, this item draws only the caret, the selection and a dashed frame.
//
// A hidden TextEdit owns the text, the keys and the input method. Every change goes to
// EditorState.updateSceneTextEdit, which redraws the title; the whole edit is one undo step
// (beginSceneTextEdit / endSceneTextEdit). Caret positions come from the painter's layout of the
// text (sceneTextSlots: "bounds", design px). Esc cancels, Enter or a click outside keeps it, Tab
// moves to the next text of the same title.
//
// Dafin, a text box like Filmora's: a text that wraps in a box (slot "wraps") shows the box itself,
// its width, not just the ink. The side handles change the width the words wrap at, the corner
// handles the font size, and Enter starts a new line (Ctrl+Enter, or a click outside, keeps the
// edit). The caret and the selection follow the lines (slot "tops" / "heights").
Item {
    id: root

    // The canvas rect inside this item's parent, which the project's px map onto.
    property Item canvas

    property bool active: false
    property int editTrack: -1
    property int editClip: -1
    property string slotId: ""
    property var slot: ({})
    // Why the last keystroke was not drawn (a key the keyboard dictionary does not know, …).
    property string error: ""

    anchors.fill: parent
    visible: active

    readonly property real projectW: {
        void EditorState.tracksRevision
        return Math.max(1, EditorState.projectFile.projectWidth())
    }
    readonly property real projectH: {
        void EditorState.tracksRevision
        return Math.max(1, EditorState.projectFile.projectHeight())
    }

    function toItem(p) {
        return Qt.point(canvas.x + p.x * canvas.width / projectW, canvas.y + p.y * canvas.height / projectH)
    }
    function toCanvas(p) {
        return Qt.point((p.x - canvas.x) * projectW / Math.max(1, canvas.width),
                        (p.y - canvas.y) * projectH / Math.max(1, canvas.height))
    }

    function clipBox(track, clip) {
        for (const b of EditorState.preview.clipsAtPlayhead()) {
            if (b.track === track && b.clip === clip)
                return b
        }
        return null
    }

    // The scene's canvas sits in the clip's box fitted by height and centred (the painter's rule).
    // Rotation is left out: a turned title is edited in its upright frame.
    function fitOf(box, row) {
        if (!box || !row || !(row.sceneHeight > 0))
            return null
        const s = box.height / row.sceneHeight
        return { "s": s, "ox": box.x + (box.width - row.sceneWidth * s) / 2, "oy": box.y }
    }
    function designToItem(fit, x, y) {
        return toItem(Qt.point(fit.ox + x * fit.s, fit.oy + y * fit.s))
    }
    function itemToDesign(fit, p) {
        const c = toCanvas(p)
        return Qt.point((c.x - fit.ox) / fit.s, (c.y - fit.oy) / fit.s)
    }
    // A slot's box on this item, slack included so thin text is easy to hit.
    function slotRect(fit, row, slack) {
        if (!fit || !row.box || row.box.length !== 4)
            return null
        const a = designToItem(fit, row.box[0], row.box[1])
        const b = designToItem(fit, row.box[0] + row.box[2], row.box[1] + row.box[3])
        return Qt.rect(a.x - slack, a.y - slack, b.x - a.x + 2 * slack, b.y - a.y + 2 * slack)
    }
    function contains(r, p) {
        return !!r && p.x >= r.x && p.x <= r.x + r.width && p.y >= r.y && p.y <= r.y + r.height
    }

    // The text of this title under an item point: the smallest box that has it.
    function slotAt(rows, box, p) {
        let best = null
        let bestArea = Infinity
        for (const row of rows) {
            const r = slotRect(fitOf(box, row), row, 4)
            if (!contains(r, p))
                continue
            const area = r.width * r.height
            if (area < bestArea) {
                best = row
                bestArea = area
            }
        }
        return best
    }

    // The caret index nearest to an item point (core caretIndexAt: never inside a surrogate pair).
    // A wrapped text: the nearest line first, then the nearest stop on it.
    function caretAt(p) {
        const fit = fitOf(clipBox(root.editTrack, root.editClip), root.slot)
        const b = root.slot.bounds || []
        const text = proxy.text
        if (!fit || b.length !== text.length + 1)
            return text.length
        const dp = itemToDesign(fit, p)
        const x = dp.x
        const tops = root.slot.tops || []
        const heights = root.slot.heights || []
        const lined = tops.length === b.length && heights.length === b.length
        let lineTop = 0
        if (lined) {
            let bestLine = Infinity
            for (let i = 0; i < tops.length; ++i) {
                const d = Math.abs(tops[i] + heights[i] / 2 - dp.y)
                if (d < bestLine) {
                    bestLine = d
                    lineTop = tops[i]
                }
            }
        }
        let best = -1
        let bestD = Infinity
        for (let i = 0; i < b.length; ++i) {
            const c = text.charCodeAt(i)
            if (i > 0 && i < text.length && c >= 0xDC00 && c <= 0xDFFF)
                continue
            if (lined && tops[i] !== lineTop)
                continue
            const d = Math.abs(b[i] - x)
            if (d < bestD) {
                best = i
                bestD = d
            }
        }
        return best < 0 ? text.length : best
    }

    function wordAt(text, pos) {
        // A letter of any script (it has a case), a digit or _.
        const isWord = i => i >= 0 && i < text.length
                            && (/\w/.test(text[i]) || text[i].toLowerCase() !== text[i].toUpperCase())
        let s = pos
        let e = pos
        if (!isWord(pos) && isWord(pos - 1))
            s = e = pos - 1
        while (s > 0 && isWord(s - 1))
            --s
        while (isWord(e))
            ++e
        if (s === e && pos < text.length)
            e = pos + 1
        return { "start": s, "end": e }
    }

    property int geometryRevision: 0
    function refreshSlot() {
        if (!root.active)
            return
        for (const row of EditorState.sceneTextSlots(root.editTrack, root.editClip)) {
            if (row.id === root.slotId) {
                root.slot = row
                break
            }
        }
        root.geometryRevision++
    }

    // scenePos: where the click landed (window coordinates). False when no text of the title is there.
    function start(trackIndex, clipIndex, scenePos) {
        const data = EditorState.clipAt(trackIndex, clipIndex)
        if (!data || data.kind !== "scene")
            return false
        if (root.active)
            root.commit()
        EditorState.playing = false
        // The texts are measured at rest: the playhead goes into the title's hold if it is not there.
        const t = EditorState.sceneEditTime(trackIndex, clipIndex)
        const now = EditorState.playheadSeconds
        if (t.seconds !== undefined && (now < t.from || now > t.to))
            EditorState.playheadSeconds = t.seconds
        const rows = EditorState.sceneTextSlots(trackIndex, clipIndex)
        const p = root.mapFromItem(null, scenePos.x, scenePos.y)
        const row = root.slotAt(rows, root.clipBox(trackIndex, clipIndex), p)
        if (!row)
            return false
        EditorState.selectClip(trackIndex, clipIndex)
        if (!EditorState.beginSceneTextEdit(trackIndex, clipIndex))
            return false
        root.editTrack = trackIndex
        root.editClip = clipIndex
        root.openSlot(row, p)
        return true
    }

    // Puts the caret into one text of the title being edited (at item point p, else at its end).
    function openSlot(row, p) {
        root._loading = true
        root.slotId = row.id
        root.slot = row
        root.error = ""
        proxy.text = row.value
        root.active = true
        proxy.cursorPosition = p ? root.caretAt(p) : proxy.length
        root._loading = false
        root._starting = true
        proxy.forceActiveFocus()
        root.geometryRevision++
        // Whatever took focus in the same gesture gets it back; focus lost after this is the user leaving.
        Qt.callLater(function () {
            if (root.active && !proxy.activeFocus)
                proxy.forceActiveFocus()
            root._starting = false
        })
    }

    function nextSlot(step) {
        const rows = EditorState.sceneTextSlots(root.editTrack, root.editClip)
        const at = rows.findIndex(r => r.id === root.slotId)
        if (rows.length < 2 || at < 0)
            return
        const row = rows[(at + step + rows.length) % rows.length]
        root.openSlot(row, null)
        proxy.selectAll()
    }

    property bool _loading: false
    property bool _starting: false

    function push() {
        if (!root.active || root._loading)
            return
        if (root.slot.kind === "key" && /\+|\s(or|then)\s/i.test(proxy.text)) {
            root.error = qsTr("One key per box. Add or remove keys in Properties › Template › Shortcut.")
            return
        }
        const r = EditorState.updateSceneTextEdit(root.slotId, proxy.text)
        root.error = r.ok ? "" : (r.error || qsTr("This text can't be drawn"))
        Qt.callLater(root.refreshSlot)
    }

    function commit() {
        root.finish(true)
    }
    function cancel() {
        root.finish(false)
    }
    function finish(accept) {
        if (!root.active)
            return
        if (accept && proxy.preeditText !== "")
            Qt.inputMethod.commit()
        root.active = false
        root.error = ""
        EditorState.endSceneTextEdit(accept)
        proxy.focus = false
        Qt.inputMethod.hide()
    }

    function handleTap(pos, count, extend) {
        if (!root.active)
            return
        const box = root.clipBox(root.editTrack, root.editClip)
        // A text with a box: anywhere in the box is still this text (Filmora).
        const own = root.wraps && root.frameRect
                ? Qt.rect(root.frameRect.x - 4, root.frameRect.y - 4, root.frameRect.width + 8, root.frameRect.height + 8)
                : root.slotRect(root.fitOf(box, root.slot), root.slot, 4)
        if (!root.contains(own, pos)) {
            // Another text of the same title: edit that one (same undo step).
            const rows = EditorState.sceneTextSlots(root.editTrack, root.editClip)
            const other = root.slotAt(rows, box, pos)
            if (other) {
                root.openSlot(other, pos)
                return
            }
            // Anywhere else: keep the edit and pick what is under the click, in the same click.
            root.commit()
            const cp = root.toCanvas(pos)
            const hit = EditorState.preview.visibleClipAtCanvasPoint(cp.x, cp.y)
            if (hit && hit.track !== undefined)
                EditorState.selectClip(hit.track, hit.clip)
            return
        }
        const at = root.caretAt(pos)
        if (count >= 3) {
            proxy.selectAll()
        } else if (count === 2) {
            const w = root.wordAt(proxy.text, at)
            proxy.select(w.start, w.end)
        } else if (extend) {
            proxy.select(proxy.selectionStart === proxy.cursorPosition ? proxy.selectionEnd : proxy.selectionStart, at)
        } else {
            proxy.cursorPosition = at
        }
        proxy.forceActiveFocus()
    }

    Component.onDestruction: {
        if (root.active)
            EditorState.endSceneTextEdit(true)
    }

    Connections {
        target: EditorState
        function onPlayingChanged() {
            if (EditorState.playing)
                root.commit()
        }
        function onPlayheadSecondsChanged() {
            if (!root._loading)
                root.commit()
        }
        function onSelectionChanged() {
            if (root.active && (EditorState.selectedTrack !== root.editTrack
                                || EditorState.selectedClip !== root.editClip))
                root.commit()
        }
        function onTracksChanged() { root.geometryRevision++ }
    }

    Item {
        id: noHit
        width: 0
        height: 0
    }

    // Never drawn and never takes the pointer: it holds the text, the keys and the input method.
    TextEdit {
        id: proxy
        width: 1
        x: root.caretX
        y: root.caretTop
        opacity: 0
        containmentMask: noHit
        textFormat: TextEdit.PlainText
        wrapMode: TextEdit.NoWrap
        color: "transparent"
        selectionColor: "transparent"
        selectedTextColor: "transparent"
        cursorDelegate: Item { }
        selectByMouse: false
        persistentSelection: true
        activeFocusOnPress: false
        font.pixelSize: Math.max(8, Math.round(root.caretHeight))

        onTextChanged: root.push()
        onCursorPositionChanged: root.geometryRevision++
        onSelectionStartChanged: root.geometryRevision++
        onSelectionEndChanged: root.geometryRevision++

        onActiveFocusChanged: {
            if (!activeFocus && root.active && !root._starting)
                root.commit()
        }

        Keys.onPressed: event => {
            switch (event.key) {
            case Qt.Key_Escape:
                root.cancel()
                event.accepted = true
                break
            case Qt.Key_Return:
            case Qt.Key_Enter:
                // Dafin: a text with a box takes a new line on Enter (the field inserts it);
                // Ctrl+Enter, or a text without a box, keeps the edit.
                if (root.wraps && !(event.modifiers & (Qt.ControlModifier | Qt.MetaModifier))) {
                    event.accepted = false
                    break
                }
                root.commit()
                event.accepted = true
                break
            case Qt.Key_Tab:
                root.nextSlot(1)
                event.accepted = true
                break
            case Qt.Key_Backtab:
                root.nextSlot(-1)
                event.accepted = true
                break
            }
        }
        // Escape, Enter, Tab and the field's own undo would otherwise go to the app's shortcuts.
        Keys.onShortcutOverride: event => {
            const ctrl = (event.modifiers & (Qt.ControlModifier | Qt.MetaModifier)) !== 0
            if (event.key === Qt.Key_Escape || event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                    || event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab
                    || (ctrl && (event.key === Qt.Key_Z || event.key === Qt.Key_Y || event.key === Qt.Key_A)))
                event.accepted = true
        }
    }

    // ---- what is drawn: frame, selection, caret ---------------------------------------------
    readonly property var fit: {
        void geometryRevision
        return active ? fitOf(clipBox(editTrack, editClip), slot) : null
    }
    // Dafin: a text with a box (Filmora): the frame is the box, as wide as the words wrap (centred on
    // the drawn text), as tall as the text. `liveWrap` follows a side handle while it is dragged.
    readonly property bool wraps: !!slot.wraps
    property real liveWrap: -1
    readonly property var frameRect: {
        void geometryRevision
        if (!fit)
            return null
        const ink = slotRect(fit, slot, 3)
        const w = liveWrap > 0 ? liveWrap : (slot.wrapWidth || 0)
        if (!ink || !wraps || !(w > 0))
            return ink
        const cx = slot.box[0] + slot.box[2] / 2
        const a = designToItem(fit, cx - w / 2, slot.box[1])
        const b = designToItem(fit, cx + w / 2, slot.box[1] + slot.box[3])
        return Qt.rect(Math.min(a.x, ink.x), ink.y, Math.max(b.x, ink.x + ink.width) - Math.min(a.x, ink.x), ink.height)
    }
    readonly property var bounds: slot.bounds || []
    readonly property bool hasBounds: fit !== null && bounds.length === proxy.text.length + 1
    // Dafin: each caret position's line, once the text wraps onto several lines.
    readonly property var tops: slot.tops || []
    readonly property var heights: slot.heights || []
    readonly property bool multiLine: hasBounds && tops.length === bounds.length && heights.length === bounds.length
    function boundX(i) {
        const b = root.bounds
        if (!root.fit || b.length === 0)
            return 0
        return root.designToItem(root.fit, b[Math.max(0, Math.min(b.length - 1, i))], 0).x
    }
    function clampIndex(i) {
        return Math.max(0, Math.min(root.bounds.length - 1, i))
    }
    function lineTopAt(i) {
        if (!root.multiLine)
            return root.frameRect ? root.frameRect.y + 3 : 0
        return root.designToItem(root.fit, 0, root.tops[clampIndex(i)]).y
    }
    function lineHeightAt(i) {
        if (!root.multiLine)
            return root.frameRect ? Math.max(4, root.frameRect.height - 6) : 0
        const k = clampIndex(i)
        return Math.max(4, root.designToItem(root.fit, 0, root.tops[k] + root.heights[k]).y - lineTopAt(k))
    }
    readonly property real caretTop: {
        void geometryRevision
        return lineTopAt(proxy.cursorPosition)
    }
    readonly property real caretHeight: {
        void geometryRevision
        return lineHeightAt(proxy.cursorPosition)
    }
    readonly property real caretX: {
        void geometryRevision
        return hasBounds ? boundX(proxy.cursorPosition) : (frameRect ? frameRect.x + frameRect.width : 0)
    }
    // The selection as one rectangle per line it covers.
    readonly property var selectionRects: {
        void geometryRevision
        const s = Math.min(proxy.selectionStart, proxy.selectionEnd)
        const e = Math.max(proxy.selectionStart, proxy.selectionEnd)
        if (!active || !hasBounds || s === e)
            return []
        if (!multiLine)
            return [Qt.rect(boundX(s), caretTop, boundX(e) - boundX(s), caretHeight)]
        const out = []
        const seg = (a, b) => Qt.rect(boundX(a), lineTopAt(a), Math.max(2, boundX(b) - boundX(a)), lineHeightAt(a))
        let from = s
        for (let i = s + 1; i <= e; ++i) {
            if (tops[i] !== tops[from]) { // i starts the next line: [from, i - 1] is on this one
                out.push(seg(from, i - 1))
                from = i
            }
        }
        if (tops[e] === tops[from] && from < e)
            out.push(seg(from, e))
        return out
    }

    Shape {
        anchors.fill: parent
        visible: root.active && !!root.frameRect
        ShapePath {
            strokeColor: root.error !== "" ? Theme.destructive : Theme.c.transformOverlayBoxBorder.borderSelected
            strokeWidth: 1
            strokeStyle: ShapePath.DashLine
            dashPattern: [4, 3]
            fillColor: "transparent"
            PathPolyline {
                path: root.frameRect ? [Qt.point(root.frameRect.x, root.frameRect.y),
                                        Qt.point(root.frameRect.x + root.frameRect.width, root.frameRect.y),
                                        Qt.point(root.frameRect.x + root.frameRect.width, root.frameRect.y + root.frameRect.height),
                                        Qt.point(root.frameRect.x, root.frameRect.y + root.frameRect.height),
                                        Qt.point(root.frameRect.x, root.frameRect.y)] : []
            }
        }
    }

    Repeater {
        model: root.selectionRects
        delegate: Rectangle {
            required property var modelData
            x: modelData.x
            y: modelData.y
            width: modelData.width
            height: modelData.height
            color: Theme.c.transformOverlayBoxBorder.borderSelected
            opacity: 0.35
        }
    }

    Rectangle {
        id: caret
        visible: root.active && proxy.selectionStart === proxy.selectionEnd && blink.on
        x: root.caretX - width / 2
        y: root.caretTop
        width: 2
        height: root.caretHeight
        color: "white"
        border.width: 0
        Rectangle { // a dark edge, so the caret shows on light text too
            anchors.fill: parent
            anchors.margins: -1
            z: -1
            color: "black"
            opacity: 0.6
        }
        Timer {
            id: blink
            property bool on: true
            interval: 530
            repeat: true
            running: root.active
            onRunningChanged: on = true
            onTriggered: on = !on
        }
        Connections {
            target: proxy
            function onCursorPositionChanged() { blink.on = true; blink.restart() }
        }
    }

    // Why the last keystroke could not be drawn, under the frame.
    Rectangle {
        visible: root.active && root.error !== "" && !!root.frameRect
        x: root.frameRect ? root.frameRect.x : 0
        y: root.frameRect ? root.frameRect.y + root.frameRect.height + 4 : 0
        width: Math.min(root.width - x - 8, errorText.implicitWidth + 12)
        height: errorText.implicitHeight + 8
        radius: 4
        color: Theme.destructive
        Text {
            id: errorText
            anchors.fill: parent
            anchors.margins: 4
            wrapMode: Text.WordWrap
            color: "white"
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            text: root.error
        }
    }

    Item {
        anchors.fill: parent

        HoverHandler {
            acceptedDevices: PointerDevice.Mouse
            cursorShape: Qt.IBeamCursor
        }
        TapHandler {
            id: plainTap
            acceptedModifiers: Qt.NoModifier
            onTapped: eventPoint => root.handleTap(eventPoint.position, plainTap.tapCount, false)
        }
        TapHandler {
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            acceptedModifiers: Qt.ShiftModifier
            onTapped: eventPoint => root.handleTap(eventPoint.position, 1, true)
        }
        DragHandler {
            target: null
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            acceptedButtons: Qt.LeftButton
            property int anchorPos: 0
            onActiveChanged: {
                if (active)
                    anchorPos = root.caretAt(centroid.pressPosition)
            }
            onCentroidChanged: {
                if (active)
                    proxy.select(anchorPos, root.caretAt(centroid.position))
            }
        }
    }

    // ---- Dafin: the box's handles (Filmora) ------------------------------------------------------
    // Sides: the width the words wrap at (the box stays centred on the text, so both edges move).
    // Corners: the font size, by how far the pointer moved from the box's centre. Each drag redraws
    // as it goes and is part of the edit's one undo step.
    property real _dragWrap: -1
    property real _dragSize: -1
    function queueBox(wrap, size) {
        root._dragWrap = wrap
        root._dragSize = size
        if (!boxPush.running)
            boxPush.start()
    }
    function pushBox() {
        if (!root.active || (root._dragWrap <= 0 && root._dragSize <= 0))
            return
        const r = EditorState.updateSceneTextBox(root.slotId, root._dragWrap, root._dragSize)
        root.error = r.ok ? "" : (r.error || "")
        root._dragWrap = -1
        root._dragSize = -1
        Qt.callLater(root.refreshSlot)
    }
    Timer {
        id: boxPush
        interval: 40
        onTriggered: root.pushBox()
    }

    Repeater {
        model: [
            { "id": "l", "fx": 0, "fy": 0.5, "side": -1, "cursor": Qt.SizeHorCursor },
            { "id": "r", "fx": 1, "fy": 0.5, "side": 1, "cursor": Qt.SizeHorCursor },
            { "id": "tl", "fx": 0, "fy": 0, "side": 0, "cursor": Qt.SizeFDiagCursor },
            { "id": "tr", "fx": 1, "fy": 0, "side": 0, "cursor": Qt.SizeBDiagCursor },
            { "id": "bl", "fx": 0, "fy": 1, "side": 0, "cursor": Qt.SizeBDiagCursor },
            { "id": "br", "fx": 1, "fy": 1, "side": 0, "cursor": Qt.SizeFDiagCursor }
        ]
        delegate: Item {
            id: grip
            required property var modelData
            readonly property bool isSide: modelData.side !== 0
            visible: root.active && root.wraps && !!root.frameRect
            width: 10
            height: 10
            x: root.frameRect ? root.frameRect.x + root.frameRect.width * modelData.fx - width / 2 : 0
            y: root.frameRect ? root.frameRect.y + root.frameRect.height * modelData.fy - height / 2 : 0
            z: 10

            Rectangle { // squares on the sides, dots on the corners, as the transform box draws them
                anchors.fill: parent
                radius: grip.isSide ? 2 : width / 2
                color: Theme.c.transformOverlayBoxBorder.borderSelected
                border.width: 1
                border.color: "white"
            }

            MouseArea {
                anchors.fill: parent
                anchors.margins: -8
                hoverEnabled: true
                preventStealing: true
                cursorShape: grip.modelData.cursor
                property point press
                property real startWrap: 0
                property real startSize: 0
                property real startDist: 1
                property point centre
                property real pxPerDesign: 1
                onPressed: mouse => {
                    press = mapToItem(root, mouse.x, mouse.y)
                    startWrap = root.slot.wrapWidth || 0
                    startSize = root.slot.size || 0
                    const f = root.frameRect
                    centre = Qt.point(f.x + f.width / 2, f.y + f.height / 2)
                    startDist = Math.max(4, Math.hypot(press.x - centre.x, press.y - centre.y))
                    pxPerDesign = root.fit ? root.fit.s * root.canvas.width / root.projectW : 1
                }
                onPositionChanged: mouse => {
                    if (!pressed)
                        return
                    const p = mapToItem(root, mouse.x, mouse.y)
                    if (grip.isSide) {
                        const w = Math.max(40, startWrap + 2 * grip.modelData.side * (p.x - press.x) / Math.max(0.01, pxPerDesign))
                        root.liveWrap = w
                        root.queueBox(w, -1)
                    } else if (startSize > 0) {
                        const k = Math.hypot(p.x - centre.x, p.y - centre.y) / startDist
                        root.queueBox(-1, Math.max(8, Math.round(startSize * k)))
                    }
                }
                onReleased: {
                    boxPush.stop()
                    root.pushBox()
                    root.liveWrap = -1
                    proxy.forceActiveFocus()
                }
                onCanceled: {
                    boxPush.stop()
                    root.pushBox()
                    root.liveWrap = -1
                }
            }
        }
    }
}
