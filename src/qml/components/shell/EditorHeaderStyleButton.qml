import QtQuick
import Drift

// Dafin: the header's Learn my style button. It opens a small menu (StylePopup) to choose which
// style is being edited, make a new one, remove one, and start or stop learning. Removing asks
// "are you sure" first, because it deletes what was learned in that style.
Item {
    id: styleButton
    implicitWidth: button.implicitWidth
    implicitHeight: button.implicitHeight
    width: implicitWidth
    height: implicitHeight
    anchors.verticalCenter: parent ? parent.verticalCenter : undefined

    IconButton {
        id: button
        anchors.fill: parent
        glyph: Theme.icons.wand
        variant: "ghost"
        text: qsTr("Learn my style")
        active: StyleLearner.learning || popup.opened
        tooltip: StyleLearner.learning
                 ? qsTr("Learning your %1 style — click to change style, make a new one, or stop and save").arg(StyleLearner.category)
                 : qsTr("Learn my style — click to choose the style you are editing in (now %1), make a new one, and start. Nothing leaves this computer unless you connect Google Drive (Settings › Style)").arg(StyleLearner.category)
        onClicked: popup.opened ? popup.close() : popup.open()
    }

    StylePopup {
        id: popup
        x: 0
        y: styleButton.height + Theme.spacingMd
        onRemoveRequested: name => {
            confirmRemove.styleName = name
            // After the menu has closed on screen.
            Qt.callLater(() => confirmRemove.open())
        }
    }

    ThemedDialog {
        id: confirmRemove
        property string styleName: ""
        title: qsTr("Are you sure you want to remove the style?")
        acceptText: qsTr("Remove style")
        acceptVariant: "destructive"
        preferredWidth: Theme.dialogWidthSm
        // Enter must not throw what was learned away.
        acceptOnReturn: false

        contentItem: ThemedLabel {
            width: parent ? parent.width : Theme.dialogWidthSm
            wrapMode: Text.WordWrap
            size: "sm"
            text: qsTr("Removing “%1” takes it out of the list and deletes everything Dafin learned in it. This cannot be undone.").arg(confirmRemove.styleName)
        }

        onAccepted: {
            StyleLearner.removeStyle(confirmRemove.styleName)
            confirmRemove.styleName = ""
        }
        onRejected: confirmRemove.styleName = ""
    }
}
