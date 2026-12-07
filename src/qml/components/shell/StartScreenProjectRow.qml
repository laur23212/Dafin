import QtQuick
import Drift

// One project in the start screen's list view: a small picture, the name, and when it was saved,
// how long it runs and (for Filmora / Premiere Pro projects) whose it is. Show in folder and
// remove appear on hover.
Rectangle {
    id: projectRow

    required property var modelData
    property string dateText: ""
    property string durationText: ""
    property string removeLabel: qsTr("Remove from list")

    signal openRequested(string path)
    signal removeRequested(string path)
    signal revealRequested(string path)
    signal relocateRequested(string path)
    signal deleteRequested(string path)

    property bool deleteMode: false
    property bool canRelocate: true

    readonly property bool exists: modelData.exists !== false
    readonly property bool hovered: rowHover.hovered
    readonly property string kind: modelData.kind || "dafin"
    readonly property string details: {
        const parts = []
        if (dateText.length > 0)
            parts.push(dateText)
        if (durationText.length > 0)
            parts.push(durationText)
        if (kind === "filmora")
            parts.push("Filmora")
        else if (kind === "premiere")
            parts.push("Premiere Pro")
        if (!exists)
            parts.push(qsTr("missing"))
        return parts.join("  ·  ")
    }

    width: ListView.view ? ListView.view.width : 0
    height: 64
    radius: Theme.c.startScreenProjectRow.radius
    color: hovered && (exists || deleteMode) ? Theme.c.startScreenProjectRow.backgroundHover
                             : Theme.c.startScreenProjectRow.background
    border.width: Theme.c.startScreenProjectRow.borderWidth
    border.color: deleteMode && hovered ? Theme.c.themedButton.destructiveBackgroundHover : Theme.c.startScreenProjectRow.border
    opacity: exists ? 1 : 0.6

    Behavior on color {
        ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
    }

    HoverHandler {
        id: rowHover
    }

    Row {
        anchors.left: parent.left
        anchors.right: rowButtons.left
        anchors.leftMargin: Theme.spacingMd
        anchors.rightMargin: Theme.spacingLg
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.spacingLg

        Rectangle {
            id: thumb
            width: 76
            height: 43
            radius: Theme.radiusSm
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.c.startScreenProjectCard.placeholder
            clip: true

            Image {
                id: thumbImage
                anchors.fill: parent
                source: projectRow.modelData.thumbnail || ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                cache: false
                sourceSize.width: 152
            }

            IconGlyph {
                anchors.centerIn: parent
                visible: thumbImage.status !== Image.Ready
                glyph: Theme.icons.film
                iconSize: Theme.iconSizeMd
                iconColor: Theme.c.startScreenProjectCard.placeholderIcon
            }
        }

        Column {
            width: parent.width - thumb.width - Theme.spacingLg
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            Text {
                width: parent.width
                text: projectRow.modelData.name
                color: Theme.c.startScreenProjectRow.foreground
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBase
                font.weight: Font.Medium
                elide: Text.ElideMiddle
            }

            Text {
                width: parent.width
                text: projectRow.details
                color: Theme.c.startScreenProjectRow.foregroundMuted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeXs
                elide: Text.ElideRight
            }
        }
    }

    // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
    // panel and most never show. visible is bound after creation so the reveal delay still applies.
    Loader {
        id: tipLoader
        visible: false
        readonly property bool want: projectRow.hovered && !revealArea.containsMouse && !removeArea.containsMouse
        property bool made: false
        onWantChanged: if (want) made = true
        active: made || want
        sourceComponent: Component {
            ThemedToolTip {
                parent: tipLoader.parent
                text: projectRow.exists
                      ? projectRow.modelData.path
                      : qsTr("This file has been moved or deleted:\n%1").arg(projectRow.modelData.path)
                Component.onCompleted: visible = Qt.binding(() => tipLoader.want)
            }
        }
    }

    // Below the buttons so a click on one of them never also opens the project.
    MouseArea {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: rowButtons.left
        cursorShape: projectRow.exists || projectRow.deleteMode ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: {
            if (projectRow.deleteMode)
                projectRow.deleteRequested(projectRow.modelData.path)
            else if (projectRow.exists)
                projectRow.openRequested(projectRow.modelData.path)
        }
    }

    Row {
        id: rowButtons
        anchors.right: parent.right
        anchors.rightMargin: Theme.spacingSm
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        opacity: projectRow.hovered || !projectRow.exists || projectRow.deleteMode ? 1 : 0

        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
        }

        Item {
            width: Theme.iconSizeMd + Theme.spacingSm * 2
            height: width
            visible: !projectRow.exists && projectRow.canRelocate

            IconGlyph {
                anchors.centerIn: parent
                glyph: Theme.icons.folderInput
                iconSize: Theme.iconSizeMd
                iconColor: locateArea.containsMouse ? Theme.c.startScreenProjectRow.iconHover
                                                    : Theme.c.startScreenProjectRow.icon
            }

            // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
            // panel and most never show. visible is bound after creation so the reveal delay still applies.
            Loader {
                id: tipLoader2
                visible: false
                readonly property bool want: locateArea.containsMouse
                property bool made: false
                onWantChanged: if (want) made = true
                active: made || want
                sourceComponent: Component {
                    ThemedToolTip {
                        parent: tipLoader2.parent
                        text: qsTr("Locate the file…")
                        Component.onCompleted: visible = Qt.binding(() => tipLoader2.want)
                    }
                }
            }

            MouseArea {
                id: locateArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: projectRow.relocateRequested(projectRow.modelData.path)
            }
        }

        Item {
            width: Theme.iconSizeMd + Theme.spacingSm * 2
            height: width
            visible: projectRow.exists

            IconGlyph {
                anchors.centerIn: parent
                glyph: Theme.icons.folder
                iconSize: Theme.iconSizeMd
                iconColor: revealArea.containsMouse ? Theme.c.startScreenProjectRow.iconHover
                                                    : Theme.c.startScreenProjectRow.icon
            }

            // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
            // panel and most never show. visible is bound after creation so the reveal delay still applies.
            Loader {
                id: tipLoader3
                visible: false
                readonly property bool want: revealArea.containsMouse
                property bool made: false
                onWantChanged: if (want) made = true
                active: made || want
                sourceComponent: Component {
                    ThemedToolTip {
                        parent: tipLoader3.parent
                        text: qsTr("Show in folder")
                        Component.onCompleted: visible = Qt.binding(() => tipLoader3.want)
                    }
                }
            }

            MouseArea {
                id: revealArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: projectRow.revealRequested(projectRow.modelData.path)
            }
        }

        Item {
            width: Theme.iconSizeMd + Theme.spacingSm * 2
            height: width

            IconGlyph {
                anchors.centerIn: parent
                glyph: Theme.icons.x
                iconSize: Theme.iconSizeMd
                iconColor: removeArea.containsMouse ? Theme.c.startScreenProjectRow.iconHover
                                                    : Theme.c.startScreenProjectRow.icon
            }

            // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
            // panel and most never show. visible is bound after creation so the reveal delay still applies.
            Loader {
                id: tipLoader4
                visible: false
                readonly property bool want: removeArea.containsMouse
                property bool made: false
                onWantChanged: if (want) made = true
                active: made || want
                sourceComponent: Component {
                    ThemedToolTip {
                        parent: tipLoader4.parent
                        text: projectRow.removeLabel
                        Component.onCompleted: visible = Qt.binding(() => tipLoader4.want)
                    }
                }
            }

            MouseArea {
                id: removeArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: projectRow.removeRequested(projectRow.modelData.path)
            }
        }

        Item {
            width: Theme.iconSizeMd + Theme.spacingSm * 2
            height: width

            IconGlyph {
                anchors.centerIn: parent
                glyph: Theme.icons.trash
                iconSize: Theme.iconSizeMd
                iconColor: deleteArea.containsMouse || projectRow.deleteMode ? Theme.c.themedButton.destructiveBackgroundHover
                                                                              : Theme.c.startScreenProjectRow.icon
            }

            // Dafin: made on the first hover or focus, not with the control. Hundreds were built with every
            // panel and most never show. visible is bound after creation so the reveal delay still applies.
            Loader {
                id: tipLoader5
                visible: false
                readonly property bool want: deleteArea.containsMouse
                property bool made: false
                onWantChanged: if (want) made = true
                active: made || want
                sourceComponent: Component {
                    ThemedToolTip {
                        parent: tipLoader5.parent
                        text: qsTr("Delete project…")
                        Component.onCompleted: visible = Qt.binding(() => tipLoader5.want)
                    }
                }
            }

            MouseArea {
                id: deleteArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: projectRow.deleteRequested(projectRow.modelData.path)
            }
        }
    }
}
