import QtQuick
import Drift

// Full-height ghost lane where a drop would insert a new track, with the clip that would land in it.
Item {
    id: newTrackIndicator

    property var panel
    // Not also gated on the drag being active: dropCreatesNewTrack
    // is only ever set during one, and is cleared on exit, drop
    // and abandon — an extra condition here is one more way for
    // the ghost to silently not appear.
    visible: panel.dropCreatesNewTrack
    readonly property real laneHeight: panel.newLaneHeight
    // Dafin: a track added under the last one is drawn in the empty lane it will take (where the
    // "Audio 1" lane waits), not straddling the last row's bottom edge.
    readonly property bool appending: panel.dropNewTrackIndex >= panel.tracks.length
    // Dafin: in the slot the rows made for it, or in the empty space above the first track;
    // only without either (a clip moved on the timeline) does it straddle the boundary.
    readonly property bool slotted: panel.dropSlotIndex === panel.dropNewTrackIndex
    x: 0
    y: Theme.timelineRulerHeight + Theme.timelineBookmarkRowHeight
       + (slotted ? panel.trackRowTop(panel.dropNewTrackIndex)
          : panel.dropAboveRows ? -laneHeight - Theme.trackGap
          : panel.newTrackBoundaryY(panel.dropNewTrackIndex)
            + (appending ? Theme.trackGap / 2 : -laneHeight / 2))
    width: parent.width
    height: laneHeight
    z: 240

    TimelineNewTrackGhostLane { }

    // The boundary itself, so it is unambiguous which gap the
    // lane is going into.
    TimelineNewTrackGhostBoundary { visible: !newTrackIndicator.appending && !newTrackIndicator.slotted
                                             && !newTrackIndicator.panel.dropAboveRows }

    TimelineNewTrackGhostClip {
        panel: newTrackIndicator.panel
    }
}
