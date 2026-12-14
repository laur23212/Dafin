pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Drift

// Themed right-click menu.
//
// The app previously had no context menus at all: right-clicking a clip, track,
// or ruler did nothing, so several actions were reachable only by unlabelled
// keyboard shortcut or not at all. Bookmarks now have a context menu too.
//
// Use with ThemedMenuItem for entries.
Menu {
    id: root

    implicitWidth: 200
    padding: Theme.spacingSm
    popupType: (Qt.platform.os === "android" || Qt.platform.os === "wasm") ? Popup.Item : Popup.Window
    margins: Theme.spacingSm

    // A menu in its own window is only as big as the menu, so a skin's shadow had nowhere to go
    // and was cut off at the window edge, leaving grey square corners behind the rounded card
    // (plain to see on every light theme). Negative insets make the window this much bigger on
    // each side (Qt keeps the card where the menu was asked to open).
    readonly property real shadowRoom: popupType === Popup.Window ? 24 : 0
    topInset: -shadowRoom
    bottomInset: -shadowRoom
    leftInset: -shadowRoom
    rightInset: -shadowRoom

    readonly property real _maxHeight: {
        const host = root.parent
        const avail = popupType === Popup.Window && host
                      ? host.Screen.desktopAvailableHeight
                      : (Overlay.overlay ? Overlay.overlay.height : 0)
        return avail > 0 ? avail - 2 * Theme.spacingSm : Number.POSITIVE_INFINITY
    }
    implicitHeight: Math.min(Math.max(implicitBackgroundHeight + topInset + bottomInset,
                                      implicitContentHeight + topPadding + bottomPadding),
                             _maxHeight)
    // Qt 6.10 sizes the menu's window without the shadow room above, so the card comes out
    // 2 * shadowRoom short and the last entries can only be reached by scrolling: on opening, and
    // again when an entry appears while it is open. Setting the height again puts it right.
    readonly property Timer _fitWindow: Timer {
        interval: 1
        running: root.visible && root.height !== root.implicitHeight
        onTriggered: root.height = Qt.binding(() => root.implicitHeight)
    }
    // Escape closes; clicking outside dismisses.
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    // The outer item covers the whole window; the skin is the card inside the shadow room, so
    // every skin keeps drawing from its own bounds outwards.
    background: Item {
        implicitWidth: card.implicitWidth + 2 * root.shadowRoom
        implicitHeight: card.implicitHeight + 2 * root.shadowRoom

        ThemeSlot {
            id: card
            anchors.fill: parent
            anchors.margins: root.shadowRoom
            slot: "ThemedContextMenuBackground"
            control: root
            fallback: Component {
                Rectangle {
                    id: plain
                    radius: Theme.c.themedContextMenu.radius
                    color: Theme.c.themedContextMenu.background
                    border.width: Theme.c.themedContextMenu.borderWidth
                    border.color: Theme.c.themedContextMenu.border

                    // Light themes without a skin get the same quiet lift as the skinned ones.
                    Repeater {
                        model: ThemeManager.effectiveVariant === "light" ? 6 : 0
                        delegate: Rectangle {
                            required property int index
                            readonly property real spread: (index + 1) * 2.5
                            z: -1
                            x: -spread
                            y: -spread + 4
                            width: plain.width + 2 * spread
                            height: plain.height + 2 * spread
                            radius: plain.radius + spread
                            color: "#101828"
                            opacity: 0.022
                        }
                    }
                }
            }
        }
    }

    onAboutToShow: Haptics.press()

    // Opacity alone made the menu appear out of nothing; pairing it with a scale
    // gives it presence, matching ThemedDialog. Enter is deliberate, exit snaps.
    // A QML Popup has no transformOrigin, so this scales from the menu's own
    // centre rather than from the click point — close enough at this size.
    enter: Transition {
        ParallelAnimation {
            NumberAnimation {
                property: "opacity"
                from: 0.0
                to: 1.0
                duration: Theme.durationBase
                easing.type: Theme.easing
            }
            NumberAnimation {
                property: "scale"
                from: 0.96
                to: 1.0
                duration: Theme.durationBase
                easing.type: Theme.easing
            }
        }
    }

    exit: Transition {
        ParallelAnimation {
            NumberAnimation {
                property: "opacity"
                from: 1.0
                to: 0.0
                duration: Theme.durationFast
                easing.type: Theme.easing
            }
            NumberAnimation {
                property: "scale"
                from: 1.0
                to: 0.96
                duration: Theme.durationFast
                easing.type: Theme.easing
            }
        }
    }

    // Styles Action-based entries. Inline MenuItem children bypass this
    // delegate, so declare those as ThemedMenuItem (same styling) instead.
    delegate: ThemedMenuItem {}
}
