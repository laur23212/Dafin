import QtQuick
import Drift

// Faint wash on a transform layer's row.
Rectangle {
    property var panel
    property int trackIndex: -1
    // Dafin: set by the row (its own track), so it does not follow every edit to other tracks.
    property var trackData: panel.tracks[trackIndex]
    anchors.fill: parent
    visible: !!trackData && trackData.isTransformLayer === true
    color: Qt.rgba(Theme.c.timelineTrackTransformWash.background.r, Theme.c.timelineTrackTransformWash.background.g, Theme.c.timelineTrackTransformWash.background.b, 0.07)
}
