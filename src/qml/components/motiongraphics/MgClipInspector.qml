pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: the inspector of a motion graphic's clip on the main timeline (docs/motion-graphics-workspace.md):
// only the controls pinned in the workspace (the scene's params, edited the usual way, one undo step each)
// and "Edit in Motion Graphics". Double-clicking the clip does the same. Changes made there apply to this
// clip only, unless Save updates the asset.
ColumnLayout {
    id: root
    objectName: "mgClipInspector"

    readonly property var mg: EditorState.motionGraphics
    readonly property int track: EditorState.selectedTrack
    readonly property int clip: EditorState.selectedClip

    spacing: Theme.spacingMd

    RowLayout {
        Layout.fillWidth: true
        Rectangle {
            Layout.preferredWidth: 26
            Layout.preferredHeight: 18
            radius: 4
            color: Theme.accent
            ThemedLabel { anchors.centerIn: parent; color: Theme.accentForeground; font.weight: Font.Bold; text: "MG" }
        }
        ThemedLabel {
            Layout.fillWidth: true
            tone: "default"
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            text: (EditorState.clipAt(root.track, root.clip) || {}).name || qsTr("Motion graphic")
        }
    }
    SceneInspector {
        Layout.fillWidth: true
        paramsOnly: true
    }
    ThemedLabel {
        visible: EditorState.sceneParams(root.track, root.clip).length === 0
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("This graphic has no controls on the timeline. Open it in Motion Graphics and pin the ones you want here.")
    }
    ThemedButton {
        objectName: "mgEditInWorkspace"
        Layout.fillWidth: true
        variant: "primary"
        glyph: Theme.icons.pencil
        text: qsTr("Edit in Motion Graphics")
        tooltip: qsTr("Opens this graphic in the Motion Graphics workspace. Changes go into this clip only, unless you save them to Media. Double-clicking the clip does the same.")
        onClicked: {
            if (root.mg.openClip(root.track, root.clip).ok && Workspaces.activeId !== "motion-graphics")
                Workspaces.activeId = "motion-graphics"
        }
    }
    ThemedLabel {
        visible: root.mg.mode !== "pro"
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("Position, size and blending of the whole graphic are in Pro mode (the switch in the Motion Graphics top bar).")
    }
    ThemedLabel {
        visible: root.mg.lastError !== ""
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Theme.destructive
        text: root.mg.lastError
    }
}
