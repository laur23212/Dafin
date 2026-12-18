import QtQuick
import QtQuick.Controls.Basic
import Drift

PanelFrame {
    id: root

    property int expandedId: -1
    property bool followTail: true
    // Dafin: the panel shows either the call log or what the calls added up to.
    property bool showUsage: false

    function timeText(ms) {
        return Qt.formatTime(new Date(ms), "HH:mm:ss")
    }

    function durationText(ms) {
        return ms < 1000 ? qsTr("%1 ms").arg(ms) : qsTr("%1 s").arg((ms / 1000).toFixed(1))
    }

    AssetsPanelHeader {
        id: header
        width: parent.width
        height: Theme.panelHeaderHeight
        title: qsTr("Agent log")
    }

    Item {
        id: status
        anchors.top: header.bottom
        width: parent.width
        height: 40

        Rectangle {
            id: dot
            anchors.left: parent.left
            anchors.leftMargin: Theme.pagePadding
            anchors.verticalCenter: parent.verticalCenter
            width: 8
            height: 8
            radius: 4
            color: EditorState.mcp.error.length > 0 ? Theme.destructive
                   : (EditorState.mcp.running ? Theme.constructive : Theme.mutedForeground)
        }

        Text {
            anchors.left: dot.right
            anchors.leftMargin: Theme.spacingSm
            anchors.right: connectBtn.left
            anchors.rightMargin: Theme.spacingSm
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideMiddle
            color: EditorState.mcp.error.length > 0 ? Theme.destructive : Theme.mutedForeground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            text: EditorState.mcp.error.length > 0 ? EditorState.mcp.error
                  : (EditorState.mcp.running
                     ? (EditorState.mcp.url.length > 0 ? qsTr("Listening on %1").arg(EditorState.mcp.url)
                                                       : qsTr("Access is on"))
                     : qsTr("Agent access is off"))
        }

        ThemedButton {
            id: connectBtn
            anchors.right: clearBtn.left
            anchors.rightMargin: Theme.spacingSm
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Connect an agent…")
            variant: "secondary"
            onClicked: ShellBridge.main.openAgentAccess()
        }

        IconButton {
            id: clearBtn
            anchors.right: parent.right
            anchors.rightMargin: Theme.spacingSm
            anchors.verticalCenter: parent.verticalCenter
            glyph: Theme.icons.trash
            variant: "text"
            tooltip: qsTr("Clear log")
            enabled: EditorState.mcp.toolLog.length > 0
            onClicked: {
                root.expandedId = -1
                EditorState.mcp.clearToolLog()
            }
        }
    }

    // Dafin: what to expect from the built-in AI, shown in every workspace that has this panel
    // (the AI workspace included). Mirrors docs/local-ai.md.
    ThemedLabel {
        id: notice
        anchors.bottom: footer.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.spacingLg
        size: "sm"
        wrapMode: Text.WordWrap
        visible: LocalAi.anyModelInstalled
        height: visible ? implicitHeight : 0
        text: qsTr("Built-in AI: ask it in the search box, AI Fill or the Ask AI box. It runs on this computer and nothing is uploaded. The first answer can take 10 to 60 seconds, and the computer may slow down while it answers. Small models make mistakes, so check the result; Ctrl+Z undoes every change. It cannot make real video footage. This panel is only for outside assistants such as Claude Code.")
    }

    // Dafin: who is connected, in plain words. The built-in AI, an AI service with a key, and the
    // outside assistant that last said hello to agent access (Claude Code, Codex, Cursor...).
    // Agent access is a plain HTTP server, so Dafin can say who connected, not when they left.
    function agentName(raw) {
        const n = (raw || "").toLowerCase()
        if (n.indexOf("claude") >= 0) return qsTr("Claude Code")
        if (n.indexOf("codex") >= 0) return qsTr("Codex")
        if (n.indexOf("cursor") >= 0) return qsTr("Cursor")
        if (n.indexOf("openai") >= 0 || n.indexOf("chatgpt") >= 0) return qsTr("ChatGPT")
        return raw
    }
    readonly property var connectedRows: {
        const rows = []
        if (LocalAi.anyModelInstalled)
            rows.push({ kind: "local", name: qsTr("Qwen (built-in)"),
                        detail: Assistant.provider === "local" ? Assistant.model : qsTr("installed, not in use"),
                        active: Assistant.provider === "local" })
        if (Assistant.ready && Assistant.provider === "anthropic")
            rows.push({ kind: "service", name: qsTr("Claude (API key)"), detail: Assistant.model, active: true })
        if (Assistant.ready && Assistant.provider === "openai")
            rows.push({ kind: "service", name: qsTr("OpenAI / Ollama"), detail: Assistant.model, active: true })
        if (EditorState.mcp.running && EditorState.mcp.usageClient.length > 0)
            rows.push({ kind: "agent", name: root.agentName(EditorState.mcp.usageClient),
                        detail: qsTr("connected to agent access"), active: true })
        return rows
    }

    Column {
        id: connected
        anchors.top: status.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.pagePadding
        anchors.rightMargin: Theme.pagePadding
        spacing: Theme.spacingXs

        ThemedLabel {
            text: root.connectedRows.length > 0 ? qsTr("Connected") : qsTr("Nothing connected yet")
            tone: "default"
            size: "sm"
            font.weight: Font.Medium
        }
        Repeater {
            model: root.connectedRows
            delegate: Item {
                id: aiRow
                required property var modelData
                width: connected.width
                height: 28

                Rectangle {
                    id: aiDot
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: 8
                    height: 8
                    radius: 4
                    color: aiRow.modelData.active ? Theme.constructive : Theme.mutedForeground
                }
                ThemedLabel {
                    id: aiName
                    anchors.left: aiDot.right
                    anchors.leftMargin: Theme.spacingSm
                    anchors.verticalCenter: parent.verticalCenter
                    text: aiRow.modelData.name
                    size: "sm"
                }
                ThemedLabel {
                    anchors.left: aiName.right
                    anchors.leftMargin: Theme.spacingSm
                    anchors.right: useBtn.visible ? useBtn.left : parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    size: "sm"
                    text: aiRow.modelData.detail
                }
                ThemedButton {
                    id: useBtn
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    visible: aiRow.modelData.kind === "local" && !aiRow.modelData.active
                    variant: "secondary"
                    text: qsTr("Use")
                    tooltip: qsTr("Makes the search-box chat, AI Fill and AI Assist use the built-in Qwen")
                    onClicked: Assistant.provider = "local"
                }
            }
        }
    }

    Row {
        id: tabs
        anchors.top: connected.bottom
        x: Theme.pagePadding
        height: 32
        spacing: Theme.spacingSm

        ThemedButton {
            anchors.verticalCenter: parent.verticalCenter
            variant: root.showUsage ? "ghost" : "secondary"
            text: qsTr("Calls")
            onClicked: root.showUsage = false
        }

        ThemedButton {
            anchors.verticalCenter: parent.verticalCenter
            variant: root.showUsage ? "secondary" : "ghost"
            text: qsTr("Usage")
            tooltip: qsTr("What the connected assistant's calls added up to, as measured by Dafin")
            onClicked: root.showUsage = true
        }
    }

    AgentUsageView {
        anchors.top: tabs.bottom
        anchors.bottom: notice.top
        anchors.left: parent.left
        anchors.right: parent.right
        visible: root.showUsage
    }

    EmptyState {
        anchors.top: tabs.bottom
        anchors.bottom: notice.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.spacingLg
        visible: !root.showUsage && EditorState.mcp.toolLog.length === 0
        glyph: Theme.icons.linkTwo
        title: EditorState.mcp.running ? qsTr("No tool calls yet. What a connected agent does will show up here.")
                                       : (LocalAi.anyModelInstalled
                                          ? qsTr("Your built-in AI answers in the search box and AI Fill. Turn on agent access only for outside assistants such as Claude Code.")
                                          : qsTr("Turn on agent access to let an assistant edit this project."))
    }

    ListView {
        id: list
        anchors.top: tabs.bottom
        anchors.bottom: notice.top
        anchors.left: parent.left
        anchors.right: parent.right
        visible: !root.showUsage && EditorState.mcp.toolLog.length > 0
        clip: true
        model: EditorState.mcp.toolLog
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: AppScrollBar {}

        onMovementEnded: root.followTail = list.atYEnd
        onCountChanged: if (root.followTail) Qt.callLater(list.positionViewAtEnd)
        onContentHeightChanged: if (root.followTail) Qt.callLater(list.positionViewAtEnd)

        delegate: Rectangle {
            id: row
            required property var modelData
            readonly property bool expanded: root.expandedId === modelData.id
            readonly property bool failed: !modelData.pending && !modelData.ok
            readonly property int imageId: EditorState.mcp.imageLog.count >= 0
                                           ? EditorState.mcp.imageLog.entryForCall(modelData.id) : -1
            readonly property url imageUrl: imageId >= 0 ? EditorState.mcp.imageLog.entry(imageId).url : ""

            width: ListView.view.width
            height: 28 + (expanded ? detail.height + Theme.spacingSm : 0)
            color: hover.hovered ? Theme.popoverHover : "transparent"

            Row {
                id: summaryRow
                x: Theme.pagePadding
                height: 28
                width: parent.width - 2 * Theme.pagePadding
                spacing: Theme.spacingSm

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 6
                    height: 6
                    radius: 3
                    color: row.modelData.pending ? Theme.accent
                           : (row.failed ? Theme.destructive : Theme.constructive)
                    SequentialAnimation on opacity {
                        running: row.modelData.pending
                        loops: Animation.Infinite
                        NumberAnimation { to: 0.25; duration: 500 }
                        NumberAnimation { to: 1; duration: 500 }
                    }
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.timeText(row.modelData.time)
                    color: Theme.mutedForeground
                    font.family: Theme.monoFontFamily
                    font.pixelSize: Theme.fontSizeXs
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.modelData.tool
                    color: row.failed ? Theme.destructive : Theme.foreground
                    font.family: Theme.monoFontFamily
                    font.pixelSize: Theme.fontSizeXs
                    font.weight: Font.Medium
                }

                Rectangle {
                    visible: row.imageId >= 0
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40
                    height: 22
                    radius: 2
                    color: Theme.c.agentViews.tileBackground
                    border.color: Theme.c.agentViews.tileBorder
                    border.width: 1
                    clip: true

                    Image {
                        anchors.fill: parent
                        anchors.margins: 1
                        source: row.imageUrl
                        sourceSize.height: 44
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ShellBridge.main.openImageViewer(row.imageId)
                    }
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.max(0, summaryRow.width - x - durationText.width - summaryRow.spacing)
                    text: row.modelData.summary
                    elide: Text.ElideRight
                    color: Theme.mutedForeground
                    font.family: Theme.monoFontFamily
                    font.pixelSize: Theme.fontSizeXs
                }

                Text {
                    id: durationText
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.modelData.pending ? qsTr("running…") : root.durationText(row.modelData.ms)
                    color: Theme.mutedForeground
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }
            }

            TextEdit {
                id: detail
                visible: row.expanded
                x: Theme.pagePadding
                y: 28
                width: parent.width - 2 * Theme.pagePadding
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                text: row.failed && row.modelData.error.length > 0
                      ? row.modelData.summary + "\n\n" + row.modelData.error
                      : row.modelData.summary
                color: row.failed ? Theme.destructive : Theme.foreground
                font.family: Theme.monoFontFamily
                font.pixelSize: Theme.fontSizeXs
            }

            HoverHandler { id: hover }
            TapHandler {
                onTapped: root.expandedId = row.expanded ? -1 : row.modelData.id
            }
        }
    }

    Rectangle {
        id: footer
        anchors.bottom: parent.bottom
        width: parent.width
        height: 36
        color: "transparent"

        Rectangle {
            width: parent.width
            height: 1
            color: Theme.border
        }

        Row {
            anchors.left: parent.left
            anchors.leftMargin: Theme.spacingSm
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.spacingSm

            IconButton {
                glyph: Theme.icons.undo
                variant: "text"
                tooltip: qsTr("Undo")
                enabled: EditorState.undoAvailable
                onClicked: EditorState.undo()
            }

            IconButton {
                glyph: Theme.icons.redo
                variant: "text"
                tooltip: qsTr("Redo")
                enabled: EditorState.redoAvailable
                onClicked: EditorState.redo()
            }
        }
    }
}
