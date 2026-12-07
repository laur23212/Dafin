import QtQuick
import Drift

// Mic gain slider and its percent readout.
Item {
    id: gainContainer
    property real sliderWidth: 65
    width: gainRow.implicitWidth
    height: 24
    anchors.verticalCenter: parent.verticalCenter

    Row {
        id: gainRow
        anchors.verticalCenter: parent.verticalCenter
        spacing: 4

        IconGlyph {
            glyph: Theme.icons.volumeHigh
            iconSize: 13
            iconColor: Theme.c.voiceoverGainControl.icon
            anchors.verticalCenter: parent.verticalCenter
        }

        ThemedSlider {
            id: gainSlider
            label: qsTr("Mic gain")
            width: gainContainer.sliderWidth
            anchors.verticalCenter: parent.verticalCenter
            from: 0.0
            to: 2.0
            value: EditorState.audioRecordGain
            onMoved: EditorState.setAudioRecordGain(value)
            valueFormatter: function (v) {
                return Math.round(v * 100) + "%"
            }
        }

        Text {
            text: Math.round(EditorState.audioRecordGain * 100) + "%"
            font.family: Theme.monoFontFamily
            font.pixelSize: 10
            color: Theme.c.voiceoverGainControl.foregroundMuted
            width: 32
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: gainMouse.containsMouse
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: qsTr("Voice input gain: %1% (adjust voice level)").arg(Math.round(EditorState.audioRecordGain * 100))
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }

    MouseArea {
        id: gainMouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
    }
}
