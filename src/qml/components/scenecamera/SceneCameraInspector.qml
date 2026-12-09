import QtQuick
import Drift

// Dafin: the Camera tab of a Scene Title (docs/scene-camera-ui.md): camera, layers, depth and motion
// blur as four sections. Nothing here is modal; every change is one undo step (Ctrl+Z).
Item {
    id: root

    SceneContext { id: ctx; objectName: "inspectorCtx" }

    height: col.height
    implicitHeight: col.height

    Column {
        id: col
        width: root.width
        spacing: Theme.spacingLg

        ThemedLabel {
            width: parent.width
            wrapMode: Text.WordWrap
            visible: !ctx.isScene
            text: qsTr("Select a Scene Title to give it a camera.")
        }

        CollapsibleSection {
            width: parent.width
            visible: ctx.isScene
            objectName: "cameraSection"
            title: qsTr("Camera")
            tooltip: qsTr("Zoom, slide, dolly or shake the whole picture.")
            SceneCameraPanel { objectName: "cameraPanel"; width: parent.width; ctx: ctx }
        }
        CollapsibleSection {
            width: parent.width
            visible: ctx.isScene
            objectName: "layersSection"
            title: qsTr("Layers")
            tooltip: qsTr("Link layers to a parent so they move together.")
            expanded: false
            SceneLayersPanel { objectName: "layersPanel"; width: parent.width; ctx: ctx }
        }
        CollapsibleSection {
            width: parent.width
            visible: ctx.isScene
            objectName: "depthSection"
            title: qsTr("Depth")
            tooltip: qsTr("How far behind or in front of the picture each layer sits.")
            expanded: false
            SceneDepthPanel { width: parent.width; ctx: ctx }
        }
        CollapsibleSection {
            width: parent.width
            visible: ctx.isScene
            objectName: "blurSection"
            title: qsTr("Motion blur")
            tooltip: qsTr("Smooth fast movement like a real camera.")
            expanded: false
            SceneBlurPanel { width: parent.width; ctx: ctx }
        }

        ThemedLabel {
            width: parent.width
            wrapMode: Text.WordWrap
            visible: ctx.isScene && ctx.lastError !== ""
            color: Theme.destructive
            text: ctx.lastError
        }
        Repeater {
            model: ctx.warnings()
            delegate: ThemedLabel { required property string modelData; width: col.width; wrapMode: Text.WordWrap; text: "⚠ " + modelData }
        }
    }
}
