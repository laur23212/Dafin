import QtQuick
import Drift

// Carbon Pro (Dafin Premium QML theme): tooltips. Visual only: no input, network or files.
Rectangle {
    id: root
    property var control

    radius: Theme.c.themedToolTip.radius
    color: Theme.raisedBackground
    border.width: 1
    border.color: Theme.panelBorder

}
