pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Drift

// Dafin: the chat window when an outside assistant is chosen (Claude Code, Codex, Cursor,
// ChatGPT…). Those assistants are talked to in their own app; Dafin cannot send them messages
// (MCP lets them call Dafin, not the other way round). So this shows what the assistant is doing
// in Dafin, newest first, from Agent access's tool log, and says where to talk to it.
Item {
    id: root

    // The chosen assistant: {id, label, kind, detail}.
    property var agent: ({})

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacingLg
        spacing: Theme.spacingMd

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: note.implicitHeight + Theme.spacingLg * 2
            radius: Theme.radiusMd
            color: Theme.panelSecondaryBg
            border.width: 1
            border.color: Theme.panelSecondaryBorder
            ThemedLabel {
                id: note
                anchors.fill: parent
                anchors.margins: Theme.spacingLg
                wrapMode: Text.WordWrap
                tone: "default"
                size: "sm"
                text: qsTr("%1 is connected to Dafin. Talk to it in %1 itself; what it does in this project shows here. Ctrl+Z undoes its edits like your own.")
                      .arg(root.agent.label || qsTr("The assistant"))
            }
        }

        RowLayout {
            Layout.fillWidth: true
            ThemedLabel {
                Layout.fillWidth: true
                text: qsTr("What it did")
            }
            ThemedButton {
                variant: "ghost"
                text: qsTr("Agent access…")
                onClicked: ShellBridge.dialogRequested("agentAccess", ({}))
            }
        }

        ListView {
            id: log
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 2
            boundsBehavior: Flickable.StopAtBounds
            // Newest first.
            model: EditorState.mcp.toolLog.slice().reverse()
            ScrollBar.vertical: AppScrollBar { }

            ThemedLabel {
                anchors.centerIn: parent
                width: parent.width - Theme.spacing2xl
                visible: log.count === 0
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: qsTr("Nothing yet. Ask %1 for an edit and its steps appear here.")
                      .arg(root.agent.label || qsTr("the assistant"))
            }

            delegate: RowLayout {
                id: step
                required property var modelData
                width: log.width
                spacing: Theme.spacingSm
                ThemedLabel {
                    text: step.modelData.pending ? "…" : (step.modelData.ok ? "✓" : "✗")
                    color: step.modelData.pending ? Theme.mutedForeground
                         : (step.modelData.ok ? Theme.constructive : Theme.destructive)
                }
                ThemedLabel {
                    tone: "default"
                    size: "sm"
                    text: step.modelData.tool
                }
                ThemedLabel {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: step.modelData.ok || step.modelData.pending ? step.modelData.summary : step.modelData.error
                }
                ThemedLabel {
                    text: Qt.formatTime(new Date(step.modelData.time), "hh:mm")
                }
            }
        }
    }
}
