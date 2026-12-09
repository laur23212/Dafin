pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: the one Inspector of the Motion Graphics workspace: Style | Motion | Camera | Presets, showing only
// what the selection needs, with "Controls on the timeline" pinned at the bottom. It hosts the panels the
// Scene Title camera, mask, motion and shape work already made (they edit the workspace's graphic, which
// is an ordinary Scene clip): Style = texts, settings and shapes (SceneInspector) and masks
// (SceneMaskPanel); Motion = wiggle / loop / link (SceneMotionPanel; its "More" only in Pro); Camera =
// MgCameraQuick (+ depth in Pro); Presets = start again from a starter preset.
Rectangle {
    id: root
    objectName: "mgInspector"

    readonly property var mg: EditorState.motionGraphics
    readonly property bool pro: mg.mode === "pro"
    property string tab: "style"

    implicitWidth: 340
    color: Theme.panelBackground

    SceneContext { id: ctx }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Row {
            Layout.fillWidth: true
            Layout.margins: Theme.spacingSm
            spacing: 0
            Repeater {
                model: [{ id: "style", label: qsTr("Style") }, { id: "motion", label: qsTr("Motion") },
                        { id: "camera", label: qsTr("Camera") }, { id: "presets", label: qsTr("Presets") }]
                delegate: ThemedToggleButton {
                    required property var modelData
                    objectName: "mgInspectorTab_" + modelData.id
                    text: modelData.label
                    checked: root.tab === modelData.id
                    onClicked: root.tab = modelData.id
                }
            }
        }
        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.panelBorder }

        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentHeight: body.height + Theme.spacingLg
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: body
                x: Theme.spacingMd
                y: Theme.spacingMd
                width: parent.width - 2 * Theme.spacingMd
                spacing: Theme.spacingMd

                ThemedLabel {
                    visible: !root.mg.open
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: qsTr("Open or start a graphic to see its settings here.")
                }
                // Style
                Loader {
                    active: root.mg.open && root.tab === "style"
                    visible: active
                    width: parent.width
                    sourceComponent: Column {
                        spacing: Theme.spacingMd
                        SceneInspector { width: parent.width }
                        SceneMaskPanel { width: parent.width; ctx: ctx }
                    }
                }
                // Motion
                Loader {
                    active: root.mg.open && root.tab === "motion"
                    visible: active
                    width: parent.width
                    sourceComponent: SceneMotionPanel { ctx: ctx; allowAdvanced: root.pro }
                }
                // Camera
                Loader {
                    active: root.mg.open && root.tab === "camera"
                    visible: active
                    width: parent.width
                    sourceComponent: Column {
                        spacing: Theme.spacingMd
                        MgCameraQuick { width: parent.width; ctx: ctx }
                        SceneDepthPanel { visible: root.pro; width: parent.width; ctx: ctx }
                    }
                }
                // Presets
                Loader {
                    active: root.tab === "presets"
                    visible: active
                    width: parent.width
                    sourceComponent: MgNewGraphicCard { replacing: root.mg.open }
                }
            }
        }

        MgControlsBox {
            Layout.fillWidth: true
            Layout.margins: Theme.spacingSm
            visible: root.mg.open
        }
    }
}
