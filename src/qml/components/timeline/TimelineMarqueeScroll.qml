import QtQuick

// Dafin: Filmora's drag-select autoscroll. While the selection box is dragged to an edge of the
// timeline (or past it), the view scrolls that way and the box stays with the pointer; the corner
// where the drag began stays with its clip, so the box grows over what scrolls into sight.
//
// Measured on screen recordings of Filmora and Dafin side by side: Filmora does not wait and does
// not ramp up over time. The speed is simply proportional to how far the pointer is into the edge
// band, so it starts the instant the pointer gets there, creeps when the pointer only just touches
// the band (about 22 px/s for each pixel in), reaches roughly 440 px/s at the very edge of the tracks
// and over 1000 px/s once the pointer is well outside the timeline. Dafin used to hold 1.5 s
// and then crawl at a flat 100 to 300 px/s, which felt stuck. Now the pointer is the throttle.
// Only QtQuick here, so tests/qml/marqueescroll can load it with a stand-in panel and view.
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

    // Width of the edge band, inside the view, where scrolling starts.
    readonly property real edge: 20

    // Scroll speed in px/s for every pixel the pointer is into the band (or past it). Filmora
    // measures 20 to 23: about 440 px/s at the edge of the tracks, 880 px/s 20 px further out.
    property real gain: 22
    // Safety ceiling for a pointer thrown far off screen, px/s.
    property real maxSpeed: 2400

    // When the last tick ran (ms since epoch), 0 while the drag is not scrolling: the distance
    // moved is speed times the real time between ticks, so a slow frame does not slow the view.
    property real lastTick: 0

    function press(p) {
        pressedAt = p
        pointer = p
        lastTick = 0
    }

    // Px/s for a pointer `depth` px into the edge band (more than `edge` once outside the view).
    function speed(depth) {
        return Math.min(maxSpeed, gain * depth)
    }

    // Signed px/s along one axis; 0 away from the edges. A drag that began inside a band has to
    // move towards that edge first, so a box started on the bottom row does not run off on its own.
    function axisSpeed(at, from, low, high) {
        if (at < low + edge && (at < from - 4 || at < low))
            return -speed(low + edge - at)
        if (at > high - edge && (at > from + 4 || at > high))
            return speed(at - (high - edge))
        return 0
    }

    function tick() {
        const now = Date.now()
        // The first tick after the pointer reaches an edge counts as one normal frame; a stall
        // (a dialog, the machine busy) is capped so the view does not leap afterwards.
        const dt = lastTick === 0 ? 0.016 : Math.min(0.05, (now - lastTick) / 1000)
        const vx = axisSpeed(pointer.x, pressedAt.x, 0, view.width)
        const vy = axisSpeed(pointer.y, pressedAt.y, headerHeight, view.height)
        if (vx === 0 && vy === 0) {
            lastTick = 0
            return
        }
        lastTick = now
        panel.dragEdgeScroll(vx * dt, vy * dt)
    }

    Timer {
        interval: 16
        repeat: true
        running: scroller.panel !== undefined && scroller.panel.marqueeActive
        onTriggered: scroller.tick()
        onRunningChanged: {
            if (!running)
                scroller.lastTick = 0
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
