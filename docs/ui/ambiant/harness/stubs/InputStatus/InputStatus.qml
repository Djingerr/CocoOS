pragma Singleton
import QtQuick

// Faux InputStatus : pas de manette par défaut. Les tests émettent ses signaux à
// la main (activity, homePressed, bumperPressed) et posent `streamExit` pour simuler
// le retour d'un jeu quitté par le menu en jeu ; `streamMenu` garde la dernière
// préparation de ce menu ([jeu, actions d'alimentation, glyphes]).
QtObject {
    property string layout: ""
    property int controllerBattery: -1
    property int controllerCount: 0
    property var controllers: []         // [{ name, family, battery }]
    property string streamExit: ""
    property var streamMenu: null
    property var previewState: null
    function renderMicPreview(state) { previewState = state; return "" }

    signal activity()
    signal homePressed()
    signal bumperPressed(int direction)
    signal triggerPressed(int direction)
    signal stickPressed(int side)
    signal stickTurned(int steps)
    signal powerKey(bool pressed)
    property bool start: false           // Start (≡) tenu : Key_Hangup vaut alors « valider »
    function startHeld() { return start }

    property var streamMenuInfo: ({})    // l'en-tête et le rideau du lancement (holdUntilGame…)
    function prepareStreamMenu(game, powerActions, buttonLayout, system, info) {
        streamMenu = [game, powerActions, buttonLayout]
        streamMenuInfo = info || {}
    }
    property var feedbacks: []           // sons transmis aux vibrations (feedback)
    function feedback(sound) { feedbacks = feedbacks.concat([sound]) }
    function takeStreamExit() {
        var exit = streamExit
        streamExit = ""
        return exit
    }
}
