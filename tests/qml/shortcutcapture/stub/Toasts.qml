pragma Singleton
import QtQuick

QtObject {
    property int warnings: 0
    function warning(message) { warnings = warnings + 1 }
}
