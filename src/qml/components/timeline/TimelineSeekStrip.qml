import QtQuick
import QtQuick.Controls.Basic
import Drift

// Pinned ruler and bookmark strip. Stays under the playhead head so a drag on the
// head wins, and follows vertical scroll so it never leaves the viewport.
Item {
    id: seekStrip

    property var panel
    property Flickable view
    property bool playheadDragging: false
    property var renameDialog
    property var renameField
    property alias bookmarkRenameIndex: bookmarkRow.renameIndex

    width: parent.width
    y: view.contentY
    z: 2
    height: Theme.timelineRulerHeight + Theme.timelineBookmarkRowHeight

    TimelineSeekStripFill { }
    TimelineSeekStripEdge { }

    MouseArea {
        id: rulerScrub
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.SizeHorCursor
        preventStealing: true
        // Leave room for the playhead head so its drag can start first.
        z: 1

        // Filmora-style: a single click puts the bar there; holding and dragging sideways only
        // zooms the timeline around the bar (right = zoom in, left = zoom out) and leaves the bar
        // where it was. Dragging the head still scrubs.
        readonly property real zoomDragStartPx: 6
        readonly property real zoomPxPerDoubling: 120
        property real pressPanelX: 0
        property real pressLocalX: 0
        property real startZoom: 1
        property real anchorSeconds: 0
        property real anchorViewportX: 0
        property bool zooming: false

        function scrubTo(x) {
            EditorState.playheadSeconds =
                EditorState.snapTime(Math.max(0, x) / seekStrip.panel.pxPerSecond)
        }

        // The bar only moves on a click (press and release without zooming). Seeking is not a
        // selection change: scrubbing to look at a different point used to drop the clip you
        // were editing.
        onPressed: (mouse) => {
            seekStrip.panel.forceActiveFocus()
            pressLocalX = mouse.x
            pressPanelX = mapToItem(seekStrip.panel, mouse.x, mouse.y).x
            startZoom = seekStrip.panel.zoom
            // Zoom around the bar; if the bar is off screen, around the pressed point.
            const barSeconds = Math.max(0, EditorState.playheadSeconds)
            const barViewportX = barSeconds * seekStrip.panel.pxPerSecond - seekStrip.view.contentX
            if (barViewportX >= 0 && barViewportX <= seekStrip.view.width) {
                anchorSeconds = barSeconds
                anchorViewportX = barViewportX
            } else {
                anchorSeconds = Math.max(0, mouse.x / seekStrip.panel.pxPerSecond)
                anchorViewportX = anchorSeconds * seekStrip.panel.pxPerSecond - seekStrip.view.contentX
            }
            zooming = false
        }
        onPositionChanged: (mouse) => {
            if (!pressed)
                return
            const dx = mapToItem(seekStrip.panel, mouse.x, mouse.y).x - pressPanelX
            if (!zooming && Math.abs(dx) >= zoomDragStartPx)
                zooming = true
            if (zooming)
                seekStrip.panel.setZoomAround(startZoom * Math.pow(2, dx / zoomPxPerDoubling),
                                              anchorSeconds, anchorViewportX)
        }
        onReleased: {
            const wasZooming = zooming
            zooming = false
            if (wasZooming)
                return
            seekStrip.panel.beginPlayheadSeek()
            scrubTo(pressLocalX)
            seekStrip.panel.endPlayheadSeek()
        }
        onCanceled: zooming = false
        // MouseArea would otherwise swallow wheel and block Ctrl-zoom.
        onWheel: (wheel) => seekStrip.panel.handleTimelineWheel(wheel)

        // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
        // panel and most never show. visible is bound after creation so the reveal delay still applies.
        Loader {
            id: tipLoader
            visible: false
            readonly property bool want: rulerScrub.containsMouse && !rulerScrub.pressed
                     && !seekStrip.playheadDragging
            property bool made: false
            onWantChanged: if (want) made = true
            active: made || want
            sourceComponent: Component {
                ThemedToolTip {
                    parent: tipLoader.parent
                    text: qsTr("Click to move the bar. Hold and drag left or right to zoom the timeline")
                    Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                }
            }
        }
    }

    TimelineRuler {
        panel: seekStrip.panel
        view: seekStrip.view
    }

    Item {
        id: bookmarkRow
        y: Theme.timelineRulerHeight
        width: parent.width
        height: Theme.timelineBookmarkRowHeight
        z: 2

        property int renameIndex: -1

        Repeater {
            model: EditorState.bookmarks
            delegate: TimelineBookmarkMarker {
                row: bookmarkRow
                panel: seekStrip.panel
                onContextMenu: (atPointer, anchor, ax, ay, bookmarkIndex, label, seconds, color) => {
                    bookmarkContextMenu.bookmarkIndex = bookmarkIndex
                    bookmarkContextMenu.bookmarkLabel = label
                    bookmarkContextMenu.bookmarkSeconds = seconds
                    bookmarkContextMenu.bookmarkColor = color
                    if (atPointer)
                        bookmarkContextMenu.popup(anchor, ax, ay)
                    else
                        bookmarkContextMenu.popup()
                }
                onRenameRequested: (bookmarkIndex, label) => seekStrip.openRename(bookmarkIndex, label)
            }
        }

        TimelineBookmarkContextMenu {
            id: bookmarkContextMenu
            onRenameRequested: (index, label) => seekStrip.openRename(index, label)
        }
    }

    function openRename(index, label) {
        bookmarkRow.renameIndex = index
        renameField.text = label
        renameDialog.open()
    }

    TimelineBookmarkLaneHighlight {
        pxPerSecond: panel.pxPerSecond
    }
}
