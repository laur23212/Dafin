import QtQuick
import Drift

// Dafin: Filmora's slim master volume meter. Two bars (L, R) with a dB scale, docked at the right
// edge of the timeline, so in the big-preview layout it sits right beside the preview. It reads
// the master output without consuming the mixer's peaks, so it can run next to the mixer strip.
// The scale is linear in dB from 0 at the top to -60 at the bottom, like Filmora's.
Rectangle {
    id: root

    readonly property bool shown: EditorState.preferences.masterMeterVisible
    readonly property real scaleMinDb: -60
    readonly property var ticks: [0, -6, -12, -18, -24, -30, -36, -42, -48, -54]
    readonly property real labelsWidth: 28
    readonly property real barWidth: 14
    readonly property real footerHeight: 26
    readonly property real topPad: 12

    property real levelL: 0
    property real levelR: 0
    property real peakL: 0
    property real peakR: 0
    property real peakTimeL: 0
    property real peakTimeR: 0

    width: shown ? 2 * barWidth + 3 * Theme.spacingSm + labelsWidth + Theme.spacingMd : 0
    visible: width > 0
    clip: true
    color: Theme.c.audioMixerStrip.background

    Behavior on width {
        NumberAnimation { duration: Theme.durationSlow; easing.type: Theme.easing }
    }

    function ratio(linear) {
        if (linear <= 0.0009)
            return 0
        const db = Math.max(scaleMinDb, Math.min(0, 20 * Math.log10(linear)))
        return 1 - db / scaleMinDb
    }

    function reset() {
        levelL = levelR = peakL = peakR = 0
    }

    // Falls back smoothly after the audio stops; polled only while something is playing.
    Timer {
        id: poll
        interval: 30
        repeat: true
        // Runs while hidden too: the collapsed mini meter in the toolbar reads the same levels.
        running: EditorState.playing || EditorState.isRecordingAudio
        onTriggered: {
            const now = Date.now()
            const m = EditorState.masterAudioLevels()
            const l = m.left, r = m.right
            root.levelL = l >= root.levelL ? l : Math.max(0, root.levelL - 0.04)
            root.levelR = r >= root.levelR ? r : Math.max(0, root.levelR - 0.04)
            if (l >= root.peakL) { root.peakL = l; root.peakTimeL = now }
            else if (now - root.peakTimeL > 1200) root.peakL = Math.max(0, root.peakL - 0.02)
            if (r >= root.peakR) { root.peakR = r; root.peakTimeR = now }
            else if (now - root.peakTimeR > 1200) root.peakR = Math.max(0, root.peakR - 0.02)
        }
        onRunningChanged: if (!running) root.reset()
    }

    Rectangle {
        anchors.left: parent.left
        width: 1
        height: parent.height
        color: Theme.c.timelineToolbar.border
    }

    Item {
        id: body
        x: Theme.spacingMd
        y: root.topPad
        width: parent.width - Theme.spacingMd
        height: parent.height - root.topPad - root.footerHeight

        Repeater {
            model: 2
            delegate: Item {
                id: bar
                required property int index
                readonly property real level: index === 0 ? root.levelL : root.levelR
                readonly property real peak: index === 0 ? root.peakL : root.peakR
                x: index * (root.barWidth + Theme.spacingSm)
                width: root.barWidth
                height: body.height

                Rectangle {
                    anchors.fill: parent
                    radius: 2
                    gradient: MixerZoneGradient {}
                }
                Item {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: Math.min(1, root.ratio(bar.level)) * parent.height
                    clip: true
                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: bar.height
                        radius: 2
                        gradient: MixerZoneGradient { vivid: true }
                    }
                }
                Rectangle {
                    visible: bar.peak > 0.001
                    width: parent.width
                    height: 2
                    y: Math.max(0, parent.height * (1 - root.ratio(bar.peak)) - 1)
                    color: bar.peak >= 1.0 ? Theme.c.mixerMeterChannel.peakHot
                                           : Theme.c.mixerMeterChannel.peak
                }
                Text {
                    anchors.top: parent.bottom
                    anchors.topMargin: 6
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: bar.index === 0 ? "L" : "R"
                    color: Theme.c.timelineToolbarTimecode.foregroundMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }
            }
        }

        Repeater {
            model: root.ticks
            delegate: Text {
                required property real modelData
                x: 2 * root.barWidth + 2 * Theme.spacingSm + 2
                y: body.height * (-modelData / -root.scaleMinDb) - height / 2
                text: modelData
                color: Theme.c.timelineToolbarTimecode.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeTiny
            }
        }
        Text {
            x: 2 * root.barWidth + 2 * Theme.spacingSm + 2
            y: body.height + 6
            text: qsTr("dB")
            color: Theme.c.timelineToolbarTimecode.foregroundMuted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
    }
}
