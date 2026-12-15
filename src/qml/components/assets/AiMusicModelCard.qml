import QtQuick
import Drift

// Dafin: one AI music model in Audio › AI music: what it is good at, its licence in plain words,
// whether this computer runs it well, and one button that downloads and sets up everything it
// needs (the model and, the first time, the audio.cpp engine for this computer). YuE2's
// non-commercial licence is accepted here first, the same way Extras asks for it.
Rectangle {
    id: root

    // A row of AiMusic.models.
    required property var info
    // What it is good at, one or two sentences.
    property string blurb: ""
    property string tryUrl: ""

    readonly property var entry: {
        void Addons.catalog
        return Addons.entry(root.info.id)
    }
    readonly property bool hasTerms: (root.entry.terms || "").length > 0
    readonly property bool termsAccepted: !root.hasTerms || !!root.entry.termsAccepted
    readonly property bool installed: !!root.info.installed
    readonly property var installIds: {
        void AiMusic.models
        void Addons.catalog
        return AiMusic.installIds(root.info.id)
    }

    width: parent ? parent.width : implicitWidth
    implicitHeight: body.implicitHeight + Theme.spacingMd * 2
    radius: Theme.radiusMd
    color: "transparent"
    border.width: 1
    border.color: Theme.panelBorder

    Column {
        id: body
        x: Theme.spacingMd
        y: Theme.spacingMd
        width: root.width - Theme.spacingMd * 2
        spacing: Theme.spacingSm

        Flow {
            width: parent.width
            spacing: Theme.spacingSm

            ThemedLabel {
                text: root.info.name
                size: "sm"
                tone: "default"
            }

            Rectangle {
                height: badge.implicitHeight + 4
                width: badge.implicitWidth + Theme.spacingSm * 2
                radius: height / 2
                color: "transparent"
                border.width: 1
                border.color: root.info.commercialUse ? Theme.primary : Theme.warning
                Text {
                    id: badge
                    anchors.centerIn: parent
                    text: root.info.commercialUse ? qsTr("%1 · OK for monetised videos").arg(root.info.license)
                                                  : qsTr("%1 · Non-commercial only").arg(root.info.license)
                    color: root.info.commercialUse ? Theme.primary : Theme.warning
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeXs
                }
            }

            Text {
                text: root.installed ? qsTr("Installed") : qsTr("%1 GB").arg(Number(root.info.approxGb).toFixed(1))
                color: root.installed ? Theme.primary : Theme.c.subtitlesTab.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
            }
        }

        AiHint { text: root.blurb; visible: text.length > 0 }

        AiHint {
            text: root.info.placementText || ""
            warning: root.info.placement === "too-big"
        }

        // YuE2: its licence has to be accepted before it downloads (installMany refuses otherwise).
        Column {
            width: parent.width
            spacing: Theme.spacingXs
            visible: !root.installed && root.hasTerms

            AiHint {
                warning: true
                text: root.entry.terms || ""
            }

            ThemedCheckBox {
                width: parent.width
                text: qsTr("I accept: I will use YuE2 and its songs for non-commercial projects only")
                checked: root.termsAccepted
                enabled: !root.termsAccepted
                onToggled: if (checked) Addons.acceptTerms(root.info.id)
            }
        }

        ThemedButton {
            visible: !root.installed && root.tryUrl.length > 0
            text: qsTr("Hear it online first")
            glyph: Theme.icons.externalLink
            variant: "ghost"
            tooltip: qsTr("Opens the makers' demo on Hugging Face in your browser")
            onClicked: Qt.openUrlExternally(root.tryUrl)
        }

        AiModelDownload {
            width: parent.width
            visible: !root.installed && root.termsAccepted && root.installIds.length > 0
            addonIds: root.installIds
            compact: true
            purpose: qsTr("Dafin downloads %1 and sets it up; nothing else to install.").arg(root.info.name)
            buttonText: qsTr("Download and set up")
        }

        ThemedButton {
            visible: root.installed
            text: qsTr("Licence and details")
            glyph: Theme.icons.externalLink
            variant: "ghost"
            tooltip: qsTr("Opens this model in Extras: its licence, where it comes from, and Remove")
            onClicked: ShellBridge.main.openExtrasTarget("addon:" + root.info.id)
        }
    }
}
