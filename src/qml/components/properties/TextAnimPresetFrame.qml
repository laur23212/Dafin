import QtQuick
import Drift

Rectangle {
    property string slot: "in"
    property string presetId: ""
    property bool selected: false
    property bool playing: false
    property real tileWidth: 104
    readonly property alias hovered: tileHover.hovered
    signal clicked()
    id: root
    width: root.tileWidth
    height: Math.round(root.tileWidth * 58 / 104)
    radius: Theme.c.textAnimPresetFrame.radius
    color: Theme.c.textAnimPresetFrame.background
    border.width: root.selected ? Theme.c.textAnimPresetFrame.borderWidthFocus : Theme.c.textAnimPresetFrame.borderWidth
    border.color: root.selected ? Theme.c.textAnimPresetFrame.borderSelected
                                : (tileHover.hovered ? Theme.c.textAnimPresetFrame.borderHover : Theme.c.textAnimPresetFrame.border)
    clip: true

    Behavior on border.color {
        ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    readonly property string spriteBase: root.presetId.length > 0
                                         ? "image://textanim/" + root.slot + "/" + root.presetId + "?w=104&h=58"
                                         : ""

    Image {
        anchors.fill: parent
        anchors.margins: 1
        visible: root.presetId.length > 0 && !player.ready
        source: root.spriteBase.length > 0 ? root.spriteBase + "&still=1" : ""
        fillMode: Image.PreserveAspectFit
        asynchronous: true
    }

    // Dafin: the playing tile runs the preset over its own window (an entrance and a short hold,
    // an exit, or one loop period) at real speed and the project's frame rate, drawn by the text
    // painter in the background (CardFramePlayer), instead of a 24-frame sheet stepped at 12 fps.
    CardFramePlayer {
        id: player
        anchors.fill: parent
        anchors.margins: 1
        source: "textanim"
        key: root.presetId.length > 0 ? root.slot + "/" + root.presetId : ""
        fps: EditorState.projectFile ? EditorState.projectFile.projectFps() : 30
        playing: root.playing && root.presetId.length > 0
    }

    Text {
        anchors.centerIn: parent
        visible: root.presetId.length === 0
        text: qsTr("None")
        color: Theme.c.textAnimPresetFrame.foregroundMuted
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeXs
    }

    // A tap synthesises hover on a phone, so hover only means anything with a pointer.
    HoverHandler { id: tileHover; enabled: !Theme.touchUi }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            Haptics.select()
            root.clicked()
        }
    }
}
