import QtQuick
import QtQuick.Controls.Basic
import Drift

// Square mute / solo / record toggle. `tone` is "destructive" or "active".
AbstractButton {
    id: toggle

    property string glyph: ""
    property string tooltip: ""
    property string tone: "destructive"
    property bool blinking: false

    readonly property color _checkedFg: tone === "active" ? Theme.c.mixerStripToggle.activeForeground : Theme.c.mixerStripToggle.destructive

    implicitWidth: 28
    implicitHeight: 28
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    scale: down ? Theme.pressScale : 1.0

    Behavior on scale {
        NumberAnimation { duration: Theme.durationPress; easing.type: Theme.easing }
    }

    Accessible.role: Accessible.CheckBox
    Accessible.name: tooltip
    Accessible.checked: checked

    background: Rectangle {
        radius: Theme.c.mixerStripToggle.radius
        color: toggle.checked
               ? (toggle.tone === "active" ? Theme.c.mixerStripToggle.activeBackground
                                           : Qt.rgba(Theme.c.mixerStripToggle.destructive.r, Theme.c.mixerStripToggle.destructive.g, Theme.c.mixerStripToggle.destructive.b, 0.16))
               : (toggle.down ? Theme.c.mixerStripToggle.backgroundPressed : (toggle.hovered ? Theme.c.mixerStripToggle.backgroundHover : "transparent"))
        border.width: toggle.checked || toggle.visualFocus ? Theme.c.mixerStripToggle.borderWidth : 0
        border.color: toggle.visualFocus ? Theme.c.mixerStripToggle.borderFocus
                    : toggle.tone === "active" ? Theme.c.mixerStripToggle.activeBorder
                    : Qt.rgba(Theme.c.mixerStripToggle.destructive.r, Theme.c.mixerStripToggle.destructive.g, Theme.c.mixerStripToggle.destructive.b, 0.45)

        Behavior on color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    contentItem: Item {
        IconGlyph {
            id: toggleGlyph
            anchors.centerIn: parent
            glyph: toggle.glyph
            iconSize: Theme.iconSizeBase
            iconColor: toggle.checked ? toggle._checkedFg
                     : (toggle.hovered ? Theme.c.mixerStripToggle.foreground : Theme.c.mixerStripToggle.foregroundMuted)

            SequentialAnimation on opacity {
                running: toggle.blinking
                loops: Animation.Infinite
                onStopped: toggleGlyph.opacity = 1
                NumberAnimation { to: 0.3; duration: 450 }
                NumberAnimation { to: 1.0; duration: 450 }
            }
        }
    }

    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: toggle.tooltip.length > 0 && (toggle.hovered || toggle.visualFocus)
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: toggle.tooltip
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        cursorShape: Qt.PointingHandCursor
    }
}
