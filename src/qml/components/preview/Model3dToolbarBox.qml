import QtQuick
import Drift

// Dafin: one box of the 3D model toolbar above the preview: a small title, then its controls in a
// row, outlined in the accent colour while its tool is the one in use.
Rectangle {
    id: box

    property string title: ""
    property bool active: false
    default property alias content: row.data

    implicitWidth: row.implicitWidth + label.implicitWidth + Theme.spacingSm * 3
    implicitHeight: Theme.controlHeightSm + 4
    radius: Theme.c.previewPanel.radius > 0 ? 6 : 0
    color: Theme.c.viewport3dPanel.toolbarBackground
    border.width: active ? 2 : 1
    border.color: active ? Theme.c.themedChip.primaryBackground : Theme.c.viewport3dPanel.divider

    Text {
        id: label
        anchors.left: parent.left
        anchors.leftMargin: Theme.spacingSm
        anchors.verticalCenter: parent.verticalCenter
        text: box.title
        color: Theme.c.view3dPanel.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
        font.bold: box.active
    }

    Row {
        id: row
        anchors.left: label.right
        anchors.leftMargin: Theme.spacingSm
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
    }
}
