import QtQuick
import Drift

// One timeline toolbar icon button. Stays the text variant unless a caller overrides it.
IconButton {
    variant: "text"
    buttonSize: Theme.iconButtonSize * Theme.timelineUiScale
    iconSize: Theme.iconSizeBase * Theme.timelineUiScale
}
