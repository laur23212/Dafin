import QtQuick
import Drift

// Dafin: one equal-spacing mark while a clip is moved on the preview: a dimension line across a
// gap with a short tick at each end, in the snap guides' colour. `horizontal` for a gap measured
// left to right, which runs from `from` to `to` along x at height `at`; otherwise along y at `at`.
// Overlay px.
Item {
    id: mark

    property bool horizontal: true
    property real from: 0
    property real to: 0
    property real at: 0

    readonly property real tick: 9
    readonly property real span: Math.max(1, mark.to - mark.from)
    readonly property color tint: Theme.c.transformOverlaySnapGuide.background

    z: 400
    visible: mark.to - mark.from >= 2
    x: mark.horizontal ? mark.from : mark.at - mark.tick / 2
    y: mark.horizontal ? mark.at - mark.tick / 2 : mark.from
    width: mark.horizontal ? mark.span : mark.tick
    height: mark.horizontal ? mark.tick : mark.span

    // The line across the gap.
    Rectangle {
        x: mark.horizontal ? 0 : Math.floor(mark.tick / 2)
        y: mark.horizontal ? Math.floor(mark.tick / 2) : 0
        width: mark.horizontal ? mark.width : 1
        height: mark.horizontal ? 1 : mark.height
        color: mark.tint
    }
    // The ticks at its ends.
    Rectangle {
        x: 0
        y: 0
        width: mark.horizontal ? 1 : mark.tick
        height: mark.horizontal ? mark.tick : 1
        color: mark.tint
    }
    Rectangle {
        x: mark.horizontal ? mark.width - 1 : 0
        y: mark.horizontal ? 0 : mark.height - 1
        width: mark.horizontal ? 1 : mark.tick
        height: mark.horizontal ? mark.tick : 1
        color: mark.tint
    }
}
