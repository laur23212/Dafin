import QtQuick
Rectangle {
    id: b
    property string glyph: ""
    property real glyphSize: 14
    property string tooltip: ""
    property real toggleHeight: 28
    property string text: ""
    property bool checked: false
    property bool checkable: true
    signal clicked()
    signal toggled()
    implicitWidth: row.implicitWidth + 18
    implicitHeight: toggleHeight
    opacity: enabled ? 1 : 0.4
    color: checked ? Theme.accent : Theme.raisedBackground
    border.width: 1
    border.color: Theme.panelBorder
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 5
        Text { visible: b.glyph !== ""; text: b.glyph; color: b.checked ? "white" : Theme.foreground; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
        Text { visible: b.text !== ""; text: b.text; color: b.checked ? "white" : Theme.foreground; font.family: Theme.fontFamily; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
    }
    MouseArea { anchors.fill: parent; onClicked: b.clicked() }
}
