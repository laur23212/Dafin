import QtQuick
import QtQuick.Controls.Basic
ComboBox {
    property string tooltip: ""
    property real widestContentWidth: 120
    implicitHeight: 28
    font.pixelSize: 12
    contentItem: Text { leftPadding: 8; text: parent.displayText; color: Theme.foreground; font.pixelSize: 12; verticalAlignment: Text.AlignVCenter }
    background: Rectangle { color: Theme.raisedBackground; border.color: Theme.panelBorder; radius: 4 }
}
