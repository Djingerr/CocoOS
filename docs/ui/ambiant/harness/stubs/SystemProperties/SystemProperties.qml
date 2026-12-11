pragma Singleton
import QtQuick

// Faux SystemProperties : largeur 0 tant qu'un test ne donne pas de dalle (repli sur Screen).
QtObject {
    property rect panel: Qt.rect(0, 0, 0, 0)
    function getNativeResolution(display) { return panel }
    function refreshDisplays() {}
}
