import QtQuick
import Drift

// Dafin: the collapsed form of the master meter. Two small level bars that stay in the timeline
// toolbar while the full meter is hidden, as in Filmora, so the level is still visible.
Item {
    id: mini

    // The MasterMeterPanel that owns the levels.
    property var panel

    readonly property real barWidth: 5

    implicitWidth: 2 * barWidth + 3
    implicitHeight: 20

    Repeater {
        model: 2
        delegate: Item {
            id: bar
            required property int index
            readonly property real level: mini.panel ? (index === 0 ? mini.panel.levelL : mini.panel.levelR) : 0
            x: index * (mini.barWidth + 3)
            width: mini.barWidth
            height: mini.height

            Rectangle {
                anchors.fill: parent
                radius: 1
                gradient: MixerZoneGradient {}
            }
            Item {
                anchors.bottom: parent.bottom
                width: parent.width
                height: mini.panel ? Math.min(1, mini.panel.ratio(bar.level)) * parent.height : 0
                clip: true
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: bar.height
                    radius: 1
                    gradient: MixerZoneGradient { vivid: true }
                }
            }
        }
    }
}
