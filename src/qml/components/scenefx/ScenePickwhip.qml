pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: the pick whip (docs/scene-fx-ui.md). "Link to..." opens this list of every property the chosen one
// could follow. A property that would make a loop (A follows B follows A) or follow itself is greyed out with
// the reason as the tooltip, so nobody has to guess why a link was refused. Picking one is add_scene_link
// with strength 1 and shift 0; the Motion section then shows its sliders.
Popup {
    id: root

    required property var ctx
    property string target: ""
    readonly property var candidates: target === "" ? [] : (ctx.ask("pickwhipTargets", { target: target }) || [])

    padding: Theme.spacingSm
    width: 300
    height: Math.min(360, list.contentHeight + 2 * padding + head.height + 8)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    background: Rectangle {
        radius: Theme.radiusSm
        color: Theme.panelSecondaryBg
        border.color: Theme.panelBorder
    }

    Column {
        anchors.fill: parent
        spacing: 4
        ThemedLabel {
            id: head
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("Pick the property that %1 should follow.").arg(root.target)
        }
        ListView {
            id: list
            objectName: "pickwhipList"
            width: parent.width
            height: parent.height - head.height - 4
            clip: true
            model: root.candidates
            delegate: ThemedButton {
                id: item
                required property var modelData
                width: ListView.view.width
                variant: "ghost"
                enabled: modelData.ok === true
                text: modelData.label + "  (" + modelData.path + ")"
                tooltip: modelData.ok ? qsTr("%1 will copy this property. You can change how strongly in the Motion section.").arg(root.target)
                                       : modelData.reason
                onClicked: {
                    if (root.ctx.run("add_scene_link", { target: root.target, source: item.modelData.path }) && root.ctx.lastInfo.id)
                        root.ctx.motionId = root.ctx.lastInfo.id
                    root.close()
                }
            }
        }
    }
}
