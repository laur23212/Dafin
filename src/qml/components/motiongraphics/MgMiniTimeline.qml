pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: the Motion Graphics mini-timeline, in the graphic's own seconds: a ruler, one lane per layer in the
// Layers panel's order, the camera's keyframe diamonds, the red playhead (click or drag to move it), and in
// Pro the "Graph editor" toggle, which shows the key feel of the picked layer's keys (smooth, ease in/out,
// linear, overshoot, bounce: set_scene_key_feel).
Rectangle {
    id: root
    objectName: "mgMiniTimeline"

    readonly property var mg: EditorState.motionGraphics
    readonly property bool pro: mg.mode === "pro"
    property bool graph: false
    readonly property real labelW: 140
    readonly property real laneH: 22

    color: Theme.panelBackground

    SceneContext { id: ctx }

    readonly property real dur: Math.max(0.1, ctx.duration)
    readonly property var rows: ctx.isScene ? (ctx.ask("layerRows", { t: ctx.t }) || []) : []
    readonly property var camLane: ctx.isScene && ctx.hasCamera ? (ctx.ask("cameraLane", ({})) || ({})) : ({})
    readonly property real trackW: Math.max(10, width - labelW - 2 * Theme.spacingMd)

    function xOf(t) { return labelW + Theme.spacingMd + (t / root.dur) * root.trackW }
    function seek(px) {
        const t = Math.max(0, Math.min(root.dur, (px - labelW - Theme.spacingMd) / root.trackW * root.dur))
        EditorState.playheadSeconds = (Number(ctx.clipData.start) || 0) + t
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            Layout.leftMargin: Theme.spacingMd
            Layout.rightMargin: Theme.spacingMd
            ThemedLabel { tone: "default"; font.weight: Font.DemiBold; text: qsTr("Timeline (graphic time)") }
            ThemedLabel { text: ctx.isScene ? qsTr("%1 s of %2 s").arg(ctx.t.toFixed(2)).arg(root.dur.toFixed(2)) : "" }
            Item { Layout.fillWidth: true }
            ThemedToggleButton {
                objectName: "mgGraphToggle"
                visible: root.pro
                glyph: Theme.icons.spline
                text: qsTr("Graph editor")
                checked: root.graph
                tooltip: qsTr("How each move speeds up and slows down between its keyframes.")
                onClicked: root.graph = !root.graph
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            // ruler
            Repeater {
                model: Math.floor(root.dur) + 1
                delegate: Item {
                    required property int index
                    x: root.xOf(index)
                    y: 0
                    Rectangle { width: 1; height: 8; color: Theme.panelBorder }
                    ThemedLabel { x: 3; y: -2; text: index + "s" }
                }
            }
            Column {
                y: 18
                width: parent.width
                Repeater {
                    model: root.rows
                    delegate: Item {
                        id: lane
                        required property var modelData
                        required property int index
                        width: parent.width
                        height: root.laneH
                        Rectangle { anchors.fill: parent; color: index % 2 ? "transparent" : Qt.rgba(1, 1, 1, 0.02) }
                        ThemedLabel {
                            x: Theme.spacingMd + 12 * (modelData.indent || 0)
                            width: root.labelW - x
                            anchors.verticalCenter: parent.verticalCenter
                            elide: Text.ElideRight
                            text: (modelData.indent ? "↳ " : "") + (modelData.label || modelData.id)
                        }
                        Rectangle {
                            x: root.xOf(0)
                            width: root.trackW
                            height: 10
                            anchors.verticalCenter: parent.verticalCenter
                            radius: 3
                            color: modelData.kind === "camera" ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.18)
                                                               : Qt.rgba(Theme.foreground.r, Theme.foreground.g, Theme.foreground.b, 0.08)
                        }
                        Repeater {
                            model: modelData.kind === "camera" ? (root.camLane.times || []) : []
                            delegate: Rectangle {
                                required property var modelData
                                objectName: "mgCameraKey"
                                x: root.xOf(Number(modelData)) - 5
                                anchors.verticalCenter: parent.verticalCenter
                                width: 10; height: 10
                                rotation: 45
                                color: Theme.accent
                                border.width: 1
                                border.color: Theme.panelBackground
                            }
                        }
                    }
                }
            }
            // playhead
            Rectangle {
                objectName: "mgPlayhead"
                visible: ctx.isScene
                x: root.xOf(ctx.t)
                width: 2
                height: parent.height
                color: Theme.destructive
            }
            MouseArea {
                x: root.labelW
                width: parent.width - root.labelW
                height: parent.height
                enabled: ctx.isScene
                onPressed: (m) => root.seek(m.x + root.labelW)
                onPositionChanged: (m) => { if (pressed) root.seek(m.x + root.labelW) }
            }
            ThemedLabel {
                visible: !root.mg.open
                anchors.centerIn: parent
                text: qsTr("The graphic's layers and keyframes show here once a graphic is open.")
            }
        }

        // Pro: the key feel of the camera's segments (the graph editor's beginner face).
        Row {
            visible: root.pro && root.graph && ctx.hasCamera
            Layout.leftMargin: Theme.spacingMd
            Layout.bottomMargin: Theme.spacingSm
            spacing: Theme.spacingSm
            ThemedLabel { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Camera key feel:") }
            Repeater {
                model: [{ id: "smoothstep", label: qsTr("Smooth") }, { id: "easeOutCubic", label: qsTr("Ease out") },
                        { id: "linear", label: qsTr("Linear") }, { id: "overshoot", label: qsTr("Overshoot") },
                        { id: "bounce", label: qsTr("Bounce") }]
                delegate: ThemedChip {
                    required property var modelData
                    text: modelData.label
                    tooltip: qsTr("The camera move's first segment, from its first keyframe.")
                    onClicked: {
                        const animated = (ctx.camera.animated || [])
                        const prop = animated.length ? animated[0] : "zoom"
                        const keys = ctx.camera.keyTimes || [0]
                        ctx.run("set_scene_key_feel", { target: "camera." + prop, t: Number(keys[0]) || 0, ease: modelData.id })
                    }
                }
            }
        }
    }
}
