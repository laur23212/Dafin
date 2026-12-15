import QtQuick
import Drift

// Playhead line and scrubber head.
Item {
    id: playhead

    property var panel
    property Flickable view
    property var interpolator
    readonly property bool headDragging: scrubbing && playheadDragArea.pressed
    // Dafin: true once a press on the head or the line has moved. The bar follows the pointer's
    // place in the visible timeline (not MouseArea.drag, which knows nothing of the view moving),
    // so it stays under the pointer while the edge scroll below carries the timeline.
    property bool scrubbing: false
    property real scrubViewX: 0
    property real scrubGrabX: 0
    // The scissors chip sits on the bar: click it to cut at the bar, drag it up or down along the
    // bar to put it where you like (kept while the timeline is open), drag it sideways to move the
    // playhead.
    //
    // Dafin: like Filmora's big tip, the chip is pinned to what is on screen. scissorsY is measured
    // from the top of the visible timeline, not from the top of the tracks, so scrolling the tracks
    // up and down never carries the chip away and it is always there to grab. viewTopY is that
    // visible top edge in this item's own coordinates (this item rides up with the spare rows
    // above the first track, see y below, and stays at the content's top otherwise).
    readonly property real scissorsWidth: 28
    readonly property real scissorsHeight: 42
    readonly property real viewTopY: view ? view.contentY - y : 0
    readonly property real scissorsMinY: Theme.timelineRulerHeight
    // Not past the bottom of the visible timeline, nor past the end of the bar.
    readonly property real scissorsMaxY: Math.max(scissorsMinY,
        Math.min(view ? view.height : height, height - viewTopY) - scissorsHeight)
    property real scissorsY: Theme.timelineRulerHeight + Theme.timelineBookmarkRowHeight + 8
    // Where the chip is drawn, from the top of the visible timeline.
    readonly property real scissorsShownY: clampScissorsY(scissorsY)

    function clampScissorsY(v) {
        return Math.max(scissorsMinY, Math.min(scissorsMaxY, v))
    }
    // The chip answers clicks a little outside its drawn edge, and a press only turns into a
    // drag after this many pixels, so a slightly shaky click still cuts.
    readonly property real scissorsHitMargin: 6
    readonly property real scissorsDragThreshold: 8
    // Dafin: always at the top of what is on screen, riding with the pinned ruler, so the head (the
    // thick part you grab to drag the bar over the clips) never scrolls away with the tracks.
    // contentY is negative while the spare rows above the first track show, and positive once the
    // tracks are scrolled down; either way the head sits on the ruler and the line runs from there
    // to the bottom of the last track.
    y: view ? view.contentY : 0
    // Above the seek strip (z: 2), otherwise the scrub area
    // covers the handle and swallows the press before drag starts.
    z: 3
    width: Theme.playheadLineWidth
    height: Theme.timelineRulerHeight + Theme.timelineBookmarkRowHeight
            + Math.max(0, panel.totalTracksHeightCached - y)

    Binding {
        target: playhead
        property: "x"
        value: interpolator.seconds * panel.pxPerSecond
        when: !playhead.scrubbing
        // Keep x where it is when a scrub starts instead of restoring what was there before.
        restoreMode: Binding.RestoreNone
    }

    function pressScrub(area, mouse) {
        startScrub(area.mapToItem(view, mouse.x, mouse.y).x)
    }

    // viewX: where the pointer is in the visible timeline. The chip calls this late, once a drag
    // is known to be sideways, with the place where the press began.
    function startScrub(viewX) {
        panel.beginPlayheadSeek()
        scrubViewX = viewX
        scrubGrabX = view.contentX + scrubViewX - playhead.x
    }

    function moveScrub(area, mouse) {
        if (!area.pressed)
            return
        const viewX = area.mapToItem(view, mouse.x, mouse.y).x
        if (!scrubbing && viewX === scrubViewX)
            return
        scrubViewX = viewX
        scrubbing = true
        followScrub()
    }

    // Put the bar back under the pointer and show that frame in the preview.
    function followScrub() {
        const maxX = view.contentWidth - Theme.playheadLineWidth
        playhead.x = Math.max(0, Math.min(maxX, view.contentX + scrubViewX - scrubGrabX))
        EditorState.playheadSeconds = playhead.x / panel.pxPerSecond
    }

    function finishSeek() {
        EditorState.playheadSeconds =
            EditorState.snapTime(playhead.x / panel.pxPerSecond)
        scrubbing = false
        panel.endPlayheadSeek()
    }

    // Scroll the timeline while the bar is held near an edge, with the same zone, dwell, ease
    // and speed as a clip dragged with the mouse (TimelineTrackArea.mouseScroll).
    Timer {
        id: scrubScrollTimer
        interval: 16
        repeat: true
        running: playhead.scrubbing

        property real heldMs: 0
        onRunningChanged: heldMs = 0

        onTriggered: {
            const viewW = playhead.panel.timelineViewW
            const px = playhead.scrubViewX
            const edgeX = Math.min(56, viewW * 0.15)
            let depth = 0
            let dir = 0
            if (px < edgeX) {
                depth = edgeX - px
                dir = -1
            } else if (px > viewW - edgeX) {
                depth = px - (viewW - edgeX)
                dir = 1
            }
            if (dir === 0) {
                heldMs = 0
                return
            }
            heldMs += interval
            if (heldMs < 120)
                return
            const ease = Math.max(0.2, Math.min(1, (heldMs - 120) / 300))
            const t = Math.min(1, depth / (edgeX + 60))
            const applied = playhead.panel.dragEdgeScroll(dir * (3 + 33 * t) * ease, 0)
            if (applied.x !== 0)
                playhead.followScrub()
        }
    }

    TimelinePlayheadLine { }

    TimelinePlayheadHead { }

    // Cut feedback: a bright mark flashes along the bar and fades, so a cut is seen even where
    // the two halves look the same. Runs for every cut at the playhead (chip, S, menu).
    Rectangle {
        id: cutFlash
        x: -(width - Theme.playheadLineWidth) / 2
        y: Theme.timelineRulerHeight + Theme.timelineBookmarkRowHeight
        width: 4
        height: Math.max(0, playhead.height - y)
        radius: 2
        color: "white"
        opacity: 0
        visible: opacity > 0

        Rectangle {
            // Soft glow either side of the mark.
            anchors.centerIn: parent
            width: 14
            height: parent.height
            radius: 7
            color: Theme.c.timelinePlayheadHead.background
            opacity: 0.45
            z: -1
        }

        SequentialAnimation {
            id: cutFlashAnim
            PropertyAction { target: cutFlash; property: "opacity"; value: 1 }
            PauseAnimation { duration: 120 }
            NumberAnimation { target: cutFlash; property: "opacity"; to: 0; duration: 450; easing.type: Easing.OutCubic }
        }
    }

    Connections {
        target: EditorState
        function onSplitAtPlayheadDone(seconds) {
            cutFlashAnim.restart()
            chipPulse.restart()
        }
    }

    // Wide grab across the seek strip head.
    MouseArea {
        id: playheadDragArea
        width: Theme.playheadSeekGrabWidth
        height: Theme.timelineRulerHeight + Theme.timelineBookmarkRowHeight
        x: -(width - Theme.playheadLineWidth) / 2
        y: 0
        cursorShape: Qt.SizeHorCursor
        preventStealing: true
        hoverEnabled: true
        onPressed: (mouse) => playhead.pressScrub(playheadDragArea, mouse)
        onPositionChanged: (mouse) => playhead.moveScrub(playheadDragArea, mouse)
        onReleased: playhead.finishSeek()
        onCanceled: playhead.finishSeek()
    }

    // Narrow grab down the timeline line — stays thin so clip
    // clicks aren't stolen.
    MouseArea {
        id: playheadLineDrag
        width: 7
        height: parent.height - playheadDragArea.height
        x: -(width - Theme.playheadLineWidth) / 2
        y: playheadDragArea.height
        cursorShape: Qt.SizeHorCursor
        preventStealing: true
        onPressed: (mouse) => playhead.pressScrub(playheadLineDrag, mouse)
        onPositionChanged: (mouse) => playhead.moveScrub(playheadLineDrag, mouse)
        onReleased: playhead.finishSeek()
        onCanceled: playhead.finishSeek()
    }

    // Scissors chip: click cuts at the bar (nothing selected cuts every clip under it, a selection
    // cuts only that), dragging moves it up and down the bar. Declared last so it is on top.
    Rectangle {
        id: scissorsChip
        width: playhead.scissorsWidth
        height: playhead.scissorsHeight
        radius: width / 2
        x: -(width - Theme.playheadLineWidth) / 2
        y: playhead.viewTopY + playhead.scissorsShownY
        color: Theme.c.timelinePlayheadHead.background
        border.width: scissorsDrag.containsMouse || scissorsDrag.pressed ? 1 : 0
        border.color: "white"
        // Pressed look, so the click is felt before the cut lands.
        scale: scissorsDrag.pressed && !scissorsDrag.moved ? 0.9 : 1

        SequentialAnimation {
            id: chipPulse
            NumberAnimation { target: scissorsChip; property: "scale"; to: 1.25; duration: 90; easing.type: Easing.OutQuad }
            NumberAnimation { target: scissorsChip; property: "scale"; to: 1; duration: 220; easing.type: Easing.OutBack }
        }

        IconGlyph {
            anchors.centerIn: parent
            glyph: Theme.icons.scissors
            iconSize: 20
            iconColor: "white"
        }

        MouseArea {
            id: scissorsDrag
            anchors.fill: parent
            anchors.margins: -playhead.scissorsHitMargin
            hoverEnabled: true
            preventStealing: true
            cursorShape: !pressed ? Qt.PointingHandCursor
                         : dragMode === "scrub" ? Qt.SizeHorCursor : Qt.SizeVerCursor
            // The press place and the pointer are read in the visible timeline's own coordinates,
            // which do not shift when the tracks scroll under a held chip.
            property real pressViewX: 0
            property real pressViewY: 0
            property real pressChipY: 0
            property bool moved: false
            // "" until the press has moved past the threshold, then "move" (up or down the bar)
            // or "scrub" (sideways: the playhead follows), whichever way it went first.
            property string dragMode: ""
            onPressed: (mouse) => {
                const p = mapToItem(playhead.view, mouse.x, mouse.y)
                pressViewX = p.x
                pressViewY = p.y
                pressChipY = playhead.scissorsShownY
                moved = false
                dragMode = ""
            }
            onPositionChanged: (mouse) => {
                if (!pressed)
                    return
                if (dragMode === "scrub") {
                    playhead.moveScrub(scissorsDrag, mouse)
                    return
                }
                const p = mapToItem(playhead.view, mouse.x, mouse.y)
                const dx = p.x - pressViewX
                const dy = p.y - pressViewY
                if (dragMode === "") {
                    if (Math.max(Math.abs(dx), Math.abs(dy)) < playhead.scissorsDragThreshold)
                        return
                    moved = true
                    if (Math.abs(dx) > Math.abs(dy)) {
                        dragMode = "scrub"
                        playhead.startScrub(pressViewX)
                        playhead.moveScrub(scissorsDrag, mouse)
                        return
                    }
                    dragMode = "move"
                }
                playhead.scissorsY = playhead.clampScissorsY(pressChipY + dy)
            }
            onReleased: if (dragMode === "scrub") playhead.finishSeek()
            onCanceled: if (dragMode === "scrub") playhead.finishSeek()
            onClicked: {
                if (!moved)
                    EditorState.splitSelectionOrAllAtPlayhead()
            }
        }

        // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
        // panel and most never show. visible is bound after creation so the reveal delay still applies.
        Loader {
            id: tipLoader
            visible: false
            readonly property bool want: scissorsDrag.containsMouse && !scissorsDrag.pressed
            property bool made: false
            onWantChanged: if (want) made = true
            active: made || want
            sourceComponent: Component {
                ThemedToolTip {
                    parent: tipLoader.parent
                    text: qsTr("Cut at the bar — the selected clip, or every clip under it when nothing is selected. Drag up or down to move this button along the bar.")
                    Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                }
            }
        }
    }
}
