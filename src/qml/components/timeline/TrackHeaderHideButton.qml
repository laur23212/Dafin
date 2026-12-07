import QtQuick
import Drift

// Hide / bypass toggle. On a transform layer the eye bypasses the layer, not the tracks under it.
IconGlyph {
    id: hideGlyph

    property int trackIndex: -1
    property bool shown: false
    property bool trackHidden: false
    property string hideLabel: ""

    visible: shown
    glyph: trackHidden ? Theme.icons.eyeOff : Theme.icons.eye
    iconSize: 16
    iconColor: trackHidden ? Theme.c.trackHeaderHideButton.destructive : Theme.c.trackHeaderHideButton.foregroundMuted
    anchors.verticalCenter: parent.verticalCenter

    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: hideMouse.containsMouse
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: hideGlyph.hideLabel
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }

    Accessible.role: Accessible.CheckBox
    Accessible.name: hideLabel
    Accessible.checked: trackHidden
    Accessible.onToggleAction: hideMouse.clicked(null)

    MouseArea {
        id: hideMouse
        anchors.fill: parent
        anchors.margins: -4
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            Haptics.toggle(!hideGlyph.trackHidden)
            EditorState.setTrackHidden(hideGlyph.trackIndex, !hideGlyph.trackHidden)
        }
    }
}
