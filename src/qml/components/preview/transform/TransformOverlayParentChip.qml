import QtQuick
import Drift
// Chip that selects the transform layer moving the selected clip.
Rectangle {
    id: chip

    // The parent-frame item: quad and corner(i) in overlay px.
    required property var frame
    required property string layerName

    visible: chip.frame.quad.length === 4
    x: chip.frame.corner(0).x
    y: chip.frame.corner(0).y - height - Theme.spacingSm
    width: parentChipLabel.implicitWidth + Theme.spacingLg
    height: parentChipLabel.implicitHeight + Theme.spacingSm
    radius: height / 2
    color: parentChipMouse.containsMouse ? Qt.lighter(Theme.c.transformOverlayParentChip.background, 1.15) : Theme.c.transformOverlayParentChip.background

    Text {
        id: parentChipLabel
        anchors.centerIn: parent
        text: qsTr("Select %1").arg(chip.layerName || qsTr("Transform"))
        color: Theme.c.transformOverlayParentChip.foreground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }

    MouseArea {
        id: parentChipMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: EditorState.selectTransformParent()
    }

    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: parentChipMouse.containsMouse
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: qsTr("Select the transform layer moving this clip (%1)")
                          .arg(EditorState.shortcutFor("selectTransformLayer"))
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }
}
