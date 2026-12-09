pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: the first-run tips of the Motion Graphics workspace: four steps in order, each saying where to
// click. Shown until "Got it" (remembered per user); never in the way of the work.
Rectangle {
    id: root

    implicitHeight: 40
    color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.08)
    objectName: "mgTipStrip"

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.spacingMd
        anchors.rightMargin: Theme.spacingMd
        spacing: Theme.spacingLg

        Repeater {
            model: [
                { n: 1, title: qsTr("Add camera move"), how: qsTr("Camera tab: pick Zoom in or Dolly in.") },
                { n: 2, title: qsTr("Add motion"), how: qsTr("Motion tab: Wiggle, Loop or Link a property.") },
                { n: 3, title: qsTr("Pin controls"), how: qsTr("Pin what others may change, like the title text.") },
                { n: 4, title: qsTr("Save to Media"), how: qsTr("Then drag it from Media onto your timeline.") }
            ]
            delegate: RowLayout {
                required property var modelData
                spacing: Theme.spacingSm
                Rectangle {
                    Layout.preferredWidth: 20
                    Layout.preferredHeight: 20
                    radius: 10
                    color: Theme.accent
                    ThemedLabel { anchors.centerIn: parent; color: Theme.accentForeground; text: modelData.n }
                }
                ColumnLayout {
                    spacing: 0
                    ThemedLabel { tone: "default"; font.weight: Font.DemiBold; text: modelData.title }
                    ThemedLabel { text: modelData.how }
                }
            }
        }
        Item { Layout.fillWidth: true }
        ThemedButton {
            variant: "ghost"
            text: qsTr("Got it")
            tooltip: qsTr("Hide these tips. They will not come back.")
            onClicked: EditorState.motionGraphics.dismissTips()
        }
    }
}
