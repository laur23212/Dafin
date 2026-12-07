import QtQuick
import QtQuick.Controls.Basic
import Drift

// The bell's contents, shared by the desktop popup and the phone sheet: an available
// app update pinned on top, then every toast this session, newest first.
Item {
    id: root

    property real horizontalPadding: Theme.spacingLg
    property real rowHeight: Theme.controlHeight + Theme.spacingXl
    // The phone sheet titles itself, so only its Clear button is wanted.
    property bool showTitle: true

    signal updateRequested()
    // An entry's button ran; the host closes.
    signal actionTaken()

    // Phone updates come from the store, so the row only exists on desktop.
    readonly property bool showUpdate: Updates.updateAvailable && Qt.platform.os !== "android"

    function _accent(severity) {
        switch (severity) {
        case "error": return Theme.c.notificationList.accentError
        case "warning": return Theme.c.notificationList.accentWarning
        case "success": return Theme.c.notificationList.accentSuccess
        default: return Theme.c.notificationList.accent
        }
    }

    function _glyph(severity) {
        switch (severity) {
        case "error": return Theme.icons.error
        case "warning": return Theme.icons.warning
        case "success": return Theme.icons.success
        default: return Theme.icons.info
        }
    }

    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: root.showTitle || Toasts.history.count > 0 ? Theme.controlHeight + Theme.spacingMd : 0

        Text {
            visible: root.showTitle
            anchors.left: parent.left
            anchors.leftMargin: root.horizontalPadding
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Notifications")
            color: Theme.c.notificationList.foreground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            font.weight: Font.Medium
        }

        ThemedButton {
            anchors.right: parent.right
            anchors.rightMargin: root.horizontalPadding - Theme.spacingSm
            anchors.verticalCenter: parent.verticalCenter
            visible: Toasts.history.count > 0
            variant: "ghost"
            text: qsTr("Clear")
            onClicked: Toasts.clearHistory()
        }
    }

    NotificationUpdateRow {
        id: updateRow
        showUpdate: root.showUpdate
        rowHeight: root.rowHeight
        horizontalPadding: root.horizontalPadding
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        onUpdateRequested: root.updateRequested()
    }

    // Dafin local AI: a newer AI model for this PC, kept here until it is installed or skipped.
    Rectangle {
        id: aiUpdateRow
        readonly property var update: LocalAi.pendingUpdate
        readonly property bool shown: !!aiUpdateRow.update.id
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: updateRow.bottom
        height: shown ? aiColumn.implicitHeight + Theme.spacingMd * 2 : 0
        visible: shown
        color: "transparent"
        Column {
            id: aiColumn
            x: root.horizontalPadding
            y: Theme.spacingMd
            width: parent.width - root.horizontalPadding * 2
            spacing: Theme.spacingXs
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("AI model update: %1").arg(aiUpdateRow.update.name || "")
                color: Theme.c.notificationList.foreground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.Medium
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("Newer than %1, same size class · %2 GB · %3")
                      .arg(aiUpdateRow.update.fromName || "")
                      .arg(((aiUpdateRow.update.sizeBytes || 0) / 1073741824).toFixed(1))
                      .arg(aiUpdateRow.update.fitText || "")
                color: Theme.mutedForeground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }
            Row {
                spacing: Theme.spacingSm
                ThemedButton {
                    variant: "primary"
                    text: qsTr("Update…")
                    onClicked: {
                        LocalAi.applyUpdate()
                        root.actionTaken()
                    }
                }
                ThemedButton {
                    variant: "ghost"
                    text: qsTr("Not now")
                    onClicked: LocalAi.dismissUpdate()
                }
                ThemedButton {
                    variant: "ghost"
                    text: qsTr("Skip this version")
                    onClicked: LocalAi.skipUpdate()
                }
            }
        }
    }

    ThemedLabel {
        anchors.top: aiUpdateRow.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.WordWrap
        visible: Toasts.history.count === 0 && !aiUpdateRow.shown
        text: qsTr("No notifications yet.")
    }

    ListView {
        id: list
        anchors.top: aiUpdateRow.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        model: Toasts.history
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: AppScrollBar { }

        delegate: NotificationHistoryRow {
            host: root
        }
    }
}
