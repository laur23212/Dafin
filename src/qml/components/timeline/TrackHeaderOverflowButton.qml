import QtQuick
import Drift

IconGlyph {
    id: overflowGlyph

    property bool shown: false
    signal activated()

    visible: shown
    glyph: Theme.icons.ellipsis
    iconSize: 16
    iconColor: Theme.c.trackHeaderOverflowButton.foregroundMuted
    anchors.verticalCenter: parent.verticalCenter

    Accessible.role: Accessible.Button
    Accessible.name: qsTr("More track actions")
    Accessible.onPressAction: overflowGlyph.activated()

    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: overflowMouse.containsMouse
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: qsTr("More track actions")
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }

    MouseArea {
        id: overflowMouse
        anchors.fill: parent
        anchors.margins: -4
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: overflowGlyph.activated()
    }
}
