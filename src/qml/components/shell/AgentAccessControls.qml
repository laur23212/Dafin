import QtQuick
import QtQuick.Controls.Basic
import Drift

// Agent access, written for someone who just wants it working: one button per assistant, the
// state, Stop, and one switch. Everything technical (what is opened, the helper, the secret
// address, manual setup, launch commands) is under "Details & security" for anyone who wants
// to check what Dafin is doing.
//
// One surface, two hosts: AgentAccessDialog (the header button) and the Agent access section
// of SettingsPane (where the phone reaches it), so the two never say different things.
Column {
    id: root

    property bool detailsOpen: false
    property bool manualOpen: false
    property string chatGptAddress: ""
    // The dialog leads with its own explanation; the settings section has a heading above it.
    property bool showIntro: true
    // Dafin: pressing Ollama or Install built-in AI leaves for another window; the dialog hosting
    // this closes itself on it.
    signal navigated()

    readonly property var chat: EditorState.mcp.chatGpt
    readonly property string chatState: chat ? chat.state : "idle"

    // The Claude / Cursor / Codex copies need access on; pressing one turns it on.
    function ensureOn() {
        if (!EditorState.mcp.running)
            EditorState.mcp.enabled = true
        return EditorState.mcp.running
    }

    // Dafin: one message to paste into ANY AI chat or coding assistant. It carries the address and key
    // and every way to connect, so the assistant picks the one that fits and can say where to paste
    // it if it cannot change its own settings. (The Claude Code command alone only works in a
    // terminal that has the claude program, which is why pasting it into a chat did nothing.)
    function connectMessage() {
        const m = EditorState.mcp
        return ("Please connect yourself to my Dafin video editor, so you can edit my project.\n\n"
            + "Dafin runs a local MCP server on this computer. Address: %1\n"
            + "Header to send: Authorization: Bearer %2\n\n"
            + "Use the way that fits what you are. If you cannot change your own settings, tell me exactly where to paste it.\n\n"
            + "1) Claude Code: run this in a terminal (it needs the claude program), then restart Claude Code:\n%3\n\n"
            + "2) Cursor, or any app that takes an MCP JSON config over HTTP: add this, then restart the app:\n%4\n"
            + "3) Claude Desktop and apps that only start programs: add this to the app's MCP config file "
            + "(claude_desktop_config.json), then restart the app:\n%5\n"
            + "Keep the key private. Dafin must stay open with Agent access on. "
            + "When you are connected, say so and ask me what to edit.")
            .arg(m.url).arg(m.token).arg(m.claudeCommand).arg(m.cursorSnippet).arg(m.stdioSnippet)
    }

    spacing: Theme.spacingLg

    ThemedLabel {
        width: parent.width
        size: "sm"
        wrapMode: Text.WordWrap
        visible: root.showIntro
        text: qsTr("Let an AI assistant edit this project for you. Press the one you use.")
    }

    // ---- Claude Code ----

    CopyButton {
        id: claudeButton
        width: parent.width
        variant: "primary"
        glyph: claudeButton.result === 1 ? Theme.icons.check : Theme.icons.linkTwo
        label: qsTr("Connect Claude Code")
        copiedText: qsTr("Copied: paste it in a terminal, then restart Claude Code")
        tooltip: qsTr("Copies a command. Paste it in a terminal (PowerShell or Command Prompt) where Claude Code is installed, not in the chat. No terminal or Claude Code? Use \"Any AI\" below instead.")
        copy: function () { return root.ensureOn() && EditorState.mcp.copyClaudeCommand() }
    }

    // ---- Dafin: an AI that runs on this computer, no account ----

    ThemedLabel {
        width: parent.width
        size: "sm"
        wrapMode: Text.WordWrap
        text: LocalAi.anyModelInstalled
              ? qsTr("Dafin's built-in AI is installed. It needs no agent connection:")
              : qsTr("No account? Use an AI that runs on this computer:")
    }

    Flow {
        width: parent.width
        spacing: Theme.spacingMd

        ThemedButton {
            variant: "secondary"
            glyph: Theme.icons.linkTwo
            text: qsTr("Ollama")
            tooltip: qsTr("Already run Ollama? Dafin looks for it on this computer and lets you pick one of its models")
            onClicked: {
                LocalAi.detectServers()
                root.navigated()
                ShellBridge.dialogRequested("localAi", ({}))
            }
        }
        // Dafin: a Qwen model is already installed, so use it instead of offering the download again.
        ThemedButton {
            visible: LocalAi.anyModelInstalled
            variant: "primary"
            glyph: Theme.icons.puzzle
            text: Assistant.provider === "local" ? qsTr("Built-in AI (Qwen) is on") : qsTr("Use built-in AI (Qwen)")
            enabled: Assistant.provider !== "local"
            tooltip: qsTr("Makes AI Assist, AI Fill and the search-bar chat use the Qwen model on this computer. Ask it in the search box.")
            onClicked: {
                Assistant.provider = "local"
                root.navigated()
                Toasts.success(qsTr("Built-in AI is on. Ask it in the search box."))
            }
        }
        ThemedButton {
            visible: !LocalAi.anyModelInstalled
            variant: "secondary"
            glyph: Theme.icons.puzzle
            text: qsTr("Install built-in AI (Qwen)")
            tooltip: qsTr("Opens Extras, where you choose and install the Qwen model that comes with Dafin. Free, offline, no account.")
            onClicked: {
                root.navigated()
                ShellBridge.main.openExtrasTarget("addon:dafin.llm.qwen35-4b")
            }
        }
    }

    // Dafin: what to expect from the built-in AI, so nobody is surprised (mirrors docs/local-ai.md).
    ThemedLabel {
        width: parent.width
        size: "sm"
        wrapMode: Text.WordWrap
        visible: LocalAi.anyModelInstalled
        text: qsTr("What to expect: ask it in the search box (it switches to Chat with AI), in AI Fill, or in the Ask AI box. It runs on this computer's processor or graphics card and nothing is uploaded. The first answer can take 10 to 60 seconds while the model loads, and the computer may feel slower while it answers. Small models make mistakes, so check the result. Every change can be undone with Ctrl+Z. It cannot make real video footage, only designs such as titles and slides.")
    }

    // ---- Other assistants ----

    ThemedLabel {
        width: parent.width
        size: "sm"
        wrapMode: Text.WordWrap
        text: qsTr("Using another assistant? Press it to connect or copy its setup:")
    }

    Flow {
        width: parent.width
        spacing: Theme.spacingMd

        ThemedButton {
            variant: "secondary"
            glyph: Theme.icons.linkTwo
            enabled: !!root.chat && root.chatState === "idle"
            text: qsTr("ChatGPT")
            tooltip: qsTr("Dafin sets everything up, then gives you a prompt to paste into ChatGPT. Not every ChatGPT plan can connect.")
            onClicked: root.chat.start()
        }
        CopyButton {
            variant: "secondary"
            label: qsTr("Any AI (copy a message)")
            copiedText: qsTr("Copied: paste it into the AI's chat")
            tooltip: qsTr("A message for any AI chat or coding assistant. It holds the address, the key and every way to connect, and the AI connects itself or tells you where to paste it.")
            copy: function () { return root.ensureOn() && EditorState.mcp.copyText(root.connectMessage()) }
        }
        CopyButton {
            variant: "secondary"
            label: qsTr("Cursor")
            copiedText: qsTr("Copied: paste it in Cursor Settings > MCP")
            tooltip: qsTr("A setup to paste into Cursor's MCP settings")
            copy: function () { return root.ensureOn() && EditorState.mcp.copyCursorSnippet() }
        }
        CopyButton {
            variant: "secondary"
            label: qsTr("Codex")
            copiedText: qsTr("Copied: add it to ~/.codex/config.toml")
            tooltip: qsTr("A block to add to ~/.codex/config.toml")
            copy: function () { return root.ensureOn() && EditorState.mcp.copyCodexSnippet() }
        }
    }

    // The ChatGPT connection, once its button was pressed.
    Column {
        width: parent.width
        spacing: Theme.spacingMd
        visible: root.chatState !== "idle"

        ThemedLabel {
            width: parent.width
            wrapMode: Text.WordWrap
            visible: root.chatState !== "connected"
            tone: "default"
            size: "sm"
            color: root.chatState === "failed" ? Theme.c.agentAccessControls.foregroundError
                                               : Theme.c.agentAccessControls.foreground
            text: root.chatState === "downloading" && root.chat.progress > 0
                  ? qsTr("%1 %2%").arg(root.chat.message).arg(Math.round(root.chat.progress * 100))
                  : root.chat ? root.chat.message : ""
        }

        // Asked once: the helper is downloaded only after this OK.
        Row {
            spacing: Theme.spacingMd
            visible: root.chatState === "needsDownload"

            ThemedButton {
                variant: "primary"
                text: qsTr("Download and connect")
                onClicked: root.chat.confirmDownload()
            }
            ThemedButton {
                variant: "ghost"
                text: qsTr("Cancel")
                onClicked: root.chat.stop()
            }
        }

        Row {
            spacing: Theme.spacingMd
            visible: root.chatState === "failed"

            ThemedButton {
                variant: "primary"
                glyph: Theme.icons.refresh
                text: qsTr("Try again")
                onClicked: { root.chat.stop(); root.chat.start() }
            }
            ThemedButton {
                variant: "ghost"
                text: qsTr("Close")
                onClicked: root.chat.stop()
            }
        }

        Column {
            width: parent.width
            spacing: Theme.spacingMd
            visible: root.chatState === "connected"

            Row {
                spacing: Theme.spacingMd

                IconGlyph {
                    glyph: Theme.icons.success
                    iconSize: Theme.iconSizeMd
                    iconColor: Theme.c.agentAccessControls.icon
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: qsTr("Ready: ChatGPT can reach this project")
                    color: Theme.c.agentAccessControls.foreground
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeSm
                    font.weight: Font.Medium
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            CopyButton {
                width: parent.width
                variant: "primary"
                label: qsTr("Copy prompt for ChatGPT")
                copiedText: qsTr("✓ Copied, now paste it into ChatGPT")
                copy: function () { return root.chat.copyPrompt() }
            }

            ThemedLabel {
                width: parent.width
                size: "sm"
                wrapMode: Text.WordWrap
                text: qsTr("Paste it into a new ChatGPT chat. ChatGPT tells you where to click, one step at a time.")
            }

            Flow {
                width: parent.width
                spacing: Theme.spacingMd

                ThemedButton {
                    variant: "secondary"
                    text: qsTr("Open ChatGPT")
                    onClicked: Qt.openUrlExternally("https://chatgpt.com/")
                }
                ThemedButton {
                    variant: "secondary"
                    text: root.chat.testState === "testing" ? qsTr("Testing…") : qsTr("Test connection")
                    enabled: root.chat.testState !== "testing"
                    tooltip: qsTr("Checks from the internet side that ChatGPT can reach Dafin")
                    onClicked: root.chat.test()
                }
                ThemedButton {
                    variant: "destructive"
                    text: qsTr("Stop")
                    tooltip: qsTr("Closes the connection. The copied address stops working.")
                    onClicked: root.chat.stop()
                }
            }

            ThemedLabel {
                width: parent.width
                size: "sm"
                wrapMode: Text.WordWrap
                visible: root.chat.testMessage.length > 0
                color: root.chat.testState === "failed" ? Theme.c.agentAccessControls.foregroundError
                                                        : Theme.c.agentAccessControls.foreground
                text: root.chat.testMessage
            }
        }
    }

    // ---- State and the one safety switch ----

    Row {
        spacing: Theme.spacingMd
        visible: EditorState.mcp.running

        Text {
            text: qsTr("● Agent access is on")
            color: Theme.c.agentAccessControls.foreground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            anchors.verticalCenter: parent.verticalCenter
        }
        ThemedButton {
            variant: "ghost"
            text: qsTr("Turn off")
            tooltip: qsTr("No assistant can edit this project until you turn it on again")
            onClicked: EditorState.mcp.enabled = false
        }
    }

    ThemedSwitch {
        checked: EditorState.mcp.confirmIrreversible
        text: qsTr("Ask me before anything that can't be undone")
        tooltip: qsTr("Before an agent overwrites a file, replaces the project from a snapshot, changes your snapping or shortcuts, or removes protected footage, Dafin asks you first.")
        onToggled: EditorState.mcp.confirmIrreversible = checked
    }

    ThemedLabel {
        width: parent.width
        wrapMode: Text.WordWrap
        visible: EditorState.mcp.error.length > 0
        text: EditorState.mcp.error
        color: Theme.c.agentAccessControls.foregroundError
    }

    // ---- Details & security ----

    ThemedButton {
        variant: "ghost"
        glyph: root.detailsOpen ? Theme.icons.chevronDown : Theme.icons.chevronRight
        text: qsTr("Details & security")
        onClicked: root.detailsOpen = !root.detailsOpen
    }

    Column {
        width: parent.width
        spacing: Theme.spacingMd
        visible: root.detailsOpen

        ThemedLabel {
            width: parent.width
            text: qsTr("What is opened on this computer")
            tone: "default"
            size: "sm"
            font.weight: Font.Medium
        }
        ThemedLabel {
            width: parent.width
            size: "sm"
            wrapMode: Text.WordWrap
            text: qsTr("Agent access opens a small server that only programs on this computer can reach (127.0.0.1). Every request needs a secret key, which is inside the setups you copy. Access is off each time Dafin starts, unless you choose otherwise below, and an agent can never confirm the “can't be undone” questions for you: only your click can.")
        }
        ThemedLabel {
            width: parent.width
            size: "sm"
            wrapMode: Text.WordWrap
            visible: EditorState.mcp.url.length > 0
            text: qsTr("Listening on %1").arg(EditorState.mcp.url)
        }
        ThemedSwitch {
            checked: EditorState.mcp.enabled
            text: qsTr("Allow for this session")
            tooltip: qsTr("Let an assistant on this device edit this project until you turn it off or quit.")
            onToggled: EditorState.mcp.enabled = checked
        }
        ThemedSwitch {
            visible: EditorState.mcp.running || EditorState.mcp.startOnLaunch
            checked: EditorState.mcp.startOnLaunch
            text: qsTr("Start agent access when Dafin opens")
            tooltip: qsTr("Turning access off resets this.")
            onToggled: EditorState.mcp.startOnLaunch = checked
        }
        ThemedSwitch {
            checked: EditorState.mcp.logFailures
            text: qsTr("Keep a log of failed agent calls")
            tooltip: qsTr("Writes the name of each call that failed, its error and the names of its settings (never their values) to %1 on this computer. Shows which steps assistants trip over.").arg(EditorState.mcp.failureLogPath)
            onToggled: EditorState.mcp.logFailures = checked
        }
        ThemedButton {
            variant: "ghost"
            glyph: Theme.icons.refresh
            visible: EditorState.mcp.running
            text: qsTr("New key")
            tooltip: qsTr("Replace the key. Every assistant set up with the old one, ChatGPT's address included, stops working until you copy the setup again.")
            onClicked: {
                EditorState.mcp.rotateToken()
                Toasts.success(qsTr("New key made, copy the setup again"))
            }
        }

        ThemedLabel {
            width: parent.width
            text: qsTr("How ChatGPT reaches Dafin")
            tone: "default"
            size: "sm"
            font.weight: Font.Medium
        }
        ThemedLabel {
            width: parent.width
            size: "sm"
            wrapMode: Text.WordWrap
            text: qsTr("ChatGPT runs on OpenAI's servers, so it cannot reach this computer by itself. Dafin starts Cloudflare's free tunnel program (cloudflared) in the background, which gives a temporary public https address that forwards to Dafin. Only one secret path on it works, and only while the ChatGPT connection is on; anyone who has the full address can edit this project, so keep the prompt private and press Stop when you finish. Stop, New key, turning access off or quitting all close it. If Dafin downloads cloudflared, it comes from Cloudflare's official GitHub releases and runs only if its SHA-256 matches the checksum published there. Which ChatGPT plans can add a custom MCP server, and whether it may change things or only read, is decided by OpenAI.")
        }
        ThemedLabel {
            width: parent.width
            size: "sm"
            wrapMode: Text.WrapAnywhere
            visible: root.chat && root.chat.helperPath.length > 0
            text: root.chat ? qsTr("Helper: %1\n%2\nSHA-256: %3")
                              .arg(root.chat.helperPath).arg(root.chat.helperOrigin)
                              .arg(root.chat.helperChecksum) : ""
        }
        ThemedLabel {
            width: parent.width
            size: "sm"
            wrapMode: Text.WrapAnywhere
            visible: root.chat && root.chat.chatGptAddress.length > 0
            text: root.chat ? qsTr("ChatGPT address: %1").arg(root.chat.chatGptAddress) : ""
        }
        CopyButton {
            variant: "ghost"
            visible: root.chat && root.chat.chatGptAddress.length > 0
            label: qsTr("Copy only the address")
            copy: function () { return root.chat.copyAddress() }
        }
        TextArea {
            width: parent.width
            visible: root.chat && root.chat.helperLog.length > 0
            readOnly: true
            selectByMouse: true
            wrapMode: Text.WrapAnywhere
            font.family: "monospace"
            font.pixelSize: Theme.fontSizeSm
            color: Theme.c.agentAccessControls.foreground
            text: root.chat ? root.chat.helperLog.split("\n").slice(-12).join("\n") : ""
        }

        ThemedButton {
            variant: "ghost"
            glyph: root.manualOpen ? Theme.icons.chevronDown : Theme.icons.chevronRight
            text: qsTr("Manual ChatGPT setup (run the tunnel yourself)")
            onClicked: root.manualOpen = !root.manualOpen
        }
        Column {
            width: parent.width
            spacing: Theme.spacingMd
            visible: root.manualOpen

            ThemedSwitch {
                checked: EditorState.mcp.webAccess
                enabled: EditorState.mcp.running
                text: qsTr("1. Allow ChatGPT (web access)")
                tooltip: qsTr("Opens the secret address. It closes when you turn it off, turn access off or quit.")
                onToggled: EditorState.mcp.webAccess = checked
            }
            CopyButton {
                width: parent.width
                variant: "ghost"
                enabled: EditorState.mcp.webAccess
                label: qsTr("2. Copy the tunnel command, run it in a terminal")
                copy: function () { return EditorState.mcp.copyTunnelCommand() }
            }
            ThemedTextField {
                width: parent.width
                enabled: EditorState.mcp.webAccess
                placeholderText: qsTr("3. Paste the https:// address it prints")
                text: root.chatGptAddress
                onTextEdited: root.chatGptAddress = text
            }
            CopyButton {
                width: parent.width
                variant: "secondary"
                enabled: EditorState.mcp.chatGptUrl(root.chatGptAddress).length > 0
                label: qsTr("4. Copy the ChatGPT address and add it in ChatGPT")
                copy: function () { return EditorState.mcp.copyChatGptUrl(root.chatGptAddress) }
            }
        }

        ThemedLabel {
            width: parent.width
            text: qsTr("Help for the agent")
            tone: "default"
            size: "sm"
            font.weight: Font.Medium
        }
        CopyButton {
            width: parent.width
            variant: "ghost"
            label: qsTr("Copy a how-to for the agent")
            tooltip: qsTr("A short list of what the agent can do here; paste it into the chat")
            copy: function () { return EditorState.mcp.copyAgentGuide() }
        }
        CopyButton {
            width: parent.width
            variant: "ghost"
            label: qsTr("Copy one-time setup (other assistants)")
            tooltip: qsTr("Add this once to the assistant's config. Access still has to be turned on here.")
            copy: function () { return root.ensureOn() && EditorState.mcp.copyStdioSnippet() }
        }

        ThemedLabel {
            width: parent.width
            text: qsTr("Start Claude Code or Codex on a chosen model")
            tone: "default"
            size: "sm"
            font.weight: Font.Medium
        }
        ThemedLabel {
            width: parent.width
            size: "sm"
            wrapMode: Text.WordWrap
            text: qsTr("Most edits here are small, so a mid-size model is enough and a top model only uses up your limit faster. Dafin cannot change the model of an assistant that is already running; start it with the copied command. ChatGPT's model is chosen inside ChatGPT.")
        }
        ThemedComboBox {
            id: modelBox
            width: parent.width
            textRole: "label"
            valueRole: "value"
            model: [
                { label: qsTr("Claude: the app's own default"), value: "" },
                { label: qsTr("Claude Sonnet · recommended for most edits"), value: "sonnet" },
                { label: qsTr("Claude Opus · harder jobs, uses more of your limit"), value: "opus" },
                { label: qsTr("Claude Haiku · fastest and cheapest"), value: "haiku" }
            ]
            currentIndex: {
                var current = EditorState.mcp.assistantModel
                for (var i = 0; i < modelBox.model.length; ++i) {
                    if (modelBox.model[i].value === current)
                        return i
                }
                return 0
            }
            onActivated: index => EditorState.mcp.assistantModel = modelBox.model[index].value
        }
        CopyButton {
            width: parent.width
            variant: "ghost"
            label: qsTr("Copy Claude launch command")
            copy: function () { return EditorState.mcp.copyClaudeLaunchCommand() }
        }
        ModelPicker {
            width: parent.width
            options: EditorState.mcp.codexModelOptions
            current: EditorState.mcp.codexModel
            placeholder: qsTr("Codex model name")
            onPicked: value => EditorState.mcp.codexModel = value
        }
        CopyButton {
            width: parent.width
            variant: "ghost"
            label: qsTr("Copy Codex launch command")
            copy: function () { return EditorState.mcp.copyCodexLaunchCommand() }
        }
    }
}
