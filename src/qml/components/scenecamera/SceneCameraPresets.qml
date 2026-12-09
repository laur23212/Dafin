import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: the five camera moves as tiles — Static, Zoom in, Dolly in, Pan right, Handheld — each with
// the one thing a beginner needs to know about it ("no parallax" / "parallax changes"). Hovering a tile
// only previews it (the toolbar draws where the picture would end up); clicking it applies it as one undo
// step. `adding` makes the click add the camera first.
Item {
    id: root

    required property SceneContext ctx
    // True: the title has no camera yet and a click adds it ("Add Camera").
    property bool adding: false
    property real intensity: 1.0
    property string hovered: ""
    property string current: ""
    signal applied(string preset)

    implicitHeight: col.implicitHeight
    implicitWidth: 260

    // The preview draws a ghost of the hovered move (PreviewController.sceneHoverPreset).
    onHoveredChanged: {
        EditorState.preview.sceneHoverIntensity = root.intensity
        EditorState.preview.sceneHoverPreset = root.hovered
    }
    Component.onDestruction: EditorState.preview.sceneHoverPreset = ""

    readonly property var infos: ctx.ask("presetInfos", ({})) || []

    function apply(id) {
        const args = { preset: id, intensity: root.intensity, start: 0, duration: Math.max(0.1, ctx.duration > 0 ? Math.min(2, ctx.duration) : 2) }
        if (ctx.run(root.adding ? "add_scene_camera" : "apply_camera_preset", args)) {
            root.current = id
            root.applied(id)
        }
    }

    Column {
        id: col
        width: parent.width
        spacing: Theme.spacingSm

        ThemedLabel {
            width: parent.width
            wrapMode: Text.WordWrap
            text: root.adding ? qsTr("Pick how the camera moves. You can change it any time.") : qsTr("How the camera moves")
        }

        Flow {
            width: parent.width
            spacing: Theme.spacingSm

            Repeater {
                model: root.infos
                delegate: Rectangle {
                    id: tile
                    required property var modelData
                    objectName: "tile-" + modelData.id
                    readonly property bool active: root.current === modelData.id
                    width: (col.width - Theme.spacingSm) / 2
                    height: 52
                    radius: Theme.radiusSm
                    color: tileArea.containsMouse ? Theme.popoverHover : Theme.panelSecondaryBg
                    border.width: active ? 2 : 1
                    border.color: active ? Theme.accent : Theme.panelBorder
                    activeFocusOnTab: true
                    Keys.onReturnPressed: root.apply(modelData.id)
                    Keys.onSpacePressed: root.apply(modelData.id)
                    onActiveFocusChanged: root.hovered = activeFocus ? modelData.id : (root.hovered === modelData.id ? "" : root.hovered)

                    Column {
                        anchors.centerIn: parent
                        width: parent.width - 12
                        ThemedLabel { width: parent.width; text: tile.modelData.label.replace(/ \(.*\)$/, ""); tone: "default"; horizontalAlignment: Text.AlignHCenter }
                        ThemedLabel { width: parent.width; size: "xs"; text: tile.modelData.parallaxLabel; horizontalAlignment: Text.AlignHCenter
                            color: tile.modelData.parallax ? Theme.accentOnPanel : Theme.mutedForeground }
                    }
                    MouseArea {
                        id: tileArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onEntered: root.hovered = tile.modelData.id
                        onExited: if (root.hovered === tile.modelData.id) root.hovered = ""
                        onClicked: root.apply(tile.modelData.id)
                    }
                    ThemedToolTip {
                        visible: tileArea.containsMouse
                        text: tile.modelData.summary
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: tile.modelData.label
                }
            }
        }

        SceneField {
            width: parent.width
            label: qsTr("Intensity")
            tooltip: qsTr("How big the move is. 1 is normal; 2 is twice as far; 0.5 is gentle.")
            value: root.intensity
            from: 0.1
            to: 3
            step: 0.1
            decimals: 1
            onEdited: v => root.intensity = v
        }

        ThemedLabel {
            width: parent.width
            wrapMode: Text.WordWrap
            visible: root.hovered !== ""
            text: {
                const p = ctx.ask("presetPreview", { preset: root.hovered, start: 0, duration: Math.min(2, ctx.duration || 2), intensity: root.intensity })
                if (!p || !p.ok)
                    return (p && p.error) || ""
                let s = p.summary
                for (const w of p.warnings || [])
                    s += "\n⚠ " + w
                return s
            }
        }
    }
}
