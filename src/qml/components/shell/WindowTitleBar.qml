import QtQuick
import QtQuick.Window
import Drift

// Dafin's own title bar, drawn instead of the system frame when the theme asks for it
// (`window.customChrome`, set by Dafin Premium). Dafin logo and name on the left, the project
// name in the middle, minimize / maximize / close on the right, all in the theme's colours.
//
// - Dragging the bar moves the window through the system (startSystemMove), so the platform's own
//   edge snapping keeps working; double-click maximizes and restores.
// - The three buttons are drawn from plain shapes, so they look the same on every platform.
// - Resizing from the edges is WindowResizeGrips.qml, which Main.qml puts over the window.
// Visual and window-state only: no files, network or project data.
Item {
    id: root

    // The window this bar belongs to (the editor's ApplicationWindow or a tool Window).
    required property var appWindow
    // Shown in the middle: the project's name in the editor, the tool's title in a tool window.
    property string centerText: ""
    property bool showCenterText: true
    // False drops the minimize button. minimizeAction, when set, replaces the system minimize.
    property bool canMinimize: true
    property var minimizeAction: null

    readonly property bool maximized: appWindow.visibility === Window.Maximized
    readonly property color barColor: Theme.c.appWindow.background
    readonly property color foreground: Theme.c.themedLabel.foreground
    readonly property color muted: Theme.c.themedLabel.foregroundMuted
    readonly property color hoverFill: Theme.popoverHover

    implicitHeight: 40
    height: implicitHeight

    function toggleMaximize() {
        root.appWindow.visibility = root.maximized ? Window.Windowed : Window.Maximized
    }

    Rectangle {
        anchors.fill: parent
        color: root.barColor
    }

    // Hairline between the bar and the header below it.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: Theme.c.themedDialog.border
        opacity: 0.6
    }

    // Everything that is not a button drags the window.
    Item {
        id: dragArea
        anchors.fill: parent

        DragHandler {
            target: null
            grabPermissions: PointerHandler.CanTakeOverFromAnything
            onActiveChanged: if (active) root.appWindow.startSystemMove()
        }
        TapHandler {
            acceptedButtons: Qt.LeftButton
            onDoubleTapped: root.toggleMaximize()
        }
    }

    // ---- Logo and name -----------------------------------------------------------------------
    Row {
        id: brand
        anchors.left: parent.left
        anchors.leftMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10

        Rectangle {
            width: 26
            height: 26
            radius: 8
            color: Theme.raisedBackground
            border.width: 1
            border.color: Theme.c.themedDialog.border
            anchors.verticalCenter: parent.verticalCenter

            Image {
                anchors.centerIn: parent
                width: 18
                height: 18
                source: "qrc:/app/drift.png"
                sourceSize.width: 36
                sourceSize.height: 36
                smooth: true
                mipmap: true
                fillMode: Image.PreserveAspectFit
            }
        }

        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 5

            Text {
                text: "Dafin"
                color: root.foreground
                font.family: Theme.fontFamily
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }
            Text {
                text: qsTr("Video Editor")
                color: root.muted
                font.family: Theme.fontFamily
                font.pixelSize: 14
            }
        }
    }

    // ---- Project name ------------------------------------------------------------------------
    Text {
        id: projectName
        readonly property string name: root.centerText
        anchors.verticalCenter: parent.verticalCenter
        x: Math.max(brand.x + brand.width + 24,
                    Math.min((root.width - width) / 2, windowButtons.x - 24 - width))
        width: Math.min(implicitWidth, Math.max(0, windowButtons.x - brand.x - brand.width - 48))
        visible: root.showCenterText && name.length > 0 && width > 40
        text: name
        elide: Text.ElideRight
        color: root.muted
        font.family: Theme.fontFamily
        font.pixelSize: 13
    }

    // ---- Window buttons ----------------------------------------------------------------------
    Row {
        id: windowButtons
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        spacing: 4

        component ChromeButton: Rectangle {
            id: button
            property string kind: "minimize"
            property bool danger: false
            signal clicked()

            readonly property bool hovered: hover.hovered
            readonly property color ink: button.danger && button.hovered ? "#FFFFFF" : root.foreground

            width: 36
            height: 28
            radius: 8
            color: button.hovered ? (button.danger ? "#E5484D" : root.hoverFill) : "transparent"

            Behavior on color {
                ColorAnimation { duration: Theme.durationFast; easing.type: Theme.easing }
            }

            Accessible.role: Accessible.Button
            Accessible.name: button.kind
            Accessible.onPressAction: button.clicked()

            HoverHandler { id: hover }
            TapHandler {
                acceptedButtons: Qt.LeftButton
                onTapped: button.clicked()
            }

            // Minimize: a bar.
            Rectangle {
                visible: button.kind === "minimize"
                anchors.centerIn: parent
                width: 11
                height: 1.5
                radius: 1
                color: button.ink
            }
            // Maximize: a square.
            Rectangle {
                visible: button.kind === "maximize"
                anchors.centerIn: parent
                width: 10
                height: 10
                radius: 2.5
                color: "transparent"
                border.width: 1.5
                border.color: button.ink
            }
            // Restore: two overlapping squares.
            Item {
                visible: button.kind === "restore"
                anchors.centerIn: parent
                width: 12
                height: 12
                Rectangle {
                    x: 3
                    y: 0
                    width: 9
                    height: 9
                    radius: 2.5
                    color: "transparent"
                    border.width: 1.5
                    border.color: button.ink
                }
                Rectangle {
                    x: 0
                    y: 3
                    width: 9
                    height: 9
                    radius: 2.5
                    color: root.barColor
                    border.width: 1.5
                    border.color: button.ink
                }
            }
            // Close: a cross.
            Item {
                visible: button.kind === "close"
                anchors.centerIn: parent
                width: 12
                height: 12
                Rectangle {
                    anchors.centerIn: parent
                    width: 14
                    height: 1.5
                    radius: 1
                    rotation: 45
                    color: button.ink
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: 14
                    height: 1.5
                    radius: 1
                    rotation: -45
                    color: button.ink
                }
            }
        }

        ChromeButton {
            kind: "minimize"
            visible: root.canMinimize
            onClicked: {
                if (root.minimizeAction)
                    root.minimizeAction()
                else
                    root.appWindow.showMinimized()
            }
        }
        ChromeButton {
            kind: root.maximized ? "restore" : "maximize"
            onClicked: root.toggleMaximize()
        }
        ChromeButton {
            kind: "close"
            danger: true
            // Goes through the window's own onClosing, so the unsaved-changes prompt still runs.
            onClicked: root.appWindow.close()
        }
    }
}
