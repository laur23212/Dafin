import QtQuick
import Drift

// Dafin: the small phase map on the Phases card (docs/preproduction-pipeline.md, section 3.3):
// four dots and "Discovery › Previs › Production › Post", the first one marked as where a plan
// would start. Drawing only.
Row {
    id: root

    // The phase to mark: 0 Discovery … 3 Post.
    property int current: 0
    readonly property var names: [qsTr("Discovery"), qsTr("Previs"), qsTr("Production"), qsTr("Post")]

    spacing: Theme.spacingXs

    Repeater {
        model: 4
        Rectangle {
            required property int index
            anchors.verticalCenter: parent.verticalCenter
            width: 8
            height: 8
            radius: 4
            color: index === root.current ? "transparent" : Theme.panelMuted
            border.width: index === root.current ? 2 : 0
            border.color: Theme.primary
        }
    }

    ThemedLabel {
        leftPadding: Theme.spacingSm
        anchors.verticalCenter: parent.verticalCenter
        size: "sm"
        text: root.names.join(" \u203A ")
    }
}
