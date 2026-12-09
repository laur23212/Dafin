import QtQuick
import Drift

// Dafin: how far behind or in front of the picture each actor sits. One click stages the title —
// the bottom actor on the background, the rest on the subject, anything nearer on the foreground — and a
// depth ruler shows who is where. Things farther away move less when the camera slides: that is what
// makes a camera move feel three-dimensional.
Column {
    id: root

    required property SceneContext ctx
    spacing: Theme.spacingSm

    readonly property var ruler: {
        void ctx.rev
        return ctx.ask("depthRuler", ({})) || []
    }

    ThemedLabel {
        width: parent.width
        wrapMode: Text.WordWrap
        text: qsTr("Put things at different distances. When the camera moves, far things move less than near ones.")
    }

    ThemedButton {
        glyph: Theme.icons.layers
        text: qsTr("Stage: foreground, subject, background")
        tooltip: qsTr("One click: the bottom layer goes to the back, the rest stay on the subject plane, and anything that was already in front stays in front.")
        onClicked: ctx.run("set_depth", { stage: true })
    }

    ThemedLabel {
        width: parent.width
        wrapMode: Text.WordWrap
        visible: root.ruler.length === 0
        text: qsTr("Nothing to place yet.")
    }

    // The depth ruler: nearest on the left, farthest on the right.
    Item {
        width: parent.width
        height: 56
        visible: root.ruler.length > 0
        Rectangle { id: bar; x: 0; y: 24; width: parent.width; height: 3; radius: 1.5; color: Theme.sliderTrack }
        Repeater {
            model: ["foreground", "subject", "background"]
            delegate: ThemedLabel {
                required property int index
                required property string modelData
                x: index === 0 ? 0 : index === 1 ? (bar.width - width) / 2 : bar.width - width
                y: 36
                text: modelData
            }
        }
        Repeater {
            model: root.ruler
            delegate: Rectangle {
                required property var modelData
                required property int index
                x: modelData.pos * (bar.width - 10)
                y: 14 + (index % 2) * 0
                width: 10
                height: 22
                radius: 3
                color: modelData.role === "background" ? Theme.mutedForeground : modelData.role === "foreground" ? Theme.accent : Theme.panelForeground
                ThemedToolTip {
                    visible: dot.containsMouse
                    text: modelData.id + ": " + Math.round(modelData.depthPx) + " px (" + modelData.role + ")"
                }
                MouseArea { id: dot; anchors.fill: parent; hoverEnabled: true }
            }
        }
    }

    Repeater {
        model: root.ruler
        delegate: SceneField {
            required property var modelData
            width: root.width
            label: modelData.id + " — " + modelData.role
            tooltip: qsTr("Distance from the picture plane in px. Bigger is farther away, negative is nearer than the picture.")
            value: modelData.depthPx
            from: -2000; to: 5000; step: 10; decimals: 0; unit: " px"
            onEdited: v => ctx.run("set_depth", { actor: modelData.id, depth_px: v })
        }
    }
}
