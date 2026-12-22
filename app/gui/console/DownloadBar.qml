import QtQuick

// Barre d'un téléchargement à distance + son état en toutes lettres (« 42 % · 504 Mo / 1,2 Go »,
// « En pause · … », « En attente », « Préparation… »), sur l'accueil (HeroBlock) et la fiche (GamePage).
// `fraction` : -1, rien ; 0..1, l'avancement (0 : piste vide). `busy` : le PC y travaille sans rien
// avoir mesuré (Steam redémarre, petit jeu) : un trait qui va et vient plutôt qu'un 0 % figé.
// L'état est sous la barre, en chiffres de même largeur : la barre (de largeur fixe, centrée sur
// l'accueil) ne bouge plus quand « 9 % » devient « 10 % ».
Column {
    id: root

    property real fraction: -1
    property bool busy: false
    property string text: ""
    property bool lively: true           // faux au repos (HomeScreen) : le trait s'arrête au milieu
    readonly property bool shown: fraction >= 0

    width: Theme.homeDownloadWidth
    spacing: Theme.homeDownloadGap
    opacity: shown ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Theme.reducedMotion ? 0 : 200 } }

    Item {
        id: track
        width: parent.width; height: Theme.homeDownloadHeight
        clip: true
        Rectangle { anchors.fill: parent; radius: height / 2; color: Theme.homeDownloadTrack }
        Rectangle {
            visible: !root.busy
            height: parent.height; radius: height / 2; color: Theme.ink
            width: parent.width * Math.max(0, Math.min(1, root.fraction))
            Behavior on width { NumberAnimation { duration: Theme.reducedMotion ? 0 : 600; easing.type: Easing.OutCubic } }
        }
        // Pas encore de mesure : un trait qui va et vient (fixe sous « Réduire les animations »).
        Rectangle {
            id: sweep
            visible: root.busy
            width: parent.width * 0.3; height: parent.height; radius: height / 2; color: Theme.ink
            x: Theme.reducedMotion || !root.lively ? (parent.width - width) / 2 : 0
            SequentialAnimation on x {
                running: sweep.visible && root.visible && root.lively && !Theme.reducedMotion
                loops: Animation.Infinite
                NumberAnimation { to: track.width - sweep.width; duration: 900; easing.type: Easing.InOutSine }
                NumberAnimation { to: 0; duration: 900; easing.type: Easing.InOutSine }
            }
        }
    }
    Text {
        text: root.text
        color: Theme.homeMetaInk
        font.family: Theme.fontUi; font.pixelSize: Theme.homeDownloadSize; font.weight: Font.Medium
        font.features: { "tnum": 1 }
    }
}
