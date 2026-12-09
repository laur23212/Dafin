import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: a header button that drops a menu (File, Edit, Tools). Its children are the menu's.
Item {
    id: menuButton
    property alias glyph: button.glyph
    property alias text: button.text
    default property alias entries: menu.contentData
    readonly property alias menu: menu
    signal aboutToShow()

    implicitWidth: button.implicitWidth
    implicitHeight: button.implicitHeight
    width: implicitWidth
    height: implicitHeight
    anchors.verticalCenter: parent ? parent.verticalCenter : undefined

    IconButton {
        id: button
        anchors.fill: parent
        variant: "ghost"
        active: menu.opened
        onClicked: menu.opened ? menu.close() : menu.open()
    }

    ThemedContextMenu {
        id: menu
        implicitWidth: 270
        x: 0
        y: menuButton.height + Theme.spacingMd
        // A press on the button itself is left to the button, which closes the menu.
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        onAboutToShow: menuButton.aboutToShow()
    }
}
