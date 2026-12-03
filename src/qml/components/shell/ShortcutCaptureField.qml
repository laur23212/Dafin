import QtQuick
import QtQuick.Controls.Basic
import Drift

// Click or focus and press Space/Enter to arm, then press a chord (modifiers + key).
// Esc cancels; Backspace clears.
//
// Built on AbstractButton rather than a bare Rectangle so it joins the tab chain and
// reports a role — as a plain Rectangle it was unreachable by keyboard, which made the
// keyboard-settings panel itself impossible to use from the keyboard.
AbstractButton {
    id: root

    property string actionId
    property string shortcut
    property bool capturing: false
    // Set the instant a capture ends (Escape, Backspace/Delete clearing the binding, a
    // completed chord, or losing focus) and held until the physical key is released.
    // Without this, a key held down keeps generating autorepeat press events after
    // `capturing` has already gone false; nothing then claims them, so they fall
    // through to the global ApplicationShortcut dispatch and fire whatever that key
    // is bound to elsewhere (Delete removing timeline clips, for one).
    property bool suppressUntilRelease: false
    // A chord that already belongs to another action is refused. By default a toast says so;
    // a host that offers to move the key over turns that off and answers `clashed` instead.
    property bool toastClash: true
    signal clashed(string chord, string holder)

    implicitWidth: 120
    implicitHeight: 26
    width: 120
    height: 26
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus

    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Shortcut for %1").arg(root.actionId)
    Accessible.description: root.shortcut.length > 0 ? Theme.shortcutDisplay(root.shortcut) : qsTr("Not set")
    Accessible.onPressAction: root.arm()

    function arm() {
        // Defensive: a stuck suppressUntilRelease (should not happen, but a release event
        // can in principle be lost — e.g. a window losing OS-level focus mid-press) would
        // otherwise swallow every key forever and make this field permanently unusable.
        root.suppressUntilRelease = false
        root.capturing = true
        root.forceActiveFocus()
    }

    onClicked: root.arm()

    background: Rectangle {
        radius: Theme.c.shortcutCaptureField.radius
        color: root.capturing ? Theme.c.shortcutCaptureField.backgroundCapturing
                              : (root.hovered ? Theme.c.shortcutCaptureField.backgroundHover
                                             : Theme.c.shortcutCaptureField.background)
        border.width: root.capturing || root.visualFocus ? Theme.c.shortcutCaptureField.borderWidthFocus
                                                         : Theme.c.shortcutCaptureField.borderWidth
        border.color: root.capturing ? Theme.c.shortcutCaptureField.borderCapturing
                                     : (root.visualFocus ? Theme.c.shortcutCaptureField.borderFocus
                                                         : Theme.c.shortcutCaptureField.border)

        Behavior on color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
        Behavior on border.color {
            ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }
    }

    function chordFromEvent(event) {
        return EditorState.shortcutChord(event.key, event.modifiers)
    }

    contentItem: Text {
        anchors.margins: 4
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        text: root.capturing ? qsTr("Press keys…")
                             : (root.shortcut.length > 0
                                ? Theme.shortcutDisplay(root.shortcut)
                                : qsTr("Click to set"))
        color: root.capturing ? Theme.c.shortcutCaptureField.foregroundCapturing
                              : Theme.c.shortcutCaptureField.foreground
        font.family: Theme.monoFontFamily
        font.pixelSize: Theme.fontSizeXs
    }

    Keys.onPressed: function(event) {
        // Still holding down the key (or one of the keys) that ended the previous
        // capture: claim and drop every autorepeat press until it's released, rather
        // than letting it leak out as an ordinary key press once capturing is false.
        if (root.suppressUntilRelease) {
            event.accepted = true
            return
        }

        // Space/Enter arm the field for keyboard users; AbstractButton would
        // otherwise consume them as an activation while already armed.
        if (!root.capturing) {
            if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter) {
                root.arm()
                event.accepted = true
            }
            return
        }

        if (event.key === Qt.Key_Escape) {
            root.capturing = false
            root.suppressUntilRelease = true
            event.accepted = true
            return
        }
        if (event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) {
            EditorState.setShortcut(root.actionId, "")
            root.capturing = false
            root.suppressUntilRelease = true
            event.accepted = true
            return
        }

        const chord = root.chordFromEvent(event)
        if (chord.length === 0)
            return

        // Non-empty means refused: the chord already belongs to another action, and
        // binding it twice would make Qt fire neither.
        const clash = EditorState.setShortcut(root.actionId, chord)
        if (clash.length > 0) {
            if (root.toastClash)
                Toasts.warning(qsTr("“%1” is already used by %2.")
                               .arg(Theme.shortcutDisplay(chord)).arg(clash))
            root.clashed(chord, clash)
        }
        root.capturing = false
        root.suppressUntilRelease = true
        event.accepted = true
    }

    // While armed, every key is part of the chord being recorded. Without this a key the app
    // already uses (Space, M, Delete…) fired that action instead of being recorded. Keep
    // claiming it for as long as suppressUntilRelease holds too, so the ShortcutOverride
    // that an autorepeat press generates after capture already ended still routes to
    // Keys.onPressed above (which now just swallows it) instead of to the global dispatch.
    Keys.onShortcutOverride: function(event) {
        if (root.capturing || root.suppressUntilRelease)
            event.accepted = true
    }

    Keys.onReleased: function(event) {
        if (root.suppressUntilRelease) {
            root.suppressUntilRelease = false
            event.accepted = true
        }
    }

    onActiveFocusChanged: {
        // Losing focus mid-capture: just stop capturing. suppressUntilRelease exists to
        // swallow a still-held key's autorepeat on *this* item, but an unfocused item
        // receives no more key events at all (not even the eventual release), so setting
        // it here would latch true forever and silently break every future arm() on this
        // field — the real swallowing in that case falls to whichever item has focus now.
        if (!activeFocus && root.capturing)
            root.capturing = false
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        cursorShape: Qt.PointingHandCursor
        onWheel: (wheel) => { wheel.accepted = false }
    }
}
