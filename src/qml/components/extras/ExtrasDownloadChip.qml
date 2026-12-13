import QtQuick
import Drift

// The addon install queue, in a corner of the editor while the Extras window is out of sight.
// The label wraps, so it is never cut off. Click to open Extras; the cross hides the card until
// the queue is empty.
Rectangle {
    id: root

    required property bool extrasShown
    signal openRequested()

    property bool dismissed: false
    property var seen: ({})
    property int batchTotal: 0
    property string progressId: ""
    property real progressFraction: 0

    readonly property var queueIds: Addons.queue.ids || []
    readonly property string currentId: queueIds.length > 0 ? queueIds[0] : ""
    readonly property var currentRow: currentId.length > 0 ? Addons.entry(currentId) : ({})
    readonly property int doneCount: Math.max(0, batchTotal - queueIds.length)
    readonly property real currentFraction: progressId === currentId ? progressFraction : 0

    function syncQueue() {
        const ids = Addons.queue.ids || []
        if (ids.length === 0) {
            root.seen = {}
            root.batchTotal = 0
            root.progressId = ""
            root.dismissed = false
            return
        }
        const next = Object.assign({}, root.seen)
        let fresh = 0
        for (const id of ids) {
            if (!next[id]) {
                next[id] = true
                ++fresh
            }
        }
        root.seen = next
        root.batchTotal += fresh
    }

    Component.onCompleted: root.syncQueue()

    Connections {
        target: Addons
        function onQueueChanged() { root.syncQueue() }
        function onProgressChanged(id, fraction, phase) {
            if (id !== root.currentId)
                return
            root.progressId = id
            root.progressFraction = fraction
        }
    }

    visible: queueIds.length > 0 && !extrasShown && !dismissed
    width: 320
    height: column.implicitHeight + Theme.spacingLg * 2
    radius: Theme.radiusMd
    color: Theme.c.extrasStore.barBackground
    border.width: Theme.c.extrasStore.borderWidth
    border.color: Theme.c.extrasStore.barBorder

    // Keeps clicks from reaching the timeline underneath.
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.openRequested()
        onWheel: (wheel) => wheel.accepted = true
    }

    Column {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.spacingLg
        spacing: Theme.spacingSm

        Item {
            width: parent.width
            height: Math.max(label.implicitHeight, hideButton.height)

            ThemedLabel {
                id: label
                anchors.left: parent.left
                anchors.right: hideButton.left
                anchors.rightMargin: Theme.spacingSm
                anchors.verticalCenter: parent.verticalCenter
                tone: "default"
                size: "sm"
                font.weight: Font.Medium
                wrapMode: Text.Wrap
                // Same strings as ExtrasInstallBar, so they share its translations.
                text: {
                    const name = root.currentRow.name || ""
                    return root.batchTotal > 1
                           ? qsTranslate("ExtrasInstallBar", "Installing %1 of %2 · %3")
                                 .arg(Math.min(root.doneCount + 1, root.batchTotal))
                                 .arg(root.batchTotal).arg(name)
                           : qsTranslate("ExtrasInstallBar", "Installing %1").arg(name)
                }
            }

            IconButton {
                id: hideButton
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                buttonSize: 24
                iconSize: Theme.iconSizeSm
                glyph: Theme.icons.x
                tooltip: qsTr("Hide")
                onClicked: root.dismissed = true
            }
        }

        ThemedProgressBar {
            width: parent.width
            value: root.batchTotal > 0
                   ? Math.min(1, (root.doneCount + root.currentFraction) / root.batchTotal) : 0
        }
    }
}
