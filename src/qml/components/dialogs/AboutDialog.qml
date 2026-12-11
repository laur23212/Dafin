import QtQuick
import QtQuick.Controls.Basic
import Drift

ThemedDialog {
    id: root

    title: qsTr("About Drift")
    preferredWidth: 520
    showFooter: true
    showReject: false
    acceptText: qsTr("Close")

    contentItem: Column {
        spacing: Theme.spacingXl
        width: parent ? parent.width : 520

        Row {
            spacing: Theme.spacingXl
            anchors.horizontalCenter: parent.horizontalCenter

            Image {
                source: "qrc:/app/drift.png"
                width: 64
                height: 64
                fillMode: Image.PreserveAspectFit
                mipmap: true
            }

            Column {
                spacing: Theme.spacingXs
                anchors.verticalCenter: parent.verticalCenter

                ThemedLabel {
                    text: qsTr("Drift")
                    size: "xl"
                    font.weight: Font.DemiBold
                }

                ThemedLabel {
                    text: qsTr("Version %1").arg(Updates.currentVersion)
                    tone: "muted"
                    size: "sm"
                }
            }
        }

        ThemedLabel {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            size: "sm"
            text: qsTr("Dafin is an open-source video editor forked from Drift by Cutwire Studios, developed by Laurențiu Lucaci using Claude and ChatGPT for code and asset generation.")
        }

        ThemedLabel {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            size: "sm"
            text: qsTr("While AI tools made this fork possible, Dafin is strictly human-directed—not \"vibe-coded\" or AI slop. This isn't a weekend project; it represents long-term, dedicated development driven by my experience as a YouTuber. My goal is to make Dafin the best editor it can be, and I plan to keep improving it for a long time to come. I hope you enjoy using it and find it valuable for your own projects!")
        }

        // Dafin: the donation window, same link as under the export progress.
        DonateLink {
            width: parent.width
        }

        ThemedLabel {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            size: "xs"
            tone: "muted"
            text: qsTr("Licensed under GPLv3. Copyright © CutWire Studios.")
        }
    }
}
