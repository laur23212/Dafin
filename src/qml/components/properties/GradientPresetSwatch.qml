import QtQuick
import Drift

Canvas {
    property var editor
    id: presetChip
    required property var modelData
    width: 44
    height: 24
    onPaint: {
        const ctx = getContext("2d")
        editor.paintBar(ctx, width, height, presetChip.modelData.stops || [])
    }

    Rectangle {
        anchors.fill: parent
        color: "transparent"
        radius: Theme.c.gradientPresetSwatch.radius
        border.width: presetHover.hovered ? Theme.c.gradientPresetSwatch.borderWidthFocus : Theme.c.gradientPresetSwatch.borderWidth
        border.color: presetHover.hovered ? Theme.c.gradientPresetSwatch.borderHover : Theme.c.gradientPresetSwatch.border
    }
    HoverHandler { id: presetHover }
    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: presetHover.hovered
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: presetChip.modelData.label
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: editor.commitGradient({ "kind": presetChip.modelData.kind,
                                         "angle": presetChip.modelData.angle,
                                         "stops": editor.cloneStops(presetChip.modelData.stops || []) })
    }
}
