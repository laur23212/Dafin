pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Drift

// Dafin: the header search box's chat. When the user types a sentence or a question, the search
// results give way to this: the AI Assist conversation, with the
// header field as its text box (Enter sends). Clicking away hides it; clicking the box again
// brings it back. Without an AI set up it offers the local model picker.
Item {
    id: root

    signal searchRequested()
    signal closeRequested()

    implicitHeight: 440

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacingSm

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm
            ThemedChip {
                text: qsTr("Search")
                selected: false
                onClicked: root.searchRequested()
            }
            ThemedChip {
                text: qsTr("Chat")
                selected: true
            }
            ThemedLabel {
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: Assistant.ready ? Assistant.model : qsTr("No AI set up yet")
            }
            ThemedLabel {
                visible: Assistant.provider === "local" && LocalAi.state === "starting"
                text: LocalAi.statusText
            }
            IconButton {
                visible: Assistant.ready
                glyph: Theme.icons.plus
                tooltip: qsTr("New chat")
                Accessible.name: qsTr("New chat")
                enabled: Assistant.messages.length > 0 && !Assistant.busy
                onClicked: Assistant.newChat()
            }
            ThemedButton {
                visible: Assistant.busy
                variant: "destructive"
                text: qsTr("Stop")
                onClicked: Assistant.stop()
            }
        }

        // ---- No AI yet ----
        ColumnLayout {
            visible: !Assistant.ready
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.spacingMd
            ThemedLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                tone: "default"
                size: "sm"
                text: qsTr("Chatting needs an AI. Install one that runs on this computer (free, no account, nothing uploaded), or connect another AI service.")
            }
            RowLayout {
                spacing: Theme.spacingSm
                ThemedButton {
                    variant: "primary"
                    glyph: Theme.icons.bot
                    text: qsTr("Choose a local AI model…")
                    onClicked: {
                        root.closeRequested()
                        ShellBridge.dialogRequested("localAi", ({}))
                    }
                }
                ThemedButton {
                    text: qsTr("Other AI services…")
                    onClicked: {
                        root.closeRequested()
                        ShellBridge.aiAssistSetupRequested()
                    }
                }
            }
            Item { Layout.fillHeight: true }
        }

        // ---- The conversation ----
        ListView {
            id: chat
            visible: Assistant.ready
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: Theme.spacingSm
            boundsBehavior: Flickable.StopAtBounds
            model: Assistant.messages
            ScrollBar.vertical: AppScrollBar { }
            onCountChanged: Qt.callLater(chat.positionViewAtEnd)
            Component.onCompleted: Qt.callLater(chat.positionViewAtEnd)

            ThemedLabel {
                anchors.centerIn: parent
                width: parent.width - Theme.spacingLg * 2
                visible: chat.count === 0
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                size: "sm"
                text: qsTr("Ask anything about your video, or ask for an edit: “Cut the silences longer than a second”, “Add a title at the start”. Press Enter to send. Every change can be undone.")
            }

            delegate: Item {
                id: row
                required property var modelData
                readonly property string kind: modelData.kind
                readonly property bool mine: kind === "user"
                width: chat.width
                implicitHeight: body.implicitHeight + (mine ? Theme.spacingMd * 2 : 0)

                Rectangle {
                    visible: row.mine
                    anchors.right: parent.right
                    width: Math.min(body.implicitWidth + Theme.spacingMd * 2, row.width * 0.85)
                    height: parent.height
                    radius: Theme.radiusMd
                    color: Theme.panelSecondaryBg
                }
                TextEdit {
                    id: body
                    readonly property real maxWidth: row.mine ? row.width * 0.85 - Theme.spacingMd * 2 : row.width - Theme.spacingSm
                    x: row.mine ? row.width - Math.min(implicitWidth, maxWidth) - Theme.spacingMd : 0
                    y: row.mine ? Theme.spacingMd : 0
                    width: Math.min(implicitWidth, maxWidth)
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    textFormat: row.kind === "assistant" ? TextEdit.MarkdownText : TextEdit.PlainText
                    font.family: Theme.fontFamily
                    font.pixelSize: row.kind === "step" || row.kind === "answer" ? Theme.fontSizeXs : Theme.fontSizeSm
                    color: row.kind === "error" ? Theme.destructive
                         : (row.kind === "step" || row.kind === "info" || row.kind === "answer")
                           ? Theme.mutedForeground : Theme.panelForeground
                    text: row.kind === "step"
                          ? (row.modelData.ok ? "✓ " : "✗ ") + row.modelData.text
                          : row.kind === "answer" ? qsTr("You: %1").arg(row.modelData.text)
                          : row.modelData.text
                }
            }
        }

        // An open question from the AI: only these buttons answer it.
        // The wrapping question text sits outside the Flow: a word-wrapped child whose height
        // follows the Flow's own width made the Flow re-polish itself in a loop (thousands of
        // "possible QQuickItem::polish() loop" warnings and a busy UI thread during playback).
        ColumnLayout {
            visible: Assistant.ready && (Assistant.question.id || "").length > 0
            Layout.fillWidth: true
            spacing: Theme.spacingSm
            ThemedLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                tone: "default"
                text: Assistant.question.text || ""
            }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.spacingSm
                Repeater {
                    model: Assistant.question.options || []
                    ThemedButton {
                        required property string modelData
                        required property int index
                        text: modelData
                        onClicked: Assistant.answerQuestion(Assistant.question.id, index)
                    }
                }
                ThemedButton {
                    text: qsTr("Skip")
                    variant: "secondary"
                    onClicked: Assistant.answerQuestion(Assistant.question.id, -1)
                }
            }
        }

        ThemedLabel {
            visible: Assistant.ready
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: Assistant.busy ? qsTr("The AI is working… (Stop ends it)")
                                 : qsTr("Type in the box above · Enter sends · Esc hides the chat · Ctrl+Z undoes an edit")
        }
    }
}
