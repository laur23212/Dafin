import QtQuick
import Drift
IconButton {
    buttonSize: Theme.previewTransportButtonSize
    iconSize: Theme.previewTransportIconSize
    id: button

    property string shortcutTip: ""

    anchors.verticalCenter: parent.verticalCenter
    glyph: Theme.icons.skipForward
    variant: "text"
    tooltip: button.shortcutTip
    onClicked: EditorState.triggerAction("goToEnd")
}
