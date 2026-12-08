import QtQuick
import Drift
IconButton {
    buttonSize: Theme.previewTransportButtonSize
    iconSize: Theme.previewTransportIconSize
    id: button

    property string shortcutTip: ""

    anchors.verticalCenter: parent.verticalCenter
    glyph: Theme.icons.stepBack
    variant: "text"
    tooltip: button.shortcutTip
    onClicked: EditorState.stepFrames(-1)
}
