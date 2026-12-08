import QtQuick
import Drift

// Dafin: posing a 3D model by its rig, the way a game's pose editor does. While the toolbar's
// Pose box is on (EditorState.preview.poseMode), every joint of the selected model is a dot and
// its bones are lines; dragging a dot bends the limb so the joint follows the pointer (a hand
// brings the whole arm with it while Reach is on), and the wheel over a dot twists that joint
// about its bone. In "rig" mode the dots are the joints of a rig Auto-rig made, at rest, and
// dragging one moves the joint itself (its partner on the other side follows with Mirror on).
//
// Sits over the canvas rect; only the dots take the pointer, so everything else reaches the tools.
Item {
    id: root

    // 0 for the Edit preview (through the scene camera, or each clip's own eye), 1 for the 3D view.
    property int viewport: 0

    readonly property string mode: EditorState.preview.poseMode
    readonly property bool on: mode !== "" && !EditorState.playing
    property var state: ({})
    property string dragging: ""
    property string hovered: ""

    readonly property real sx: width / Math.max(1, EditorState.projectFile.projectWidth())
    readonly property real sy: height / Math.max(1, EditorState.projectFile.projectHeight())
    readonly property var joints: {
        if (!on || !state.ok)
            return []
        const showFine = EditorState.preview.poseShowFine || mode === "rig"
        return state.joints.filter(j => showFine || !j.fine)
    }
    readonly property var byKey: {
        const out = {}
        for (const j of state.ok ? state.joints : [])
            out[j.key] = j
        return out
    }

    function refresh() {
        state = on ? EditorState.preview.poseJoints(viewport) : ({})
    }

    // The nearest dot within reach of (x, y), or "".
    function pick(x, y) {
        let best = ""
        let bestD = 14 * 14
        for (const j of joints) {
            const dx = j.x * sx - x
            const dy = j.y * sy - y
            const d = dx * dx + dy * dy
            if (d < bestD) {
                bestD = d
                best = j.key
            }
        }
        return best
    }

    function moveTo(key, x, y) {
        if (mode === "rig")
            EditorState.preview.dragRigJoint(key, x / sx, y / sy, viewport)
        else
            EditorState.preview.dragPoseJoint(key, x / sx, y / sy, viewport)
    }

    visible: on
    onOnChanged: refresh()
    onWidthChanged: bones.requestPaint()
    onHeightChanged: bones.requestPaint()
    onJointsChanged: bones.requestPaint()
    onHoveredChanged: bones.requestPaint()

    Connections {
        target: EditorState
        enabled: root.on
        function onTracksChanged() { root.refresh() }
        function onSelectionChanged() { root.refresh() }
        function onPlayheadSecondsChanged() { root.refresh() }
        function onClipPropertiesPreviewed(trackIndex, clipIndex, keys) { root.refresh() }
    }
    Connections {
        target: EditorState.preview
        function onPoseChanged() { root.refresh() }
        function onViewChanged() { root.refresh() }
    }

    // The bones, under the dots.
    Canvas {
        id: bones
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            if (!root.on)
                return
            ctx.lineCap = "round"
            for (const j of root.joints) {
                const p = root.byKey[j.parent]
                if (!p || (p.fine && !EditorState.preview.poseShowFine && root.mode !== "rig"))
                    continue
                ctx.strokeStyle = Qt.rgba(0, 0, 0, 0.55)
                ctx.lineWidth = 5
                ctx.beginPath()
                ctx.moveTo(p.x * root.sx, p.y * root.sy)
                ctx.lineTo(j.x * root.sx, j.y * root.sy)
                ctx.stroke()
                ctx.strokeStyle = j.key === root.hovered || j.key === root.dragging
                        ? Theme.c.transformGizmo.uniform : Qt.rgba(1, 1, 1, 0.85)
                ctx.lineWidth = 2
                ctx.stroke()
            }
        }
    }

    Repeater {
        model: root.joints
        delegate: Rectangle {
            required property var modelData
            readonly property bool hot: modelData.key === root.hovered || modelData.key === root.dragging
            // Hands, feet and the head (the ends of limbs) are the dots most often dragged: bigger.
            readonly property real size: (modelData.end ? 14 : 10) * (hot ? 1.3 : 1)
            x: modelData.x * root.sx - width / 2
            y: modelData.y * root.sy - height / 2
            width: size
            height: size
            radius: size / 2
            color: root.mode === "rig" ? Theme.c.transformGizmo.z
                 : modelData.end ? Theme.c.transformGizmo.y : Theme.c.transformGizmo.uniform
            border.width: 2
            border.color: hot ? "white" : Qt.rgba(0, 0, 0, 0.7)
        }
    }

    // The name of the joint under the pointer, so a crowded hand is still readable.
    Rectangle {
        readonly property var joint: root.byKey[root.dragging !== "" ? root.dragging : root.hovered]
        visible: !!joint && joint.name !== ""
        x: joint ? joint.x * root.sx + 12 : 0
        y: joint ? joint.y * root.sy - height - 6 : 0
        width: nameText.implicitWidth + 10
        height: nameText.implicitHeight + 4
        radius: 4
        color: Qt.rgba(0, 0, 0, 0.75)
        Text {
            id: nameText
            anchors.centerIn: parent
            text: parent.joint ? parent.joint.name : ""
            color: "white"
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }

    // Why there is nothing to drag.
    Rectangle {
        visible: root.on && !root.state.ok && root.state.reason !== "none"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: Theme.spacingLg
        width: Math.min(parent.width - Theme.spacingLg * 2, reasonText.implicitWidth + 20)
        height: reasonText.implicitHeight + 10
        radius: height / 2
        color: Qt.rgba(0, 0, 0, 0.75)
        Text {
            id: reasonText
            anchors.centerIn: parent
            width: parent.width - 20
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            color: "white"
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            text: root.state.reason === "norig"
                  ? (root.state.canAutoRig
                     ? qsTr("This model has no rig (no bones to pose). Press Auto-rig above the preview to make one.")
                     : qsTr("This model has no rig (no bones to pose)."))
                  : root.state.reason === "noautorig" ? qsTr("Only a rig made by Auto-rig can be adjusted.")
                  : root.state.reason === "hidden" ? qsTr("The model is hidden at this point of its animation.")
                  : ""
        }
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.on
        hoverEnabled: true
        preventStealing: true
        acceptedButtons: Qt.LeftButton
        cursorShape: root.dragging !== "" ? Qt.ClosedHandCursor : root.hovered !== "" ? Qt.OpenHandCursor : Qt.ArrowCursor
        // Only the dots are "inside", so every other press reaches the tools underneath.
        containmentMask: QtObject {
            function contains(point: point): bool {
                return root.dragging !== "" || root.pick(point.x, point.y) !== ""
            }
        }

        onPositionChanged: (mouse) => {
            if (root.dragging === "") {
                root.hovered = root.pick(mouse.x, mouse.y)
                return
            }
            root.moveTo(root.dragging, mouse.x, mouse.y)
        }
        onExited: if (!pressed) root.hovered = ""
        onPressed: (mouse) => {
            const key = root.pick(mouse.x, mouse.y)
            if (key === "") {
                mouse.accepted = false
                return
            }
            root.dragging = key
            EditorState.beginPreviewDrag()
        }
        onReleased: finish()
        onCanceled: finish()
        // The wheel over a dot twists that joint about its bone: a wrist, the head.
        onWheel: (wheel) => {
            const key = root.pick(wheel.x, wheel.y)
            if (key === "" || root.mode !== "pose" || wheel.angleDelta.y === 0) {
                wheel.accepted = false
                return
            }
            EditorState.beginPreviewDrag()
            EditorState.preview.twistPoseJoint(key, wheel.angleDelta.y > 0 ? 10 : -10, root.viewport)
            EditorState.commitPreviewDrag()
            wheel.accepted = true
        }

        function finish() {
            if (root.dragging === "")
                return
            root.dragging = ""
            EditorState.commitPreviewDrag()
            root.refresh()
        }
    }
}
