import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import Drift

// Results for the header search field. The field keeps focus and forwards Up/Down/Enter here;
// the popup never takes focus itself. The index is rebuilt on every open, so addon installs and
// new presets show up without listening to each catalog's change signal.
Popup {
    id: root

    property int highlightIndex: 0
    // Dafin: "search" lists results; "ask" is one line offering to send what is typed to the AI;
    // "chat" shows the AI conversation (SearchChatPanel).
    property string mode: "search"

    signal finished()
    signal searchModeRequested()
    signal sendRequested()

    padding: Theme.spacingMd
    modal: false
    dim: false
    focus: false
    closePolicy: Popup.CloseOnPressOutsideParent

    readonly property var _kindLabels: ({
        "action": qsTr("Action"),
        "command": qsTr("Command"),
        "panel": qsTr("Panel"),
        "effect": qsTr("Effect"),
        "template": qsTr("Template"),
        "stack": qsTr("Effect stack"),
        "audioEffect": qsTr("Audio FX"),
        "transition": qsTr("Transition"),
        "mask": qsTr("Mask"),
        "shape": qsTr("Shape"),
        "sticker": qsTr("Sticker"),
        "textStyle": qsTr("Text style"),
        "addon": qsTr("Add-on"),
        "control": qsTr("Control")
    })

    Connections {
        target: SearchIndex
        function onNavigateRequested(target) {
            ShellBridge.navigate(target)
        }
    }

    function showChat() {
        mode = "chat"
        if (!opened)
            open()
    }

    function showAsk() {
        mode = "ask"
        if (!opened)
            open()
    }

    function search(query) {
        mode = "search"
        if (!opened)
            SearchIndex.rebuild()
        SearchIndex.setQuery(query)
        highlightIndex = 0
        list.positionViewAtBeginning()
        if (!opened)
            open()
    }

    function moveHighlight(step) {
        if (SearchIndex.count === 0)
            return
        highlightIndex = (highlightIndex + step + SearchIndex.count) % SearchIndex.count
        list.positionViewAtIndex(highlightIndex, ListView.Contain)
    }

    function activate(index) {
        const row = list.itemAtIndex(index)
        if (!row || !row.runnable)
            return
        close()
        SearchIndex.activate(index)
        root.finished()
    }

    background: Rectangle {
        color: Theme.c.globalSearchPopup.background
        border.width: Theme.c.globalSearchPopup.borderWidth
        border.color: Theme.c.globalSearchPopup.border
        radius: Theme.c.globalSearchPopup.radius
    }

    contentItem: Item {
        implicitHeight: root.mode === "chat" ? chatPanel.implicitHeight
                        : root.mode === "ask" ? askRow.implicitHeight
                        : SearchIndex.count > 0 ? Math.min(list.contentHeight, 420) : empty.implicitHeight

        SearchChatPanel {
            id: chatPanel
            anchors.fill: parent
            visible: root.mode === "chat"
            onSearchRequested: root.searchModeRequested()
            onCloseRequested: root.close()
        }

        Rectangle {
            id: askRow
            visible: root.mode === "ask"
            width: parent.width
            implicitHeight: askText.implicitHeight + Theme.spacingMd * 2
            radius: Theme.c.globalSearchResultRow.radius
            color: Theme.c.globalSearchResultRow.backgroundHover

            Accessible.role: Accessible.Button
            Accessible.name: askText.text
            Accessible.onPressAction: root.sendRequested()

            IconGlyph {
                id: askIcon
                anchors.left: parent.left
                anchors.leftMargin: Theme.spacingLg
                anchors.verticalCenter: parent.verticalCenter
                glyph: Theme.icons.messageCircle
                iconSize: Theme.iconSizeMd
                iconColor: Theme.c.globalSearchResultRow.foregroundMuted
            }
            Text {
                id: askText
                anchors.left: askIcon.right
                anchors.right: parent.right
                anchors.leftMargin: Theme.spacingMd
                anchors.rightMargin: Theme.spacingLg
                anchors.verticalCenter: parent.verticalCenter
                text: Assistant.busy ? qsTr("The AI is still working on your last message")
                                     : qsTr("Press Enter to ask the AI (%1)").arg(Assistant.model)
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: Theme.c.globalSearchResultRow.foreground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
            }
            MouseArea {
                anchors.fill: parent
                enabled: !Assistant.busy
                cursorShape: Qt.PointingHandCursor
                onClicked: root.sendRequested()
            }
        }

        Text {
            id: empty
            visible: root.mode === "search" && SearchIndex.count === 0
            width: parent.width
            padding: Theme.spacingLg
            text: qsTr("No matches")
            color: Theme.c.globalSearchPopup.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
        }

        ListView {
            id: list
            anchors.fill: parent
            visible: root.mode === "search"
            clip: true
            spacing: 2
            boundsBehavior: Flickable.StopAtBounds
            model: SearchIndex
            ScrollBar.vertical: AppScrollBar { }

            delegate: GlobalSearchResultRow {
                highlightIndex: root.highlightIndex
                kindLabels: root._kindLabels
                onActivated: (i) => root.activate(i)
            }
        }
    }
}
