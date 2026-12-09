import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Drift

// Dafin: which AI answers in the search-bar chat and in AI Fill (AssistantController): the local
// model, or your own key or server. Nothing is sent until a service is set up and agreed to.
ColumnLayout {
    id: root

    spacing: Theme.spacingMd

    ThemedLabel { text: qsTr("AI service") }
    ThemedComboBox {
        Layout.fillWidth: true
        model: [qsTr("On this computer (Dafin's local AI, no key)"), qsTr("Anthropic (Claude)"),
                qsTr("OpenAI-compatible (OpenAI, Ollama, LM Studio…)")]
        currentIndex: Assistant.provider === "local" ? 0 : Assistant.provider === "openai" ? 2 : 1
        Accessible.name: qsTr("AI service")
        onActivated: index => Assistant.provider = index === 0 ? "local" : index === 2 ? "openai" : "anthropic"
    }

    // Dafin local AI: the model is picked in the local AI window, not typed.
    RowLayout {
        visible: Assistant.provider === "local"
        Layout.fillWidth: true
        ThemedLabel {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: LocalAi.available ? Assistant.model : qsTr("No local AI model installed yet.")
        }
        ThemedButton {
            variant: LocalAi.available ? "secondary" : "primary"
            text: LocalAi.available ? qsTr("Change model…") : qsTr("Choose a model…")
            onClicked: ShellBridge.dialogRequested("localAi", ({}))
        }
    }

    ThemedLabel {
        visible: Assistant.provider === "openai" && Assistant.baseUrl.length === 0
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("This uses an OpenAI API key, which is billed apart from a ChatGPT subscription. To use your ChatGPT subscription instead, press ChatGPT in Agent access.")
    }

    ThemedLabel { visible: Assistant.provider !== "local"; text: Assistant.modelsLoading ? qsTr("Model (loading the list…)") : qsTr("Model") }
    // Dafin: a dropdown, filled from the service once the key is set and consent
    // given (Assistant.refreshModels); a short built-in list before that.
    ModelPicker {
        visible: Assistant.provider !== "local"
        Layout.fillWidth: true
        options: Assistant.modelOptions
        current: Assistant.model
        placeholder: Assistant.provider === "openai" ? qsTr("The model name your server lists")
                                                     : qsTr("e.g. claude-sonnet-5-5")
        onPicked: value => Assistant.model = value
        onOpened: Assistant.refreshModels(false)
    }
    ThemedLabel {
        visible: Assistant.modelsMessage.length > 0
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: Assistant.modelsMessage
    }

    ThemedLabel { visible: Assistant.provider === "openai"; text: qsTr("Server address (leave empty for OpenAI)") }
    ThemedTextField {
        visible: Assistant.provider === "openai"
        Layout.fillWidth: true
        text: Assistant.baseUrl
        placeholderText: "http://localhost:11434/v1"
        Accessible.name: qsTr("Server address")
        onEditingFinished: {
            Assistant.baseUrl = text
            Assistant.refreshModels(false)
        }
    }

    ThemedLabel { visible: Assistant.provider !== "local"; text: qsTr("API key") }
    ThemedLabel {
        visible: Assistant.provider !== "local" && Assistant.keyFromEnvironment
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("Using the key from the %1 environment variable.")
              .arg(Assistant.provider === "openai" ? "OPENAI_API_KEY" : "ANTHROPIC_API_KEY")
    }
    RowLayout {
        visible: Assistant.provider !== "local" && !Assistant.keyFromEnvironment && Assistant.hasKey
        Layout.fillWidth: true
        ThemedLabel { Layout.fillWidth: true; text: qsTr("Key saved on this computer.") }
        ThemedButton {
            text: qsTr("Remove key")
            onClicked: Assistant.clearApiKey()
        }
    }
    RowLayout {
        visible: Assistant.provider !== "local" && !Assistant.keyFromEnvironment && !Assistant.hasKey
        Layout.fillWidth: true
        ThemedTextField {
            id: keyField
            Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: Assistant.provider === "openai" ? qsTr("Optional for a local server") : "sk-ant-…"
            Accessible.name: qsTr("API key")
            onAccepted: saveKey.clicked()
        }
        ThemedButton {
            id: saveKey
            text: qsTr("Save key")
            enabled: keyField.text.trim().length > 0
            onClicked: {
                keySaveError.visible = !Assistant.setApiKey(keyField.text)
                if (!keySaveError.visible)
                    Assistant.refreshModels(true)
                keyField.text = ""
            }
        }
    }
    ThemedLabel {
        id: keySaveError
        visible: false
        color: Theme.destructive
        text: qsTr("Couldn't save the key.")
    }
    ThemedLabel {
        visible: Assistant.provider !== "local" && !Assistant.keyFromEnvironment && !Assistant.keyStorageEncrypted
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: qsTr("On this system the key is kept in a file only your account can read; it is not encrypted.")
    }

    ThemedSwitch {
        checked: Assistant.allowFrames
        text: qsTr("Allow the assistant to see frames")
        tooltip: qsTr("Lets the model look at pictures from your footage to check its edits. Off by default; the pictures are sent to the AI service.")
        onToggled: Assistant.allowFrames = checked
    }

    ThemedLabel { text: qsTr("Editing knowledge folder (optional; built-in by default)") }
    ThemedTextField {
        Layout.fillWidth: true
        text: Assistant.knowledgeFolder
        placeholderText: qsTr("Empty = built-in editing skill. Or a folder with your own SKILL.md")
        Accessible.name: qsTr("Editing knowledge folder")
        onEditingFinished: Assistant.knowledgeFolder = text
    }

    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.panelBorder }

    ThemedLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        size: "sm"
        tone: "default"
        text: Assistant.consentText
    }
    ThemedCheckBox {
        visible: Assistant.provider !== "local"
        text: qsTr("I understand and agree")
        checked: Assistant.consent
        onToggled: {
            Assistant.consent = checked
            if (checked)
                Assistant.refreshModels(false)
        }
    }

    ThemedLabel {
        visible: !Assistant.ready
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: Assistant.notReadyReason
    }

    ThemedLabel {
        Layout.fillWidth: true
        wrapMode: Text.WrapAnywhere
        visible: Assistant.usageLogPath.length > 0
        text: qsTr("Token use per request is saved to %1").arg(Assistant.usageLogPath)
    }
}
