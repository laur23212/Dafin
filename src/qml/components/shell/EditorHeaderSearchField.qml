import QtQuick
import QtQuick.Controls.Basic
import Drift
import QtQuick.Window
import "ChatBrief.js" as ChatBrief

// --- Centre: workspace switcher + global search -------------------------
// One bar, two targets: the left segment switches workspaces, the rest is the search field.
// An empty search lists the workspaces too, so switching works from the keyboard.
Rectangle {
    id: searchBox
    signal exportRequested()
    signal downloadsRequested()
    signal languageRequested()
    signal videoSizeRequested()
    signal searchFinished()
    // The search shortcut: always the search, also while a conversation exists (a click on the
    // box is what opens that).
    function focusField() {
        searchBox.searchVisit = true
        searchInput.forceActiveFocus()
        searchInput.selectAll()
        if (searchPopup.visible && searchPopup.mode === "chat")
            searchPopup.search(searchInput.text)
        else
            searchBox.route(searchInput.text)
    }
    function dismiss() {
        searchInput.text = ""
        searchPopup.close()
        searchInput.focus = false
    }

    // Dafin: the box is also the AI chat. A sentence or a question goes to the AI; a few words
    // search Dafin. Sent from the box, the conversation stays closed: the box itself says what the
    // AI is doing, then shows the start of its reply (ChatBrief.js). While there is a conversation,
    // clicking the box always opens it, whatever the box was used for before.
    readonly property bool hasChat: Assistant.messages.length > 0
    // The user asked for the search (its shortcut, or Search in the chat): until the popup closes.
    property bool searchVisit: false
    // The × on the brief hides it until the conversation moves on.
    property int briefHiddenAt: -1
    readonly property var brief: ChatBrief.brief(Assistant.messages, Assistant.busy,
                                                 (Assistant.question.id || "").length > 0
                                                 ? Assistant.question.text : "")
    readonly property bool briefShown: hasChat && brief.state !== "" && !searchPopup.visible
                                       && !searchInput.activeFocus && searchInput.text.length === 0
                                       && briefHiddenAt !== Assistant.messages.length
    readonly property string briefText: {
        switch (brief.state) {
        case "question": return qsTr("The AI asks: %1").arg(brief.text)
        case "working": return brief.text.length > 0 ? brief.text : qsTr("The AI is working…")
        case "done": return qsTr("Done. Click to see what changed")
        default: return brief.text
        }
    }
    readonly property bool aiOffered: Assistant.ready || LocalAi.available
    // Dafin: the conversation lives in the floating chat window (AssistantWindow); the box only
    // starts it. The web build keeps the conversation in the popup under the box.
    readonly property bool useChatWindow: Qt.platform.os !== "wasm"
    property bool showChatHint: false
    function looksLikeChat(text) {
        const t = text.trim()
        if (t.length === 0)
            return false
        if (/\?$/.test(t) || /^(ai|chat)[:,]?\s/i.test(t))
            return true
        return t.split(/\s+/).length >= 4
    }
    function route(text) {
        // An open conversation keeps the box as its text box, whatever is typed.
        if (searchPopup.visible && searchPopup.mode === "chat" && (hasChat || Assistant.ready))
            return
        if (searchBox.looksLikeChat(text)) {
            // Without an AI the chat panel is what offers to set one up.
            if (Assistant.ready)
                searchPopup.showAsk()
            else
                searchPopup.showChat()
        } else if (hasChat && !searchVisit && !searchBox.useChatWindow) {
            searchPopup.showChat()
        } else {
            searchPopup.search(text)
        }
    }
    function openChat() {
        if (searchBox.useChatWindow && Assistant.ready) {
            searchPopup.close()
            ShellBridge.chatWindowRequested("show", "")
            return
        }
        searchBox.searchVisit = false
        searchInput.forceActiveFocus()
        searchPopup.showChat()
    }
    function sendChat() {
        const text = searchInput.text.trim().replace(/^(ai|chat)[:,]?\s+/i, "")
        if (text.length === 0 || !Assistant.ready || Assistant.busy)
            return
        // An open question is answered only by its buttons, which are in the conversation.
        if ((Assistant.question.id || "").length > 0) {
            if (searchBox.useChatWindow) {
                searchBox.searchFinished()
                ShellBridge.chatWindowRequested("show", "")
            } else {
                searchPopup.showChat()
            }
            return
        }
        if (searchBox.useChatWindow) {
            // The window shows the answer; the box goes back to searching.
            searchInput.text = ""
            searchBox.searchFinished()
            ShellBridge.chatWindowRequested("send", text)
            return
        }
        const fromBox = searchPopup.mode !== "chat"
        Assistant.send(text)
        searchInput.text = ""
        // Closes the popup and gives the keyboard back to the editor; the brief takes over the box.
        if (fromBox)
            searchBox.searchFinished()
    }
    // The placeholder takes turns saying Search and Chat, so people find out the box talks back.
    Timer {
        interval: 3500
        repeat: true
        running: searchBox.aiOffered && !searchInput.activeFocus && searchInput.text.length === 0
                 && !searchBox.briefShown
        onTriggered: searchBox.showChatHint = !searchBox.showChatHint
        onRunningChanged: if (!running) searchBox.showChatHint = false
    }
    implicitHeight: Theme.controlHeight
    radius: Theme.c.editorHeaderSearchField.radius
    color: Theme.c.editorHeaderSearchField.background
    border.width: searchInput.activeFocus ? Theme.c.editorHeaderSearchField.borderWidthFocus
                                          : Theme.c.editorHeaderSearchField.borderWidth
    border.color: Theme.c.editorHeaderSearchField.border

    // Dafin: the menu entry of the open workspace; one of Dafin's layouts (Settings > Layout) shows as Dafin.
    readonly property string activeWorkspaceName: {
        const list = Workspaces.menuWorkspaces
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === Workspaces.activeMenuId)
                return list[i].name
        }
        return ""
    }

    Item {
        id: workspaceSegment
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: workspaceRow.implicitWidth + Theme.spacingXl * 2

        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Workspace: %1").arg(searchBox.activeWorkspaceName)

        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            radius: Math.max(0, searchBox.radius - 2)
            color: Theme.c.editorHeaderSearchField.workspaceBackgroundHover
            visible: workspaceArea.containsMouse || workspaceMenu.opened
        }

        Row {
            id: workspaceRow
            anchors.left: parent.left
            anchors.leftMargin: Theme.spacingXl
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.spacingSm

            Text {
                text: qsTr("Workspace:")
                color: Theme.c.editorHeaderSearchField.workspacePrefix
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                text: searchBox.activeWorkspaceName
                color: Theme.c.editorHeaderSearchField.workspaceForeground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.Medium
                anchors.verticalCenter: parent.verticalCenter
            }

            IconGlyph {
                glyph: Theme.icons.chevronsUpDown
                iconSize: Theme.iconSizeSm
                iconColor: Theme.c.editorHeaderSearchField.icon
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
        // panel and most never show. visible is bound after creation so the reveal delay still applies.
        Loader {
            id: tipLoader
            visible: false
            readonly property bool want: workspaceArea.containsMouse && !workspaceMenu.opened
            property bool made: false
            onWantChanged: if (want) made = true
            active: made || want
            sourceComponent: Component {
                ThemedToolTip {
                    parent: tipLoader.parent
                    text: qsTr("Switch workspace")
                    Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
                }
            }
        }

        MouseArea {
            id: workspaceArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: workspaceMenu.popup(0, searchBox.height + Theme.spacingMd)
        }

        // Dafin: right-click Dafin in the menu above for this; the layouts themselves live on the
        // Layout page of Settings, so the menu stays a short list of workspaces.
        ThemedContextMenu {
            id: layoutMenu
            implicitWidth: 188

            ThemedMenuItem {
                text: qsTr("Change layout…")
                icon.name: Theme.icons.sliders
                onTriggered: Qt.callLater(() => ShellBridge.main.openLayoutMenu())
            }
        }

        ThemedContextMenu {
            id: workspaceMenu
            implicitWidth: 340

            Instantiator {
                model: Workspaces.menuWorkspaces

                ThemedMenuItem {
                    id: entry
                    required property var modelData
                    // An entry that has layouts to pick from says how, next to its name.
                    readonly property bool hasLayouts: Workspaces.layoutsFor(modelData.id).length > 1
                    text: modelData.name
                    hintText: hasLayouts ? qsTr("Right-click to change layout") : ""
                    icon.name: modelData.id === Workspaces.activeMenuId ? Theme.icons.check : ""
                    onTriggered: Workspaces.activeId = Workspaces.entryFor(modelData.id)

                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        enabled: entry.hasLayouts
                        onTapped: {
                            workspaceMenu.close()
                            Qt.callLater(() => layoutMenu.popup())
                        }
                    }
                }

                onObjectAdded: (index, object) => workspaceMenu.insertItem(index, object)
                onObjectRemoved: (index, object) => workspaceMenu.removeItem(object)
            }

            ThemedMenuSeparator { }

            ThemedMenuItem {
                text: qsTr("Change layout…")
                icon.name: Theme.icons.sliders
                onTriggered: Qt.callLater(() => ShellBridge.main.openLayoutMenu())
            }

            ThemedMenuItem {
                text: qsTr("Customize layouts in Settings…")
                icon.name: Theme.icons.sliders
                onTriggered: Qt.callLater(() => ShellBridge.main.openSettings("workspaces"))
            }
        }
    }

    Rectangle {
        id: segmentDivider
        anchors.left: workspaceSegment.right
        anchors.verticalCenter: parent.verticalCenter
        width: 1
        height: parent.height - Theme.spacingMd * 2
        color: Theme.c.editorHeaderSearchField.divider
    }

    IconGlyph {
        id: searchLens
        anchors.left: segmentDivider.right
        anchors.leftMargin: Theme.spacingLg
        anchors.verticalCenter: parent.verticalCenter
        glyph: searchPopup.visible && searchPopup.mode !== "search" || searchBox.briefShown
               || searchBox.showChatHint
               ? Theme.icons.messageCircle : Theme.icons.search
        iconSize: Theme.iconSizeMd
        iconColor: Theme.c.editorHeaderSearchField.icon
    }

    // Dafin: pressing the magnifying glass or the speech bubble opens the Search / Chat popup, so the
    // conversation (or the search) can be read without typing and sending something first. The bubble
    // opens the chat, the magnifying glass the search; the tabs at the top of the popup switch.
    MouseArea {
        anchors.fill: searchLens
        anchors.margins: -Theme.spacingSm
        cursorShape: Qt.PointingHandCursor
        Accessible.role: Accessible.Button
        Accessible.name: searchLens.glyph === Theme.icons.messageCircle ? qsTr("Open the AI chat") : qsTr("Open search")
        onClicked: {
            if (searchPopup.visible)
                return
            if (searchLens.glyph === Theme.icons.messageCircle && searchBox.aiOffered) {
                searchBox.openChat()
            } else {
                searchBox.searchVisit = true
                searchInput.forceActiveFocus()
                searchPopup.search(searchInput.text)
            }
        }
    }

    TextField {
        id: searchInput
        anchors.left: searchLens.right
        anchors.right: parent.right
        anchors.leftMargin: Theme.spacingMd
        anchors.rightMargin: Theme.spacingXl
        anchors.verticalCenter: parent.verticalCenter
        background: null
        leftPadding: 0
        rightPadding: 0
        color: Theme.c.editorHeaderSearchField.foreground
        placeholderText: {
            if (searchBox.briefShown)
                return ""
            if (searchPopup.visible && searchPopup.mode === "chat" && Assistant.ready)
                return qsTr("Message the AI…")
            if (searchBox.showChatHint)
                return qsTr("Chat with AI: type a question")
            const keys = EditorState.shortcutFor("search")
            return keys.length > 0 ? qsTr("Search  %1").arg(Theme.shortcutDisplay(keys))
                                   : qsTr("Search")
        }
        placeholderTextColor: Theme.c.editorHeaderSearchField.placeholder
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeSm
        selectByMouse: true
        selectedTextColor: Theme.c.editorHeaderSearchField.selectionForeground
        selectionColor: Theme.c.editorHeaderSearchField.selection

        onTextEdited: searchBox.route(text)
        onActiveFocusChanged: if (activeFocus) searchBox.route(text)
        // Clicking elsewhere can close the popup and leave the keyboard here, so the next click on
        // the box changes no focus: without this it opened nothing.
        onPressed: if (!searchPopup.visible) searchBox.route(text)

        // The popup never takes focus, so the field drives it.
        Keys.onUpPressed: (event) => { if (searchPopup.mode === "search") searchPopup.moveHighlight(-1); event.accepted = true }
        Keys.onDownPressed: (event) => { if (searchPopup.mode === "search") searchPopup.moveHighlight(1); event.accepted = true }
        Keys.onReturnPressed: (event) => {
            if (searchPopup.mode !== "search") searchBox.sendChat()
            else searchPopup.activate(searchPopup.highlightIndex)
            event.accepted = true
        }
        Keys.onEnterPressed: (event) => {
            if (searchPopup.mode !== "search") searchBox.sendChat()
            else searchPopup.activate(searchPopup.highlightIndex)
            event.accepted = true
        }
        Keys.onEscapePressed: (event) => { searchBox.searchFinished(); event.accepted = true }
    }

    // Dafin: the conversation in one line, over the empty field. Clicking it opens the conversation.
    Item {
        id: briefRow
        visible: searchBox.briefShown
        anchors.left: searchLens.right
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.leftMargin: Theme.spacingMd
        anchors.rightMargin: Theme.spacingSm

        Accessible.role: Accessible.Button
        Accessible.name: qsTr("AI chat: %1").arg(searchBox.briefText)
        Accessible.onPressAction: searchBox.openChat()

        Text {
            anchors.left: parent.left
            anchors.right: briefClose.left
            anchors.rightMargin: Theme.spacingSm
            anchors.verticalCenter: parent.verticalCenter
            text: searchBox.briefText
            textFormat: Text.PlainText
            elide: Text.ElideRight
            maximumLineCount: 1
            color: searchBox.brief.state === "error" ? Theme.destructive
                 : searchBox.brief.state === "working" ? Theme.c.editorHeaderSearchField.placeholder
                 : Theme.c.editorHeaderSearchField.foreground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: searchBox.openChat()
        }
        IconButton {
            id: briefClose
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            buttonSize: Math.min(Theme.iconButtonSize, searchBox.height - 4)
            iconSize: Theme.iconSizeSm
            glyph: Theme.icons.x
            tooltip: qsTr("Hide until the AI's next message")
            Accessible.name: tooltip
            onClicked: searchBox.briefHiddenAt = Assistant.messages.length
        }
    }

    GlobalSearchPopup {
        id: searchPopup
        y: searchBox.height + Theme.spacingMd
        x: (searchBox.width - width) / 2
        width: Math.max(searchBox.width, 480)
        onFinished: searchBox.searchFinished()
        onClosed: searchBox.searchVisit = false
        onSendRequested: searchBox.sendChat()
        onSearchModeRequested: {
            searchBox.searchVisit = true
            searchPopup.search(searchInput.text)
            searchInput.forceActiveFocus()
        }
    }

    Connections {
        target: ShellBridge
        function onDialogRequested(name, params) {
            switch (name) {
            case "export": searchBox.exportRequested(); break
            case "downloads": searchBox.downloadsRequested(); break
            case "language": searchBox.languageRequested(); break
            case "videoSize": searchBox.videoSizeRequested(); break
            case "mobileShell": ShellBridge.main.switchShell("mobile"); break
            }
        }
    }
}
