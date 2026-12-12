import QtQuick
import Drift

// Dafin: the strip above the picture with the VR view buttons, Merged (one normal picture) and
// Both eyes (each eye's view side by side). It is there only while VR is on screen: a VR project,
// or a VR video wrapped as a 360° / 180° sky under the playhead (the same test the Pilot HUD uses,
// `pilotState.vr`). It sets the preview's stereo check (EditorState.preview.stereoPreview: 0
// merged, 3 both eyes), the property the Pilot HUD's "VR" menu also sets, so the two always agree.
// The preview only; the export is never affected.
Item {
    id: root

    // False in fullscreen, which gives the whole panel to the picture.
    property bool allowed: true
    // Whether a VR picture is on screen.
    property bool vrActive: false
    readonly property bool shown: allowed && vrActive
    readonly property int eyeView: EditorState.preview.stereoPreview

    height: shown ? Theme.controlHeightSm + Theme.spacingMd * 2 : 0
    visible: height > 0

    function refresh() {
        root.vrActive = !!EditorState.preview.pilotState.vr
    }
    Component.onCompleted: refresh()

    // The playhead moving, an edit or undo, and the pilot all end in one of these two.
    Connections {
        target: EditorState.preview
        function onView360Changed() { root.refresh() }
        function onPilotChanged() { root.refresh() }
    }

    // Without VR the check shows two copies of the same view and has no control to switch it off.
    onVrActiveChanged: {
        if (!vrActive && EditorState.preview.stereoPreview !== 0)
            EditorState.preview.stereoPreview = 0
    }

    Row {
        anchors.centerIn: parent
        spacing: Theme.spacingMd

        ThemedLabel {
            anchors.verticalCenter: parent.verticalCenter
            size: "sm"
            text: qsTr("VR view")
        }
        ThemedChip {
            objectName: "vrMergedButton"
            variant: "outline"
            selected: root.eyeView === 0
            text: qsTr("Merged")
            tooltip: qsTr("One normal picture, as a flat 360° player shows VR video")
            onClicked: EditorState.preview.stereoPreview = 0
        }
        ThemedChip {
            objectName: "vrBothEyesButton"
            variant: "outline"
            selected: root.eyeView === 3
            text: qsTr("Both eyes")
            tooltip: qsTr("Each eye's view next to the other, as a headset's two screens show it")
            onClicked: EditorState.preview.stereoPreview = 3
        }
    }
}
