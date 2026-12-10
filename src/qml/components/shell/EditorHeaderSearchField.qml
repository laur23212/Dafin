import QtQuick
import QtQuick.Controls.Basic
import Drift
import QtQuick.Window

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
    function focusField() {
        searchInput.forceActiveFocus()
        searchInput.selectAll()
    }
    function dismiss() {
        searchInput.text = ""
        searchPopup.close()
        searchInput.focus = false
    }

    // Dafin: the box is also the AI chat. A sentence or a question goes to the AI; a few words
    // search Dafin. Once a chat has started, clicking the box brings the conversation back until
    // the user picks Search (or starts a new chat).
    property bool chatActive: false
    readonly property bool aiOffered: Assistant.ready || LocalAi.available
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
        if (searchBox.chatActive || searchBox.looksLikeChat(text)) {
            searchBox.chatActive = true
            searchPopup.showChat()
        } else {
            searchPopup.search(text)
        }
    }
    function sendChat() {
        const text = searchInput.text.trim().replace(/^(ai|chat)[:,]?\s+/i, "")
        if (text.length === 0 || !Assistant.ready || Assistant.busy)
            return
        Assistant.send(text)
        searchInput.text = ""
    }
    // The placeholder takes turns saying Search and Chat, so people find out the box talks back.
    Timer {
        interval: 3500
        repeat: true
        running: searchBox.aiOffered && !searchInput.activeFocus && searchInput.text.length === 0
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
                onTriggered: Qt.callLater(() => ShellBridge.main.openSettings("layout"))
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
        glyph: searchPopup.opened && searchPopup.mode === "chat" || searchBox.showChatHint
               ? Theme.icons.messageCircle : Theme.icons.search
        iconSize: Theme.iconSizeMd
        iconColor: Theme.c.editorHeaderSearchField.icon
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
            if (searchBox.chatActive && Assistant.ready)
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

        // The popup never takes focus, so the field drives it.
        Keys.onUpPressed: (event) => { if (searchPopup.mode === "search") searchPopup.moveHighlight(-1); event.accepted = true }
        Keys.onDownPressed: (event) => { if (searchPopup.mode === "search") searchPopup.moveHighlight(1); event.accepted = true }
        Keys.onReturnPressed: (event) => {
            if (searchPopup.mode === "chat") searchBox.sendChat()
            else searchPopup.activate(searchPopup.highlightIndex)
            event.accepted = true
        }
        Keys.onEnterPressed: (event) => {
            if (searchPopup.mode === "chat") searchBox.sendChat()
            else searchPopup.activate(searchPopup.highlightIndex)
            event.accepted = true
        }
        Keys.onEscapePressed: (event) => { searchBox.searchFinished(); event.accepted = true }
    }

    GlobalSearchPopup {
        id: searchPopup
        y: searchBox.height + Theme.spacingMd
        x: (searchBox.width - width) / 2
        width: Math.max(searchBox.width, 480)
        onFinished: searchBox.searchFinished()
        onSearchModeRequested: {
            searchBox.chatActive = false
            searchPopup.search(searchInput.text)
            searchInput.forceActiveFocus()
        }
    }
    Connections {
        target: Assistant
        // A new chat leaves the box a search box again until the next sentence.
        function onMessagesChanged() {
            if (Assistant.messages.length === 0 && !searchPopup.opened)
                searchBox.chatActive = false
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
