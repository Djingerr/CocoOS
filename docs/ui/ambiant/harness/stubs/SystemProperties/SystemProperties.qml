pragma Singleton
import QtQuick

// Faux SystemProperties : largeur 0 tant qu'un test ne donne pas de dalle (repli sur Screen).
QtObject {
    property rect panel: Qt.rect(0, 0, 0, 0)
    property size maximumResolution: Qt.size(0, 0)     // -1 x -1 : aucun décodeur vidéo
    property string friendlyNativeArchName: "x64"      // « ARM64 » : un Raspberry Pi
    function getNativeResolution(display) { return panel }
    function refreshDisplays() {}
}
