import QtQuick
import Drift

// Matrix Rain: the start screen backdrop (New project / Open). Visual only: no input, network or
// files. Motion stops with Reduce motion on (animation durations 0).
Rectangle {
    id: root
    property var control

    readonly property bool animated: Theme.durationFast > 0 && root.visible
    color: Theme.appBackground
    readonly property int colW: 22
    readonly property int cols: Math.min(64, Math.max(1, Math.floor(width / colW)))
    readonly property string glyphs: "ｱｲｳｴｵｶｷｸｹｺｻｼｽｾｿﾀﾁﾂﾃﾄﾅﾆﾇﾈﾉ0123456789"
    function glyph(c, r) {
        const k = Math.abs(Math.floor(Math.sin(c * 12.9898 + r * 78.233) * 43758.5453))
        return glyphs.charAt(k % glyphs.length)
    }

    Item {
        anchors.fill: parent
        opacity: 0.6
        clip: true
        Repeater {
            model: root.cols
            delegate: Item {
                id: lane
                required property int index
                x: index * root.colW + 3
                width: root.colW
                height: parent.height
                readonly property int len: 9 + (index * 7) % 10
                Column {
                    id: trail
                    y: (lane.index * 97) % Math.max(1, lane.height)
                    Repeater {
                        model: lane.len
                        delegate: Text {
                            required property int index
                            text: root.glyph(lane.index, index)
                            font.family: "monospace"
                            font.pixelSize: 16
                            color: index === lane.len - 1 ? "#E8FFEE" : Theme.primary
                            opacity: index === lane.len - 1 ? 1 : (index + 1) / lane.len * 0.8
                        }
                    }
                    SequentialAnimation on y {
                        running: root.animated
                        loops: Animation.Infinite
                        PauseAnimation { duration: (lane.index * 397) % 3500 }
                        NumberAnimation { from: -trail.height; to: lane.height; duration: 5200 + (lane.index * 613) % 4200 }
                    }
                }
            }
        }
    }

    // Dim the middle so the text on top stays easy to read.
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#00000000" }
            GradientStop { position: 0.28; color: Qt.alpha(Theme.appBackground, 0.62) }
            GradientStop { position: 0.72; color: Qt.alpha(Theme.appBackground, 0.62) }
            GradientStop { position: 1.0; color: "#00000000" }
        }
    }

}
