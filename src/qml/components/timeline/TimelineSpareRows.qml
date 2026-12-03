import QtQuick
import Drift

// Dafin: the empty rows above the top track and below the bottom one (Settings › Timeline ›
// Empty rows), drawn faintly like empty tracks so they read as room to work in, as in Filmora.
// They are view space only (the timeline Flickable's margins), never tracks of the project: a
// drag-select can start in them, and a clip dropped in them gets a new track of its own kind.
// Lives in the timeline content, behind the tracks.
Item {
    id: root

    property var panel
    property Flickable view

    readonly property real headerHeight: Theme.timelineRulerHeight + Theme.timelineBookmarkRowHeight
    readonly property real rowHeight: panel ? panel.spareRowHeight : 0
    readonly property int rowsAbove: rowHeight > 0 && view ? Math.round(view.topMargin / rowHeight) : 0
    readonly property int rowsBelow: rowHeight > 0 && view ? Math.round(view.bottomMargin / rowHeight) : 0
    readonly property color tint: Qt.rgba(Theme.c.timelinePanel.trackBackground.r,
                                          Theme.c.timelinePanel.trackBackground.g,
                                          Theme.c.timelinePanel.trackBackground.b, 0.12)

    width: parent ? parent.width : 0
    height: parent ? parent.height : 0

    // Above the first track: from the ruler's bottom edge up.
    Repeater {
        model: root.rowsAbove
        Rectangle {
            required property int index
            x: 0
            y: root.headerHeight - (index + 1) * root.rowHeight
            width: root.width
            height: root.rowHeight - Theme.trackGap
            color: root.tint
        }
    }

    // Below the bottom of the content (under the waiting audio lane).
    Repeater {
        model: root.rowsBelow
        Rectangle {
            required property int index
            x: 0
            y: (root.view ? root.view.contentHeight : 0) + index * root.rowHeight + Theme.trackGap
            width: root.width
            height: root.rowHeight - Theme.trackGap
            color: root.tint
        }
    }
}
