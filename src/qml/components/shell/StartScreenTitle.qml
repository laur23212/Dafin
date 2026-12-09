import QtQuick
import Drift
import "StartScreenMessages.js" as Messages

Column {
    id: root
    width: parent.width
    spacing: Theme.spacingSm

    // Dafin: the line under the title is a random message (StartScreenMessages.js), like the
    // splash text on Minecraft's title screen, with a button beside it for another one.
    //
    // What is shown, in order: the Christmas greeting on 25-27 December; "Check for updates" while
    // an update is waiting; otherwise a random message. Each of those is held in its own property so
    // a binding that re-runs (the update check finishing a moment after the screen opens) does not
    // roll the dice again. Once the button is pressed, `chosen` holds the user's pick and wins.
    readonly property string greeting: Messages.christmasGreeting(new Date())
    readonly property string firstRandom: Messages.pick("", EditorState.preferences.lowSpecMode)
    property string chosen: ""

    readonly property string message: chosen !== "" ? chosen
                                    : greeting !== "" ? greeting
                                    : Updates.updateAvailable ? qsTr("Check for updates")
                                    // Only if the list were ever empty: the tagline this line used to be.
                                    : firstRandom !== "" ? firstRandom
                                    : qsTr("Create polished videos fast")

    function shuffle() {
        const next = Messages.pick(root.message, EditorState.preferences.lowSpecMode)
        if (next !== "")
            root.chosen = next
    }

    Text {
        text: "Dafin"
        color: Theme.c.startScreenTitle.foreground
        font.family: Theme.fontFamily
        font.pixelSize: 44
        font.weight: Font.Bold
    }

    Item {
        width: parent.width
        height: Math.max(messageText.height, shuffleButton.height)

        // Natural width of the message on one line: lets the label hug its text (so the button sits
        // right after it) and still wrap when the window is too narrow for the whole line.
        TextMetrics {
            id: oneLine
            text: root.message
            font: messageText.font
        }

        Text {
            id: messageText
            width: Math.min(Math.ceil(oneLine.advanceWidth),
                            parent.width - shuffleButton.width - Theme.spacingSm)
            text: root.message
            color: Theme.c.startScreenTitle.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: 20
            wrapMode: Text.WordWrap
        }

        IconButton {
            id: shuffleButton
            x: messageText.width + Theme.spacingSm
            // Centred on the message's first line, so it stays put if the message wraps.
            y: Math.max(0, (messageText.contentHeight / Math.max(1, messageText.lineCount) - height) / 2)
            glyph: Theme.icons.shuffle
            variant: "ghost"
            tooltip: qsTr("Show another message")
            onClicked: root.shuffle()
        }
    }
}
