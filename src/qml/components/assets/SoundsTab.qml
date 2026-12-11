import QtQuick
import Drift

// Audio FX tab: audio-effect preset library (browse left, edit in the Audio inspector).
Item {
    id: root

    property alias searchText: browser.searchText
    property alias activeCategory: browser.activeCategory
    property alias categories: browser.categories
    // Dafin: cards per row from the header's 1 2 3 4 control; 0 = as many as fit.
    property alias columns: browser.columns

    AudioEffectBrowser {
        id: browser
        anchors.fill: parent
    }
}
