import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: saves the picture shown in the preview at the playhead as a PNG at the project's full
// resolution (Pictures/Dafin Screenshots). Only the picture, none of the editing overlays. Opens the
// Snapshot window first unless the choice was remembered (Settings > Screenshot).
// Feedback: while the picture is being made the button pulses and says "Saving…"; when it is done the
// camera turns into a green check (or a red warning if it failed) for two seconds and the tooltip says
// where the file went. The preview also flashes white at the click (PreviewPanel.qml).
IconButton {
    id: root

    // "" = idle, "saving", "done", "failed"
    property string phase: ""
    property string savedPath: ""

    buttonSize: Theme.previewTransportButtonSize
    iconSize: Theme.previewTransportIconSize
    Layout.alignment: Qt.AlignVCenter
    glyph: phase === "done" ? Theme.icons.success
         : phase === "failed" ? Theme.icons.error
         : Theme.icons.image
    variant: "text"
    active: phase === "saving" || phase === "done"
    tooltip: phase === "saving" ? qsTr("Saving the screenshot…")
           : phase === "done" ? qsTr("Screenshot saved: %1").arg(root.savedPath)
           : phase === "failed" ? qsTr("The screenshot could not be saved")
           : qsTr("Save a screenshot of the preview (full resolution)")
    onClicked: snapshotDialog.request()

    // Dafin: format / folder / thumbnail, asked unless "Remember my choice" was ticked.
    SnapshotDialog { id: snapshotDialog }

    Timer {
        id: resetTimer
        interval: 2200
        onTriggered: root.phase = ""
    }

    Connections {
        target: EditorState
        function onPreviewScreenshotStarted() {
            resetTimer.stop()
            root.savedPath = ""
            root.phase = "saving"
        }
        function onPreviewScreenshotFinished(ok, path) {
            root.savedPath = ok ? (Qt.platform.os === "windows" ? path.replace(/\//g, "\\") : path) : ""
            root.phase = ok ? "done" : "failed"
            resetTimer.restart()
        }
    }

    // A ring that grows out of the button and fades: at the click, and again when it is done.
    Rectangle {
        id: ring
        anchors.centerIn: parent
        width: root.width
        height: width
        radius: width / 2
        color: "transparent"
        border.width: 2
        border.color: root.phase === "failed" ? Theme.destructive : Theme.constructive
        opacity: 0
        scale: 1
        z: -1
        visible: opacity > 0
    }
    ParallelAnimation {
        id: ringPulse
        NumberAnimation { target: ring; property: "scale"; from: 0.8; to: 1.7; duration: 600
                          easing.type: Easing.OutCubic }
        NumberAnimation { target: ring; property: "opacity"; from: 0.9; to: 0; duration: 600 }
    }
    onPhaseChanged: if (phase !== "") ringPulse.restart()

    // While saving, the button breathes.
    SequentialAnimation on opacity {
        running: root.phase === "saving"
        loops: Animation.Infinite
        onRunningChanged: if (!running) root.opacity = 1
        NumberAnimation { to: 0.45; duration: 350 }
        NumberAnimation { to: 1.0; duration: 350 }
    }
}
