import QtQuick
Rectangle {
    id: b
    property string glyph: ""
    property bool active: false
    property string tooltip: ""
    property real glyphSize: 14
    property bool checked: false
    property string text: ""
    signal clicked()
    implicitWidth: 28; implicitHeight: 28; radius: 5
    opacity: enabled ? 1 : 0.4
    color: active ? Theme.accent : "transparent"
    Text { anchors.centerIn: parent; text: b.glyph; color: Theme.foreground; font.pixelSize: 14 }
    MouseArea { anchors.fill: parent; onClicked: b.clicked() }
}
