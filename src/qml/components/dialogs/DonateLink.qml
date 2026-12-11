import QtQuick
import Drift

// Dafin: a hyperlink that opens the donation window (DonateDialog.qml). Drop it anywhere; it brings
// its own dialog, built the first time the link is clicked. Used under "When Done" in the export
// window and in About.
Item {
    id: root

    property string text: qsTr("Did the software help you? You can support the creator")
    property int horizontalAlignment: Text.AlignHCenter

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight

    function openDonate() {
        loader.active = true
        if (loader.item)
            loader.item.openDialog()
    }

    Text {
        id: label
        width: parent.width
        horizontalAlignment: root.horizontalAlignment
        wrapMode: Text.WordWrap
        textFormat: Text.StyledText
        linkColor: Theme.primary
        color: Theme.mutedForeground
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeSm
        text: "<a href=\"donate\">" + root.text + "</a>"
        onLinkActivated: root.openDonate()
        // Keyboard users: the link text is not focusable, so the whole item is.
        Accessible.role: Accessible.Link
        Accessible.name: root.text
        Accessible.onPressAction: root.openDonate()

        HoverHandler {
            cursorShape: label.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
        }
    }

    Loader {
        id: loader
        active: false
        sourceComponent: DonateDialog { }
    }
}
