pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Drift

// Basic style's default ScrollBar reads control.palette.dark/mid, which the platform
// theme (e.g. KDE Breeze) populates independently of the QQC2 style. Override both
// visual pieces with Theme colors so it doesn't pick up the desktop color scheme.
ScrollBar {
    id: control

    // Overridable (the timeline's bar does); the defaults are the ordinary app scrollbar.
    property real thickness: 8
    property color handleColor: Theme.c.appScrollBar.handleBackground
    property color handleHoverColor: Theme.c.appScrollBar.handleBackgroundHover
    property color handlePressedColor: Theme.c.appScrollBar.handleBackgroundPressed
    property color gripColor: "transparent"
    property real trackOpacity: 0.45

    padding: 2
    hoverEnabled: true

    contentItem: ThemeSlot {
        slot: "AppScrollBarHandle"
        control: control
        fallback: Component {
            Rectangle {
                id: handle
                implicitWidth: control.interactive ? control.thickness : 2
                implicitHeight: control.interactive ? control.thickness : 2
                radius: Theme.c.appScrollBar.handleRadius
                color: control.pressed ? control.handlePressedColor
                                      : (control.hovered ? control.handleHoverColor
                                                         : control.handleColor)
                opacity: 0.0

                // Grip lines: "drag me".
                Row {
                    anchors.centerIn: parent
                    visible: control.gripColor.a > 0
                    spacing: 3
                    Repeater {
                        model: 3
                        Rectangle {
                            width: 2
                            height: Math.round(handle.height / 2)
                            radius: 1
                            color: control.gripColor
                        }
                    }
                }

                states: State {
                    name: "active"
                    when: control.policy === ScrollBar.AlwaysOn || (control.active && control.size < 1.0)
                    PropertyChanges {
                        handle.opacity: control.policy === ScrollBar.AlwaysOn ? 1.0 : 0.85
                    }
                }

                transitions: Transition {
                    from: "active"
                    SequentialAnimation {
                        PauseAnimation { duration: 450 }
                        NumberAnimation { target: handle; duration: 200; property: "opacity"; to: 0.0 }
                    }
                }
            }
        }
    }

    // Visible track for always-on bars (e.g. the timeline) so the handle reads as
    // a position indicator; transient bars keep an invisible track.
    background: Rectangle {
        radius: Theme.c.appScrollBar.trackRadius
        color: Theme.c.appScrollBar.trackBackground
        opacity: control.policy === ScrollBar.AlwaysOn ? control.trackOpacity : 0.0
    }
}
