import QtQuick
import Drift

// Dafin: the Color Warper as one of the Video Scopes, right under the picture it changes. The grid
// and what one needs while dragging; the rest is in the Color panel's Warper tab, one click away.
Item {
    id: root

    property bool shown: false
    // Popped out into its own window, where the picture is not at hand to drag colours in.
    property bool floating: false
    // Room the tile's own type menu takes at the top left.
    property real menuWidth: 0
    property real barHeight: Theme.controlHeightSm

    readonly property var colorState: EditorState.color
    readonly property bool hasTarget: !!colorState.target.hasTarget
    readonly property string warp: hasTarget && colorState.target.params ? (colorState.target.params.warp || "") : ""
    property bool locked: false

    Row {
        id: bar
        anchors.right: parent.right
        visible: root.hasTarget
        height: root.barHeight
        spacing: 0
        // The least needed go first when the tile is narrow.
        readonly property int room: Math.floor((root.width - root.menuWidth) / root.barHeight)

        IconButton {
            visible: bar.room >= 5 && !root.floating
            glyph: Theme.icons.pipette
            tooltip: qsTr("Drag colors in the picture")
            buttonSize: root.barHeight
            onClicked: pictureLoader.open()
        }
        IconButton {
            visible: bar.room >= 4
            glyph: root.locked ? Theme.icons.lock : Theme.icons.lockOpen
            active: root.locked
            tooltip: root.locked ? qsTr("Auto Lock is on: only the dragged point moves")
                                 : qsTr("Auto Lock: keep the colors around the dragged point still")
            buttonSize: root.barHeight
            onClicked: root.locked = !root.locked
        }
        IconButton {
            visible: bar.room >= 2
            glyph: Theme.icons.layoutGrid
            active: canvas.tone
            tooltip: canvas.tone ? qsTr("Show hue and saturation") : qsTr("Show color and brightness")
            buttonSize: root.barHeight
            onClicked: canvas.tone = !canvas.tone
        }
        IconButton {
            visible: bar.room >= 3
            glyph: Theme.icons.reset
            enabled: root.warp.length > 0
            tooltip: qsTr("Reset the Color Warper")
            buttonSize: root.barHeight
            onClicked: root.colorState.resetGroup("Color Warper")
        }
        IconButton {
            glyph: Theme.icons.sliders
            tooltip: qsTr("All Color Warper controls")
            buttonSize: root.barHeight
            onClicked: ShellBridge.navigate("panel:color#tab=5")
        }
    }

    ColorWarpCanvas {
        id: canvas
        anchors.top: bar.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: Theme.spacingXs
        anchors.horizontalCenter: parent.horizontalCenter
        // The web is round; the tone grid takes all the width there is.
        width: tone ? parent.width : Math.min(parent.width, height)
        visible: root.hasTarget
        shown: root.shown && root.hasTarget
        lock: root.locked ? 1 : 0
        text: root.warp
        onBegan: root.colorState.beginEdit(qsTr("Warp colors"))
        onChanged: text => root.colorState.setText("warp", text)
        onEnded: root.colorState.commitEdit()
    }

    Text {
        anchors.centerIn: parent
        width: parent.width - Theme.spacingLg * 2
        visible: !root.hasTarget
        text: qsTr("Select a clip to warp its colors")
        color: Theme.c.scopes.label
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
    }

    Loader {
        id: pictureLoader
        active: false
        function open() {
            active = true
            item.open()
        }
        sourceComponent: ColorWarpPicture { plot: canvas.plot }
    }
}
