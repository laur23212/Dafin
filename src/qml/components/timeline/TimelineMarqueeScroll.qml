import QtQuick

// Dafin: Filmora's drag-select autoscroll. While the selection box is dragged to an edge of the
// timeline (or past it), the view scrolls that way and the box stays with the pointer; the corner
// where the drag began stays with its clip, so the box grows over what scrolls into sight.
// Only QtQuick here, so tests/qml/marquee can load it with a stand-in panel and view.
Item {
    id: scroller

    property var panel
    property Flickable view
    // Height of the ruler strip pinned over the top of the view.
    property real headerHeight: 0

    // The pointer and where it went down, in viewport coordinates: they stay put while the
    // content moves underneath.
    property point pointer
    property point pressedAt

    readonly property real edge: 28

    function press(p) {
        pressedAt = p
        pointer = p
    }

    // Pixels per tick for a pointer `depth` px into the edge band (more than `edge` once outside).
    function step(depth) {
        return Math.min(20, 4 + depth * 0.2)
    }

    // Signed step along one axis; 0 away from the edges. A drag that began inside a band has to
    // move towards that edge first, so a box started on the bottom row does not run off on its own.
    function axisStep(at, from, low, high) {
        if (at < low + edge && (at < from - 4 || at < low))
            return -step(low + edge - at)
        if (at > high - edge && (at > from + 4 || at > high))
            return step(at - (high - edge))
        return 0
    }

    function tick() {
        const dx = axisStep(pointer.x, pressedAt.x, 0, view.width)
        const dy = axisStep(pointer.y, pressedAt.y, headerHeight, view.height)
        if (dx !== 0 || dy !== 0)
            panel.dragEdgeScroll(dx, dy)
    }

    Timer {
        interval: 16
        repeat: true
        running: scroller.panel !== undefined && scroller.panel.marqueeActive
        onTriggered: scroller.tick()
    }

    // Any scroll during the drag (the edge above, the wheel, playback following the playhead)
    // moves the content under a pointer that did not move.
    Connections {
        target: scroller.view
        enabled: scroller.panel !== undefined && scroller.panel.marqueeActive
        function onContentXChanged() { scroller.panel.updateMarquee() }
        function onContentYChanged() { scroller.panel.updateMarquee() }
    }
}
