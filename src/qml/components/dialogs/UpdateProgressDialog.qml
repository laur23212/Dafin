pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Drift

// Dafin: the one window an update lives in once Update is pressed. It shows a progress bar while
// the new version downloads and is prepared, then the gift on top of it opens with a burst of
// confetti and "Open new version" restarts into the update. Replaces the old flow, where the
// Downloads window opened first and a second "Update ready" pop-up appeared at the end.
//
// - Hide keeps the download going in the background; the window comes back by itself, gift and
//   all, when the update is ready (Main.qml opens it on Updates.installReady).
// - Open new version closes the window and calls Updates.requestQuit(), so the unsaved-changes
//   prompt still runs before Dafin restarts.
// - Weak computers (Low-spec mode) get fewer confetti pieces; the animation is plain Rectangles
//   and one NumberAnimation per piece, with no particle module and nothing running once it ends.
ThemedDialog {
    id: root

    readonly property bool failed: Updates.phase === "failed"
    readonly property bool done: Updates.readyToInstall && !failed
    readonly property bool busy: !done && !failed

    // Fired when the gift opens; every confetti piece listens.
    signal celebrate()

    // Gift colours are decoration, not UI chrome, so they do not come from the theme.
    readonly property color giftBody: "#E5484D"
    readonly property color giftBodyDark: "#C93A40"
    readonly property color giftRibbon: "#F8B81C"
    readonly property color giftRibbonDark: "#D99A0B"
    readonly property var confettiColors: ["#F8B81C", "#E5484D", "#3E9BFF", "#30C48D", "#B26BFF", "#FF7AC6"]
    readonly property int confettiCount: EditorState.preferences.lowSpecMode ? 28 : 64

    title: failed ? qsTr("Update failed")
           : done ? qsTr("Dafin %1 is ready").arg(Updates.latestVersion)
                  : qsTr("Updating Dafin")
    preferredWidth: Theme.dialogWidthMd
    showFooter: false
    acceptOnReturn: false
    closePolicy: busy ? Popup.CloseOnEscape : (Popup.CloseOnEscape | Popup.CloseOnPressOutside)

    Shortcut {
        sequences: ["Return", "Enter"]
        enabled: root.visible && root.done
        onActivated: root.openNewVersion()
    }

    function openNewVersion() {
        root.close()
        Updates.requestQuit()
    }

    readonly property string statusText: {
        if (failed)
            return Updates.error.length > 0 ? Updates.error : qsTr("The update did not finish.")
        if (done)
            return Updates.installScheduled
                   ? qsTr("Dafin %1 will install when you close Dafin. You can also open it right now.")
                         .arg(Updates.latestVersion)
                   : qsTr("Your new version is wrapped up and waiting. Save your work, then open it.")
        if (Updates.preparing)
            return qsTr("Getting the update ready…")
        // The download never gives up on a slow or dropped connection: it waits, then carries
        // on from the byte it stopped at.
        if (Updates.reconnecting)
            return qsTr("The connection dropped. Picking up where it stopped… %1%")
                   .arg(Math.round(Updates.progress * 100))
        if (Updates.progress > 0)
            return qsTr("Downloading Dafin %1… %2%").arg(Updates.latestVersion)
                   .arg(Math.round(Updates.progress * 100))
        return qsTr("Starting the download…")
    }

    onDoneChanged: {
        if (done && opened)
            celebrateTimer.restart()
    }

    onOpened: {
        Updates.markAnnounced()
        if (done)
            celebrateTimer.restart()
        else
            primaryButton.forceActiveFocus()
    }

    // A short beat after the window appears, so the gift is seen closed first.
    Timer {
        id: celebrateTimer
        interval: 350
        onTriggered: root.celebrate()
    }

    contentItem: Item {
        id: stage
        implicitHeight: column.implicitHeight
        width: parent ? parent.width : Theme.dialogWidthMd

        Column {
            id: column
            width: parent.width
            spacing: Theme.spacingLg

            // ---- The gift ------------------------------------------------------------------
            Item {
                id: gift
                width: parent.width
                height: 150

                // 0 = wrapped, 1 = open. Eases with a little overshoot so the lid pops.
                property real open: root.done ? 1 : 0
                Behavior on open {
                    NumberAnimation { duration: 650; easing.type: Easing.OutBack; easing.overshoot: 1.6 }
                }

                // Soft light that rises out of the open box.
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 30
                    width: 150
                    height: 110
                    radius: 75
                    opacity: gift.open * 0.55
                    scale: 0.6 + gift.open * 0.5
                    gradient: Gradient {
                        orientation: Gradient.Vertical
                        GradientStop { position: 0.0; color: "#00FFE9A8" }
                        GradientStop { position: 1.0; color: "#FFFFE9A8" }
                    }
                }

                // The gift wobbles gently while the download runs and stops when it is open.
                Item {
                    id: giftBox
                    width: 112
                    height: 112
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    transformOrigin: Item.Bottom

                    SequentialAnimation on rotation {
                        running: root.busy && root.visible
                        loops: Animation.Infinite
                        onRunningChanged: if (!running) giftBox.rotation = 0
                        NumberAnimation { to: -3; duration: 520; easing.type: Easing.InOutSine }
                        NumberAnimation { to: 3; duration: 1040; easing.type: Easing.InOutSine }
                        NumberAnimation { to: 0; duration: 520; easing.type: Easing.InOutSine }
                    }

                    // Box.
                    Rectangle {
                        id: boxBody
                        width: 96
                        height: 66
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        radius: 6
                        color: root.giftBody

                        // Shaded side so it reads as a box, not a flat tile.
                        Rectangle {
                            anchors.right: parent.right
                            width: parent.width * 0.22
                            height: parent.height
                            radius: parent.radius
                            color: root.giftBodyDark
                            opacity: 0.55
                        }
                        // Ribbon down the front.
                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 16
                            height: parent.height
                            color: root.giftRibbon
                        }
                    }

                    // Lid with its bow; hops up and to the side when the gift opens.
                    Item {
                        id: lid
                        width: 108
                        height: 44
                        anchors.horizontalCenter: parent.horizontalCenter
                        x: (parent.width - width) / 2 + gift.open * 46
                        y: parent.height - boxBody.height - 18 - gift.open * 56
                        rotation: gift.open * 24
                        transformOrigin: Item.Bottom

                        Rectangle {
                            id: lidBar
                            width: parent.width
                            height: 20
                            anchors.bottom: parent.bottom
                            radius: 5
                            color: root.giftBodyDark

                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 16
                                height: parent.height
                                color: root.giftRibbonDark
                            }
                        }

                        // Bow: two loops and a knot.
                        Rectangle {
                            width: 26
                            height: 16
                            radius: 8
                            color: root.giftRibbon
                            border.width: 2
                            border.color: root.giftRibbonDark
                            x: parent.width / 2 - 25
                            y: 6
                            rotation: -22
                        }
                        Rectangle {
                            width: 26
                            height: 16
                            radius: 8
                            color: root.giftRibbon
                            border.width: 2
                            border.color: root.giftRibbonDark
                            x: parent.width / 2 - 1
                            y: 6
                            rotation: 22
                        }
                        Rectangle {
                            width: 10
                            height: 10
                            radius: 5
                            color: root.giftRibbonDark
                            x: parent.width / 2 - 5
                            y: 11
                        }
                    }
                }
            }

            // ---- Message and bar -----------------------------------------------------------
            ThemedLabel {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                size: "base"
                tone: "default"
                wrapMode: Text.WordWrap
                text: root.failed ? qsTr("Something went wrong")
                      : root.done ? qsTr("Your update is ready!")
                      : qsTr("Dafin %1 is on its way").arg(Updates.latestVersion)
            }

            ThemedProgressBar {
                width: parent.width
                visible: root.busy
                indeterminate: Updates.downloading && Updates.progress <= 0
                value: Updates.preparing ? 1 : Updates.progress
            }

            ThemedLabel {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                size: "sm"
                tone: "default"
                wrapMode: Text.WordWrap
                text: root.statusText
                color: root.failed ? Theme.c.downloadsJobRow.destructive : Theme.c.themedLabel.foreground
            }

            // ---- Buttons -------------------------------------------------------------------
            Item {
                width: parent.width
                height: primaryButton.height

                // Only while it downloads: stop the update altogether.
                ThemedButton {
                    anchors.left: parent.left
                    visible: root.busy
                    variant: "ghost"
                    text: qsTr("Cancel update")
                    tooltip: qsTr("Stops the download. You can start it again from the update notice.")
                    onClicked: {
                        Updates.cancelDownload()
                        root.close()
                    }
                }

                Row {
                    anchors.right: parent.right
                    spacing: Theme.spacingLg

                    ThemedButton {
                        visible: root.busy
                        variant: "secondary"
                        text: qsTr("Hide")
                        tooltip: qsTr("Keep working. The update keeps downloading and this window comes back when it is ready.")
                        onClicked: root.close()
                    }

                    ThemedButton {
                        visible: root.done && !Updates.installScheduled
                        variant: "secondary"
                        text: qsTr("Install when I close Dafin")
                        onClicked: {
                            Updates.scheduleInstallOnQuit()
                            root.close()
                        }
                    }

                    ThemedButton {
                        visible: root.failed
                        variant: "secondary"
                        text: qsTr("Close")
                        onClicked: root.close()
                    }

                    ThemedButton {
                        id: primaryButton
                        visible: root.done || root.failed
                        variant: "primary"
                        glyph: Theme.icons.refresh
                        text: root.failed ? qsTr("Retry") : qsTr("Open new version")
                        tooltip: root.failed ? qsTr("Try the update again")
                                 : qsTr("Closes Dafin (you can save first), installs the update and opens Dafin again")
                        onClicked: {
                            if (root.failed)
                                Updates.retryUpdate()
                            else
                                root.openNewVersion()
                        }
                    }
                }
            }
        }

        // ---- Confetti ----------------------------------------------------------------------
        // Drawn over the whole window area, ignoring the mouse. Each piece flies on a parabola
        // from the open box: t runs 0..1 once per celebration and everything else is a function
        // of t, so a finished piece costs nothing.
        Item {
            id: confetti
            anchors.fill: parent
            z: 10
            enabled: false

            Repeater {
                model: root.confettiCount

                delegate: Rectangle {
                    id: piece
                    required property int index

                    // Cheap deterministic pseudo-random numbers per piece (same look every time).
                    function rnd(salt) {
                        const v = Math.sin((piece.index + 1) * 12.9898 + salt * 78.233) * 43758.5453
                        return v - Math.floor(v)
                    }

                    property real t: 0
                    readonly property real originX: confetti.width / 2
                    readonly property real originY: gift.y + gift.height * 0.55
                    readonly property real vx: (rnd(1) - 0.5) * confetti.width * 1.15
                    readonly property real vy: -(150 + rnd(2) * 190)
                    readonly property real gravity: 520 + rnd(3) * 220
                    readonly property real life: 1500 + rnd(4) * 1100

                    width: 6 + rnd(5) * 5
                    height: 9 + rnd(6) * 7
                    radius: rnd(7) > 0.7 ? width / 2 : 1
                    color: root.confettiColors[index % root.confettiColors.length]
                    visible: t > 0 && t < 1
                    x: originX + vx * t - width / 2
                    // Time in seconds scaled to this piece's own lifetime.
                    y: originY + vy * (t * life / 1000) + 0.5 * gravity * Math.pow(t * life / 1000, 2)
                    rotation: (rnd(8) - 0.5) * 900 * t
                    opacity: t < 0.72 ? 1 : Math.max(0, (1 - t) / 0.28)
                    // Pieces turn edge-on as they tumble, which is what makes it read as paper.
                    transform: Scale {
                        origin.x: piece.width / 2
                        origin.y: piece.height / 2
                        yScale: Math.cos(piece.t * (6 + piece.rnd(9) * 10))
                    }

                    NumberAnimation {
                        id: flight
                        target: piece
                        property: "t"
                        from: 0
                        to: 1
                        duration: piece.life
                    }

                    Connections {
                        target: root
                        function onCelebrate() {
                            flight.restart()
                        }
                    }
                }
            }
        }
    }
}
