import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: the timeline's horizontal scrollbar, with the look and height chosen in
// Settings > Timeline. Left at the defaults it is the plain 5.1.0 bar.
AppScrollBar {
    id: bar

    readonly property string look: EditorState.preferences.timelineScrollBarStyle
    readonly property int barHeight: EditorState.preferences.timelineScrollBarHeight
    // Anything but the 5.1.0 bar gets a strip of its own instead of covering the tracks.
    readonly property bool custom: look !== "classic" || barHeight !== 12
    readonly property bool accent: look !== "classic"
    // So a long, zoomed-in project can still be grabbed.
    readonly property real minimumHandleWidth: 80

    orientation: Qt.Horizontal
    policy: ScrollBar.AlwaysOn
    thickness: barHeight - topPadding - bottomPadding
    minimumSize: custom && availableWidth > 0 ? Math.min(1, minimumHandleWidth / availableWidth) : 0

    handleColor: accent ? Theme.primary : Theme.c.appScrollBar.handleBackground
    handleHoverColor: accent ? Qt.lighter(Theme.primary, 1.15)
                             : Theme.c.appScrollBar.handleBackgroundHover
    handlePressedColor: accent ? Qt.darker(Theme.primary, 1.2)
                               : Theme.c.appScrollBar.handleBackgroundPressed
    gripColor: look === "grip" ? Theme.primaryForeground : "transparent"
    trackOpacity: custom ? 1.0 : 0.45
}
