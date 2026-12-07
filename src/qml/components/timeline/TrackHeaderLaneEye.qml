import QtQuick
import Drift

// Eye for one nested adjustment lane, level with that lane's strip.
Item {
    id: laneEye

    property var column
    required property var modelData
    readonly property bool laneHidden: !!column.tracks[modelData] && column.tracks[modelData].hidden === true

    width: 16
    height: Theme.adjustmentLaneHeight

    IconGlyph {
        anchors.centerIn: parent
        glyph: laneEye.laneHidden ? Theme.icons.eyeOff : Theme.icons.eye
        iconSize: 14
        iconColor: laneEye.laneHidden ? Theme.c.trackHeaderLaneEye.destructive : Theme.c.trackHeaderLaneEye.foregroundMuted

        // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
        // panel and most never show. visible is bound after creation so the reveal delay still applies.
        Loader {
            id: tipLoader
            visible: false
            readonly property bool want: laneEyeMouse.containsMouse
            property bool made: false
            onWantChanged: if (want) made = true
            active: made || want
            sourceComponent: Component {
                ThemedToolTip {
                    parent: tipLoader.parent
                    text: laneEye.laneHidden ? qsTr("Turn adjustment on") : qsTr("Turn adjustment off")
                    Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                }
            }
        }

        Accessible.role: Accessible.CheckBox
        Accessible.name: laneEye.laneHidden ? qsTr("Turn adjustment on") : qsTr("Turn adjustment off")
        Accessible.checked: laneEye.laneHidden
        Accessible.onToggleAction: laneEyeMouse.clicked(null)
    }

    MouseArea {
        id: laneEyeMouse
        anchors.fill: parent
        anchors.margins: -2
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            Haptics.toggle(!laneEye.laneHidden)
            EditorState.setTrackHidden(laneEye.modelData, !laneEye.laneHidden)
        }
    }
}
