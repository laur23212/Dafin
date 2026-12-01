import QtQuick
import Drift

// The update pinned on top of the bell list. Dafin: every update state has its own text and the
// button does that state's job right here (Restart and update now, Retry); the rest of the row
// still opens the update dialog with the release notes.
Rectangle {
    property bool showUpdate
    property real rowHeight
    property real horizontalPadding
    signal updateRequested()
    id: updateRow
    visible: showUpdate
    height: visible ? rowHeight + Theme.spacingSm : 0
    color: updateArea.containsMouse ? Qt.darker(Theme.c.notificationUpdateRow.background, 1.08)
                                    : Theme.c.notificationUpdateRow.background

    readonly property string phase: Updates.phase
    readonly property bool busy: phase === "downloading" || phase === "preparing"

    // The whole row opens the dialog, not just its button.
    MouseArea {
        id: updateArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: updateRequested()
    }

    IconGlyph {
        id: updateIcon
        anchors.left: parent.left
        anchors.leftMargin: horizontalPadding
        anchors.verticalCenter: parent.verticalCenter
        glyph: updateRow.phase === "failed" ? Theme.icons.warning
             : updateRow.phase === "ready" ? Theme.icons.refresh
             : Theme.icons.download
        iconSize: Theme.iconSizeBase
        iconColor: Theme.c.notificationUpdateRow.icon
    }

    Text {
        anchors.left: updateIcon.right
        anchors.leftMargin: Theme.spacingMd
        anchors.right: updateButton.visible ? updateButton.left : parent.right
        anchors.rightMargin: updateButton.visible ? Theme.spacingMd : horizontalPadding
        anchors.verticalCenter: parent.verticalCenter
        text: {
            switch (updateRow.phase) {
            case "downloading":
                return Updates.progress > 0
                        ? qsTr("Downloading Dafin %1… %2%").arg(Updates.latestVersion).arg(Math.round(Updates.progress * 100))
                        : qsTr("Downloading Dafin %1…").arg(Updates.latestVersion)
            case "preparing":
                return qsTr("Preparing Dafin %1…").arg(Updates.latestVersion)
            case "ready":
                return Updates.installScheduled
                        ? qsTr("Dafin %1 is ready · installs when you close Dafin").arg(Updates.latestVersion)
                        : qsTr("Dafin %1 is ready to install").arg(Updates.latestVersion)
            case "failed":
                return Updates.error.length > 0 ? Updates.error
                                                 : qsTr("The update to Dafin %1 failed").arg(Updates.latestVersion)
            default:
                return qsTr("Dafin %1 is available").arg(Updates.latestVersion)
            }
        }
        color: Theme.c.notificationUpdateRow.foreground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeSm
        font.weight: Font.Medium
        elide: Text.ElideRight
    }

    ThemedButton {
        id: updateButton
        anchors.right: parent.right
        anchors.rightMargin: horizontalPadding
        anchors.verticalCenter: parent.verticalCenter
        visible: !updateRow.busy
        variant: "primary"
        text: updateRow.phase === "ready" ? qsTr("Restart and update now")
              : updateRow.phase === "failed" ? qsTr("Retry")
              : qsTr("Update")
        tooltip: updateRow.phase === "ready" ? qsTr("Closes Dafin (you can save first), installs the update and opens Dafin again")
                 : updateRow.phase === "failed" ? qsTr("Try the update again")
                 : qsTr("Shows what's new and downloads the update")
        onClicked: {
            if (updateRow.phase === "ready")
                Updates.requestQuit()
            else if (updateRow.phase === "failed")
                Updates.retryUpdate()
            else
                updateRequested()
        }
    }

    // Download progress along the row's bottom edge.
    ThemedProgressBar {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        barHeight: 3
        visible: updateRow.busy
        indeterminate: updateRow.phase === "preparing" || Updates.progress <= 0
        value: Updates.progress
    }
}
