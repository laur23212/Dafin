import QtQuick
import Drift

// Carbon Pro (Dafin Premium QML theme): the progress bar. Motion stops with Reduce motion on. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    readonly property real fraction: control ? Math.max(0, Math.min(1, Number(control.value || 0))) : 0
    readonly property bool indeterminate: !!(control && control.indeterminate === true)
    readonly property bool animated: Theme.durationFast > 0 && root.visible
    readonly property int segment: 7
    readonly property int count: Math.max(1, Math.floor((root.width + 2) / (root.segment + 2)))
    property real lit: root.fraction * root.count
    property real scanAt: -1

    Behavior on lit {
        enabled: root.animated
        NumberAnimation { duration: 250; easing.type: Easing.OutCubic }
    }

    radius: 2
    color: "#0B0D10"
    border.width: 1
    border.color: Theme.panelBorder
    clip: true

    // LED segments, blue to cyan; the lit ones glow, the rest stay dark.
    Row {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 2
        Repeater {
            model: root.count
            delegate: Rectangle {
                required property int index
                readonly property real t: root.count > 1 ? index / (root.count - 1) : 0
                readonly property bool near: Math.abs(index - root.scanAt) < 1.2
                readonly property bool lit: root.indeterminate ? Math.abs(index - root.scanAt) < 2.5 : index < Math.round(root.lit)
                width: root.segment
                height: parent.height
                radius: 1
                color: !lit ? "#1A1F27"
                            : (near ? "#E6FBFF"
                                    : Qt.rgba(0.239 + (0.133 - 0.239) * t, 0.545 + (0.827 - 0.545) * t, 1.0 + (0.933 - 1.0) * t, 1))
            }
        }
    }

    // A bright scan that runs across the lit part (or the whole meter while the length is unknown).
    NumberAnimation on scanAt {
        running: root.animated && (root.indeterminate || root.lit > 1)
        loops: Animation.Infinite
        from: -3
        to: root.indeterminate ? root.count + 3 : Math.max(1, root.lit) + 3
        duration: root.indeterminate ? 1200 : 1600
    }
}
