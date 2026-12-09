import QtQuick
import QtQuick.Window
import Drift

Item {
    property string fontFamily: ""
    property real cellWidth: 40
    property real cellHeight: 40
    signal picked(string emoji, string name)
    id: cell
    required property var modelData
    width: cellWidth
    height: cellHeight

    Rectangle {
        anchors.fill: parent
        anchors.margins: 2
        radius: Theme.c.emojiGridCell.radius
        color: cellDrag.hovered ? Theme.c.emojiGridCell.backgroundHover : "transparent"

        Behavior on color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }

        // Dafin: a picture, not text in the 43 MB colour emoji font. ~1,900 cells of that text froze
        // the window for seconds on opening the picker and kept it laggy after. The picture is the
        // same 160 px glyph an emoji clip is made from, drawn off the GUI thread by the "emoji"
        // image provider and kept on disk after the first time.
        Image {
            id: glyphPicture
            anchors.centerIn: parent
            width: Math.round(cell.cellWidth * 0.7)
            height: width
            visible: cell.fontFamily.length > 0
            source: cell.fontFamily.length > 0
                    ? "image://emoji/" + encodeURIComponent(cell.modelData.emoji) : ""
            sourceSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio),
                                Math.ceil(width * Screen.devicePixelRatio))
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            smooth: true
            opacity: status === Image.Ready ? 1 : 0

            Behavior on opacity {
                NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
            }
        }
    }

    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: cellDrag.hovered && !cellDrag.active
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: cell.modelData.name
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }

    // Draggable on the desktop; on the phone this grid is a modal popup, which a
    // lifted card cannot leave, so there it stays tap-to-add.
    AssetDragSource {
        id: cellDrag
        anchors.fill: parent
        kind: "emoji"
        payload: cell.modelData.emoji
        label: cell.modelData.name
        liftEnabled: false
        onTapped: cell.picked(cell.modelData.emoji, cell.modelData.name)
    }
}
