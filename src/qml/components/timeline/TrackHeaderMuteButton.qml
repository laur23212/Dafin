import QtQuick
import Drift

// Mute toggle on a video or audio track header.
IconGlyph {
    id: muteGlyph

    property int trackIndex: -1
    property bool shown: false
    property bool trackMuted: false

    visible: shown
    glyph: trackMuted ? Theme.icons.volumeOff : Theme.icons.volumeHigh
    iconSize: 16
    iconColor: trackMuted ? Theme.c.trackHeaderMuteButton.destructive : Theme.c.trackHeaderMuteButton.foregroundMuted
    anchors.verticalCenter: parent.verticalCenter

    // The tooltip above never renders on touch, so the same string has to
    // reach tooling and screen readers through the accessible name instead.
    Accessible.role: Accessible.CheckBox
    Accessible.name: trackMuted ? qsTr("Unmute track") : qsTr("Mute track")
    Accessible.checked: trackMuted
    Accessible.onToggleAction: muteMouse.clicked(null)

    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: muteMouse.containsMouse
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: muteGlyph.trackMuted ? qsTr("Unmute track") : qsTr("Mute track")
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }

    MouseArea {
        id: muteMouse
        anchors.fill: parent
        anchors.margins: -4
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            Haptics.toggle(!muteGlyph.trackMuted)
            EditorState.setTrackMuted(muteGlyph.trackIndex, !muteGlyph.trackMuted)
        }
    }
}
