import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import Drift

// Dafin: the Color Warper on the picture itself. Press a colour in the preview and drag: the nearest
// grid point comes along, as if it had been dragged on the grid. It stays on for the next colour
// until Done, a right click or Escape. Reads the window's own picture, as ColorEyedropper does.
Popup {
    id: root

    required property var plot // ColorWarpPlot

    property var _grab: null
    property bool _grabbing: false

    parent: Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    dim: false
    closePolicy: Popup.CloseOnEscape
    background: null

    function _refresh() {
        if (_grabbing || area.dragging || !parent || !parent.parent)
            return
        _grabbing = true
        const target = parent.parent
        target.grabToImage(function (result) {
            root._grabbing = false
            root._grab = result
        }, Qt.size(Math.round(target.width * area.dpr), Math.round(target.height * area.dpr)))
    }

    onAboutToShow: {
        _grab = null
        _refresh()
    }
    onClosed: {
        area.stop()
        _grab = null
    }

    Timer {
        interval: 200
        repeat: true
        running: root.visible
        onTriggered: root._refresh()
    }

    contentItem: MouseArea {
        id: area

        readonly property real dpr: Screen.devicePixelRatio
        property bool dragging: false
        property point from: Qt.point(0, 0)

        function stop() {
            if (!dragging)
                return
            dragging = false
            root.plot.pictureEnd()
        }

        preventStealing: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: dragging ? Qt.ClosedHandCursor : Qt.CrossCursor

        onPressed: (mouse) => {
            if (mouse.button === Qt.RightButton) {
                root.close()
                return
            }
            if (!root._grab)
                return
            const color = AppController.imagePixel(root._grab.image, Math.floor(mouse.x * dpr),
                                                   Math.floor(mouse.y * dpr))
            from = Qt.point(mouse.x, mouse.y)
            dragging = root.plot.pictureBegin(color)
        }
        onPositionChanged: (mouse) => {
            if (dragging)
                root.plot.pictureMove(mouse.x - from.x, mouse.y - from.y)
        }
        onReleased: stop()
        onCanceled: stop()

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.spacing2xl + ((Overlay.overlay && Overlay.overlay.SafeArea)
                                   ? Overlay.overlay.SafeArea.margins.top : 0)
            width: hintText.implicitWidth + doneButton.width + Theme.spacing2xl * 2 + Theme.spacingMd
            height: Theme.controlHeight + Theme.spacingSm * 2
            radius: height / 2
            color: Theme.c.colorEyedropper.hintBackground
            border.width: Theme.c.colorEyedropper.hintBorderWidth
            border.color: Theme.c.colorEyedropper.hintBorder

            Text {
                id: hintText
                anchors.verticalCenter: parent.verticalCenter
                x: Theme.spacing2xl
                text: qsTr("Press a color in the picture and drag it")
                color: Theme.c.colorEyedropper.hintForeground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeSm
            }

            ThemedButton {
                id: doneButton
                anchors.right: parent.right
                anchors.rightMargin: Theme.spacingLg
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Done")
                onClicked: root.close()
            }
        }
    }
}
