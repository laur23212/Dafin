pragma Singleton
import QtQuick

// Records what ShortcutCaptureField asks of EditorState, instead of actually binding
// anything, so a test can assert exactly how many times (and with what) the field
// tried to change a shortcut — in particular that a held key's autorepeat after a
// capture has ended never calls setShortcut() a second time.
QtObject {
    id: root

    property int setShortcutCalls: 0
    property string lastActionId: ""
    property string lastChord: ""
    // Set by a test to make the next setShortcut() call report a clash.
    property string clashResult: ""

    // Good enough to drive the field under test: a bare modifier never forms a chord
    // (matching the real EditorState's refusal to bind one), anything else does.
    function shortcutChord(key, modifiers) {
        if (key === Qt.Key_Control || key === Qt.Key_Shift
                || key === Qt.Key_Alt || key === Qt.Key_Meta)
            return ""
        let parts = []
        if (modifiers & Qt.ControlModifier) parts.push("Ctrl")
        if (modifiers & Qt.ShiftModifier) parts.push("Shift")
        if (modifiers & Qt.AltModifier) parts.push("Alt")
        parts.push(key)
        return parts.join("+")
    }

    function setShortcut(actionId, chord) {
        root.setShortcutCalls = root.setShortcutCalls + 1
        root.lastActionId = actionId
        root.lastChord = chord
        return root.clashResult
    }
}
