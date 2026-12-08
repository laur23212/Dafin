import QtQuick
import QtQuick.Layouts
import Drift
// Current time / total, with the project frame rate in the tooltip.
Row {
    id: timecode

    required property int projectFps
    required property real currentSeconds
    required property real durationSeconds
    required property var formatTimecode

    Layout.alignment: Qt.AlignVCenter
    spacing: 0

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
        text: timecode.formatTimecode(timecode.currentSeconds)
        color: Theme.c.previewTransportTimecode.foreground
        font.family: Theme.monoFontFamily
        font.pixelSize: Theme.fontSizeSm
        anchors.verticalCenter: parent.verticalCenter
    }
    Text {
        text: " / "
        color: Theme.c.previewTransportTimecode.foregroundMuted
        font.family: Theme.monoFontFamily
        font.pixelSize: Theme.fontSizeSm
        anchors.verticalCenter: parent.verticalCenter
    }
    Text {
        text: timecode.formatTimecode(timecode.durationSeconds)
        color: Theme.c.previewTransportTimecode.foregroundMuted
        font.family: Theme.monoFontFamily
        font.pixelSize: Theme.fontSizeSm
        anchors.verticalCenter: parent.verticalCenter
    }
}
