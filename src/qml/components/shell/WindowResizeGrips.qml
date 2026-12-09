import QtQuick
import QtQuick.Window
import Drift

// Resize edges for a window without a system frame (see WindowTitleBar). Thin strips along the
// four sides and four corners hand the drag to the system (startSystemResize), which gives the
// platform's own resize behaviour and snapping. Off while the window is maximized or fullscreen.
// Place over the window's content, above everything else. Window-state only.
Item {
    id: root

    required property var appWindow
    readonly property int grip: 6
    readonly property int corner: 12

    anchors.fill: parent
    enabled: appWindow.visibility === Window.Windowed
    visible: enabled

    component Grip: Item {
        id: edge
        property int edges: 0
        property alias cursor: hover.cursorShape

        HoverHandler {
            id: hover
        }
        DragHandler {
            target: null
            grabPermissions: PointerHandler.CanTakeOverFromAnything
            onActiveChanged: if (active) root.appWindow.startSystemResize(edge.edges)
        }
    }

    Grip {
        edges: Qt.LeftEdge
        cursor: Qt.SizeHorCursor
        x: 0
        y: root.corner
        width: root.grip
        height: root.height - 2 * root.corner
    }
    Grip {
        edges: Qt.RightEdge
        cursor: Qt.SizeHorCursor
        x: root.width - root.grip
        y: root.corner
        width: root.grip
        height: root.height - 2 * root.corner
    }
    Grip {
        edges: Qt.TopEdge
        cursor: Qt.SizeVerCursor
        x: root.corner
        y: 0
        width: root.width - 2 * root.corner
        height: root.grip
    }
    Grip {
        edges: Qt.BottomEdge
        cursor: Qt.SizeVerCursor
        x: root.corner
        y: root.height - root.grip
        width: root.width - 2 * root.corner
        height: root.grip
    }
    Grip {
        edges: Qt.LeftEdge | Qt.TopEdge
        cursor: Qt.SizeFDiagCursor
        x: 0
        y: 0
        width: root.corner
        height: root.corner
    }
    Grip {
        edges: Qt.RightEdge | Qt.BottomEdge
        cursor: Qt.SizeFDiagCursor
        x: root.width - root.corner
        y: root.height - root.corner
        width: root.corner
        height: root.corner
    }
    Grip {
        edges: Qt.RightEdge | Qt.TopEdge
        cursor: Qt.SizeBDiagCursor
        x: root.width - root.corner
        y: 0
        width: root.corner
        height: root.corner
    }
    Grip {
        edges: Qt.LeftEdge | Qt.BottomEdge
        cursor: Qt.SizeBDiagCursor
        x: 0
        y: root.height - root.corner
        width: root.corner
        height: root.corner
    }
}
