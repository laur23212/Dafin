import QtQuick
import Drift

// Clickable colour chip. The field that owns it opens the dialog.
Rectangle {
    id: root

    property string hex: "#ffffffff"
    property string tip: qsTr("Choose colour")
    signal activated()

    width: Theme.spacing3xl
    height: Theme.spacing3xl
    radius: Theme.c.colorSwatchButton.radius
    anchors.verticalCenter: parent.verticalCenter
    color: root.hex
    border.width: swatchMouse.containsMouse ? Theme.c.colorSwatchButton.borderWidthFocus : Theme.c.colorSwatchButton.borderWidth
    border.color: swatchMouse.containsMouse ? Theme.c.colorSwatchButton.borderHover : Theme.c.colorSwatchButton.border

    Behavior on border.color {
        ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: swatchMouse.containsMouse
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: root.tip
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }

    MouseArea {
        id: swatchMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.activated()
        onWheel: (wheel) => { wheel.accepted = false }
    }
}
