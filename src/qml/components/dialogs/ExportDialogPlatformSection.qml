import QtQuick
import QtQuick.Layouts
import Drift
import "ExportFormats.js" as Fmt
import "ExportQualityTiers.js" as Tiers

// Dafin: the Platform specific tab. Chat apps and email refuse files over a size; picking one
// makes an MP4 (H.264 + AAC, which they all play) that fits under it: Dafin shares the size
// between picture and sound over the export's length and picks the largest resolution that still
// looks right at that bitrate (Fmt.planForLimit). The limits and their sources are in
// ExportFormats.js. Social sites (YouTube, TikTok, Instagram) have no small cap; they get the
// size and bitrate they recommend.
Column {
    id: section
    required property var dialog

    width: parent.width
    spacing: Theme.spacingLg
    visible: dialog.exportTab === "platform"
    height: visible ? implicitHeight : 0
    clip: true

    ThemedLabel {
        text: qsTr("Messaging and email (size limit)")
    }

    Flow {
        width: parent.width
        spacing: Theme.spacingMd

        Repeater {
            model: Fmt.CAPPED_PLATFORMS

            delegate: ThemedChip {
                required property var modelData
                text: qsTr(modelData.label)
                selected: section.dialog.platformId === modelData.id
                tooltip: qsTr("Fit the export under %1's limit").arg(modelData.label)
                onClicked: section.dialog.pickPlatform(modelData.id)
            }
        }
    }

    // The platform's options (WhatsApp fast / slow connection, Discord Free / Nitro...).
    Flow {
        width: parent.width
        spacing: Theme.spacingMd
        visible: !!section.dialog.platformCurrent && section.dialog.platformCurrent.variants.length > 1
        height: visible ? implicitHeight : 0

        Repeater {
            model: section.dialog.platformCurrent ? section.dialog.platformCurrent.variants : []

            delegate: ThemedChip {
                required property var modelData
                variant: "secondary"
                text: qsTr(modelData.label)
                selected: !!section.dialog.platformVariant && section.dialog.platformVariant.id === modelData.id
                onClicked: section.dialog.pickPlatformVariant(modelData.id)
            }
        }
    }

    // What will be made, in one block.
    Column {
        width: parent.width
        spacing: Theme.spacingSm
        visible: !!section.dialog.platformCurrent
        height: visible ? implicitHeight : 0

        ThemedLabel {
            width: parent.width
            size: "sm"
            tone: "default"
            wrapMode: Text.WordWrap
            visible: section.dialog.platformPlan.ok
            text: section.dialog.platformPlan.ok
                  ? qsTr("Limit %1 MB · Dafin aims for %2 MB: %3×%4, %5 fps, %6 video + %7 kbps sound, MP4 (H.264 + AAC). About %8.")
                        .arg(section.dialog.platformVariant.capMB)
                        .arg(section.dialog.platformVariant.targetMB)
                        .arg(section.dialog.platformPlan.width).arg(section.dialog.platformPlan.height)
                        .arg(section.dialog.platformPlan.fps)
                        .arg(Tiers.fmtMbps(section.dialog.platformPlan.videoKbps / 1000))
                        .arg(section.dialog.platformPlan.audioKbps)
                        .arg(Tiers.fmtBytes(section.dialog.platformPlan.estimatedBytes))
                  : ""
        }

        ThemedLabel {
            width: parent.width
            size: "sm"
            wrapMode: Text.WordWrap
            color: Theme.c.toast.warning
            visible: section.dialog.platformPlan.ok && section.dialog.platformPlan.tooLong
            height: visible ? implicitHeight : 0
            text: qsTr("This video is too long to fit at a watchable quality (%1). Mark a shorter work area, or pick a larger option.")
                  .arg(Tiers.fmtDuration(section.dialog.exportSeconds))
        }

        ThemedLabel {
            width: parent.width
            size: "sm"
            wrapMode: Text.WordWrap
            visible: !!section.dialog.platformCurrent && section.dialog.platformCurrent.note.length > 0
            height: visible ? implicitHeight : 0
            text: section.dialog.platformCurrent ? qsTr(section.dialog.platformCurrent.note) : ""
        }
    }

    ThemedLabel {
        text: qsTr("Social media")
    }

    Flow {
        width: parent.width
        spacing: Theme.spacingMd

        Repeater {
            model: Fmt.SOCIAL_PLATFORMS

            delegate: ThemedChip {
                required property var modelData
                text: qsTr(modelData.label)
                selected: section.dialog.socialId === modelData.id
                tooltip: qsTr("%1 · %2:%3 · %4 kbps").arg(modelData.label)
                    .arg(modelData.aspectW).arg(modelData.aspectH).arg(modelData.videoBitrateKbps)
                onClicked: section.dialog.pickSocial(modelData.id)
            }
        }
    }

    ThemedLabel {
        width: parent.width
        size: "sm"
        wrapMode: Text.WordWrap
        visible: !!section.dialog.socialCurrent
        height: visible ? implicitHeight : 0
        text: {
            var p = section.dialog.socialCurrent
            if (!p)
                return ""
            var line = qsTr("%1×%2, %3 kbps, MP4 (H.264 + AAC).")
                       .arg(section.dialog.exportSize.width).arg(section.dialog.exportSize.height)
                       .arg(section.dialog.videoBitrateKbps)
            if (section.dialog.socialAspectMismatch(p))
                line += " " + qsTr("%1 videos are usually %2:%3. The export keeps your project's picture shape, so change the project size to match if you need that.")
                              .arg(p.label).arg(p.aspectW).arg(p.aspectH)
            return line
        }
    }
}
