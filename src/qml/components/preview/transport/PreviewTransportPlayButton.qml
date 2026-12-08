import QtQuick
import Drift
IconButton {
    buttonSize: Theme.previewTransportButtonSize
    iconSize: Theme.previewTransportIconSize
    anchors.verticalCenter: parent.verticalCenter
    glyph: EditorState.playing ? Theme.icons.pause : Theme.icons.play
    variant: "text"
    tooltip: EditorState.playing ? qsTr("Pause") : qsTr("Play")
    onClicked: EditorState.togglePlayback()
}
