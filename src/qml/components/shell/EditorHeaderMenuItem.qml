import QtQuick
import Drift

// Dafin: an entry of the header's File, Edit and Tools menus. `actionId` runs that editor action,
// exactly as its keyboard shortcut would, and shows the shortcut. `shortcutId` only shows it, for
// entries with their own onTriggered.
ThemedMenuItem {
    id: item
    property string actionId: ""
    property string shortcutId: actionId

    // Read when the menu shows, so a rebound key is current.
    shortcutText: {
        if (item.shortcutId.length === 0 || !item.menu || !item.menu.visible)
            return ""
        const keys = EditorState.shortcutFor(item.shortcutId)
        return keys.length > 0 ? Theme.shortcutDisplay(keys) : ""
    }

    onTriggered: if (item.actionId.length > 0) ShellBridge.main.dispatchAction(item.actionId)
}
