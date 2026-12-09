pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: "Controls on the timeline", pinned at the bottom of the Motion Graphics inspector. The pinned
// properties in order; only these appear in the inspector of the graphic's clips on the main timeline.
// "Pin a property" lists everything that can be pinned (text, colors, fonts, sizes, the value a move ends
// on, Speed). Each pin is one undo step of the workspace and the MCP tool pin_property.
Rectangle {
    id: root
    objectName: "mgControlsBox"

    readonly property var mg: EditorState.motionGraphics
    property bool picking: false

    implicitHeight: col.implicitHeight + 2 * Theme.spacingMd
    color: Theme.raisedBackground
    border.width: 1
    border.color: Theme.panelBorder
    radius: Theme.radiusMd

    ColumnLayout {
        id: col
        anchors.fill: parent
        anchors.margins: Theme.spacingMd
        spacing: Theme.spacingSm

        RowLayout {
            Layout.fillWidth: true
            ThemedLabel { Layout.fillWidth: true; tone: "default"; font.weight: Font.DemiBold; text: qsTr("Controls on the timeline") }
            ThemedButton {
                objectName: "mgPinButton"
                variant: "ghost"
                glyph: Theme.icons.plus
                text: qsTr("Pin")
                enabled: root.mg.open
                tooltip: qsTr("Choose a property to show on the main timeline.")
                onClicked: root.picking = !root.picking
            }
        }
        Repeater {
            model: root.mg.controls
            delegate: RowLayout {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                ThemedLabel { text: "●"; color: Theme.accent }
                ThemedLabel { Layout.fillWidth: true; tone: "default"; elide: Text.ElideRight; text: modelData.label }
                IconButton {
                    glyph: Theme.icons.chevronUp
                    visible: index > 0
                    tooltip: qsTr("Move up")
                    onClicked: root.mg.editControl(modelData.path, "", index - 1)
                }
                IconButton {
                    glyph: Theme.icons.x
                    tooltip: qsTr("Unpin. The value stays as it is.")
                    onClicked: root.mg.unpin(modelData.path)
                }
            }
        }
        ThemedLabel {
            visible: root.mg.controls.length === 0
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: qsTr("Nothing pinned yet. Pin the things people should change on the timeline, like the title text or the accent color.")
        }
        // ----- the pin list (inline) -----
        Column {
            visible: root.picking
            Layout.fillWidth: true
            spacing: 2
            Repeater {
                model: root.mg.pinnable.filter(p => !p.pinned)
                delegate: ThemedButton {
                    required property var modelData
                    width: parent.width
                    variant: "ghost"
                    text: modelData.label
                    tooltip: qsTr("Pin “%1”").arg(modelData.label)
                    onClicked: { root.mg.pin(modelData.path, ""); root.picking = false }
                }
            }
        }
        ThemedLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            font.italic: true
            text: qsTr("Only these appear on the main timeline.")
        }
    }
}
