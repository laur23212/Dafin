import QtQuick
import Drift

// Shared style-pack thumbnail: dark canvas so light glyphs stay legible in both themes.
//
// Dafin: while hovered the card plays the title — entrance, hold and exit over three seconds,
// looping — drawn by the same text painter as the timeline, at its real speed and the project's
// frame rate (CardFramePlayer: frames drawn ahead in the background, no blink while they render).
Item {
    id: root

    property string presetId: ""
    property bool selected: false
    property bool hovered: false
    // Off where a card is too small to read the motion, or many cards would animate at once.
    property bool animateOnHover: true
    // Bumped by the owner when the template behind presetId changes, so stale frames are dropped.
    property int revision: 0

    // Landscape cards match the properties picker; assets can size freely.
    implicitWidth: 120
    implicitHeight: Math.round(implicitWidth * 0.5)

    readonly property bool playing: root.animateOnHover && root.hovered && root.presetId.length > 0

    Rectangle {
        anchors.fill: parent
        radius: Theme.c.textStylePackThumb.radius
        color: Theme.c.textStylePackThumb.background
        border.width: root.selected ? Theme.c.textStylePackThumb.borderWidthFocus : Theme.c.textStylePackThumb.borderWidth
        border.color: root.selected ? Theme.c.textStylePackThumb.borderSelected
                                    : (root.hovered ? Theme.c.textStylePackThumb.borderHover : Theme.c.textStylePackThumb.border)
        clip: true

        Behavior on border.color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }

        Image {
            id: still
            anchors.fill: parent
            anchors.margins: 4
            visible: root.presetId.length > 0 && !player.ready
            asynchronous: true
            fillMode: Image.Pad
            source: root.presetId.length > 0 ? ("image://textstyle/" + root.presetId) : ""
            sourceSize.width: Math.max(1, Math.round(width))
            sourceSize.height: Math.max(1, Math.round(height))
        }

        CardFramePlayer {
            id: player
            anchors.fill: still
            source: "textstyle"
            key: root.presetId
            revision: root.revision
            // Starts a little in, so the first frame already shows text.
            startAt: 0.4
            // The rate the big preview plays at (clamped to 60).
            fps: EditorState.projectFile ? EditorState.projectFile.projectFps() : 30
            playing: root.playing
        }

        Text {
            anchors.centerIn: parent
            visible: root.presetId.length === 0
            text: qsTr("Custom")
            color: Theme.c.textStylePackThumb.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }
}
