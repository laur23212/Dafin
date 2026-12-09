import QtQuick
import Drift

// Dafin Premium: the start screen (New project / Open) sits on the navy gradient of the update
// window, with a faint green glow in the top corner and a blue one at the bottom. Visual only.
Rectangle {
    id: root
    property var control

    gradient: Gradient {
        GradientStop { position: 0.0; color: "#151C2E" }
        GradientStop { position: 1.0; color: "#090D16" }
    }

    Rectangle {
        width: Math.min(root.width, root.height) * 0.9
        height: width
        radius: width / 2
        x: -width * 0.35
        y: -height * 0.45
        opacity: 0.10
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#30C48D" }
            GradientStop { position: 1.0; color: "#0030C48D" }
        }
    }
    Rectangle {
        width: Math.min(root.width, root.height) * 0.8
        height: width
        radius: width / 2
        x: root.width - width * 0.6
        y: root.height - height * 0.6
        opacity: 0.10
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#3E9BFF" }
            GradientStop { position: 1.0; color: "#003E9BFF" }
        }
    }
}
