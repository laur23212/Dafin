import QtQuick
import Drift

// Voiceover record button on an audio track header.
IconGlyph {
    id: micIcon

    property int trackIndex: -1
    property bool shown: false
    readonly property bool isRecordingHere:
        EditorState.isRecordingAudio && EditorState.recordingTrackIndex === trackIndex

    visible: shown
    glyph: Theme.icons.mic
    iconSize: 16
    anchors.verticalCenter: parent.verticalCenter
    iconColor: isRecordingHere
               ? (EditorState.isAudioRecordingPaused ? Theme.c.trackHeaderMicButton.paused : Theme.c.trackHeaderMicButton.recording)
               : (micMouse.containsMouse ? Theme.c.trackHeaderMicButton.foreground : Theme.c.trackHeaderMicButton.foregroundMuted)

    Accessible.role: Accessible.Button
    Accessible.name: isRecordingHere ? qsTr("Stop recording") : qsTr("Record voiceover")

    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: micMouse.containsMouse
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: micIcon.isRecordingHere
                      ? (EditorState.isAudioRecordingPaused ? qsTr("Paused — click to finish recording") : qsTr("Recording — click to finish recording"))
                      : qsTr("Record voiceover (mic)")
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }

    MouseArea {
        id: micMouse
        anchors.fill: parent
        anchors.margins: -4
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            if (EditorState.isRecordingAudio)
                EditorState.stopAudioRecording()
            else
                EditorState.startAudioRecording(micIcon.trackIndex)
        }
    }

    SequentialAnimation on opacity {
        running: micIcon.isRecordingHere && !EditorState.isAudioRecordingPaused
        loops: Animation.Infinite
        NumberAnimation { to: 0.3; duration: 450 }
        NumberAnimation { to: 1.0; duration: 450 }
    }
}
