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
    function caretAt(p) {
        const fit = fitOf(clipBox(root.editTrack, root.editClip), root.slot)
        const b = root.slot.bounds || []
        const text = proxy.text
        if (!fit || b.length !== text.length + 1)
            return text.length
        const x = itemToDesign(fit, p).x
        let best = 0
        let bestD = Math.abs(b[0] - x)
        for (let i = 1; i < b.length; ++i) {
            const c = text.charCodeAt(i)
            if (i < text.length && c >= 0xDC00 && c <= 0xDFFF)
                continue
            const d = Math.abs(b[i] - x)
            if (d < bestD) {
                best = i
                bestD = d
            }
        }
        return best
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
        const own = root.slotRect(root.fitOf(box, root.slot), root.slot, 4)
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
    readonly property var frameRect: {
        void geometryRevision
        return fit ? slotRect(fit, slot, 3) : null
    }
    readonly property var bounds: slot.bounds || []
    readonly property bool hasBounds: fit !== null && bounds.length === proxy.text.length + 1
    function boundX(i) {
        const b = root.bounds
        if (!root.fit || b.length === 0)
            return 0
        return root.designToItem(root.fit, b[Math.max(0, Math.min(b.length - 1, i))], 0).x
    }
    readonly property real caretTop: frameRect ? frameRect.y + 3 : 0
    readonly property real caretHeight: frameRect ? Math.max(4, frameRect.height - 6) : 0
    readonly property real caretX: {
        void geometryRevision
        return hasBounds ? boundX(proxy.cursorPosition) : (frameRect ? frameRect.x + frameRect.width : 0)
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

    Rectangle {
        visible: root.active && root.hasBounds && proxy.selectionStart !== proxy.selectionEnd
        x: Math.min(root.boundX(proxy.selectionStart), root.boundX(proxy.selectionEnd))
        width: Math.abs(root.boundX(proxy.selectionEnd) - root.boundX(proxy.selectionStart))
        y: root.caretTop
        height: root.caretHeight
        color: Theme.c.transformOverlayBoxBorder.borderSelected
        opacity: 0.35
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
}
