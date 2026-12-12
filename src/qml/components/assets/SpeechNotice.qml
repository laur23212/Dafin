import QtQuick
import Drift

// Dafin: a short boxed note in the speech tools: what is missing or what happened, with at most
// one button that fixes it (usually "open this in Extras").
Rectangle {
    id: root

    property string text: ""
    property bool warning: false
    property string buttonText: ""
    property string buttonGlyph: Theme.icons.puzzle
    property string buttonTooltip: ""
    signal buttonClicked()
    signal dismissed()

    width: parent ? parent.width : implicitWidth
    implicitHeight: column.implicitHeight + Theme.spacingMd * 2
    radius: Theme.c.speechTab.meterRadius * 2
    color: Theme.c.speechTab.meterBackground
    border.width: 1
    border.color: root.warning ? Theme.c.speechTab.destructive : "transparent"

    Column {
        id: column
        x: Theme.spacingMd
        y: Theme.spacingMd
        width: root.width - Theme.spacingMd * 2
        spacing: Theme.spacingSm

        Row {
            width: parent.width
            spacing: Theme.spacingSm

            AiHint {
                width: parent.width - closeButton.width - parent.spacing
                warning: root.warning
                text: root.text
                color: root.warning ? Theme.c.speechTab.destructive : Theme.c.speechTab.foreground
            }

            IconButton {
                id: closeButton
                glyph: Theme.icons.x
                tooltip: qsTr("Hide")
                onClicked: root.dismissed()
            }
        }

        ThemedButton {
            visible: root.buttonText.length > 0
            text: root.buttonText
            glyph: root.buttonGlyph
            variant: "secondary"
            tooltip: root.buttonTooltip
            onClicked: root.buttonClicked()
        }
    }
}
