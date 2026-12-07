import QtQuick
import Drift

// Channel name, with a colour dot for armed / master / video / audio.
Item {
    id: nameRow
    property var channel
    anchors.top: parent.top
    anchors.left: parent.left
    anchors.right: parent.right
    height: 32

    Row {
        anchors.centerIn: parent
        width: Math.min(implicitWidth, parent.width - Theme.spacingLg * 2)
        spacing: Theme.spacingSm

        Rectangle {
            id: nameDot
            width: 6
            height: 6
            radius: Theme.c.mixerChannelName.dotRadius
            anchors.verticalCenter: parent.verticalCenter
            color: nameRow.channel.armed ? (nameRow.channel.armPaused ? Theme.c.mixerChannelName.paused : Theme.c.mixerChannelName.recording)
                 : nameRow.channel.master ? Theme.c.mixerChannelName.master
                 : nameRow.channel.isVideo ? Theme.c.mixerChannelName.video : Theme.c.mixerChannelName.audio
        }

        Text {
            width: Math.min(implicitWidth, nameRow.width - Theme.spacingLg * 2 - nameDot.width - parent.spacing)
            anchors.verticalCenter: parent.verticalCenter
            text: nameRow.channel.name
            elide: Text.ElideRight
            color: nameRow.channel.master ? Theme.c.mixerChannelName.masterForeground : Theme.c.mixerChannelName.foreground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeSm
            font.weight: Font.DemiBold
        }
    }

    HoverHandler { id: nameHover }
    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: nameHover.hovered
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: nameRow.channel.fullName + (nameRow.channel.armed ? qsTr(" (recording)") : "")
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }
}
