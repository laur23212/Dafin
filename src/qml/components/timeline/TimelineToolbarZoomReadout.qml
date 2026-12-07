import QtQuick
import Drift

// Numeric zoom level, and a click target to return to 1×.
Text {
    id: readout

    property var panel

    anchors.verticalCenter: parent.verticalCenter
    width: 44
    text: panel.zoom.toFixed(2) + "×"
    color: Theme.c.timelineToolbarZoomReadout.foregroundMuted
    font.family: Theme.monoFontFamily
    font.pixelSize: Theme.fontSizeTick
    horizontalAlignment: Text.AlignHCenter

    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: zoomLabelMouse.containsMouse
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: qsTr("Zoom level — click to reset to 1×. Ctrl+wheel over the timeline also zooms.")
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }

    MouseArea {
        id: zoomLabelMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: readout.panel.setZoom(1.0)
    }
}
