import QtQuick
import QtQuick.Controls.Basic
import Drift

// The app-level Settings menu: the infrequent project tools, help, and the full Settings dialog.
// None of it needs a project, so the editor header and the start screen both offer it; each wires
// the signals to its own window.
ThemedContextMenu {
    id: root
    implicitWidth: 248

    // Multicam acts on the open timeline; the start screen has none.
    property bool projectTools: true

    signal multicamRequested()
    signal moreSettingsRequested()
    signal helpRequested()
    // Dafin: only offered where this copy can update itself (an installed one).
    signal updatesRequested()

    // Infrequent tools. They were icon-only header buttons of their own,
    // unlabelled and easy to hit by accident next to Export.
    ThemedMenuItem {
        visible: root.projectTools
        text: qsTr("Multicam")
        icon.name: Theme.icons.shuffle
        onTriggered: root.multicamRequested()
    }

    ThemedMenuItem {
        text: qsTr("Help…")
        icon.name: Theme.icons.help
        onTriggered: root.helpRequested()
    }

    // Dafin: logs + GPU info + version in one zip, and its folder opened, to attach to a bug report.
    ThemedMenuItem {
        text: qsTr("Export diagnostics")
        icon.name: Theme.icons.package
        onTriggered: EditorState.exportDiagnostics()
    }

    // Dafin: a downloaded update is one click from here too, not only behind the bell.
    ThemedMenuItem {
        visible: Updates.phase === "ready" || Updates.phase === "failed"
        height: visible ? implicitHeight : 0
        text: Updates.phase === "failed" ? qsTr("Retry update to Dafin %1").arg(Updates.latestVersion)
                                         : qsTr("Restart and update now (Dafin %1)").arg(Updates.latestVersion)
        icon.name: Updates.phase === "failed" ? Theme.icons.warning : Theme.icons.download
        onTriggered: Updates.phase === "failed" ? Updates.retryUpdate() : Updates.requestQuit()
    }

    ThemedMenuItem {
        visible: Updates.canCheck
        height: visible ? implicitHeight : 0
        text: qsTr("Check for updates…")
        icon.name: Theme.icons.refresh
        onTriggered: root.updatesRequested()
    }

    ThemedMenuSeparator { }

    ThemedMenuItem {
        text: qsTr("Settings…")
        icon.name: Theme.icons.sliders
        onTriggered: root.moreSettingsRequested()
    }
}
