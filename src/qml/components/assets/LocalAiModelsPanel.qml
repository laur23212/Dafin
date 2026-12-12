pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs
import Drift

// Dafin local AI: pick a chat model that runs on this computer (LocalAi), see which ones this PC
// can handle before downloading, open Qwen Chat outside Dafin, or use an Ollama / LM Studio
// server instead. Shown in the AI tab and as the "Local AI" dialog (Extras, AI Fill, search bar).
Flickable {
    id: root

    // id -> { fraction, phase } of downloads in flight.
    property var transfers: ({})
    // Confirmation for a model this PC is too small for.
    property string confirmId: ""
    property bool triedDetect: false
    // Why the folder picked for the models was refused ("" when it was accepted).
    property string folderError: ""

    contentWidth: width
    contentHeight: column.implicitHeight + Theme.spacing3xl
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: AppScrollBar { }

    function gb(bytes) {
        return (bytes / (1024 * 1024 * 1024)).toFixed(bytes >= 10 * 1024 * 1024 * 1024 ? 0 : 1)
    }
    function stateOf(id) {
        const row = Addons.entry(id)
        return row && row.state ? row.state : "available"
    }
    function install(model) {
        if (model.fit === "tooBig" && root.confirmId !== model.id) {
            root.confirmId = model.id
            return
        }
        root.confirmId = ""
        // Ask where first (Dafin's folder, or another drive); the window starts the install.
        installLocation.openFor([model.id])
    }

    LocalAiInstallLocationDialog {
        id: installLocation
    }

    function folderFromUrl(url) {
        // file:///D:/AI (Windows) -> D:/AI, file:///mnt/ssd (Linux/macOS) -> /mnt/ssd
        const text = decodeURIComponent(String(url))
        return text.replace(/^file:\/\/\/(?=[A-Za-z]:)/, "").replace(/^file:\/\//, "")
    }

    FolderDialog {
        id: modelFolderDialog
        title: qsTr("Where should new AI models be installed?")
        onAccepted: root.folderError = LocalAi.setModelFolder(root.folderFromUrl(selectedFolder))
    }

    Connections {
        target: Addons
        function onProgressChanged(id, fraction, phase) {
            const next = Object.assign({}, root.transfers)
            next[id] = { fraction: fraction, phase: phase }
            root.transfers = next
        }
        function onTransferSucceeded(id) {
            const next = Object.assign({}, root.transfers)
            delete next[id]
            root.transfers = next
        }
        function onTransferFailed(id, reason) {
            const next = Object.assign({}, root.transfers)
            delete next[id]
            root.transfers = next
        }
    }

    ColumnLayout {
        id: column
        x: Theme.pagePadding
        y: Theme.pagePadding
        width: root.width - Theme.pagePadding * 2
        spacing: Theme.spacingMd

        ThemedLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            tone: "default"
            size: "sm"
            text: qsTr("Pick one model to chat with Dafin from the search bar, and to power AI Fill and AI Assist. It runs on this computer: nothing is uploaded, and no account or key is needed. Dafin itself ships without one; the model downloads once.")
        }

        // ---- What this PC has ----
        ThemedLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            tone: "default"
            text: {
                const ram = qsTr("This PC: %1 GB of RAM").arg(Math.round(LocalAi.ramGb))
                return LocalAi.vramGb > 0
                       ? ram + qsTr(" · %1 (%2 GB graphics memory)").arg(LocalAi.gpuName).arg(Math.round(LocalAi.vramGb))
                       : ram + qsTr(" · no graphics card with its own memory (the processor runs the model)")
            }
        }

        ThemedLabel {
            visible: EditorState.preferences.lowSpecMode
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.destructive
            text: qsTr("Compatibility mode is on, so local AI is off. Settings › Performance › Low-spec mode turns it back on.")
        }

        // ---- Where new models are installed ----
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: folderColumn.implicitHeight + Theme.spacingMd * 2
            radius: Theme.radiusMd
            color: Theme.panelSecondaryBg

            ColumnLayout {
                id: folderColumn
                x: Theme.spacingMd
                y: Theme.spacingMd
                width: parent.width - Theme.spacingMd * 2
                spacing: Theme.spacingXs

                ThemedLabel {
                    text: qsTr("Install models in")
                    tone: "default"
                    size: "base"
                    font.weight: Font.DemiBold
                }
                ThemedLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.WrapAnywhere
                    tone: "default"
                    size: "sm"
                    text: LocalAi.modelFolder.length > 0
                          ? LocalAi.modelFolderShown
                          : qsTr("Dafin's own folder (%1)").arg(LocalAi.modelFolderShown)
                }
                ThemedLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: Theme.mutedForeground
                    size: "xs"
                    text: qsTr("%1 GB free there. The model, and its download while it is in progress, go in this folder, so a full drive is not used. Models you already installed stay where they are.")
                              .arg(LocalAi.modelFolderFreeGb.toFixed(0))
                }
                ThemedLabel {
                    visible: root.folderError.length > 0
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: Theme.destructive
                    text: root.folderError
                }
                RowLayout {
                    spacing: Theme.spacingSm
                    ThemedButton {
                        variant: "secondary"
                        text: qsTr("Choose folder…")
                        onClicked: modelFolderDialog.open()
                    }
                    ThemedButton {
                        visible: LocalAi.modelFolder.length > 0
                        variant: "ghost"
                        text: qsTr("Use Dafin's own folder")
                        onClicked: root.folderError = LocalAi.setModelFolder("")
                    }
                }
            }
        }

        // ---- The models ----
        Repeater {
            model: LocalAi.models
            delegate: Rectangle {
                id: card
                required property var modelData
                // Re-read whenever the add-on list changes (Addons.entry has no signal of its own).
                readonly property string addonState: { Addons.catalog; return root.stateOf(modelData.id) }
                readonly property var transfer: root.transfers[modelData.id]
                readonly property bool busy: addonState === "queued" || addonState === "downloading" || addonState === "installing"
                Layout.fillWidth: true
                implicitHeight: cardColumn.implicitHeight + Theme.spacingMd * 2
                radius: Theme.radiusMd
                color: Theme.panelSecondaryBg
                border.width: modelData.recommended || modelData.active ? 1 : 0
                border.color: Theme.primary

                ColumnLayout {
                    id: cardColumn
                    x: Theme.spacingMd
                    y: Theme.spacingMd
                    width: card.width - Theme.spacingMd * 2
                    spacing: Theme.spacingXs

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSm
                        ThemedLabel {
                            text: card.modelData.name
                            tone: "default"
                            size: "base"
                            font.weight: Font.DemiBold
                        }
                        ThemedLabel {
                            visible: card.modelData.recommended
                            text: qsTr("Recommended for this PC")
                            color: Theme.primary
                            size: "xs"
                        }
                        ThemedLabel {
                            visible: card.modelData.active && card.modelData.installed
                            text: qsTr("In use")
                            color: Theme.primary
                            size: "xs"
                        }
                        Item { Layout.fillWidth: true }
                        ThemedLabel {
                            text: qsTr("%1 GB").arg(root.gb(card.modelData.sizeBytes))
                        }
                    }
                    ThemedLabel {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        tone: "default"
                        text: card.modelData.use
                    }
                    // The verdict for this PC, in plain words.
                    ThemedLabel {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: (card.modelData.fit === "good" ? "● " : card.modelData.fit === "slow" ? "◐ " : "○ ")
                              + card.modelData.fitText
                        color: card.modelData.fit === "good" ? Theme.primary
                             : card.modelData.fit === "slow" ? Theme.panelForeground : Theme.destructive
                    }
                    ThemedProgressBar {
                        visible: card.busy
                        Layout.fillWidth: true
                        value: card.transfer ? card.transfer.fraction : 0
                        indeterminate: !card.transfer || card.addonState === "installing"
                    }
                    ThemedLabel {
                        visible: card.busy
                        text: card.transfer ? qsTr("%1 · %2%").arg(card.transfer.phase).arg(Math.round(card.transfer.fraction * 100))
                                            : (card.addonState === "installing" ? qsTr("Installing…") : qsTr("Waiting…"))
                    }
                    ThemedLabel {
                        visible: card.addonState === "failed"
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.destructive
                        text: (Addons.entry(card.modelData.id).error || qsTr("The download failed.")) + " " + qsTr("Try again.")
                    }
                    ThemedLabel {
                        visible: root.confirmId === card.modelData.id
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.destructive
                        text: qsTr("This model is too big for this PC: it may not start at all, or make the computer crawl. Press Install anyway to try it.")
                    }
                    ThemedLabel {
                        visible: !card.modelData.installed && !card.busy
                                 && LocalAi.modelFolderFreeGb >= 0 && LocalAi.spaceLeftAfter(card.modelData.id) < 0
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.destructive
                        text: qsTr("Not enough free space in the install folder for this model. Choose another folder above.")
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSm
                        ThemedButton {
                            visible: !card.modelData.installed && !card.busy
                            variant: card.modelData.recommended ? "primary" : "secondary"
                            glyph: Theme.icons.download
                            text: root.confirmId === card.modelData.id ? qsTr("Install anyway") : qsTr("Install")
                            enabled: !EditorState.preferences.lowSpecMode
                            onClicked: root.install(card.modelData)
                        }
                        ThemedButton {
                            visible: card.busy
                            text: qsTr("Cancel")
                            onClicked: Addons.cancel(card.modelData.id)
                        }
                        ThemedButton {
                            visible: card.modelData.installed && !card.modelData.active
                            variant: "primary"
                            text: qsTr("Use this one")
                            onClicked: LocalAi.activeModel = card.modelData.id
                        }
                        Item { Layout.fillWidth: true }
                        ThemedButton {
                            visible: card.modelData.installed
                            variant: "ghost"
                            glyph: Theme.icons.trash
                            text: qsTr("Remove")
                            onClicked: LocalAi.uninstall(card.modelData.id)
                        }
                    }
                }
            }
        }

        ThemedSwitch {
            visible: LocalAi.gpuEngineAvailable
            checked: LocalAi.useGpu
            text: qsTr("Use the graphics card when it can hold the model")
            tooltip: qsTr("Much faster. Works on NVIDIA, AMD and Intel cards (Vulkan). Turn it off if the local AI fails to start.")
            onToggled: LocalAi.useGpu = checked
        }

        ThemedLabel {
            visible: LocalAi.statusText.length > 0
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: LocalAi.state === "error" ? Theme.destructive : Theme.mutedForeground
            text: LocalAi.statusText
        }

        // ---- Updates ----
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.panelBorder }
        ThemedLabel {
            text: qsTr("Model updates")
            tone: "default"
            size: "sm"
            font.weight: Font.DemiBold
        }
        ThemedLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: qsTr("New models come out often. Dafin keeps a short list of the ones tried in Dafin and offers a newer one when it runs on this PC, in the same size class as yours. The old model stays until the new one works.")
        }
        // The update on offer, if any.
        Rectangle {
            visible: !!LocalAi.pendingUpdate.id
            Layout.fillWidth: true
            implicitHeight: visible ? offerColumn.implicitHeight + Theme.spacingMd * 2 : 0
            radius: Theme.radiusMd
            color: Theme.panelSecondaryBg
            border.width: 1
            border.color: Theme.primary
            ColumnLayout {
                id: offerColumn
                x: Theme.spacingMd
                y: Theme.spacingMd
                width: parent.width - Theme.spacingMd * 2
                spacing: Theme.spacingXs
                ThemedLabel {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    tone: "default"
                    text: qsTr("Newer model available: %1 (%2 GB), replaces %3. %4")
                          .arg(LocalAi.pendingUpdate.name || "")
                          .arg(root.gb(LocalAi.pendingUpdate.sizeBytes || 0))
                          .arg(LocalAi.pendingUpdate.fromName || "")
                          .arg(LocalAi.pendingUpdate.fitText || "")
                }
                RowLayout {
                    spacing: Theme.spacingSm
                    ThemedButton {
                        variant: "primary"
                        glyph: Theme.icons.download
                        text: qsTr("Update")
                        onClicked: LocalAi.applyUpdate()
                    }
                    ThemedButton {
                        variant: "ghost"
                        text: qsTr("Skip this version")
                        onClicked: LocalAi.skipUpdate()
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm
            ThemedLabel { text: qsTr("Check for updates") }
            ThemedComboBox {
                Layout.fillWidth: true
                readonly property var values: ["start", "weekly", "never"]
                model: [qsTr("When Dafin starts (once a day at most)"), qsTr("Once a week"), qsTr("Never")]
                currentIndex: Math.max(0, values.indexOf(LocalAi.updateCheck))
                onActivated: index => LocalAi.updateCheck = values[index]
            }
        }
        ThemedCheckBox {
            text: qsTr("Ask before downloading an update")
            checked: LocalAi.askBeforeDownload
            onToggled: LocalAi.askBeforeDownload = checked
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm
            ThemedButton {
                text: LocalAi.checking ? qsTr("Checking…") : qsTr("Check now")
                enabled: !LocalAi.checking
                onClicked: LocalAi.checkForUpdates(true)
            }
            ThemedLabel {
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: LocalAi.lastCheckText
            }
        }

        // ---- Good to know ----
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.panelBorder }
        ThemedLabel {
            text: qsTr("Good to know")
            tone: "default"
            size: "sm"
            font.weight: Font.DemiBold
        }
        ThemedLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            textFormat: Text.MarkdownText
            text: qsTr("- **The smarter the model, the stronger the computer it needs.** A big model on a low-spec PC may not start at all, or take minutes per answer. The badges above say what this PC can handle.\n"
                       + "- **The computer can feel slower while the AI answers.** It runs here, on your processor or graphics card, and uses several GB of memory. Dafin stops it after 10 minutes without use.\n"
                       + "- **The first answer takes longest** (the model loads, about 10–60 seconds); later ones are quicker.\n"
                       + "- **Small models make mistakes.** Every edit they make can be undone with Ctrl+Z; check the result.\n"
                       + "- **It cannot make real video footage.** \"Fill this space with a video\" gives an animated design (title, slide, motion graphic).\n"
                       + "- Models are by the Qwen team (Apache-2.0); the engine is llama.cpp (MIT). Downloads are checked against their published checksums.")
        }

        // ---- Qwen Chat, outside Dafin ----
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.panelBorder }
        ThemedLabel {
            text: qsTr("Qwen Chat")
            tone: "default"
            size: "sm"
            font.weight: Font.DemiBold
        }
        ThemedLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            tone: "default"
            text: qsTr("You can chat with Qwen separately from Dafin on a ChatGPT-style page in your browser. You can't edit in Dafin from there, but you can ask Qwen anything. It uses the model installed above, so nothing more is downloaded.")
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm
            ThemedButton {
                glyph: Theme.icons.messageCircle
                text: qsTr("Open Qwen Chat")
                enabled: LocalAi.available
                onClicked: LocalAi.openChat()
            }
            ThemedCheckBox {
                text: qsTr("Qwen Chat shortcut on the desktop")
                checked: LocalAi.chatShortcutExists || (!LocalAi.anyModelInstalled && LocalAi.addChatShortcut)
                onToggled: {
                    LocalAi.addChatShortcut = checked
                    if (checked && LocalAi.anyModelInstalled)
                        LocalAi.createChatShortcut()
                    else if (!checked)
                        LocalAi.removeChatShortcut()
                }
            }
        }

        // ---- Bring your own ----
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.panelBorder }
        ThemedLabel {
            text: qsTr("Advanced: use my own local AI (Ollama, LM Studio)")
            tone: "default"
            size: "sm"
            font.weight: Font.DemiBold
        }
        ThemedLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: qsTr("Already run Ollama or LM Studio? Dafin can use any model they have (DeepSeek, Llama, Mistral…). Pick one that supports tools (Ollama marks them \"tools\"): others can chat but cannot edit your project.")
        }
        ThemedButton {
            text: LocalAi.detecting ? qsTr("Looking…") : qsTr("Find local AI servers")
            enabled: !LocalAi.detecting
            onClicked: {
                root.triedDetect = true
                LocalAi.detectServers()
            }
        }
        ThemedLabel {
            visible: !LocalAi.detecting && LocalAi.externalServers.length === 0 && root.triedDetect
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: qsTr("No Ollama or LM Studio server is running on this computer.")
        }
        Repeater {
            model: LocalAi.externalServers
            delegate: RowLayout {
                id: serverRow
                required property var modelData
                Layout.fillWidth: true
                spacing: Theme.spacingSm
                ThemedLabel {
                    text: serverRow.modelData.name
                    tone: "default"
                }
                ThemedComboBox {
                    id: serverModel
                    Layout.fillWidth: true
                    model: serverRow.modelData.models
                    enabled: serverRow.modelData.models.length > 0
                }
                ThemedButton {
                    text: qsTr("Use it")
                    enabled: serverModel.currentText.length > 0
                    onClicked: Assistant.useLocalServer(serverRow.modelData.baseUrl, serverModel.currentText)
                }
            }
        }
        ThemedLabel {
            visible: Assistant.provider === "openai" && Assistant.baseUrl.indexOf("127.0.0.1") >= 0 && Assistant.ready
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Theme.primary
            text: qsTr("AI Assist now uses %1 on this computer.").arg(Assistant.model)
        }
        ThemedButton {
            visible: LocalAi.available && Assistant.provider !== "local"
            variant: "ghost"
            text: qsTr("Switch AI Assist back to Dafin's own model")
            onClicked: Assistant.provider = "local"
        }
    }
}
