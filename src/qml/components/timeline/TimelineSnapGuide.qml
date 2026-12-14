import QtQuick
import Drift

// Vertical guide at the time a dragged clip snapped to.
//
// Dafin: drawn like Filmora's, a line through every track at the edge the clip lines up with
// (another clip's start or end, the playhead, a marker), so it is clear what the clip is being
// pulled to. It used to be one pixel wide and sit under the new-track ghost lane, so a drop into a
// new track hid it, and against the green landing outline it was hard to see at all: it is now
// two pixels with a dark edge either side, above the ghost lane, and as tall as the rows are drawn
// while a new-track slot is open.
Item {
    id: guide

    property var panel
    readonly property real lineWidth: Math.max(2, Theme.c.timelineSnapGuide.borderWidth * 2)
    // The rows as drawn during a drop: the slot a new track opens between them, or the lane shown
    // above the first one, adds to their height.
    readonly property real extraAbove: panel.dropCreatesNewTrack && panel.dropAboveRows
                                       ? panel.newLaneHeight + Theme.trackGap : 0
    readonly property real extraBelow: panel.dropSlotIndex >= 0 ? panel.dropSlotHeight
                                       : panel.dropCreatesNewTrack && !panel.dropAboveRows
                                         && panel.dropNewTrackIndex >= panel.tracks.length
                                         ? panel.newLaneHeight + Theme.trackGap : 0

    visible: opacity > 0
    opacity: panel.snapGuideSeconds >= 0 ? 1 : 0
    // Centred on the time, so the line covers the edge it names instead of sitting beside it.
    x: panel.snapGuideSeconds * panel.pxPerSecond - width / 2
    y: Theme.timelineRulerHeight + Theme.timelineBookmarkRowHeight - extraAbove
    width: lineWidth + 2
    height: panel.totalTracksHeightCached + extraAbove + extraBelow
    // Above the clips, the landing outline and the new-track ghost lane (z 240); under the asset
    // drop overlay (z 250), which draws nothing, and the hover scrub.
    z: 245

    Behavior on opacity {
        NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    // Dark edge, so the line reads over a clip or a landing outline of its own colour.
    Rectangle {
        anchors.fill: parent
        color: Theme.c.timelineSnapGuideLabel.foreground
        opacity: 0.55
    }

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        width: guide.lineWidth
        height: parent.height
        color: Theme.c.timelineSnapGuide.foreground
    }

    // Says what the clip snapped to, instead of leaving a bare
    // unexplained line on screen.
    TimelineSnapGuideLabel {
        panel: guide.panel
    }
}
