import QtQuick
import Drift

// One preset shade on a colour parameter (Face Retouch's lip colours and the like).
Rectangle {
    id: swatch

    required property string modelData
    property bool current: false
    property int effectIndex: -1
    property string paramKey: ""

    width: 22
    height: 22
    radius: Theme.c.effectsColorSwatchChip.radius
    color: modelData
    border.width: current ? Theme.c.effectsColorSwatchChip.borderWidthSelected : Theme.c.effectsColorSwatchChip.borderWidth
    border.color: current ? Theme.c.effectsColorSwatchChip.borderSelected
                : swatchMouse.containsMouse ? Theme.c.effectsColorSwatchChip.borderForeground
                : Theme.c.effectsColorSwatchChip.border

    MouseArea {
        id: swatchMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: EditorState.setEffectColorParam(
                       EditorState.selectedTrack, EditorState.selectedClip,
                       swatch.effectIndex, swatch.paramKey, swatch.modelData)
    }
    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: swatchMouse.containsMouse
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: swatch.modelData
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }
}
