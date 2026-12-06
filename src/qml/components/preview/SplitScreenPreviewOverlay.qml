import QtQuick
import Drift

// Dafin: the cells of the split screen under the playhead on the preview (AppController::
// splitScreenOverlay), placed as in Filmora:
//  - outlined and numbered, with "Drop media here" on the empty ones, while that split screen is
//    selected or while a video or picture is being dragged (drops are PreviewDropOverlay's: planDrop
//    finds the cell and fills it);
//  - a click on a cell selects the split screen and picks the cell (EditorState.splitScreenCell),
//    outlined in full colour with the cell bar under it: zoom slider with − and +, mute for a video,
//    empty the cell, close;
//  - a drag inside a filled cell slides its media there (it always keeps covering the cell), one undo
//    step per drag (setSplitScreenCellView inside begin/commitPreviewDrag).
// A click on another clip drawn over the split screen (a title, a sticker) goes through to it.
// Nothing here while playing.
Item {
    id: root

    property int revision: 0
    readonly property bool dragging: EditorState.draggingAssetIndex >= 0
    readonly property var overlay: {
        void root.revision
        void EditorState.tracksRevision
        void EditorState.playheadSeconds
        if (EditorState.playing)
            return ({})
        return EditorState.splitScreenOverlay()
    }
    readonly property var cells: root.overlay.cells || []
    readonly property bool selected: !!root.overlay.selected
    readonly property int splitTrack: root.overlay.track !== undefined ? root.overlay.track : -1
    readonly property int splitClip: root.overlay.clip !== undefined ? root.overlay.clip : -1
    readonly property int pickedCell: {
        void root.revision
        return root.selected ? EditorState.splitScreenCell : -1
    }
    readonly property var pickedData: root.pickedCell >= 0 && root.pickedCell < root.cells.length
                                      ? root.cells[root.pickedCell] : null
    // The picked cell's media: zoom and pan (splitScreenCellView).
    readonly property var view: {
        void root.revision
        void EditorState.tracksRevision
        if (!root.pickedData || !root.pickedData.filled)
            return ({})
        return EditorState.splitScreenCellView(root.splitTrack, root.splitClip, root.pickedCell)
    }

    // Canvas px per item px.
    readonly property real canvasPerPx: root.width > 0 ? Math.max(1, EditorState.projectFile.projectWidth()) / root.width : 1

    visible: root.cells.length > 0

    Connections {
        target: EditorState
        function onSelectionChanged() { root.revision++ }
        function onSplitScreenCellChanged() { root.revision++ }
    }

    // ---- geometry ---------------------------------------------------------------------------

    function pointInCell(cell, fx, fy) {
        const pts = cell.points || []
        let inside = false
        for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
            const xi = pts[i].x, yi = pts[i].y, xj = pts[j].x, yj = pts[j].y
            if (((yi > fy) !== (yj > fy)) && (fx < (xj - xi) * (fy - yi) / (yj - yi) + xi))
                inside = !inside
        }
        return inside
    }

    function cellAt(px, py) {
        if (root.width <= 0 || root.height <= 0)
            return -1
        const fx = px / root.width
        const fy = py / root.height
        for (let i = 0; i < root.cells.length; ++i) {
            if (root.pointInCell(root.cells[i], fx, fy))
                return i
        }
        return -1
    }

    // The cell's box in item px.
    function cellBox(cell) {
        const pts = (cell && cell.points) || []
        let minX = 1, maxX = 0, minY = 1, maxY = 0
        for (let j = 0; j < pts.length; ++j) {
            minX = Math.min(minX, pts[j].x)
            maxX = Math.max(maxX, pts[j].x)
            minY = Math.min(minY, pts[j].y)
            maxY = Math.max(maxY, pts[j].y)
        }
        return Qt.rect(minX * root.width, minY * root.height, Math.max(0, maxX - minX) * root.width,
                       Math.max(0, maxY - minY) * root.height)
    }

    // ---- outlines ---------------------------------------------------------------------------

    Canvas {
        id: outlines
        anchors.fill: parent
        visible: root.selected || root.dragging

        Connections {
            target: root
            function onOverlayChanged() { outlines.requestPaint() }
            function onPickedCellChanged() { outlines.requestPaint() }
        }
        onVisibleChanged: if (visible) requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const accent = Theme.c.effectTemplateCard.accent
            const numberSize = Math.max(11, Math.min(22, height * 0.05))
            ctx.textAlign = "center"
            ctx.textBaseline = "middle"
            for (let i = 0; i < root.cells.length; ++i) {
                const cell = root.cells[i]
                const points = cell.points || []
                if (points.length < 3)
                    continue
                const picked = i === root.pickedCell
                let minX = 1, maxX = 0, minY = 1, maxY = 0
                ctx.beginPath()
                for (let j = 0; j < points.length; ++j) {
                    const x = points[j].x * width
                    const y = points[j].y * height
                    if (j === 0)
                        ctx.moveTo(x, y)
                    else
                        ctx.lineTo(x, y)
                    minX = Math.min(minX, points[j].x)
                    maxX = Math.max(maxX, points[j].x)
                    minY = Math.min(minY, points[j].y)
                    maxY = Math.max(maxY, points[j].y)
                }
                ctx.closePath()
                ctx.lineWidth = picked ? 3 : 1.5
                ctx.strokeStyle = Qt.rgba(accent.r, accent.g, accent.b, picked ? 1.0 : (cell.filled ? 0.55 : 0.9))
                ctx.stroke()

                // A filled cell shows its number only until one is picked, so the picture can be seen.
                if (cell.filled && root.pickedCell >= 0)
                    continue
                const cx = (minX + maxX) / 2 * width
                const cy = (minY + maxY) / 2 * height
                ctx.fillStyle = Qt.rgba(0, 0, 0, 0.55)
                ctx.beginPath()
                ctx.arc(cx, cy - (cell.filled ? 0 : numberSize * 0.7), numberSize * 0.8, 0, Math.PI * 2)
                ctx.fill()
                ctx.fillStyle = "#ffffff"
                ctx.font = "600 " + Math.round(numberSize) + "px sans-serif"
                ctx.fillText(String(cell.number), cx, cy - (cell.filled ? 0 : numberSize * 0.7))
                if (!cell.filled) {
                    ctx.font = Math.round(numberSize * 0.6) + "px sans-serif"
                    ctx.fillStyle = Qt.rgba(1, 1, 1, 0.85)
                    ctx.fillText(qsTr("Drop media here"), cx, cy + numberSize * 0.6)
                }
            }
        }
    }

    // ---- click to pick, drag to move the media ------------------------------------------------

    MouseArea {
        id: area

        property int dragCell: -1
        property bool moved: false
        property real startX: 0
        property real startY: 0
        property real startPanX: 0
        property real startPanY: 0
        property real zoom: 1
        property real slackX: 0
        property real slackY: 0

        anchors.fill: parent
        enabled: root.visible && !root.dragging && !EditorState.playing
        acceptedButtons: Qt.LeftButton
        preventStealing: true

        onPositionChanged: (mouse) => {
            if (!area.pressed || area.dragCell < 0)
                return
            const dx = (mouse.x - area.startX) * root.canvasPerPx
            const dy = (mouse.y - area.startY) * root.canvasPerPx
            if (!area.moved && Math.abs(dx) + Math.abs(dy) < 2 * root.canvasPerPx)
                return
            area.moved = true
            const panX = area.slackX > 0.5 ? Math.max(-1, Math.min(1, area.startPanX + 2 * dx / area.slackX)) : 0
            const panY = area.slackY > 0.5 ? Math.max(-1, Math.min(1, area.startPanY + 2 * dy / area.slackY)) : 0
            EditorState.setSplitScreenCellView(root.splitTrack, root.splitClip, area.dragCell, area.zoom,
                                               panX, panY, true)
        }

        onPressed: (mouse) => {
            area.dragCell = -1
            area.moved = false
            const cell = root.cellAt(mouse.x, mouse.y)
            if (cell < 0) {
                mouse.accepted = false
                return
            }
            // Another clip drawn over the split screen here (a title, a sticker) takes the click.
            const hit = EditorState.preview.visibleClipAtCanvasPoint(mouse.x * root.canvasPerPx,
                                                                      mouse.y * root.canvasPerPx)
            if (hit && hit.track !== undefined
                    && (hit.track !== root.splitTrack || hit.clip !== root.splitClip)) {
                mouse.accepted = false
                return
            }
            if (EditorState.selectedTrack !== root.splitTrack || EditorState.selectedClip !== root.splitClip)
                EditorState.selectClip(root.splitTrack, root.splitClip)
            EditorState.splitScreenCell = cell
            root.revision++

            const view = EditorState.splitScreenCellView(root.splitTrack, root.splitClip, cell)
            if (!view.filled)
                return
            area.dragCell = cell
            area.startX = mouse.x
            area.startY = mouse.y
            area.startPanX = view.panX || 0
            area.startPanY = view.panY || 0
            area.zoom = view.zoom || 1
            area.slackX = view.slackX || 0
            area.slackY = view.slackY || 0
            EditorState.beginPreviewDrag(qsTr("Picture moved in cell %1").arg(cell + 1))
        }

        onReleased: {
            if (area.dragCell >= 0) {
                if (area.moved)
                    EditorState.commitPreviewDrag()
                else
                    EditorState.cancelPreviewDrag()
            }
            area.dragCell = -1
            area.moved = false
        }

        onCanceled: {
            if (area.dragCell >= 0) {
                if (area.moved)
                    EditorState.commitPreviewDrag()
                else
                    EditorState.cancelPreviewDrag()
            }
            area.dragCell = -1
            area.moved = false
        }
    }

    // A move cursor over the filled cells of the selected split screen, so it is clear they slide.
    HoverHandler {
        id: hover
        enabled: root.selected && !root.dragging && !EditorState.playing
        cursorShape: {
            if (area.dragCell >= 0)
                return Qt.ClosedHandCursor
            if (!hover.hovered)
                return Qt.ArrowCursor
            const cell = root.cellAt(hover.point.position.x, hover.point.position.y)
            return cell >= 0 && root.cells[cell].filled ? Qt.SizeAllCursor : Qt.ArrowCursor
        }
    }

    // ---- the cell bar (Filmora's: zoom, mute, delete, close) -----------------------------------

    Rectangle {
        id: bar

        readonly property rect box: root.cellBox(root.pickedData)
        readonly property bool filled: !!root.pickedData && !!root.pickedData.filled
        readonly property bool isVideo: bar.filled && root.pickedData.kind === "video"

        visible: root.selected && root.pickedData !== null && !root.dragging && !EditorState.playing
        width: barRow.implicitWidth + 12
        height: barRow.implicitHeight + 8
        radius: 6
        color: Qt.rgba(0.09, 0.10, 0.12, 0.94)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.12)
        // Under the middle of the cell, kept inside the preview.
        x: Math.max(0, Math.min(root.width - width, bar.box.x + (bar.box.width - width) / 2))
        y: Math.max(0, Math.min(root.height - height, bar.box.y + bar.box.height - height - 10))

        // The bar takes its own clicks; nothing passes to the cells under it.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: (wheel) => wheel.accepted = true
        }

        function applyZoom(zoom, preview) {
            EditorState.setSplitScreenCellView(root.splitTrack, root.splitClip, root.pickedCell, zoom,
                                               root.view.panX || 0, root.view.panY || 0, preview)
        }

        Row {
            id: barRow
            anchors.centerIn: parent
            spacing: 2

            Text {
                visible: !bar.filled
                anchors.verticalCenter: parent.verticalCenter
                leftPadding: 4
                rightPadding: 6
                text: qsTr("Cell %1 — drop a video or picture here").arg(root.pickedCell + 1)
                color: "#ffffff"
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
            }

            IconButton {
                visible: bar.filled
                anchors.verticalCenter: parent.verticalCenter
                glyph: Theme.icons.zoomOut
                tooltip: qsTr("Smaller (it still covers the cell)")
                onClicked: bar.applyZoom(Math.max(1, (root.view.zoom || 1) - 0.1), false)
            }

            ThemedSlider {
                id: zoomSlider
                visible: bar.filled
                width: 120
                anchors.verticalCenter: parent.verticalCenter
                label: qsTr("Zoom")
                from: 1
                to: root.view.maxZoom || 5
                defaultValue: 1
                valueFormatter: function (v) { return Math.round(v * 100) + "%" }
                Binding on value {
                    when: !zoomSlider.pressed
                    value: root.view.zoom || 1
                }
                onPressedChanged: {
                    if (pressed)
                        EditorState.beginPreviewDrag(qsTr("Picture zoomed in cell %1").arg(root.pickedCell + 1))
                    else
                        EditorState.commitPreviewDrag()
                }
                onMoved: bar.applyZoom(value, true)
                onDefaultRestored: (value) => bar.applyZoom(value, false)
            }

            IconButton {
                visible: bar.filled
                anchors.verticalCenter: parent.verticalCenter
                glyph: Theme.icons.zoomIn
                tooltip: qsTr("Bigger")
                onClicked: bar.applyZoom(Math.min(root.view.maxZoom || 5, (root.view.zoom || 1) + 0.1), false)
            }

            Rectangle {
                visible: bar.filled
                anchors.verticalCenter: parent.verticalCenter
                width: 1
                height: 18
                color: Qt.rgba(1, 1, 1, 0.15)
            }

            IconButton {
                visible: bar.isVideo
                anchors.verticalCenter: parent.verticalCenter
                glyph: root.view.muted ? Theme.icons.volumeOff : Theme.icons.volumeHigh
                active: !!root.view.muted
                tooltip: root.view.muted ? qsTr("Turn this cell's sound back on") : qsTr("Mute this cell")
                onClicked: EditorState.setSplitScreenCellMuted(root.splitTrack, root.splitClip, root.pickedCell,
                                                               !root.view.muted)
            }

            IconButton {
                visible: bar.filled
                anchors.verticalCenter: parent.verticalCenter
                glyph: Theme.icons.reset
                tooltip: qsTr("Fit to the cell again (centred, no zoom)")
                onClicked: EditorState.setSplitScreenCellView(root.splitTrack, root.splitClip, root.pickedCell,
                                                              1, 0, 0, false)
            }

            IconButton {
                visible: bar.filled
                anchors.verticalCenter: parent.verticalCenter
                glyph: Theme.icons.trash
                tooltip: qsTr("Empty this cell")
                onClicked: EditorState.clearSplitScreenCell(root.splitTrack, root.splitClip, root.pickedCell)
            }

            IconButton {
                anchors.verticalCenter: parent.verticalCenter
                glyph: Theme.icons.x
                tooltip: qsTr("Close")
                onClicked: EditorState.splitScreenCell = -1
            }
        }
    }
}
