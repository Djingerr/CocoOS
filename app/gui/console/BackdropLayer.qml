import QtQuick
import QtQuick.Window
import QtQuick.Effects

// Fond CocoOS : l'art du jeu sélectionné, très flouté, en plein écran, sous un
// vignettage radial et un grain (DESIGN_SYSTEM « Couleur », AccueilCarrousel). Deux
// calques en fondu croisé : le nouveau passe devant, l'ancien est vidé ensuite.
// Le flou est fait une fois, sur une petite copie de l'image (Theme.backdropBlurSize) ;
// ensuite un seul passage de shader par calque (shaders/Backdrop.frag) la cadre, la fait
// dériver, la vignette et la graine. Chaque calque est gardé dans une image à la taille de l'écran, refaite
// seulement quand il change : la dérive avance donc par petits pas (Theme.driftSteps), et un fondu croisé ne fait
// que mélanger deux images prêtes. Aucune dépendance Moonlight.
// Graphismes allégés (Theme.lite) : ni calque, ni masque, ni flou, ni shader, ni dérive. La photo telle
// quelle, ou l'image réduite à quelques pixels et étirée (une nappe floue gratuite), sous un seul dégradé.
Item {
    id: root

    // Image à afficher. Un changement n'est appliqué qu'après l'anti-rebond, en
    // fondu croisé ; la toute première image apparaît sans fondu.
    property url source
    // Dérive lente du fond. La couper la fige sur place, ce qui laisse le GPU
    // au repos (elle redémarre à chaque nouvelle image).
    property bool driftEnabled: true
    // Vignettage : noir au centre (`vignetteIn`), au-delà de 75 % du rayon (`vignetteOut`),
    // centre en fraction de l'écran (la fiche le décale vers sa jaquette, à gauche).
    property real vignetteIn: Theme.vignetteIn
    property real vignetteOut: Theme.vignetteOut
    property point vignetteAt: Theme.vignetteAt
    property real vignette: 1                       // 0 : sans vignettage (recherche)

    // Calque au premier plan (0 ou 1) ; -1 tant que rien n'est affiché.
    property int front: -1
    // Calque en cours de chargement, qui apparaîtra dès que son image est prête.
    property Item pending: null
    property bool completed: false
    // Un changement demandé pendant un fondu attend sa fin : le calque du dessous
    // est encore visible à travers, on ne peut pas le réutiliser tout de suite.
    property bool deferred: false
    readonly property var layers: [layerA, layerB]

    Component.onCompleted: {
        completed = true
        if (source.toString() !== "")
            swap()
    }
    onSourceChanged: {
        if (!completed) return
        if (front < 0) swap()
        else debounce.restart()
    }

    function swap() {
        if (front >= 0 && layers[front].fading) {
            deferred = true
            return
        }
        pending = layers[front === 0 ? 1 : 0]
        pending.load(root.source)
    }

    function reveal(layer) {
        if (layer !== pending) return
        pending = null
        var previous = front < 0 ? null : layers[front]
        front = layers.indexOf(layer)
        layer.z = 1
        if (previous)
            previous.z = 0
        layer.show(previous === null)
        // Pas d'image à montrer : l'ancienne s'efface au lieu d'être recouverte.
        if (previous && layer.status !== Image.Ready)
            previous.fadeOut()
    }

    Timer { id: debounce; interval: Theme.backdropDebounce; onTriggered: root.swap() }

    component Layer: Item {
        id: layer

        property real drift: 0   // 0 → 1 → 0, en boucle
        readonly property alias fading: fade.running
        readonly property alias status: picture.status
        readonly property int painted: status === Image.Ready ? 1 : 0

        function load(url) {
            fade.stop()
            fadeAway.stop()
            driftAnim.stop()
            opacity = 0
            drift = 0
            picture.source = url
            driftAnim.start()
            // Images déjà disponibles (ou absentes) : onStatusChanged ne préviendra pas.
            revealWhenLoaded()
        }
        // La nappe floutée est prête bien avant la photo nette : montrer le calque trop tôt
        // faisait surgir la photo au milieu du fondu.
        function revealWhenLoaded() {
            if (picture.status !== Image.Loading && art.status !== Image.Loading)
                root.reveal(layer)
        }
        function show(instant) {
            if (instant) opacity = 1
            else fade.start()
        }
        function fadeOut() { fadeAway.start() }
        function clear() {
            fade.stop()
            fadeAway.stop()
            driftAnim.stop()
            opacity = 0
            z = 0
            picture.source = ""
        }

        anchors.fill: parent
        opacity: 0
        layer.enabled: !Theme.lite
        layer.textureSize: Qt.size(Math.round(width * Theme.scale * Screen.devicePixelRatio), Math.round(height * Theme.scale * Screen.devicePixelRatio))
        layer.effect: ShaderEffect { blending: picture.status !== Image.Ready }     // opaque : rien n'est peint dessous

        // La petite copie floutée, cadrée comme l'écran et son débord (inset : -100px). Le
        // shader lit la sortie du MultiEffect (sa couche), pas l'image.
        Image {
            id: picture
            width: Theme.lite ? parent.width : Theme.backdropBlurSize.width
            height: Theme.lite ? parent.height : Theme.backdropBlurSize.height
            visible: Theme.lite && status === Image.Ready
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            smooth: true
            sourceSize: Theme.lite ? Theme.backdropLiteSize : Qt.size(width * 2, height * 2)
            onStatusChanged: if (status === Image.Ready || status === Image.Error) layer.revealWhenLoaded()
        }
        MultiEffect {
            id: blurred
            width: picture.width
            height: picture.height
            visible: false
            source: picture
            autoPaddingEnabled: false
            blurEnabled: !Theme.lite
            blurMax: Theme.backdropBlurMax
            blur: 1
            layer.enabled: true             // toujours : rallumé après coup, le shader ne s'y rebranche pas (fond noir)
            layer.smooth: true
        }

        ShaderEffect {
            anchors.fill: parent
            visible: !Theme.lite
            opacity: layer.painted              // (pas `visible` : à chaque bascule, Qt reparcourt toute la fenêtre)
            readonly property size size: Qt.size(width, height)
            readonly property real inset: Theme.backdropInset
            readonly property real drift: Math.round(layer.drift * Theme.driftSteps) / Theme.driftSteps
            readonly property real zoom: Theme.backdropPanScaleFrom
                                         + (Theme.backdropPanScaleTo - Theme.backdropPanScaleFrom) * drift
            readonly property point offset: Qt.point(Theme.backdropPanShift.x * drift * zoom,
                                                     Theme.backdropPanShift.y * drift * zoom)
            readonly property real vignetteIn: root.vignetteIn
            readonly property point vignetteAt: root.vignetteAt
            readonly property real vignetteOut: root.vignetteOut
            readonly property real vignette: root.vignette
            readonly property color veil: Theme.background
            readonly property real grain: Theme.grainOpacity
            readonly property real grainSize: Theme.grainSize
            readonly property var source: blurred
            readonly property var grainMap: grainImage   // (pas « noise » : mot réservé en GLSL)
            fragmentShader: "shaders/Backdrop.frag.qsb"
        }

        // La photo nette (les paysages seulement), qui se fond vers le bas dans la nappe floutée.
        Image {
            id: art
            readonly property bool shown: status === Image.Ready && implicitWidth >= implicitHeight * Theme.backdropArtRatio
            width: parent.width; height: parent.height * (Theme.lite ? 1 : Theme.backdropArtHeight)
            visible: Theme.lite && shown && root.vignette > 0
            source: picture.source
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            onStatusChanged: if (status === Image.Ready || status === Image.Error) layer.revealWhenLoaded()
            smooth: true
            sourceSize.height: height * Screen.devicePixelRatio
            layer.enabled: !Theme.lite
        }
        Rectangle {
            id: artMask
            width: art.width; height: art.height
            visible: false
            layer.enabled: true
            gradient: Gradient {
                GradientStop { position: Theme.backdropArtFade; color: "white" }
                GradientStop { position: 1; color: "transparent" }
            }
        }
        MultiEffect {
            width: art.width; height: art.height
            visible: !Theme.lite
            opacity: art.shown ? root.vignette * Theme.backdropArtOpacity : 0   // la recherche n'en veut pas
            source: art
            autoPaddingEnabled: false
            maskEnabled: true
            maskSource: artMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
            brightness: -Theme.backdropArtDim
        }
        Rectangle {                         // le bas : la nappe floutée ne doit pas dominer sous la photo
            y: parent.height * Theme.backdropShadeFrom
            width: parent.width; height: parent.height - y
            visible: !Theme.lite
            opacity: layer.painted
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 0.6; color: Theme.shade(Theme.backdropShade * 0.7 * root.vignette) }
                GradientStop { position: 1; color: Theme.shade(Theme.backdropShade * root.vignette) }
            }
        }
        Rectangle {                         // la barre haute reste lisible sur une image claire
            width: parent.width; height: parent.height * 0.2
            visible: !Theme.lite
            opacity: art.status === Image.Ready ? 1 : 0
            gradient: Gradient {
                GradientStop { position: 0; color: Theme.scrim(Theme.backdropArtBar * root.vignette) }
                GradientStop { position: 1; color: "transparent" }
            }
        }
        Rectangle {                         // allégé : barre haute lisible, photo assombrie, puis fond uni
            id: plainShade
            readonly property real dim: art.visible ? 1 - Theme.backdropArtOpacity * (1 - Theme.backdropArtDim)
                                                    : (root.vignetteIn + root.vignetteOut) / 2
            anchors.fill: parent
            visible: picture.visible
            gradient: Gradient {
                GradientStop { position: 0; color: Theme.scrim(1 - (1 - plainShade.dim) * (1 - Theme.backdropArtBar)) }
                GradientStop { position: 0.2; color: Theme.scrim(plainShade.dim) }
                GradientStop { position: Theme.backdropArtHeight * Theme.backdropArtFade; color: Theme.scrim(plainShade.dim) }
                GradientStop { position: Theme.backdropArtHeight; color: Theme.background }
            }
        }

        NumberAnimation {
            id: fade
            target: layer; property: "opacity"; to: 1
            duration: Theme.backdropFade; easing.type: Easing.InOutQuad
            onFinished: {
                if (root.front >= 0 && root.layers[root.front] === layer)
                    root.layers[1 - root.front].clear()
                if (root.deferred) {
                    root.deferred = false
                    root.swap()
                }
            }
        }
        NumberAnimation {
            id: fadeAway
            target: layer; property: "opacity"; to: 0
            duration: Theme.backdropFade; easing.type: Easing.InOutQuad
        }
        SequentialAnimation {
            id: driftAnim
            loops: Animation.Infinite
            paused: running && (!root.driftEnabled || Theme.lite)
            NumberAnimation {
                target: layer; property: "drift"; from: 0; to: 1
                duration: Theme.driftDuration; easing.type: Easing.InOutSine
            }
            NumberAnimation {
                target: layer; property: "drift"; from: 1; to: 0
                duration: Theme.driftDuration; easing.type: Easing.InOutSine
            }
        }
    }

    Image {
        id: grainImage
        source: "images/grain.png"
        visible: false
    }

    Layer { id: layerA }
    Layer { id: layerB }
}
