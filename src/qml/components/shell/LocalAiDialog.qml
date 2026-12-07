import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Drift

// Dafin: the local AI model picker as a window of its own, for when it is asked for away from the
// AI tab (Extras, AI Fill without an AI, the search-bar chat). ShellBridge "localAi".
Popup {
    id: root

    parent: Overlay.overlay
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    padding: 0
    width: Math.min(560, parent ? parent.width - Theme.spacing3xl * 2 : 560)
    height: Math.min(720, parent ? parent.height - Theme.spacing3xl * 2 : 720)
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? (parent.height - height) / 2 : 0

    background: Rectangle {
        color: Theme.panelBackground
        border.color: Theme.panelBorder
        radius: Theme.radiusMd
    }

    contentItem: ColumnLayout {
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.spacingMd
            spacing: Theme.spacingSm
            IconGlyph {
                glyph: Theme.icons.bot
                iconSize: 18
                iconColor: Theme.primary
            }
            ThemedLabel {
                Layout.fillWidth: true
                text: qsTr("Local AI: models for this computer")
                tone: "default"
                size: "base"
                font.weight: Font.DemiBold
            }
            IconButton {
                glyph: Theme.icons.x
                tooltip: qsTr("Close")
                Accessible.name: qsTr("Close")
                onClicked: root.close()
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.panelBorder }
        LocalAiModelsPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }
}
