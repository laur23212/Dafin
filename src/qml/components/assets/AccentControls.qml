import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: improve the accent of a recording on the timeline (EditorState.accent): which recording
// (the selected clip or a whole track), which accent, the download the first time, and, for a chosen
// accent, the words that will be read out, to correct before or after. The result takes the clip's
// place in one undo step; another accent always starts from the original recording again.
Column {
    id: root

    spacing: Theme.spacingLg

    readonly property var accent: EditorState.accent
    readonly property bool busy: root.accent.running

    // "clip" (whatever is selected) until a track is picked. Without a usable selection the first
    // track with sound shows.
    property string wantedTarget: "clip"
    readonly property string target: targetBox.currentValue || ""
    readonly property var chosen: root.accent.accents.find(a => a.id === accentBox.currentValue) || ({})
    readonly property bool ready: root.chosen.ready === true
    readonly property bool fits: root.chosen.fits === true

    readonly property var intonations: {
        void root.accent.accents
        return root.accent.intonations(root.chosen.id || "")
    }
    readonly property var melody: root.intonations.find(m => m.id === intonationBox.currentValue) || ({})
    readonly property var performer: {
        void Addons.catalog
        return Addons.entry("dafin.accent.performer")
    }
    readonly property bool needsTerms: !root.ready && root.melody.nonCommercial === true
    readonly property bool termsAccepted: !!root.performer.termsAccepted

    readonly property bool restorable: {
        void root.accent.targets
        void root.accent.running
        return root.target.length > 0 && root.accent.canRestore(root.target)
    }
    // Heard in this recording, and a chosen accent will read them out.
    readonly property bool wordsShown: {
        void root.accent.targets
        return !root.chosen.neutral && root.accent.words.length > 0
               && root.accent.wordsTarget === root.accent.resolved(root.target)
    }

    function syncTarget() {
        const at = targetBox.indexOfValue(root.wantedTarget)
        targetBox.currentIndex = root.accent.targets.length === 0 ? -1 : Math.max(0, at)
    }

    Column {
        width: root.width
        spacing: Theme.spacingXs

        ThemedLabel {
            text: qsTr("Recording")
            tone: "default"
            size: "sm"
        }

        ThemedComboBox {
            id: targetBox
            objectName: "accentTarget"
            width: root.width
            enabled: !root.busy && count > 0
            model: root.accent.targets
            textRole: "label"
            valueRole: "value"
            displayText: count > 0 ? currentText : qsTr("No sound on the timeline")
            tooltip: qsTr("The selected clip, or every clip on a track")
            Component.onCompleted: root.syncTarget()
            onModelChanged: root.syncTarget()
            onActivated: root.wantedTarget = currentValue
        }

        AiHint {
            visible: targetBox.count === 0
            text: qsTr("Put a voice recording on the timeline first.")
        }
    }

    Column {
        width: root.width
        spacing: Theme.spacingXs

        ThemedLabel {
            text: qsTr("Accent")
            tone: "default"
            size: "sm"
        }

        ThemedComboBox {
            id: accentBox
            objectName: "accentChoice"
            width: root.width
            enabled: !root.busy
            model: root.accent.accents
            textRole: "name"
            valueRole: "id"
            function sync() { currentIndex = Math.max(0, indexOfValue(root.accent.lastAccent)) }
            Component.onCompleted: sync()
            onModelChanged: sync()
            onActivated: root.accent.lastAccent = currentValue

            Connections {
                target: root.accent
                function onLastAccentChanged() { accentBox.sync() }
            }
        }

        AiHint { text: root.chosen.hint || "" }
    }

    // Whose melody the new accent has; the neutral one always keeps the speaker's.
    Column {
        width: root.width
        spacing: Theme.spacingXs
        visible: root.intonations.length > 0

        ThemedLabel {
            text: qsTr("Intonation")
            tone: "default"
            size: "sm"
        }

        ThemedComboBox {
            id: intonationBox
            objectName: "accentIntonation"
            width: root.width
            enabled: !root.busy
            model: root.intonations
            textRole: "name"
            valueRole: "id"
            tooltip: qsTr("Whose melody the sentences have")
            function sync() { currentIndex = Math.max(0, indexOfValue(root.accent.intonation)) }
            Component.onCompleted: sync()
            onModelChanged: sync()
            onActivated: root.accent.intonation = currentValue
        }

        AiHint {
            warning: root.melody.nonCommercial === true
            text: root.melody.hint || ""
        }
    }

    AiHint {
        visible: text.length > 0
        warning: !root.fits
        text: root.chosen.where || ""
    }

    // Vevo2's licence is accepted here first, as Extras asks for it (installMany refuses otherwise).
    Column {
        width: root.width
        spacing: Theme.spacingXs
        visible: root.needsTerms && root.fits

        AiHint {
            warning: true
            text: root.performer.terms || ""
        }
        ThemedCheckBox {
            width: root.width
            text: qsTr("I accept: I will use it for non-commercial projects only")
            checked: root.termsAccepted
            enabled: !root.termsAccepted
            onToggled: if (checked) Addons.acceptTerms("dafin.accent.performer")
        }
    }

    AiModelDownload {
        width: root.width
        visible: !root.ready && root.fits && (!root.needsTerms || root.termsAccepted)
        addonIds: {
            void root.accent.accents
            return root.accent.installIds(root.chosen.id || "")
        }
        purpose: root.chosen.neutral
                 ? qsTr("The neutral accent needs its model (AuK by Tencent, MIT licence).")
                 : root.needsTerms ? qsTr("The AI intonation needs its model (Vevo2, non-commercial use only), on top of the accents.")
                 : qsTr("Chosen accents need native voices, a voice matcher and speech recognition (Kokoro, Chatterbox and Whisper, free for any use). One download covers all of them.")
        buttonText: qsTr("Download and install")
    }

    Column {
        width: root.width
        spacing: Theme.spacingSm
        visible: root.wordsShown && !root.busy

        ThemedLabel {
            text: qsTr("Words")
            tone: "default"
            size: "sm"
        }
        AiHint { text: qsTr("This is what the new accent says. Correct a word that was heard wrong, then press Improve accent.") }

        ListView {
            id: wordList
            objectName: "accentWords"
            width: root.width
            height: Math.min(contentHeight, 260)
            clip: true
            spacing: Theme.spacingXs
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: AppScrollBar { }
            model: root.accent.words

            delegate: Row {
                id: line
                required property var modelData
                required property int index
                width: ListView.view.width
                spacing: Theme.spacingSm

                Text {
                    width: 34
                    anchors.verticalCenter: parent.verticalCenter
                    text: line.modelData.time
                    color: Theme.c.subtitlesTab.foregroundMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }
                ThemedTextField {
                    width: line.width - 34 - line.spacing - Theme.spacingMd
                    text: line.modelData.text
                    font.family: Theme.fontFamily
                    Accessible.name: qsTr("Words at %1").arg(line.modelData.time)
                    onTextEdited: root.accent.setWord(line.index, text)
                }
            }
        }
    }

    Column {
        width: root.width
        spacing: Theme.spacingSm
        visible: root.ready && !root.busy

        ThemedButton {
            objectName: "accentGo"
            width: root.width
            text: qsTr("Improve accent")
            variant: "primary"
            glyph: Theme.icons.languages
            enabled: root.target.length > 0 && root.fits
            tooltip: qsTr("Replaces the recording on the timeline. One undo step.")
            onClicked: root.accent.improve(root.target, root.chosen.id)
        }

        ThemedButton {
            width: root.width
            visible: !root.chosen.neutral && !root.wordsShown
            text: qsTr("Check the words first")
            variant: "secondary"
            glyph: Theme.icons.fileText
            enabled: root.target.length > 0
            tooltip: qsTr("Writes down what is said, so you can correct it before the new accent says it")
            onClicked: root.accent.readWords(root.target, root.chosen.id)
        }
    }

    ThemedButton {
        width: root.width
        visible: root.restorable && !root.busy
        text: qsTr("Use the original recording")
        variant: "secondary"
        glyph: Theme.icons.reset
        onClicked: root.accent.restore(root.target)
    }

    Column {
        width: root.width
        spacing: Theme.spacingSm
        visible: root.busy

        Text {
            width: root.width
            elide: Text.ElideRight
            text: qsTr("%1 %2%").arg(root.accent.status).arg(Math.round(root.accent.progress * 100))
            color: Theme.c.subtitlesTab.statusForeground
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
        }
        ThemedProgressBar {
            width: root.width
            value: root.accent.progress
        }
        ThemedButton {
            text: qsTr("Cancel")
            variant: "destructive"
            glyph: Theme.icons.x
            tooltip: qsTr("Nothing is changed.")
            onClicked: root.accent.cancel()
        }
    }

    Column {
        width: root.width
        spacing: Theme.spacingSm
        visible: !root.busy && root.accent.message.length > 0

        AiHint {
            objectName: "accentMessage"
            warning: root.accent.failed
            text: root.accent.message
        }
        ThemedButton {
            visible: root.accent.otherLanguage && root.target.length > 0
            text: qsTr("It is the right language, go on")
            variant: "secondary"
            tooltip: qsTr("A strong accent can sound like another language")
            onClicked: root.accent.improve(root.target, root.chosen.id, true)
        }
    }

    AiHint {
        text: qsTr("Works best on a clean voice with no music under it: run AI audio denoise or Vocal remover first if needed. Only change your own voice, or one you have permission for.")
    }
}
