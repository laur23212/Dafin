import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs
import Drift

// Dafin: the "Where should Qwen be installed?" window, shown every time a local AI model is about
// to be installed (the AI tab, the Local AI window, Extras). The first button installs it in
// Dafin's own folder; the second opens the system folder picker, so a model can go to another
// drive (the C: drive is often the small one). Dafin finds the model there afterwards: the folder
// is saved with the install record (`dir` in installed.json), and LocalAi reads it from there.
Popup {
    id: root

    // Model ids (llm-model add-ons) waiting for a place.
    property var modelIds: []
    // Why the last attempt was refused ("" when none).
    property string errorText: ""

    readonly property string modelNames: modelIds.map(id => {
        const row = Addons.entry(id)
        return row && row.name ? row.name : id
    }).join(", ")
    readonly property real ownFreeGb: LocalAi.freeGbIn("")

    function openFor(ids) {
        modelIds = ids
        errorText = ""
        open()
    }

    // Installs every waiting model in `folder` ("" = Dafin's own folder). Closes on success.
    function installIn(folder) {
        errorText = ""
        for (let i = 0; i < modelIds.length; ++i) {
            const why = LocalAi.installIn(modelIds[i], folder)
            if (why.length > 0) {
                errorText = why
                return
            }
        }
        close()
    }

    function folderFromUrl(url) {
        // file:///D:/AI (Windows) -> D:/AI, file:///mnt/ssd (Linux/macOS) -> /mnt/ssd
        const text = decodeURIComponent(String(url))
        return text.replace(/^file:\/\/\/(?=[A-Za-z]:)/, "").replace(/^file:\/\//, "")
    }

    parent: Overlay.overlay
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    padding: Theme.spacingLg
    width: Math.min(520, parent ? parent.width - Theme.spacing3xl * 2 : 520)
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? (parent.height - height) / 2 : 0

    background: Rectangle {
        color: Theme.panelBackground
        border.color: Theme.panelBorder
        radius: Theme.radiusMd
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Where should the AI model be installed?")
        onAccepted: root.installIn(root.folderFromUrl(selectedFolder))
    }

    contentItem: ColumnLayout {
        spacing: Theme.spacingMd

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm
            IconGlyph {
                glyph: Theme.icons.bot
                iconSize: 18
                iconColor: Theme.primary
            }
            ThemedLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Where should Qwen be installed?")
                tone: "default"
                size: "base"
                font.weight: Font.DemiBold
            }
        }

        ThemedLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.mutedForeground
            size: "sm"
            text: qsTr("%1 is a large download. Install it in Dafin's folder, or pick another drive if this one is short on space. Dafin uses the model from wherever you put it.")
                      .arg(root.modelNames)
        }

        ThemedLabel {
            Layout.fillWidth: true
            wrapMode: Text.WrapAnywhere
            color: Theme.mutedForeground
            size: "xs"
            text: qsTr("Dafin's folder: %1 (%2 GB free)")
                      .arg(LocalAi.defaultFolderShown()).arg(root.ownFreeGb.toFixed(0))
        }

        ThemedLabel {
            visible: root.errorText.length > 0
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.destructive
            text: root.errorText
        }

        // The coloured button is the default: Dafin's own folder.
        ThemedButton {
            Layout.fillWidth: true
            variant: "primary"
            glyph: Theme.icons.download
            text: qsTr("Install in the Dafin folder")
            onClicked: root.installIn("")
        }
        ThemedButton {
            Layout.fillWidth: true
            variant: "secondary"
            text: qsTr("Choose where to install…")
            onClicked: folderDialog.open()
        }
        ThemedButton {
            Layout.alignment: Qt.AlignHCenter
            variant: "ghost"
            text: qsTr("Cancel")
            onClicked: root.close()
        }
    }
}
