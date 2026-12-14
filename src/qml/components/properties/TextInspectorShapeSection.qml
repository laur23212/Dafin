import QtQuick
import Drift

// Dafin: Filmora's text shape, up front in the Text tab: pick Arc, Wave, Flag, Circle... and how
// strongly it bends (keyframable). The whole block is warped, any number of lines.
CollapsibleSection {
    id: root
    property var inspector
    width: parent.width
    title: qsTr("Shape")
    tooltip: qsTr("Warp the letters into an arc, a wave, a flag, a circle and more")
    visible: inspector.hasTextStyle

    readonly property string shape: inspector.textStyle.warp || "none"

    TextShapePicker {
        width: parent.width
        shape: root.shape
        onPicked: id => inspector.setTextStyleKey("warp", id)
    }

    PropertyKeyframeRow {
        width: parent.width
        visible: root.shape !== "none"
        propDef: inspector.textProp("warpAmount", qsTr("Amount"), 0)
        keyframeList: inspector.textKeyframes("warpAmount")
        useSlider: true
        sliderFrom: -100
        sliderTo: 100
    }

    Text {
        width: parent.width
        visible: root.shape !== "none"
        wrapMode: Text.WordWrap
        text: qsTr("Below 0 the shape bends the other way.")
        color: Theme.mutedForeground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }
}
