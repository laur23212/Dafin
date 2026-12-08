import QtQuick
import QtQuick.Layouts
import Drift

// Dafin: what the file is called and where it goes, at the top of the Export dialog, as in
// Filmora. The title is the file name (without its extension, which follows the format) and the
// folder is chosen here instead of in a second window after pressing Export. A name that is
// already taken gets " (1)" added, so an export never overwrites an earlier one.
Column {
    id: section
    required property var dialog

    width: parent.width
    spacing: Theme.spacingSm

    ThemedLabel {
        text: qsTr("Title")
    }
    ThemedTextField {
        id: titleField
        width: parent.width
        text: section.dialog.exportTitle
        placeholderText: qsTr("File name")
        onTextEdited: section.dialog.exportTitle = text
    }

    ThemedLabel {
        visible: section.dialog.pathPickerAvailable
        height: visible ? implicitHeight : 0
        text: qsTr("Save to")
    }
    RowLayout {
        visible: section.dialog.pathPickerAvailable
        width: parent.width
        spacing: Theme.spacingMd

        ThemedTextField {
            Layout.fillWidth: true
            text: section.dialog.exportFolder
            placeholderText: qsTr("Choose a folder")
            onTextEdited: section.dialog.exportFolder = text
        }
        ThemedButton {
            glyph: Theme.icons.folder
            variant: "secondary"
            tooltip: qsTr("Choose the folder to save into")
            onClicked: section.dialog.chooseExportFolder()
        }
    }

    ThemedLabel {
        width: parent.width
        size: "sm"
        visible: section.dialog.pathPickerAvailable && !section.dialog.exportFolderOk
        height: visible ? implicitHeight : 0
        wrapMode: Text.WordWrap
        text: qsTr("Dafin can't save into this folder. Pick another one.")
    }

    // The file that will be written, so a taken name shows its " (1)" before the export starts.
    ThemedLabel {
        width: parent.width
        size: "sm"
        visible: section.dialog.pathPickerAvailable && section.dialog.exportFolderOk
        height: visible ? implicitHeight : 0
        elide: Text.ElideMiddle
        text: qsTr("File: %1").arg(section.dialog.exportTargetPath)
    }
}
