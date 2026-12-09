import QtQuick
Rectangle {
    id: b
    property string variant: "secondary"
    property string glyph: ""
    property real glyphSize: 14
    property string tooltip: ""
    property string text: ""
    property string haptic: "auto"
    property bool checked: false
    property bool checkable: false
    property var font: ({})
    signal clicked()
    implicitWidth: row.implicitWidth + 20
    implicitHeight: 28
    radius: 5
    opacity: enabled ? 1 : 0.45
    color: variant === "primary" ? Theme.accent : variant === "ghost" ? "transparent" : Theme.raisedBackground
    border.width: variant === "secondary" ? 1 : 0
    border.color: Theme.panelBorder
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6
        Text { visible: b.glyph !== ""; text: b.glyph; color: b.variant === "primary" ? "white" : Theme.foreground; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
        Text { visible: b.text !== ""; text: b.text; color: b.variant === "primary" ? "white" : Theme.foreground; font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: b.variant === "primary" ? Font.DemiBold : Font.Normal; anchors.verticalCenter: parent.verticalCenter }
    }
    MouseArea { anchors.fill: parent; onClicked: b.clicked() }
}
