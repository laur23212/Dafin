import QtQuick
import Drift

// Dafin: a card at the top of the 3D tab pointing at Meshy's free community models. Meshy's
// gallery has no public search API (its search is on the paid Enterprise plan, a credit per
// page), so Dafin does not list them; the card opens the gallery in the browser, and a GLB
// downloaded there drops straight into Dafin. Meshy marks those models CC0: free for any use,
// no credit needed.
Rectangle {
    id: root

    readonly property string galleryUrl: "https://www.meshy.ai/tags/3d"
    readonly property string message: qsTr("Free CC0 models and animated characters are on Meshy. Download one as "
                                           + "GLB and drag it into Dafin; drop an animation GLB onto a rigged "
                                           + "model in the preview to make it move.")

    implicitHeight: label.implicitHeight + Theme.spacingSm * 2
    radius: Theme.radiusSm
    color: Theme.c.assetsPanel.pickerBackground
    border.width: 1
    border.color: Theme.panelBorder

    IconGlyph {
        id: icon
        anchors.left: parent.left
        anchors.leftMargin: Theme.spacingSm
        anchors.verticalCenter: parent.verticalCenter
        glyph: Theme.icons.box
        iconSize: 14
        iconColor: Theme.primary
    }

    Text {
        id: label
        anchors.left: icon.right
        anchors.leftMargin: Theme.spacingSm
        anchors.right: parent.right
        anchors.rightMargin: Theme.spacingSm
        anchors.verticalCenter: parent.verticalCenter
        wrapMode: Text.WordWrap
        textFormat: Text.StyledText
        linkColor: Theme.primary
        color: Theme.panelForeground
        font.pixelSize: Theme.fontSizeSm
        text: root.message + " <a href=\"meshy\">" + qsTr("Open Meshy") + "</a>"
        onLinkActivated: Qt.openUrlExternally(root.galleryUrl)

        HoverHandler {
            cursorShape: label.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
        }
    }

    Accessible.role: Accessible.Link
    Accessible.name: root.message
}
