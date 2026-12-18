pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Drift
import "AssistantChatLogic.js" as Logic

// Dafin: the chat window's conversation with Dafin's own AI (AI Assist): the messages, an open
// question as buttons (the Phases card when the AI offers to plan a new video), and the box to
// type in. Without an AI service set up it offers to set one up instead.
Item {
    id: root

    function focusComposer() { composer.forceActiveFocus() }

    function send() {
        const text = composer.text.trim()
        if (text.length === 0 || !Assistant.ready || Assistant.busy)
            return
        Assistant.send(text)
        composer.text = ""
    }

    // ---- No AI yet ----
    ColumnLayout {
        visible: !Assistant.ready
        anchors.centerIn: parent
        width: Math.min(parent.width - Theme.spacing2xl * 2, 420)
        spacing: Theme.spacingLg
        ThemedLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            tone: "default"
            size: "sm"
            text: qsTr("Chatting needs an AI. Install one that runs on this computer (free, no account, nothing uploaded), or connect another AI service.")
        }
        ThemedButton {
            Layout.alignment: Qt.AlignHCenter
            variant: "primary"
            glyph: Theme.icons.bot
            text: qsTr("Choose a local AI model…")
            onClicked: ShellBridge.dialogRequested("localAi", ({}))
        }
        ThemedButton {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("Other AI services…")
            onClicked: ShellBridge.aiAssistSetupRequested()
        }
    }

    // ---- The conversation ----
    ListView {
        id: chat
        visible: Assistant.ready
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: questionBox.top
        anchors.margins: Theme.spacingLg
        clip: true
        spacing: Theme.spacingMd
        boundsBehavior: Flickable.StopAtBounds
        model: Assistant.messages
        ScrollBar.vertical: AppScrollBar { }
        onCountChanged: Qt.callLater(chat.positionViewAtEnd)
        Component.onCompleted: Qt.callLater(chat.positionViewAtEnd)

        ThemedLabel {
            anchors.centerIn: parent
            width: parent.width - Theme.spacing2xl * 2
            visible: chat.count === 0
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            size: "sm"
            text: qsTr("Ask anything about your video, or ask for an edit: “Cut the silences longer than a second”, “Add a title at the start”, or describe a new video idea. Every change can be undone.")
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

    // ---- An open question: only these buttons answer it ----
    // The wrapping text sits outside the Flow (see SearchChatPanel: a word-wrapped child whose
    // height follows the Flow's width made the Flow re-polish itself in a loop).
    Rectangle {
        id: questionBox
        readonly property bool open: Assistant.ready && (Assistant.question.id || "").length > 0
        readonly property bool phases: Assistant.question.style === "phases"
        visible: open
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: composerBox.top
        anchors.leftMargin: Theme.spacingLg
        anchors.rightMargin: Theme.spacingLg
        anchors.bottomMargin: open ? Theme.spacingMd : 0
        height: open ? questionColumn.implicitHeight + Theme.spacingLg * 2 : 0
        radius: Theme.radiusMd
        color: phases ? Theme.panelSecondaryBg : "transparent"
        border.width: phases ? 1 : 0
        border.color: Theme.panelSecondaryBorder

        ColumnLayout {
            id: questionColumn
            anchors.fill: parent
            anchors.margins: questionBox.phases ? Theme.spacingLg : 0
            spacing: Theme.spacingSm
            ThemedLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                tone: "default"
                size: "sm"
                font.weight: questionBox.phases ? Font.DemiBold : Font.Normal
                text: Assistant.question.text || ""
            }
            ThemedLabel {
                Layout.fillWidth: true
                visible: questionBox.phases && (Assistant.question.why || "").length > 0
                wrapMode: Text.WordWrap
                text: Assistant.question.why || ""
            }
            AssistantPhasesStrip {
                visible: questionBox.phases
            }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.spacingSm
                Repeater {
                    model: Assistant.question.options || []
                    ThemedButton {
                        required property string modelData
                        required property int index
                        variant: questionBox.phases && index === 0 ? "primary" : "secondary"
                        text: modelData
                        onClicked: Assistant.answerQuestion(Assistant.question.id, index)
                    }
                }
                ThemedButton {
                    visible: !questionBox.phases
                    text: qsTr("Skip")
                    variant: "ghost"
                    onClicked: Assistant.answerQuestion(Assistant.question.id, -1)
                }
            }
        }
    }

    // ---- The box to type in ----
    Rectangle {
        id: composerBox
        visible: Assistant.ready
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: footer.top
        anchors.leftMargin: Theme.spacingLg
        anchors.rightMargin: Theme.spacingLg
        height: visible ? Math.min(Math.max(composer.implicitHeight, 44), 160) + Theme.spacingSm * 2 : 0
        radius: Theme.radiusLg
        color: Theme.raisedBackground
        border.width: 1
        border.color: composer.activeFocus ? Theme.focusRing : Theme.panelBorder

        RowLayout {
            anchors.fill: parent
            anchors.margins: Theme.spacingSm
            spacing: Theme.spacingSm

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                ThemedTextArea {
                    id: composer
                    placeholderText: Assistant.busy ? qsTr("The AI is working…")
                                                    : qsTr("Ask for an edit, or describe a video idea")
                    background: null
                    Accessible.name: qsTr("Message to the AI")
                    Keys.onReturnPressed: (event) => {
                        if (Logic.enterSends(event.modifiers, Qt.ShiftModifier)) {
                            root.send()
                            event.accepted = true
                        } else {
                            event.accepted = false
                        }
                    }
                    Keys.onEnterPressed: (event) => {
                        root.send()
                        event.accepted = true
                    }
                }
            }
            ThemedButton {
                Layout.alignment: Qt.AlignBottom
                visible: !Assistant.busy
                variant: "primary"
                text: qsTr("Send")
                enabled: composer.text.trim().length > 0 && (Assistant.question.id || "").length === 0
                onClicked: root.send()
            }
            ThemedButton {
                Layout.alignment: Qt.AlignBottom
                visible: Assistant.busy
                variant: "destructive"
                text: qsTr("Stop")
                onClicked: Assistant.stop()
            }
        }
    }

    ThemedLabel {
        id: footer
        visible: Assistant.ready
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Theme.spacingLg
        anchors.topMargin: Theme.spacingXs
        height: visible ? implicitHeight : 0
        elide: Text.ElideRight
        text: Assistant.busy ? qsTr("The AI is working… (Stop ends it)")
                             : qsTr("Enter sends · Shift+Enter for a new line · Ctrl+Z undoes an edit")
    }
}
