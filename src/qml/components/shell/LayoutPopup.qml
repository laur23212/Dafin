pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: the small floating layout menu. It is not modal and does not dim, and it stays open
// after a pick, so the panels can be seen moving and another layout tried at once. Drag its
// title to move it out of the way; Escape, the cross or a click outside closes it.
Popup {
    id: root

    readonly property var layouts: {
        Workspaces.workspaces // re-read when a layout is rearranged or reset
        return Workspaces.layoutsFor("filmora")
    }

    width: 340
    padding: Theme.spacingLg
    modal: false
    dim: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    background: Rectangle {
        color: Theme.c.notificationsPopup.background
        border.width: Theme.c.notificationsPopup.borderWidth
        border.color: Theme.c.notificationsPopup.border
        radius: Theme.c.notificationsPopup.radius
    }

    contentItem: Column {
        spacing: Theme.spacingMd

        Item {
            width: parent.width
            height: closeButton.height

            Text {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Layout")
                color: Theme.panelForeground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBase
                font.weight: Font.Medium
            }

            // Moves the menu, kept inside the window.
            MouseArea {
                anchors.fill: parent
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                property point grab
                onPressed: (mouse) => grab = Qt.point(mouse.x, mouse.y)
                onPositionChanged: (mouse) => {
                    root.x = Math.max(0, Math.min(root.parent.width - root.width, root.x + mouse.x - grab.x))
                    root.y = Math.max(0, Math.min(root.parent.height - root.height, root.y + mouse.y - grab.y))
                }
            }

            IconButton {
                id: closeButton
                anchors.right: parent.right
                glyph: Theme.icons.x
                variant: "ghost"
                tooltip: qsTr("Close")
                onClicked: root.close()
            }
        }

        Grid {
            id: grid
            width: parent.width
            columns: 3
            spacing: Theme.spacingSm

            Repeater {
                model: root.layouts

                LayoutCard {
                    required property var modelData
                    compact: true
                    width: (grid.width - grid.spacing * (grid.columns - 1)) / grid.columns
                    layout: modelData
                    current: Workspaces.activeId === modelData.id
                    onPicked: Workspaces.activeId = modelData.id
                }
            }
        }

        ThemedButton {
            variant: "secondary"
            text: qsTr("More options…")
            onClicked: {
                root.close()
                ShellBridge.main.openSettings("layout")
            }
        }
    }
}
