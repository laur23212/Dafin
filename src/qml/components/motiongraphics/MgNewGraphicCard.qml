pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: "+ New Motion Graphic" (docs/motion-graphics-workspace.md): pick a starter preset (the first one is
// chosen already), then only the length and the aspect ratio are asked (6 s, 16:9 by default). Not a
// dialog: it sits in the Layers panel's empty state, the Inspector's Presets tab and Media › Motion
// Graphics. With a graphic open (`replacing`), it starts a new one; the open one keeps its timeline until
// closed, so nothing is lost.
ColumnLayout {
    id: root
    objectName: "mgNewGraphicCard"

    readonly property var mg: EditorState.motionGraphics
    property bool replacing: false
    property string preset: mg.presets.length ? mg.presets[0].id : "title-zoom"
    property real duration: 6.0
    property string aspect: "16:9"

    signal created()

    spacing: Theme.spacingSm

    ThemedLabel { tone: "default"; font.weight: Font.DemiBold; text: root.replacing ? qsTr("Start another graphic") : qsTr("New Motion Graphic") }
    ThemedLabel { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("1. Pick a starting point") }
    Repeater {
        model: root.mg.presets
        delegate: Rectangle {
            required property var modelData
            objectName: "mgPreset_" + modelData.id
            Layout.fillWidth: true
            implicitHeight: pcol.implicitHeight + 12
            radius: Theme.radiusSm
            color: root.preset === modelData.id ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.16) : Theme.raisedBackground
            border.width: root.preset === modelData.id ? 1 : 0
            border.color: Theme.accent
            activeFocusOnTab: true
            Keys.onSpacePressed: root.preset = modelData.id
            Keys.onReturnPressed: root.preset = modelData.id
            Column {
                id: pcol
                x: 8; y: 6
                width: parent.width - 16
                ThemedLabel { tone: "default"; text: modelData.label }
                ThemedLabel { width: parent.width; wrapMode: Text.WordWrap; text: modelData.summary }
            }
            MouseArea { anchors.fill: parent; onClicked: root.preset = modelData.id }
        }
    }
    ThemedLabel { text: qsTr("2. Length: %1 s").arg(root.duration.toFixed(1)) }
    ThemedSlider {
        objectName: "mgNewDuration"
        Layout.fillWidth: true
        from: 1; to: 30; stepSize: 0.5
        value: root.duration
        defaultValue: 6
        label: qsTr("How long the graphic is. You can stretch its clip on the timeline later; the entrance and exit keep their speed.")
        onMoved: root.duration = value
    }
    ThemedLabel { text: qsTr("3. Shape") }
    Flow {
        Layout.fillWidth: true
        spacing: Theme.spacingSm
        Repeater {
            model: root.mg.aspects
            delegate: ThemedChip {
                required property var modelData
                text: modelData.label
                selected: root.aspect === modelData.id
                tooltip: qsTr("%1 × %2 px").arg(modelData.width).arg(modelData.height)
                onClicked: root.aspect = modelData.id
            }
        }
    }
    ThemedButton {
        objectName: "mgCreate"
        Layout.fillWidth: true
        variant: "primary"
        glyph: Theme.icons.plus
        text: qsTr("Create")
        onClicked: {
            if (root.mg.newGraphic(root.preset, root.duration, root.aspect, "").ok) {
                if (Workspaces.activeId !== "motion-graphics")
                    Workspaces.activeId = "motion-graphics"
                root.created()
            }
        }
    }
}
