pragma ComponentBehavior: Bound
import QtCore
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import Drift
import "AssistantChatLogic.js" as Logic

// Dafin: the AI chat as a floating window of its own (the header's speech-bubble button, or a
// sentence typed in the search box). Move it by its top bar, resize it from any edge, hide it
// with × or Esc; it keeps its place and size. On the left, the saved conversations (hide them
// with the sidebar button); at the top, who to talk to: Dafin's own AI, or an outside assistant
// connected through Agent access, whose activity is shown instead of a chat.
// Desktop only (Main.qml); Android keeps the search-bar chat.
Window {
    id: root

    // The assistant shown: "dafin", or an id from EditorState.mcp.agents.
    property string agentId: "dafin"
    readonly property var agentList: Logic.agentOptions(Assistant.ready, Assistant.model,
                                                        EditorState.mcp.agents, qsTr("Dafin AI"))
    readonly property var agent: {
        const id = Logic.pickAgent(root.agentList, root.agentId)
        for (let i = 0; i < root.agentList.length; ++i)
            if (root.agentList[i].id === id)
                return root.agentList[i]
        return root.agentList[0]
    }
    readonly property bool dafinChat: root.agent.kind === "dafin"
    // The saved conversations on the left; hidden with the top bar's list button.
    property bool sidebarShown: true
    // False until the window has a place of its own; the first time it opens at the editor's right.
    property bool placed: false

    // Opens (or brings forward) the window; with `text`, sends it to Dafin's AI.
    function showWith(text) {
        if (!root.visible) {
            const editor = ShellBridge.main
            if (!root.placed && editor) {
                root.x = editor.x + Math.max(0, editor.width - root.width - 40)
                root.y = editor.y + 90
                root.placed = true
            }
            root.visible = true
            root.keepOnScreen()
        }
        root.raise()
        root.requestActivate()
        if (text && text.length > 0) {
            root.agentId = "dafin"
            if (Assistant.ready && !Assistant.busy)
                Assistant.send(text)
        }
        Qt.callLater(() => { if (conversation.item) conversation.item.focusComposer() })
    }
    function toggle() {
        if (root.visible && root.active)
            root.visible = false
        else
            root.showWith("")
    }

    // A saved place on a screen that is gone (a monitor unplugged) comes back on the editor's.
    function keepOnScreen() {
        const s = root.screen
        if (!s)
            return
        const left = s.virtualX
        const top = s.virtualY
        if (root.x + 80 > left + s.width || root.x + root.width < left + 80
                || root.y < top || root.y + 40 > top + s.height) {
            root.x = left + s.width - root.width - 40
            root.y = top + 80
        }
    }

    title: qsTr("Dafin AI chat")
    width: 760
    height: 620
    minimumWidth: 420
    minimumHeight: 360
    color: Theme.panelBackground
    // Above the editor, without a taskbar entry of its own; drawn without the system frame.
    flags: Qt.Tool | Qt.FramelessWindowHint
    transientParent: ShellBridge.main

    Settings {
        category: "assistantWindow"
        property alias x: root.x
        property alias y: root.y
        property alias width: root.width
        property alias height: root.height
        property alias sidebar: root.sidebarShown
        property alias placed: root.placed
        property alias agentId: root.agentId
    }

    Shortcut {
        sequence: "Esc"
        onActivated: root.visible = false
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.panelBackground
        border.width: 1
        border.color: Theme.panelBorder
    }

    // ---- Top bar: drags the window ----
    Rectangle {
        id: bar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 1
        height: 44
        color: Theme.appBackground

        Item {
            anchors.fill: parent
            DragHandler {
                target: null
                grabPermissions: PointerHandler.CanTakeOverFromAnything
                onActiveChanged: if (active) root.startSystemMove()
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.spacingSm
            anchors.rightMargin: Theme.spacingSm
            spacing: Theme.spacingXs

            IconButton {
                visible: root.dafinChat && Assistant.ready
                glyph: Theme.icons.list
                active: root.sidebarShown
                tooltip: root.sidebarShown ? qsTr("Hide chats") : qsTr("Show chats")
                Accessible.name: tooltip
                onClicked: root.sidebarShown = !root.sidebarShown
            }
            IconGlyph {
                visible: !root.dafinChat
                glyph: Theme.icons.bot
            }
            ThemedLabel {
                Layout.fillWidth: true
                elide: Text.ElideRight
                tone: "default"
                size: "sm"
                text: {
                    if (!root.dafinChat)
                        return root.agent.label
                    for (let i = 0; i < Assistant.chats.length; ++i)
                        if (Assistant.chats[i].id === Assistant.chatId)
                            return Assistant.chats[i].title
                    return qsTr("New chat")
                }
            }
            // Who to talk to: only when there is more than one.
            ThemedComboBox {
                id: agentPicker
                visible: root.agentList.length > 1
                Layout.preferredWidth: 200
                model: root.agentList.map(a => a.detail.length > 0 && a.kind === "dafin"
                                          ? a.label + " · " + a.detail : a.label)
                tooltip: qsTr("Switch assistant")
                onActivated: (index) => root.agentId = root.agentList[index].id
                // A Binding element, not a plain binding: choosing in the list sets currentIndex
                // itself, which would end a plain one, and the list changes as assistants come and go.
                Binding on currentIndex {
                    value: Math.max(0, root.agentList.findIndex(a => a.id === root.agent.id))
                }
            }
            IconButton {
                visible: root.dafinChat && Assistant.ready
                glyph: Theme.icons.plus
                tooltip: qsTr("New chat")
                Accessible.name: tooltip
                enabled: Assistant.messages.length > 0 && !Assistant.busy
                onClicked: Assistant.newChat()
            }
            IconButton {
                glyph: Theme.icons.x
                tooltip: qsTr("Hide (Esc)")
                Accessible.name: qsTr("Hide the chat")
                onClicked: root.visible = false
            }
        }
    }

    // ---- Body ----
    RowLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: bar.bottom
        anchors.bottom: parent.bottom
        anchors.margins: 1
        spacing: 0

        AssistantChatList {
            visible: root.dafinChat && root.sidebarShown && Assistant.ready
            Layout.preferredWidth: 230
            Layout.fillHeight: true
        }
        Rectangle {
            visible: root.dafinChat && root.sidebarShown && Assistant.ready
            Layout.preferredWidth: 1
            Layout.fillHeight: true
            color: Theme.panelBorder
        }
        Loader {
            id: conversation
            Layout.fillWidth: true
            Layout.fillHeight: true
            active: root.dafinChat
            visible: active
            sourceComponent: Component { AssistantConversation { } }
        }
        AssistantAgentActivity {
            visible: !root.dafinChat
            Layout.fillWidth: true
            Layout.fillHeight: true
            agent: root.agent
        }
    }

    WindowResizeGrips {
        appWindow: root
        z: 20000
    }

    Component.onCompleted: WindowBackdrop.attach(root)
}
