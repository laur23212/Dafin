pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs
import Drift

// Dafin: the Layers panel of the Motion Graphics workspace. "+ Add" (Text, Shape, Null, Camera, Media) on
// top (a picture is embedded, at most 1920 px), then the layer list of the Scene Title camera UI (SceneLayersPanel: visibility, type badge, name,
// children indented under their parent with a link, the pickwhip and its refusals in words) and a one-line
// tip. Empty states say what to do next. Every add is one undo step of the workspace and an MCP tool.
Rectangle {
    id: root
    objectName: "mgLayersPanel"

    readonly property var mg: EditorState.motionGraphics
    property bool addOpen: false

    color: Theme.panelBackground
    implicitWidth: 260

    SceneContext { id: sceneCtx }

    function add(kind) {
        root.addOpen = false
        if (kind === "text" || kind === "shape")
            root.mg.run("add_motion_graphic_layer", { kind: kind })
        else if (kind === "null")
            sceneCtx.run("add_null", ({}))
        else if (kind === "camera")
            sceneCtx.run("add_scene_camera", { preset: "static" })
        else if (kind === "media")
            pictureDialog.open()
    }

    FileDialog {
        id: pictureDialog
        title: qsTr("Add a picture to the graphic")
        nameFilters: [qsTr("Pictures (*.png *.jpg *.jpeg *.webp)")]
        onAccepted: root.mg.run("add_motion_graphic_layer", { kind: "image", path: selectedFile.toString() })
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.panelHeaderHeight
            Layout.leftMargin: Theme.spacingMd
            Layout.rightMargin: Theme.spacingSm
            ThemedLabel { Layout.fillWidth: true; tone: "default"; font.weight: Font.DemiBold; text: qsTr("Layers") }
            ThemedButton {
                objectName: "mgAddLayer"
                variant: "ghost"
                glyph: Theme.icons.plus
                text: qsTr("Add")
                enabled: root.mg.open
                tooltip: qsTr("Add a text, a shape, a null (an invisible parent) or the camera.")
                onClicked: root.addOpen = !root.addOpen
            }
        }
        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.panelBorder }

        // ----- the + Add menu (inline, not modal) -----
        Column {
            visible: root.addOpen
            Layout.fillWidth: true
            Layout.margins: Theme.spacingSm
            spacing: 2
            Repeater {
                model: [
                    { id: "text", label: qsTr("Text"), glyph: Theme.icons.type, tip: qsTr("A line of text you can type over on the picture."), ok: true },
                    { id: "shape", label: qsTr("Shape"), glyph: Theme.icons.square, tip: qsTr("A rectangle. Draw other shapes with the Pen tool."), ok: true },
                    { id: "null", label: qsTr("Null"), glyph: Theme.icons.crosshair, tip: qsTr("Draws nothing. Make layers follow it to move them together."), ok: true },
                    { id: "camera", label: qsTr("Camera"), glyph: Theme.icons.video, tip: sceneCtx.hasCamera ? qsTr("This graphic already has its camera.") : qsTr("A camera that does not move yet."), ok: !sceneCtx.hasCamera },
                    { id: "media", label: qsTr("Picture"), glyph: Theme.icons.image, tip: qsTr("A picture (PNG, JPEG or WebP) inside the graphic: the camera, masks and motion reach it like any layer. Videos go on the main timeline, under the graphic."), ok: true }
                ]
                delegate: ThemedButton {
                    required property var modelData
                    objectName: "mgAdd_" + modelData.id
                    width: parent.width
                    variant: "ghost"
                    glyph: modelData.glyph
                    text: modelData.label
                    enabled: modelData.ok
                    tooltip: modelData.tip
                    onClicked: root.add(modelData.id)
                }
            }
            Rectangle { width: parent.width; height: 1; color: Theme.panelBorder }
        }

        // ----- the list -----
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentHeight: listCol.height
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: listCol
                width: parent.width
                SceneLayersPanel {
                    visible: root.mg.open && sceneCtx.isScene
                    width: parent.width
                    ctx: sceneCtx
                }
                ThemedLabel {
                    objectName: "mgLayersEmpty"
                    visible: !root.mg.open
                    width: parent.width - 2 * Theme.spacingMd
                    x: Theme.spacingMd
                    topPadding: Theme.spacingMd
                    wrapMode: Text.WordWrap
                    text: qsTr("No graphic is open. Start a new one below, or double-click a motion graphic on the timeline to edit it.")
                }
                MgNewGraphicCard {
                    visible: !root.mg.open
                    width: parent.width - 2 * Theme.spacingMd
                    x: Theme.spacingMd
                }
            }
        }

        ThemedLabel {
            visible: root.mg.open
            Layout.fillWidth: true
            Layout.margins: Theme.spacingMd
            wrapMode: Text.WordWrap
            text: qsTr("Tip: drag a layer onto another to make it follow.")
        }
    }
}
