import QtQuick
import Drift
import QtQuick.Window

// Every toast this session, plus an available update pinned on top. The update check
// is silent, so the dot here is its whole notification.
Item {
    id: bellButton
    implicitWidth: bellBtn.implicitWidth + (updatePill.visible ? updatePill.implicitWidth + Theme.spacingSm : 0)
    implicitHeight: bellBtn.implicitHeight
    width: implicitWidth
    height: implicitHeight
    anchors.verticalCenter: parent.verticalCenter

    readonly property bool updatePending: Updates.updateAvailable && Qt.platform.os !== "android"
    readonly property string updatePhase: Updates.phase

    // Dafin: the update in the top bar, beside the bell, whenever there is one to act on — not
    // only behind the bell. Ready: restarts into it. Failed: retries. Downloading: shows progress
    // and opens Downloads. Available: opens the update dialog.
    ThemedButton {
        id: updatePill
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        visible: bellButton.updatePending
                 && (Updates.canInstall || bellButton.updatePhase === "ready" || bellButton.updatePhase === "failed")
        variant: bellButton.updatePhase === "ready" || bellButton.updatePhase === "available" ? "primary" : "secondary"
        glyph: bellButton.updatePhase === "failed" ? Theme.icons.warning
               : bellButton.updatePhase === "ready" ? Theme.icons.refresh
               : Theme.icons.download
        text: {
            switch (bellButton.updatePhase) {
            case "downloading":
                return Updates.progress > 0 ? qsTr("Updating %1%").arg(Math.round(Updates.progress * 100))
                                            : qsTr("Updating…")
            case "preparing": return qsTr("Updating…")
            case "ready": return qsTr("Restart to update")
            case "failed": return qsTr("Update failed · Retry")
            default: return qsTr("Update")
            }
        }
        tooltip: {
            switch (bellButton.updatePhase) {
            case "downloading":
            case "preparing": return qsTr("Downloading Dafin %1. Click to see the download.").arg(Updates.latestVersion)
            case "ready": return qsTr("Dafin %1 is downloaded. Click to restart and update now (you can save first).").arg(Updates.latestVersion)
            case "failed": return Updates.error
            default: return qsTr("Dafin %1 is available").arg(Updates.latestVersion)
            }
        }
        onClicked: {
            switch (bellButton.updatePhase) {
            case "ready": Updates.requestQuit(); break
            case "failed": Updates.retryUpdate(); break
            case "downloading":
            case "preparing": ShellBridge.main.openMarketplace("downloads"); break
            default: ShellBridge.main.openUpdateDialog()
            }
        }
    }

    IconButton {
        id: bellBtn
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: implicitWidth
        glyph: Theme.icons.bell
        variant: "ghost"
        active: notificationsPopup.opened
        tooltip: Downloads.activeCount > 0
                 ? qsTr("Notifications — %n download(s) running", "", Downloads.activeCount)
                 : bellButton.updatePending
                   ? qsTr("Notifications — Dafin %1 is available").arg(Updates.latestVersion)
                   : qsTr("Notifications")
        onClicked: notificationsPopup.opened ? notificationsPopup.close()
                                             : notificationsPopup.open()
    }

    Rectangle {
        visible: Toasts.unreadCount > 0
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.spacingXs
        width: Math.max(Theme.spacingXl, unreadCount.implicitWidth + Theme.spacingSm)
        height: Theme.spacingXl
        radius: Theme.c.editorHeaderNotificationsButton.badgeRadius
        color: Theme.c.editorHeaderNotificationsButton.badge

        Text {
            id: unreadCount
            anchors.centerIn: parent
            text: Toasts.unreadCount > 99 ? "99+" : String(Toasts.unreadCount)
            color: Theme.c.editorHeaderNotificationsButton.badgeForeground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }

    Rectangle {
        visible: bellButton.updatePending && Toasts.unreadCount === 0
        width: 8
        height: 8
        radius: Theme.c.editorHeaderNotificationsButton.badgeRadius
        color: Theme.c.editorHeaderNotificationsButton.dot
        border.width: Theme.c.editorHeaderNotificationsButton.dotBorderWidth
        border.color: Theme.c.editorHeaderNotificationsButton.dotBorder
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 3
    }

    NotificationsPopup {
        id: notificationsPopup
        x: parent.width - width
        y: parent.height + Theme.spacingMd
        onUpdateRequested: ShellBridge.main.openUpdateDialog()
    }

    Connections {
        target: Toasts
        function onHistoryRequested() {
            if (bellButton.visible)
                notificationsPopup.open()
        }
    }
}
