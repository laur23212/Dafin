pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes
import Drift

// Dafin: the Pro graph editor of the Motion Graphics mini-timeline (docs/motion-graphics-workspace.md).
// Left: every animated property (camera, layers' position / scale / rotation / opacity / depth). Middle: its
// keyframes over the graphic's time and, between them, how each move speeds up and slows down. Right: the
// picked segment's curve with two handles; dragging them writes "cubic-bezier(...)" when you let go (one undo
// step, the MCP tool set_scene_key_feel). Smooth / Ease out / Linear / Overshoot / Bounce are one click.
Item {
    id: root
    objectName: "mgGraphEditor"

    required property SceneContext ctx
    readonly property var mg: EditorState.motionGraphics
    readonly property var curves: { void ctx.rev; return mg.keyCurves() }
    property string target: ""
    property int segIndex: 0
    readonly property var cur: curves.find(c => c.target === target) || curves[0] || null
    readonly property var seg: cur && cur.segments.length ? cur.segments[Math.min(segIndex, cur.segments.length - 1)] : null
    readonly property real dur: Math.max(0.1, ctx.duration)

    // the handles while dragging (design units 0..1 of the segment)
    property var handles: seg && seg.bezier ? seg.bezier.slice() : null
    onSegChanged: handles = seg && seg.bezier ? seg.bezier.slice() : null

    function apply(ease) {
        if (!root.cur || !root.seg)
            return
        root.ctx.run("set_scene_key_feel", { target: root.cur.target, t: Number(root.seg.t0), ease: ease })
    }

    ThemedLabel {
        visible: root.curves.length === 0
        anchors.centerIn: parent
        text: qsTr("Nothing is animated yet. Give the camera a move, or key a layer's position, scale, rotation or opacity.")
    }

    RowLayout {
        visible: root.curves.length > 0
        anchors.fill: parent
        anchors.margins: Theme.spacingSm
        spacing: Theme.spacingMd

        // ----- properties -----
        Flickable {
            Layout.preferredWidth: 170
            Layout.maximumWidth: 170
            Layout.fillWidth: false
            Layout.fillHeight: true
            clip: true
            contentHeight: propCol.height
            Column {
                id: propCol
                width: parent.width
                Repeater {
                    model: root.curves
                    delegate: ThemedChip {
                        required property var modelData
                        width: propCol.width
                        text: modelData.label
                        selected: root.cur && root.cur.target === modelData.target
                        onClicked: { root.target = modelData.target; root.segIndex = 0 }
                    }
                }
            }
        }

        // ----- keys and segments over time -----
        Item {
            id: lane
            Layout.fillWidth: true
            Layout.fillHeight: true
            readonly property real k: width / root.dur
            Rectangle { anchors.fill: parent; color: Qt.rgba(1, 1, 1, 0.02); radius: Theme.radiusSm }
            Repeater {
                model: root.cur ? root.cur.segments : []
                delegate: Item {
                    id: segItem
                    required property var modelData
                    required property int index
                    x: Number(modelData.t0) * lane.k
                    width: Math.max(4, (Number(modelData.t1) - Number(modelData.t0)) * lane.k)
                    height: lane.height
                    Rectangle {
                        anchors.fill: parent
                        color: segItem.index === root.segIndex ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.10) : "transparent"
                    }
                    Shape {
                        anchors.fill: parent
                        ShapePath {
                            strokeColor: Theme.accent
                            strokeWidth: 2
                            fillColor: "transparent"
                            PathPolyline {
                                path: (segItem.modelData.curve || []).map(p => Qt.point(p[0] * segItem.width, segItem.height - 8 - p[1] * (segItem.height - 16)))
                            }
                        }
                    }
                    MouseArea { anchors.fill: parent; onClicked: root.segIndex = segItem.index }
                }
            }
            Repeater {
                model: root.cur ? root.cur.keys : []
                delegate: Rectangle {
                    required property var modelData
                    x: Number(modelData.t) * lane.k - 5
                    y: lane.height / 2 - 5
                    width: 10; height: 10; rotation: 45
                    color: Theme.accent
                    border.width: 1
                    border.color: Theme.panelBackground
                }
            }
        }

        // ----- the picked segment's curve -----
        ColumnLayout {
            Layout.preferredWidth: 210
            Layout.maximumWidth: 210
            Layout.fillWidth: false
            Layout.fillHeight: true
            spacing: Theme.spacingXs
            ThemedLabel {
                tone: "default"
                text: root.seg ? qsTr("%1 s → %2 s").arg(Number(root.seg.t0).toFixed(2)).arg(Number(root.seg.t1).toFixed(2)) : ""
            }
            Item {
                id: box
                Layout.preferredWidth: 120
                Layout.preferredHeight: 84
                readonly property real pad: 10
                function px(u) { return pad + u * (width - 2 * pad) }
                function py(v) { return height - pad - v * (height - 2 * pad) * 0.8 }
                Rectangle { anchors.fill: parent; color: Theme.raisedBackground; radius: Theme.radiusSm; border.color: Theme.panelBorder }
                Shape {
                    anchors.fill: parent
                    ShapePath {
                        strokeColor: Theme.foreground
                        strokeWidth: 2
                        fillColor: "transparent"
                        PathPolyline { path: root.seg ? root.seg.curve.map(p => Qt.point(box.px(p[0]), box.py(p[1]))) : [] }
                    }
                    ShapePath {
                        strokeColor: Theme.accent
                        strokeWidth: 1
                        fillColor: "transparent"
                        PathPolyline { path: root.handles ? [Qt.point(box.px(0), box.py(0)), Qt.point(box.px(root.handles[0]), box.py(root.handles[1]))] : [] }
                    }
                    ShapePath {
                        strokeColor: Theme.accent
                        strokeWidth: 1
                        fillColor: "transparent"
                        PathPolyline { path: root.handles ? [Qt.point(box.px(1), box.py(1)), Qt.point(box.px(root.handles[2]), box.py(root.handles[3]))] : [] }
                    }
                }
                Repeater {
                    model: root.handles ? 2 : 0
                    delegate: Rectangle {
                        id: handle
                        required property int index
                        objectName: "mgCurveHandle" + index
                        width: 12; height: 12; radius: 6
                        color: Theme.accent
                        x: box.px(root.handles[index * 2]) - 6
                        y: box.py(root.handles[index * 2 + 1]) - 6
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            preventStealing: true
                            onPositionChanged: (m) => {
                                if (!pressed) return
                                const p = mapToItem(box, m.x, m.y)
                                const h = root.handles.slice()
                                h[handle.index * 2] = Math.max(0, Math.min(1, (p.x - box.pad) / (box.width - 2 * box.pad)))
                                h[handle.index * 2 + 1] = Math.max(-1, Math.min(2, (box.height - box.pad - p.y) / ((box.height - 2 * box.pad) * 0.8)))
                                root.handles = h
                            }
                            onReleased: root.apply(root.mg.bezierEase(root.handles[0], root.handles[1], root.handles[2], root.handles[3]))
                        }
                    }
                }
            }
            ThemedLabel {
                visible: root.seg !== null && !root.seg.bezier
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("“%1” has no handles. Pick Smooth to shape it by hand.").arg(root.seg ? root.seg.ease : "")
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: [{ id: "smoothstep", label: qsTr("Smooth") }, { id: "easeOutCubic", label: qsTr("Ease out") },
                            { id: "linear", label: qsTr("Linear") }, { id: "overshoot", label: qsTr("Overshoot") },
                            { id: "bounce", label: qsTr("Bounce") }]
                    delegate: ThemedChip {
                        required property var modelData
                        text: modelData.label
                        selected: root.seg !== null && root.seg.ease === modelData.id
                        onClicked: root.apply(modelData.id)
                    }
                }
            }
        }
    }
}
