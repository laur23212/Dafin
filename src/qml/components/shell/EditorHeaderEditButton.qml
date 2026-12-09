import QtQuick
import Drift

// Dafin: the header's Edit menu. Every entry is an editor action, the same one its key runs.
EditorHeaderMenuButton {
    id: editButton
    readonly property bool hasClip: EditorState.selectedClip >= 0
    property bool canPasteEffects: false
    property bool canPasteAttributes: false

    glyph: Theme.icons.pencil
    text: qsTr("Edit")
    onAboutToShow: {
        canPasteEffects = editButton.hasClip && EditorState.clipboardHasEffects()
        canPasteAttributes = EditorState.canPasteAttributes()
    }

    EditorHeaderMenuItem { text: qsTr("Undo"); actionId: "undo"; enabled: EditorState.undoAvailable }
    EditorHeaderMenuItem { text: qsTr("Redo"); actionId: "redo"; enabled: EditorState.redoAvailable }
    EditorHeaderMenuItem {
        text: qsTr("History")
        onTriggered: ShellBridge.navigate("panel:undoHistory")
    }
    ThemedMenuSeparator { }
    EditorHeaderMenuItem { text: qsTr("Cut"); actionId: "cut"; enabled: editButton.hasClip }
    EditorHeaderMenuItem { text: qsTr("Copy"); actionId: "copy"; enabled: editButton.hasClip }
    EditorHeaderMenuItem { text: qsTr("Paste"); actionId: "paste" }
    EditorHeaderMenuItem { text: qsTr("Duplicate"); actionId: "duplicate"; enabled: editButton.hasClip }
    EditorHeaderMenuItem { text: qsTr("Delete"); actionId: "delete"; enabled: editButton.hasClip }
    ThemedMenuSeparator { }
    EditorHeaderMenuItem { text: qsTr("Trim start to playhead"); actionId: "deleteLeft"; enabled: editButton.hasClip }
    EditorHeaderMenuItem { text: qsTr("Trim end to playhead"); actionId: "deleteRight"; enabled: editButton.hasClip }
    EditorHeaderMenuItem { text: qsTr("Remove all gaps"); actionId: "removeAllGaps" }
    ThemedMenuSeparator { }
    EditorHeaderMenuItem { text: qsTr("Select all"); actionId: "selectAll" }
    EditorHeaderMenuItem { text: qsTr("Deselect all"); actionId: "clearSelection"; enabled: editButton.hasClip }
    ThemedMenuSeparator { }
    EditorHeaderMenuItem { text: qsTr("Copy effects"); actionId: "copyEffects"; enabled: editButton.hasClip }
    EditorHeaderMenuItem { text: qsTr("Paste effects"); actionId: "pasteEffects"; enabled: editButton.canPasteEffects }
    EditorHeaderMenuItem { text: qsTr("Paste attributes…"); actionId: "pasteAttributes"; enabled: editButton.canPasteAttributes }
}
