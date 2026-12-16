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

    // Dafin: the time's size, 1 to 3 times the normal text (Settings > Preview, or Ctrl + wheel here).
    readonly property real textSize: Theme.fontSizeSm * EditorState.preferences.previewTimecodeScale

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

    // Ctrl + wheel over the time makes it bigger or smaller.
    WheelHandler {
        acceptedModifiers: Qt.ControlModifier
        onWheel: (event) => {
            const step = event.angleDelta.y > 0 ? 0.1 : -0.1
            EditorState.preferences.previewTimecodeScale = EditorState.preferences.previewTimecodeScale + step
        }
    }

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
                text: qsTr("Current time / total · %1 frames per second · Ctrl + wheel changes the size").arg(timecode.projectFps)
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }

    Text {
        id: currentText
        text: timecode.formatTimecode(timecode.currentSeconds)
        color: Theme.c.previewTransportTimecode.foreground
        font.family: Theme.monoFontFamily
        font.pixelSize: timecode.textSize
    }
    Text {
        id: separator
        visible: !timecode.stacked
        text: " / "
        color: Theme.c.previewTransportTimecode.foregroundMuted
        font.family: Theme.monoFontFamily
        font.pixelSize: timecode.textSize
    }
    Text {
        id: totalText
        text: timecode.formatTimecode(timecode.durationSeconds)
        color: Theme.c.previewTransportTimecode.foregroundMuted
        font.family: Theme.monoFontFamily
        font.pixelSize: timecode.textSize
    }
}
