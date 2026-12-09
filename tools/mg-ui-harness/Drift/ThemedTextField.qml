import QtQuick
import QtQuick.Controls.Basic
TextField {
    property string errorText: ""
    property var colorTokens: ({})
    property string backgroundSlot: ""
    property string tooltip: ""
    color: Theme.foreground
    font.pixelSize: 12
    background: Rectangle { color: Theme.raisedBackground; border.color: Theme.panelBorder; radius: 4 }
}
