import QtQuick
Rectangle {
    property var step

    property var unit

    id: n
    property real value: 0
    property real from: -1e9
    property real to: 1e9
    property real stepSize: 1
    property int decimals: 2
    property string suffix: ""
    property string label: ""
    property string tooltip: ""
    property real defaultValue: NaN
    signal edited(real value)
    signal valueModified(real value)
    implicitWidth: 90; implicitHeight: 28; radius: 4
    color: Theme.raisedBackground; border.color: Theme.panelBorder
    Text { anchors.verticalCenter: parent.verticalCenter; x: 8; text: Number(n.value).toFixed(n.decimals) + n.suffix; color: Theme.foreground; font.pixelSize: 12 }
}
