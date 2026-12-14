import QtQuick
import Drift

// Dafin: a labelled slider for the Text tab's quick sections (Border & shadow). While dragged it
// previews (the caller makes it one undo step); a click or the keyboard commits straight away.
// Same behaviour as the Advanced Text Edit window's rows.
Item {
    id: vr
    property string label: ""
    property real from: 0
    property real to: 1
    property real stepSize: 0.01
    property real value: 0
    property int decimals: 0
    property string unit: ""
    property real displayScale: 1
    signal dragStarted()
    signal live(real value)
    signal dragEnded()
    signal commit(real value)

    width: parent ? parent.width : 200
    height: 28

    Text {
        id: vrLabel
        width: Math.min(72, vr.width * 0.3)
        anchors.verticalCenter: parent.verticalCenter
        text: vr.label
        elide: Text.ElideRight
        color: Theme.mutedForeground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }
    ThemedSlider {
        id: vrSlider
        x: vrLabel.width + 6
        width: parent.width - x - vrValue.width - 6
        anchors.verticalCenter: parent.verticalCenter
        from: vr.from
        to: vr.to
        stepSize: vr.stepSize
        showValueTooltip: false
        Binding on value {
            when: !vrSlider.pressed
            value: vr.value
        }
        onMoved: {
            if (pressed)
                vr.live(value)
            else
                vr.commit(value)
        }
        onPressedChanged: {
            if (pressed)
                vr.dragStarted()
            else
                vr.dragEnded()
        }
    }
    Text {
        id: vrValue
        width: 46
        elide: Text.ElideRight
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 8
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        horizontalAlignment: Text.AlignRight
        text: (vrSlider.value * vr.displayScale).toFixed(vr.decimals) + vr.unit
        color: Theme.foreground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }
}
