pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Drift
import "DonationOptions.js" as Donations

// Dafin: the "support the creator" window. Stripe and then PayPal are links that open the default
// browser; each crypto address is selectable text with its own Copy button, next to the coin's icon,
// and the network each address belongs to is spelled out, because a coin sent on the wrong network may
// never arrive. Everything shown comes from DonationOptions.js. Opened from DonateLink.qml (the
// export window and About).
ThemedDialog {
    id: root

    title: qsTr("Support Dafin")
    preferredWidth: 600
    showReject: false
    acceptText: qsTr("Close")
    acceptOnReturn: true

    function openDialog() {
        open()
    }

    // "ETH on Base" for a coin that lives on another network, just "BTC" for a network's own coin.
    function rowTitle(c) {
        return c.onNetwork ? qsTr("%1 on %2").arg(c.symbol).arg(c.network) : c.symbol
    }

    contentItem: Item {
        implicitHeight: Math.min(root.availableContentHeight, flick.contentHeight)
        implicitWidth: root.preferredWidth - 2 * root.padding

        Flickable {
            id: flick
            anchors.fill: parent
            contentWidth: width
            contentHeight: column.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: AppScrollBar { }

            Column {
                id: column
                width: flick.width - Theme.spacingLg
                spacing: Theme.spacingLg

                ThemedLabel {
                    width: parent.width
                    size: "sm"
                    tone: "default"
                    text: qsTr("Dafin is free and open source. If it helped you, you can support its development with a donation. It is completely optional, and every bit helps. Thank you!")
                }

                // --- Stripe ---------------------------------------------------------------
                ThemedLabel {
                    text: qsTr("Stripe")
                    size: "sm"
                    tone: "default"
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    width: parent.width
                    height: stripeRow.implicitHeight + 2 * Theme.spacingMd
                    radius: Theme.radiusMd
                    color: Theme.raisedBackground
                    border.width: 1
                    border.color: Theme.border

                    Row {
                        id: stripeRow
                        x: Theme.spacingMd
                        y: Theme.spacingMd
                        width: parent.width - 2 * Theme.spacingMd
                        spacing: Theme.spacingMd

                        Image {
                            id: stripeIcon
                            source: "qrc:/donate/stripe.svg"
                            width: 40
                            height: 40
                            sourceSize: Qt.size(80, 80)
                            fillMode: Image.PreserveAspectFit
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Column {
                            width: parent.width - stripeIcon.width - stripeButton.width - 2 * parent.spacing
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Theme.spacingXs

                            ThemedLabel {
                                width: parent.width
                                size: "xs"
                                wrapMode: Text.WordWrap
                                text: qsTr("Pay by credit or debit card. Stripe is an international payment platform used by millions of businesses. You do not pay inside Dafin: your web browser opens Stripe's secure page, and Dafin never sees your card details.")
                            }

                            // The hyperlink itself: the real address, so it is clear where it goes.
                            Text {
                                id: stripeLink
                                width: parent.width
                                wrapMode: Text.WrapAnywhere
                                textFormat: Text.StyledText
                                linkColor: Theme.primary
                                color: Theme.panelForeground
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeSm
                                text: "<a href=\"" + Donations.stripeUrl + "\">" + Donations.stripeShown + "</a>"
                                onLinkActivated: (link) => Qt.openUrlExternally(link)
                                Accessible.role: Accessible.Link
                                Accessible.name: qsTr("Donate with Stripe")

                                HoverHandler {
                                    cursorShape: stripeLink.hoveredLink.length > 0 ? Qt.PointingHandCursor
                                                                                   : Qt.ArrowCursor
                                }
                            }
                        }

                        ThemedButton {
                            id: stripeButton
                            variant: "primary"
                            glyph: Theme.icons.externalLink
                            text: qsTr("Donate")
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: Qt.openUrlExternally(Donations.stripeUrl)
                        }
                    }
                }

                // --- PayPal ---------------------------------------------------------------
                ThemedLabel {
                    text: qsTr("PayPal")
                    size: "sm"
                    tone: "default"
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    width: parent.width
                    height: paypalRow.implicitHeight + 2 * Theme.spacingMd
                    radius: Theme.radiusMd
                    color: Theme.raisedBackground
                    border.width: 1
                    border.color: Theme.border

                    Row {
                        id: paypalRow
                        x: Theme.spacingMd
                        y: Theme.spacingMd
                        width: parent.width - 2 * Theme.spacingMd
                        spacing: Theme.spacingMd

                        Image {
                            id: paypalIcon
                            source: "qrc:/donate/paypal.svg"
                            width: 40
                            height: 40
                            sourceSize: Qt.size(80, 80)
                            fillMode: Image.PreserveAspectFit
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Column {
                            width: parent.width - paypalIcon.width - paypalButton.width - 2 * parent.spacing
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Theme.spacingXs

                            ThemedLabel {
                                width: parent.width
                                size: "xs"
                                text: qsTr("Opens PayPal in your web browser")
                            }

                            // The hyperlink itself: the real address, so it is clear where it goes.
                            Text {
                                id: paypalLink
                                width: parent.width
                                wrapMode: Text.WrapAnywhere
                                textFormat: Text.StyledText
                                linkColor: Theme.primary
                                color: Theme.panelForeground
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeSm
                                text: "<a href=\"" + Donations.paypalUrl + "\">" + Donations.paypalShown + "</a>"
                                onLinkActivated: (link) => Qt.openUrlExternally(link)
                                Accessible.role: Accessible.Link
                                Accessible.name: qsTr("Donate with PayPal")

                                HoverHandler {
                                    cursorShape: paypalLink.hoveredLink.length > 0 ? Qt.PointingHandCursor
                                                                                   : Qt.ArrowCursor
                                }
                            }
                        }

                        ThemedButton {
                            id: paypalButton
                            variant: "primary"
                            glyph: Theme.icons.externalLink
                            text: qsTr("Donate")
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: Qt.openUrlExternally(Donations.paypalUrl)
                        }
                    }
                }

                // --- Crypto ---------------------------------------------------------------
                ThemedLabel {
                    text: qsTr("Cryptocurrency")
                    size: "sm"
                    tone: "default"
                    font.weight: Font.DemiBold
                }

                // The network warning. Kept above the addresses so it is read before copying one.
                Rectangle {
                    width: parent.width
                    height: warningColumn.implicitHeight + 2 * Theme.spacingMd
                    radius: Theme.radiusMd
                    color: Theme.raisedBackground
                    border.width: 1
                    border.color: Theme.warning

                    Column {
                        id: warningColumn
                        x: Theme.spacingMd
                        y: Theme.spacingMd
                        width: parent.width - 2 * Theme.spacingMd
                        spacing: Theme.spacingSm

                        ThemedLabel {
                            width: parent.width
                            size: "sm"
                            tone: "default"
                            font.weight: Font.DemiBold
                            text: qsTr("Warning")
                        }

                        ThemedLabel {
                            width: parent.width
                            size: "xs"
                            tone: "default"
                            text: qsTr("Sending crypto over the wrong network could mean losing your funds and me not receiving anything. Be sure to choose the right network.")
                        }

                        ThemedLabel {
                            width: parent.width
                            size: "xs"
                            text: qsTr("For example, ETH on Base means you can send ETH only on the Base blockchain. USDC on Solana means you can send USDC only on the Solana blockchain. If you use a crypto exchange (Coinbase, Binance, Kraken, etc.), the blockchain options appear when you withdraw. This is just a reminder.")
                        }
                    }
                }

                Repeater {
                    model: Donations.coins

                    delegate: Rectangle {
                        id: card

                        required property var modelData

                        width: column.width
                        height: cardRow.implicitHeight + 2 * Theme.spacingMd
                        radius: Theme.radiusMd
                        color: Theme.raisedBackground
                        border.width: 1
                        border.color: Theme.border

                        Row {
                            id: cardRow
                            x: Theme.spacingMd
                            y: Theme.spacingMd
                            width: parent.width - 2 * Theme.spacingMd
                            spacing: Theme.spacingMd

                            // The coin's icon, with the network's own small icon in the corner
                            // when the coin lives on another network.
                            Item {
                                id: iconBox
                                width: 44
                                height: 44
                                anchors.verticalCenter: parent.verticalCenter

                                Image {
                                    x: 0
                                    y: 0
                                    width: 40
                                    height: 40
                                    source: "qrc:/donate/" + card.modelData.icon + ".svg"
                                    sourceSize: Qt.size(80, 80)
                                    fillMode: Image.PreserveAspectFit
                                }

                                Rectangle {
                                    visible: card.modelData.badge.length > 0
                                    x: 24
                                    y: 24
                                    width: 20
                                    height: 20
                                    radius: 10
                                    color: Theme.raisedBackground

                                    Image {
                                        anchors.centerIn: parent
                                        width: 16
                                        height: 16
                                        source: card.modelData.badge.length > 0
                                                ? "qrc:/donate/" + card.modelData.badge + ".svg" : ""
                                        sourceSize: Qt.size(32, 32)
                                        fillMode: Image.PreserveAspectFit
                                    }
                                }
                            }

                            Column {
                                width: parent.width - iconBox.width - copyButton.width - 2 * parent.spacing
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: Theme.spacingXs

                                ThemedLabel {
                                    width: parent.width
                                    size: "sm"
                                    tone: "default"
                                    font.weight: Font.DemiBold
                                    text: root.rowTitle(card.modelData)
                                }

                                ThemedLabel {
                                    width: parent.width
                                    size: "xs"
                                    text: qsTr("%1 on the %2 network").arg(card.modelData.coin).arg(card.modelData.network)
                                }

                                // Selectable as well, for anyone who would rather copy by hand.
                                TextEdit {
                                    width: parent.width
                                    readOnly: true
                                    selectByMouse: true
                                    wrapMode: TextEdit.WrapAnywhere
                                    text: card.modelData.address
                                    color: Theme.panelForeground
                                    selectionColor: Theme.primary
                                    selectedTextColor: Theme.primaryForeground
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeXs
                                    Accessible.role: Accessible.StaticText
                                    Accessible.name: qsTr("%1 address").arg(root.rowTitle(card.modelData))
                                }
                            }

                            CopyButton {
                                id: copyButton
                                width: 104
                                anchors.verticalCenter: parent.verticalCenter
                                variant: "secondary"
                                label: qsTr("Copy")
                                copiedText: qsTr("Copied")
                                tooltip: qsTr("Copy the %1 address").arg(root.rowTitle(card.modelData))
                                copy: function () { return EditorState.mcp.copyText(card.modelData.address) }
                            }
                        }
                    }
                }
            }
        }
    }
}
