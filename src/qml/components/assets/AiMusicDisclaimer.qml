import QtQuick
import Drift

// Dafin: what to know before publishing a song the AI made. Always shown at the top of Audio ›
// AI music: two lines, and the full list behind "Read more". `nonCommercial` adds YuE2's licence
// line in the warning colour (shown while YuE2 is the model picked).
Rectangle {
    id: root

    property bool nonCommercial: false
    property bool expanded: false

    width: parent ? parent.width : implicitWidth
    implicitHeight: body.implicitHeight + Theme.spacingMd * 2
    radius: Theme.radiusMd
    color: "transparent"
    border.width: 1
    border.color: root.nonCommercial ? Theme.warning : Theme.panelBorder

    Column {
        id: body
        x: Theme.spacingMd
        y: Theme.spacingMd
        width: root.width - Theme.spacingMd * 2
        spacing: Theme.spacingXs

        Row {
            spacing: Theme.spacingXs
            IconGlyph {
                anchors.verticalCenter: parent.verticalCenter
                glyph: Theme.icons.info
                iconSize: 14
                iconColor: root.nonCommercial ? Theme.warning : Theme.primary
            }
            ThemedLabel {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Before you publish an AI song")
                size: "sm"
            }
        }

        AiHint {
            text: qsTr("The songs are made on this computer and are yours to use under each model's licence, but an AI song can sound like music that already exists, by chance. Listen before you publish, and check it with YouTube's copyright check (or your platform's) before you monetise a video.")
        }

        AiHint {
            visible: root.nonCommercial
            warning: true
            text: qsTr("YuE2 is for non-commercial use only (CC BY-NC 4.0): no monetised videos, sponsored content, paid work or releases that earn money. Credit \"YuE2 by M-A-P\". For monetised videos use ACE-Step 1.5 (MIT) or HeartMuLa (Apache-2.0).")
        }

        Column {
            width: parent.width
            spacing: Theme.spacingXs
            visible: root.expanded

            AiHint { text: qsTr("• Don't ask for a real artist's voice, name or song (\"in the voice of…\", \"a copy of…\"), and don't use it to imitate a real person.") }
            AiHint { text: qsTr("• Don't paste lyrics you didn't write or don't have the right to use.") }
            AiHint { text: qsTr("• Say that the music was made with AI where your platform asks (YouTube's \"altered or synthetic content\" setting, for example).") }
            AiHint { text: qsTr("• Platforms and distributors have their own rules for AI music; some don't accept it for streaming releases or Content ID. Check theirs before you upload.") }
            AiHint { text: qsTr("• The model's licence, installed with it, is the binding text. Dafin records the model, licence, style, lyrics and seed on each song in Media, so you can show how it was made.") }
            AiHint { text: qsTr("• This is not legal advice. For a commercial release, ask someone who knows music law where you live.") }
        }

        Text {
            text: root.expanded ? qsTr("Show less") : qsTr("Read more")
            color: Theme.primary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeXs
            font.underline: moreHover.hovered
            HoverHandler { id: moreHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.expanded = !root.expanded }
            Accessible.role: Accessible.Button
            Accessible.name: text
        }
    }
}
