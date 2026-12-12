import QtQuick
import QtQuick.Layouts
import Drift
// Current time / total, with the project frame rate in the tooltip. Where the bar is too narrow for
// one line, the total goes under the current time.
Grid {
    id: timecode

    required property int projectFps
    required property real currentSeconds
    required property real durationSeconds
    required property var formatTimecode

    // The width the bar has for one item.
    property real availableWidth: 0
    readonly property bool stacked: availableWidth > 0
                                    && currentText.implicitWidth + separator.implicitWidth
                                       + totalText.implicitWidth > availableWidth

    Layout.alignment: Qt.AlignVCenter
    columns: stacked ? 1 : 3
    spacing: 0
    horizontalItemAlignment: Grid.AlignHCenter
    verticalItemAlignment: Grid.AlignVCenter

    HoverHandler { id: timecodeHover }

    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: timecodeHover.hovered
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: qsTr("Current time / total · %1 frames per second").arg(timecode.projectFps)
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }

    Text {
        id: currentText
        text: timecode.formatTimecode(timecode.currentSeconds)
        color: Theme.c.previewTransportTimecode.foreground
        font.family: Theme.monoFontFamily
        font.pixelSize: Theme.fontSizeSm
    }
    Text {
        id: separator
        visible: !timecode.stacked
        text: " / "
        color: Theme.c.previewTransportTimecode.foregroundMuted
        font.family: Theme.monoFontFamily
        font.pixelSize: Theme.fontSizeSm
    }
    Text {
        id: totalText
        text: timecode.formatTimecode(timecode.durationSeconds)
        color: Theme.c.previewTransportTimecode.foregroundMuted
        font.family: Theme.monoFontFamily
        font.pixelSize: Theme.fontSizeSm
    }
}
