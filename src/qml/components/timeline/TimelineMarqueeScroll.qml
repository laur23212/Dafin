import QtQuick

// Dafin: Filmora's drag-select autoscroll. While the selection box is dragged to an edge of the
// timeline (or past it), the view scrolls that way and the box stays with the pointer; the corner
// where the drag began stays with its clip, so the box grows over what scrolls into sight.
// Like Filmora, the scroll eases in: the pointer has to be held at the edge for `holdDelay`
// before anything moves, then the speed ramps up over `rampTime` to a calm top speed, so a box
// that only brushes an edge does not run away and a long hold sweeps the whole timeline.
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

    // Ease-in, in milliseconds (properties so the test can shorten them). Measured on Filmora:
    // about 1.5 s at the edge before the view starts to move, then it speeds up over about a second.
    property int holdDelay: 1500
    property int rampTime: 1000
    // Share of the full speed right when the ramp starts (Filmora creeps before it accelerates).
    readonly property real rampStart: 0.2

    // When the pointer began its current stay in an edge band (ms since epoch), 0 when it is not
    // in one, and which way it is pushing (so a swing from the bottom edge to the top starts over).
    property real heldSince: 0
    property string heldDirection: ""

    function press(p) {
        pressedAt = p
        pointer = p
        heldSince = 0
        heldDirection = ""
    }

    // Pixels per tick at full speed for a pointer `depth` px into the edge band (more than `edge`
    // once outside): 2 px (125 px/s) where the band begins, up to 5 px (310 px/s) well outside.
    function step(depth) {
        return Math.min(5, 2 + depth * 0.1)
    }

    // 0 until the hold delay has passed, then rampStart..1 over the ramp time, eased in.
    function ease(heldMs) {
        if (heldMs < holdDelay)
            return 0
        const t = Math.min(1, (heldMs - holdDelay) / Math.max(1, rampTime))
        return rampStart + (1 - rampStart) * t * t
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
        if (dx === 0 && dy === 0) {
            heldSince = 0
            heldDirection = ""
            return
        }
        const direction = Math.sign(dx) + "," + Math.sign(dy)
        const now = Date.now()
        if (heldSince === 0 || direction !== heldDirection) {
            heldSince = now
            heldDirection = direction
        }
        const f = ease(now - heldSince)
        if (f > 0)
            panel.dragEdgeScroll(dx * f, dy * f)
    }

    Timer {
        interval: 16
        repeat: true
        running: scroller.panel !== undefined && scroller.panel.marqueeActive
        onTriggered: scroller.tick()
        onRunningChanged: {
            if (!running) {
                scroller.heldSince = 0
                scroller.heldDirection = ""
            }
        }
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
