import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: installs the Google Font whose name is typed in the picker's search box.
Rectangle {
    id: root
    property string typed: ""
    property string match: ""
    signal installRequested(string name)
    Layout.fillWidth: true
    Layout.preferredHeight: 34
    color: googleMouse.containsMouse && match !== "" ? Theme.c.fontPickerAddRow.backgroundHover : "transparent"

    Text {
        anchors.left: parent.left
        anchors.leftMargin: 8
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        text: root.match !== "" ? qsTr("Get “%1” from Google Fonts").arg(root.match)
              : root.typed !== "" ? qsTr("Google Fonts: no family called “%1”").arg(root.typed)
              : qsTr("Type a name above to get it from Google Fonts")
        color: root.match !== "" ? Theme.c.fontPickerAddRow.foregroundAccent : Theme.c.fontPickerAddRow.foregroundAccent
        opacity: root.match !== "" ? 1.0 : 0.6
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeSm
        elide: Text.ElideRight
    }

    MouseArea {
        id: googleMouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: root.match !== ""
        cursorShape: Qt.PointingHandCursor
        onClicked: root.installRequested(root.match)
    }
}
