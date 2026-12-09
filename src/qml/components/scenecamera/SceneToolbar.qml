pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import Drift

// Dafin: the preview's Scene Title toolbar — Select, Reframe, Camera — over the top-left of the picture,
// shown only while a Scene Title is selected. "Add Camera" puts a resting camera in (it changes nothing
// you can see) and offers the five moves; pointing at a move draws a ghost of where the picture would
// end up, and clicking applies it. This item also draws that ghost, because it is the one thing that has
// to show while any tool is active.
Item {
    id: root

    // The canvas rect inside this item (the same one the tools lay themselves on).
    property Item canvas

    SceneContext { id: ctx }
    visible: ctx.isScene && EditorState.preview.handlesVisible

    readonly property string tool: EditorState.preview.sceneTool
    readonly property real sx: canvas ? canvas.width / ctx.canvasW : 1
    property bool presetsOpen: false

    function toItem(p) { return Qt.point(canvas.x + p.x * sx, canvas.y + p.y * sx) }
    function poly(region) {
        const pts = (region || []).map(p => root.toItem(p))
        if (pts.length) pts.push(pts[0])
        return pts
    }
    readonly property var ghost: {
        const id = EditorState.preview.sceneHoverPreset
        if (!id || !ctx.isScene) return null
        const p = ctx.ask("presetPreview", { preset: id, start: 0, duration: Math.min(2, ctx.duration || 2), intensity: EditorState.preview.sceneHoverIntensity })
        return p && p.ok ? p : null
    }

    // ----- the toolbar -----
    Rectangle {
        id: bar
        // Dafin: inside the Motion Graphics workspace its own tool bar (MgStageToolbar) is above the picture.
        visible: !(EditorState.motionGraphics && EditorState.motionGraphics.open)
        x: root.canvas ? root.canvas.x + Theme.spacingMd : 0
        y: root.canvas ? root.canvas.y + Theme.spacingMd : 0
        z: 5
        width: barRow.width + 12
        height: barRow.height + 8
        radius: Theme.radiusMd
        color: Theme.panelBackground
        border.width: 1
        border.color: Theme.panelBorder

        Row {
            id: barRow
            anchors.centerIn: parent
            spacing: 4
            IconButton {
                objectName: "toolSelect"
                glyph: Theme.icons.mousePointer
                active: root.tool === "select"
                tooltip: qsTr("Select: move and resize things, as usual.")
                onClicked: EditorState.preview.sceneTool = "select"
            }
            IconButton {
                objectName: "toolReframe"
                glyph: Theme.icons.crosshair
                active: root.tool === "reframe"
                enabled: ctx.hasCamera
                tooltip: ctx.hasCamera ? qsTr("Reframe: drag something and the camera follows it. Scroll to zoom.")
                                       : qsTr("Reframe needs a camera. Use Add Camera first.")
                onClicked: EditorState.preview.sceneTool = "reframe"
            }
            IconButton {
                objectName: "toolCamera"
                glyph: Theme.icons.video
                active: root.tool === "camera"
                enabled: ctx.hasCamera
                tooltip: ctx.hasCamera ? qsTr("Camera: move what it looks at, roll it, or move it closer.")
                                       : qsTr("Use Add Camera first.")
                onClicked: EditorState.preview.sceneTool = "camera"
            }
            Rectangle { width: 1; height: 20; color: Theme.panelBorder; anchors.verticalCenter: parent.verticalCenter }
            IconButton {
                objectName: "toolMaskRect"
                glyph: Theme.icons.square
                active: root.tool === "maskRect"
                tooltip: qsTr("Rectangle mask: drag to show only a box of the layer. Alt draws from the centre, Shift keeps it square.")
                onClicked: EditorState.preview.sceneTool = root.tool === "maskRect" ? "select" : "maskRect"
            }
            IconButton {
                objectName: "toolMaskEllipse"
                glyph: Theme.icons.circle
                active: root.tool === "maskEllipse"
                tooltip: qsTr("Ellipse mask: drag to show only an oval of the layer.")
                onClicked: EditorState.preview.sceneTool = root.tool === "maskEllipse" ? "select" : "maskEllipse"
            }
            IconButton {
                objectName: "toolMaskPath"
                glyph: Theme.icons.pencil
                active: root.tool === "maskPath"
                tooltip: qsTr("Free-shape mask: draw around what should stay visible.")
                onClicked: EditorState.preview.sceneTool = root.tool === "maskPath" ? "select" : "maskPath"
            }
            IconButton {
                objectName: "toolMaskEdit"
                glyph: Theme.icons.mask
                active: root.tool === "maskEdit"
                tooltip: qsTr("Edit mask: move its points, drag its soft edge. The dotted line shows how far the softness reaches.")
                onClicked: EditorState.preview.sceneTool = root.tool === "maskEdit" ? "select" : "maskEdit"
            }
            ThemedButton {
                objectName: "addCameraButton"
                visible: !ctx.hasCamera
                glyph: Theme.icons.plus
                text: qsTr("Add Camera")
                tooltip: qsTr("Adds a camera that does not move yet, then lets you pick how it moves.")
                onClicked: {
                    if (ctx.run("add_scene_camera", { preset: "static" }))
                        root.presetsOpen = true
                }
            }
            ThemedButton {
                visible: ctx.hasCamera
                variant: "ghost"
                text: qsTr("Moves")
                tooltip: qsTr("Pick a camera move: Static, Zoom in, Dolly in, Pan right or Handheld.")
                onClicked: root.presetsOpen = !root.presetsOpen
            }
            Row {
                visible: (ctx.hasCamera || root.tool.indexOf("mask") === 0) && root.tool !== "select" && ctx.keying
                spacing: 4
                anchors.verticalCenter: parent.verticalCenter
                Rectangle { width: 8; height: 8; radius: 4; color: Theme.destructive; anchors.verticalCenter: parent.verticalCenter }
                ThemedLabel { text: qsTr("Recording"); color: Theme.destructive }
            }
        }
    }

    // ----- the move picker -----
    Rectangle {
        visible: root.presetsOpen && ctx.hasCamera
        x: bar.x
        y: bar.y + bar.height + 4
        z: 5
        width: 280
        height: pickerCol.height + 16
        radius: Theme.radiusMd
        color: Theme.panelBackground
        border.width: 1
        border.color: Theme.panelBorder
        Keys.onEscapePressed: root.presetsOpen = false

        Column {
            id: pickerCol
            x: 8
            y: 8
            width: parent.width - 16
            spacing: Theme.spacingSm
            SceneCameraPresets {
                width: parent.width
                ctx: ctx
                onApplied: root.presetsOpen = false
            }
            ThemedLabel {
                width: parent.width
                wrapMode: Text.WordWrap
                visible: ctx.lastError !== ""
                color: Theme.destructive
                text: ctx.lastError
            }
            Repeater {
                model: ctx.warnings()
                delegate: ThemedLabel { required property string modelData; width: pickerCol.width; wrapMode: Text.WordWrap; text: "⚠ " + modelData }
            }
        }
    }

    // ----- the ghost of the hovered move -----
    Shape {
        anchors.fill: parent
        visible: root.ghost !== null
        ShapePath {
            strokeColor: Theme.accent
            strokeWidth: 2
            strokeStyle: ShapePath.DashLine
            fillColor: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.12)
            PathPolyline { path: root.ghost ? root.poly(root.ghost.endFrame.region) : [] }
        }
        ShapePath {
            strokeColor: Qt.rgba(1, 1, 1, 0.5)
            strokeWidth: 1
            strokeStyle: ShapePath.DashLine
            fillColor: "transparent"
            PathPolyline { path: root.ghost ? root.poly(root.ghost.startFrame.region) : [] }
        }
        ShapePath {
            strokeColor: Theme.accent
            strokeWidth: 2
            fillColor: "transparent"
            PathPolyline { path: root.ghost ? ((root.ghost.path.points || []).map(p => root.toItem(p))) : [] }
        }
    }
    Rectangle {
        visible: root.ghost !== null
        x: bar.x
        y: root.canvas ? root.canvas.y + root.canvas.height - height - Theme.spacingMd : 0
        width: ghostText.implicitWidth + 16
        height: ghostText.implicitHeight + 10
        radius: Theme.radiusSm
        color: Theme.panelBackground
        ThemedLabel {
            id: ghostText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, 360)
            wrapMode: Text.WordWrap
            tone: "default"
            text: root.ghost ? root.ghost.summary + "  —  " + root.ghost.parallaxLabel : ""
        }
    }
}
