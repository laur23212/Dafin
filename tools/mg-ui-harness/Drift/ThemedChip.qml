import QtQuick
Rectangle {
    id: c
    property bool selected: false
    property string variant: "primary"
    property real chipHeight: 26
    property string tooltip: ""
    property string text: ""
    property color accentColor: Theme.accent
    signal clicked()
    implicitWidth: t.implicitWidth + 22
    implicitHeight: chipHeight
    radius: height / 2
    color: selected ? Qt.rgba(0.31, 0.55, 1, 0.22) : "transparent"
    border.width: 1
    border.color: selected ? Theme.accent : Theme.panelBorder
    Text { id: t; anchors.centerIn: parent; text: c.text; color: c.selected ? "#cfe0ff" : Theme.foreground; font.family: Theme.fontFamily; font.pixelSize: 12 }
    MouseArea { anchors.fill: parent; onClicked: c.clicked() }
}
