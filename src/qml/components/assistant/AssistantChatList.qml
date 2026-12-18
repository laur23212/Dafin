pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Drift
import "AssistantChatLogic.js" as Logic

// Dafin: the chat window's sidebar: New chat, then the saved conversations (Assistant.chats),
// newest first under Today / Yesterday / Earlier. Click opens one; the … menu (or a right-click)
// renames or deletes it. Deleting asks once in the row itself.
Rectangle {
    id: root

    // The row waiting for "Delete?" to be confirmed, and the one being renamed.
    property string confirmId: ""
    property string renameId: ""

    color: Theme.panelBackground

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacingSm
        spacing: Theme.spacingSm

        ThemedButton {
            Layout.fillWidth: true
            glyph: Theme.icons.plus
            text: qsTr("New chat")
            enabled: !Assistant.busy && Assistant.messages.length > 0
            onClicked: Assistant.newChat()
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 2
            boundsBehavior: Flickable.StopAtBounds
            model: Logic.groupChats(Assistant.chats, new Date(), {
                today: qsTr("Today"), yesterday: qsTr("Yesterday"),
                week: qsTr("Previous 7 days"), earlier: qsTr("Earlier")
            })
            ScrollBar.vertical: AppScrollBar { }

            ThemedLabel {
                anchors.centerIn: parent
                width: parent.width - Theme.spacingLg
                visible: list.count === 0
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: qsTr("Your chats are kept here, on this computer.")
            }

            delegate: Item {
                id: row
                required property var modelData
                readonly property bool header: modelData.header !== undefined
                readonly property bool current: !header && modelData.id === Assistant.chatId
                readonly property bool confirming: !header && root.confirmId === modelData.id
                readonly property bool renaming: !header && root.renameId === modelData.id
                width: list.width
                height: header ? 26 : 34

                ThemedLabel {
                    visible: row.header
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.spacingSm
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 4
                    text: row.header ? row.modelData.header : ""
                }

                Rectangle {
                    visible: !row.header
                    anchors.fill: parent
                    radius: Theme.radiusMd
                    color: row.current ? Theme.panelAccent : (hover.hovered ? Theme.popoverHover : "transparent")
                }

                HoverHandler { id: hover; enabled: !row.header }

                // Under the row's buttons, so pressing … or Delete does not also open the chat.
                MouseArea {
                    anchors.fill: parent
                    enabled: !row.header && !row.renaming && !row.confirming
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: (mouse) => {
                        if (mouse.button === Qt.RightButton) {
                            menu.popup()
                            return
                        }
                        root.confirmId = ""
                        Assistant.openChat(row.modelData.id)
                    }
                }

                // ---- Normal row ----
                RowLayout {
                    visible: !row.header && !row.confirming && !row.renaming
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingSm
                    anchors.rightMargin: 2
                    spacing: 2
                    ThemedLabel {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        tone: "default"
                        size: "sm"
                        text: row.header ? "" : row.modelData.title
                        ToolTip.visible: hover.hovered && truncated
                        ToolTip.text: text
                    }
                    IconButton {
                        visible: hover.hovered || menu.visible
                        glyph: Theme.icons.ellipsis
                        tooltip: qsTr("Rename or delete")
                        Accessible.name: qsTr("Rename or delete this chat")
                        buttonSize: 24
                        onClicked: menu.popup()
                    }
                }

                // ---- Rename in place ----
                ThemedTextField {
                    id: renameField
                    visible: row.renaming
                    anchors.fill: parent
                    text: row.header ? "" : row.modelData.title
                    onVisibleChanged: if (visible) { selectAll(); forceActiveFocus() }
                    onAccepted: {
                        Assistant.renameChat(row.modelData.id, text)
                        root.renameId = ""
                    }
                    Keys.onEscapePressed: root.renameId = ""
                    onActiveFocusChanged: if (!activeFocus && row.renaming) root.renameId = ""
                }

                // ---- Delete, asked once ----
                RowLayout {
                    visible: row.confirming
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingSm
                    spacing: Theme.spacingXs
                    ThemedLabel {
                        Layout.fillWidth: true
                        tone: "default"
                        size: "sm"
                        text: qsTr("Delete this chat?")
                    }
                    ThemedButton {
                        variant: "destructive"
                        text: qsTr("Delete")
                        onClicked: {
                            Assistant.deleteChat(row.modelData.id)
                            root.confirmId = ""
                        }
                    }
                    ThemedButton {
                        variant: "ghost"
                        text: qsTr("Cancel")
                        onClicked: root.confirmId = ""
                    }
                }

                ThemedContextMenu {
                    id: menu
                    ThemedMenuItem {
                        text: qsTr("Rename")
                        onTriggered: root.renameId = row.modelData.id
                    }
                    ThemedMenuItem {
                        text: qsTr("Delete")
                        enabled: !(row.current && Assistant.busy)
                        onTriggered: root.confirmId = row.modelData.id
                    }
                }
            }
        }

        ThemedLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            visible: Assistant.busy && list.count > 0
            text: qsTr("Other chats open once the AI has finished.")
        }
    }
}
