pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: the tool bar above the Motion Graphics preview: Select / Reframe / Camera / Mask / Pen as one
// segmented control, a one-line hint for the tool in use, and "Recording keyframes" while a change makes a
// key. The tools are the preview's existing Scene Title tools (EditorState.preview.sceneTool and the pen of
// the shapes); inside the workspace the preview's own floating tool bar steps aside for this one.
Rectangle {
    id: root
    objectName: "mgStageToolbar"

    readonly property var mg: EditorState.motionGraphics
    readonly property string tool: EditorState.scenePenActive ? "pen" : EditorState.preview.sceneTool

    implicitHeight: 40
    color: Theme.panelBackground

    SceneContext { id: ctx }

    readonly property var tools: [
        { id: "select", label: qsTr("Select"), glyph: Theme.icons.mousePointer, needsCamera: false,
          hint: qsTr("Click a layer to pick it; drag to move it. Double-click text to type.") },
        { id: "reframe", label: qsTr("Reframe"), glyph: Theme.icons.crosshair, needsCamera: true,
          hint: qsTr("Drag a layer and the camera follows it. Scroll to zoom.") },
        { id: "camera", label: qsTr("Camera"), glyph: Theme.icons.video, needsCamera: true,
          hint: qsTr("Drag the cross to aim, the ring to roll, the camera handle to move closer (dolly).") },
        { id: "maskRect", label: qsTr("Mask"), glyph: Theme.icons.mask, needsCamera: false,
          hint: qsTr("Drag over the picked layer to show only that part. Alt draws from the centre.") },
        { id: "pen", label: qsTr("Pen"), glyph: Theme.icons.pencil, needsCamera: false,
          hint: qsTr("Click to place points, drag for curves. Click the first point to close the shape.") }
    ]
    readonly property var current: tools.find(t => t.id === root.tool || (t.id === "maskRect" && root.tool.indexOf("mask") === 0)) || tools[0]

    function pick(id) {
        EditorState.scenePenActive = id === "pen"
        EditorState.preview.sceneTool = id === "pen" ? "select" : id
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.spacingMd
        anchors.rightMargin: Theme.spacingMd
        spacing: Theme.spacingMd

        Row {
            spacing: 0
            enabled: root.mg.open
            Repeater {
                model: root.tools
                delegate: ThemedToggleButton {
                    required property var modelData
                    objectName: "mgTool_" + modelData.id
                    glyph: modelData.glyph
                    text: modelData.label
                    checked: root.current.id === modelData.id
                    enabled: !modelData.needsCamera || ctx.hasCamera
                    tooltip: enabled ? modelData.hint : qsTr("%1 needs a camera. Add one with + Add › Camera or the Camera tab.").arg(modelData.label)
                    onClicked: root.pick(modelData.id)
                }
            }
        }
        ThemedLabel {
            objectName: "mgToolHint"
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: root.mg.open ? root.current.hint : ""
        }
        Rectangle {
            objectName: "mgRecordingPill"
            visible: root.mg.open && ctx.keying && root.current.id !== "select"
            Layout.preferredHeight: 22
            Layout.preferredWidth: recRow.implicitWidth + 16
            radius: height / 2
            color: Qt.rgba(Theme.destructive.r, Theme.destructive.g, Theme.destructive.b, 0.15)
            Row {
                id: recRow
                anchors.centerIn: parent
                spacing: 6
                Rectangle { width: 8; height: 8; radius: 4; color: Theme.destructive; anchors.verticalCenter: parent.verticalCenter }
                ThemedLabel { color: Theme.destructive; text: qsTr("Recording keyframes") }
            }
        }
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.panelBorder }
}
