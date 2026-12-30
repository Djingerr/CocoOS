import QtQuick
import QtQuick.Effects

// Carrousel 3D de l'accueil CocoOS (AccueilCarrousel, MotionNavigation, MotionJaquettes,
// CasLimites) : la jaquette sélectionnée au centre, les autres de part et d'autre, plus
// petites, tournées vers elle en perspective et assombries, avec leur reflet au sol.
// Présentation pure, aucune dépendance Moonlight. Remplace l'étagère « Ambiant »
// (GameShelf) avec la même interface pour HomeScreen.
//
// Chaque jaquette suit une seule valeur, `position` (le jeu au centre, fractionnaire en
// mouvement) : sa place, sa taille, sa rotation et sa luminosité s'interpolent entre les
// emplacements de Theme.coverSlots. Un nouvel appui relance l'animation de `position`
// depuis là où elle en est (interruptible, MotionInterruption).
// Modèle : rôles `name`, `boxart` (jaquette Apollo) et, s'ils existent, `cover` (jaquette
// Playnite, préférée), `publisher` (jaquette composée). Remplit son parent : x = 0 est le
// bord du canevas, y = 0 son haut.
FocusScope {
    id: root

    property alias model: repeater.model
    readonly property alias count: repeater.count
    property int currentIndex: 0
    property int direction: 1            // sens du dernier déplacement (+1 : vers la droite)
    property string runningName: ""      // (étagère Ambiant : le jeu en cours ; pas de marque ici)
    property bool shown: true
    // Faux après un moment sans manette (HomeScreen) : reflet et oscillation s'arrêtent, l'écran
    // n'est plus redessiné à chaque image (~25 % d'un cœur au repos, mesuré le 15/12).
    property bool lively: true
    onLivelyChanged: if (!lively) Qt.callLater(function() { root.sheen = -2; root.sway = Theme.ficheTilt[0] })
    // Fournisseur des jaquettes déjà réduites (« image://jaquette/ ») ; vide : l'image d'origine, réduite à chaque lecture.
    property string artProvider: ""
    function sized(art) {
        return artProvider !== "" && /^(file|qrc):/.test(art) ? artProvider + encodeURIComponent(art) : art
    }
    property int enterStep: 0            // (étagère Ambiant : cascade d'entrée)
    property bool pressing: false        // A enfoncé
    readonly property bool focused: activeFocus
    // Flèche tenue (l'aide en bas l'allume) : -1 gauche, +1 droite, 0 aucune.
    readonly property int heldDirection: pad.heldKey === Qt.Key_Left ? -1 : pad.heldKey === Qt.Key_Right ? 1 : 0

    signal launchRequested(int index)
    signal detailsRequested()
    signal upRequested()
    signal collectionRequested(int direction)

    // La jaquette centrale, sur le canevas : l'écran de lancement en part.
    readonly property rect activeRect: Qt.rect(width / 2 - Theme.coverSlots[0][0] / 2,
                                               Theme.coverFloor - Theme.coverSlots[0][1],
                                               Theme.coverSlots[0][0], Theme.coverSlots[0][1])

    // Lancement d'un jeu (MotionLancement) : les voisines s'écartent en s'effaçant ; au retour
    // (MotionQuitter), elles reviennent du centre, à plat et plus petites.
    property bool launching: false
    // Le retour (après un jeu : MotionQuitter ; au réveil : MotionVeille) : délai, écart entre
    // rangs, durées, et d'où elles reviennent (part du chemin vers le centre, échelle).
    property int gatherDelay: Theme.returnCoverDelay
    property int gatherStagger: Theme.returnCoverStagger
    property int gatherMove: Theme.returnCoverMove
    property int gatherFade: Theme.returnCoverFade
    property real gatherAmount: Theme.returnCoverGather
    property real gatherScale: Theme.returnCoverScale
    // Au départ, les voisines se replient vers le centre au lieu de s'écarter (extinction :
    // MotionExtinction), les plus éloignées d'abord.
    property bool leaveGather: false
    // PC hors ligne (EtatHorsLigne) : jaquettes grisées, assombries, à 55 %.
    property bool greyed: false
    property real grey: greyed ? 1 : 0
    Behavior on grey { NumberAnimation { duration: Theme.offlineFade } }

    // --- Fiche du jeu (FicheEditoriale, MotionFiche) : la jaquette centrale devient la sienne ---
    // 0 → 1 : elle glisse en Theme.ficheCover et s'incline, les autres s'écartent et s'effacent.
    property bool detailOpen: false
    property real detail: detailOpen ? 1 : 0
    // Canevas plus large que 1280 (16:9) : la fiche, pensée pour 1280, est centrée (GamePage aussi).
    readonly property real ficheShift: Math.max(0, (width - Theme.canvasWidth) / 2)
    Behavior on detail {
        NumberAnimation {
            duration: Theme.reducedMotion ? Theme.reducedSpring.duration : root.detailOpen ? Theme.ficheOpen : Theme.ficheClose
            easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveMain
        }
    }
    // Inclinaison de la jaquette de la fiche, qui oscille lentement (cocoTilt).
    property real sway: Theme.ficheTilt[0]
    SequentialAnimation on sway {
        running: root.detail > 0 && root.lively && !Theme.reducedMotion && !Theme.lite
        loops: Animation.Infinite
        NumberAnimation { to: Theme.ficheTilt[1]; duration: Theme.ficheTiltPeriod; easing.type: Easing.InOutSine }
        NumberAnimation { to: Theme.ficheTilt[0]; duration: Theme.ficheTiltPeriod; easing.type: Easing.InOutSine }
    }
    function mix(a, b, t) { return a + (b - a) * t }

    // --- Position animée ---
    // En boucle (demande de Coco : autant de jeux à gauche qu'à droite au démarrage) dès qu'il y a
    // assez de jaquettes pour que celle qui passe d'un bord à l'autre le fasse hors de vue
    // (|o| = 4) ; en dessous, une liste avec butées. `position` n'est alors plus bornée : chaque
    // jaquette prend sa distance la plus courte au centre (`offset`).
    readonly property bool looping: count >= 8
    function offset(i, from = position) {
        var o = i - from
        if (!looping) return o
        o = ((o % count) + count) % count
        return o > count / 2 ? o - count : o
    }
    property real position: currentIndex
    // Au-delà de `far` places, rien d'affiché ni de chargé : la jaquette ne suit plus le mouvement image par
    // image, sinon le coût d'une image grandit avec la bibliothèque.
    property int centre: 0               // la jaquette la plus proche de `position` (`layAll`) : ne change qu'à chaque cran
    readonly property int far: 6
    // Tout ce qui suit le mouvement est posé par `lay`, une fois par image et par jaquette. En liaisons (une quarantaine
    // par jaquette), chaque valeur réveillait les suivantes : c'était la moitié du calcul d'une image.
    readonly property var look: ({
        slots: Theme.coverSlots, angles: Theme.coverAngles, floor: Theme.coverFloor, shadow: Theme.coverShadow,
        pad: Theme.coverShadowPad, sidePad: Theme.coverSideShadowPad, spread: Theme.ficheSpread, launch: Theme.launchCoverSpread,
        fiche: Theme.ficheCover, ficheBrightness: Theme.ficheCoverBrightness,
        gloss: Theme.coverGloss, ficheGloss: Theme.ficheGloss, shade: Theme.coverShade, ring: Theme.coverRing, ficheRing: Theme.ficheRing,
        reflectGap: Theme.coverReflectGap, reflectSpan: Theme.coverReflectSpan, ficheSpan: Theme.ficheReflectSpan,
        reflect: Theme.coverReflectAlpha, ficheReflect: Theme.ficheReflectAlpha, ink: Theme.ink, back: Theme.background })
    onLookChanged: layAll()
    onPositionChanged: layAll(slide.running ? 4 : far)      // (en glissant, les cachées ne changent qu'au cran…)
    onDetailChanged: layAll()
    onBumpChanged: layAll()
    onSwayChanged: if (detail > 0) layAll()
    onWidthChanged: layAll()
    onLoopingChanged: layAll(count)      // (changé après `count` : les distances ne sont plus les mêmes)
    onGatherAmountChanged: layAll()
    // Place les jaquettes jusqu'à `reach` crans du centre ; toutes au-delà de `far`.
    function layAll(reach = far) {
        var was = centre, slot, d
        centre = Math.round(position)
        if (reach > far) {
            for (d = 0; d < count; d++)
                if ((slot = repeater.itemAt(d))) slot.lay(look)
            return
        }
        if (centre !== was) {
            reach = far
            for (d = -far; d <= far; d++)        // celles qui viennent de s'éloigner
                if ((slot = coverAt(was + d)) && Math.abs(offset(slot.index, centre)) > far) slot.lay(look)
        }
        for (d = -reach; d <= reach; d++)
            if ((slot = coverAt(centre + d))) slot.lay(look, reach < far)
    }
    function coverAt(i) { return repeater.itemAt(looping ? ((i % count) + count) % count : i) }
    property bool fast: false            // flèche maintenue : pas rapides, sans rebond
    property real bump: 0                // butée : tout le carrousel recule
    property int lastIndex: 0
    property bool completed: false

    onCurrentIndexChanged: {
        // En boucle, le chemin le plus court (de la dernière à la première : un cran à droite).
        var delta = currentIndex - lastIndex
        if (looping && Math.abs(delta) > count / 2)
            delta -= Math.sign(delta) * count
        if (delta !== 0)
            direction = delta > 0 ? 1 : -1
        lastIndex = currentIndex
        if (!completed) {
            slide.stop()
            position = currentIndex
            return
        }
        // Réduire les animations (MotionReduite) : pas de rotation, un fondu enchaîné de 200 ms —
        // l'image d'avant, figée, s'efface sur la nouvelle place.
        if (Theme.reducedMotion) {
            slide.stop()
            var frozen = frozenLoader.item
            if (!frozen || !root.shown || !root.visible) {      // (caché : rien à figer, aucun rendu ne viendrait)
                position = currentIndex
                return
            }
            frozen.fade.stop()
            frozen.pending = currentIndex
            frozen.scheduleUpdate()
            return
        }
        slide.duration = fast ? Theme.coverMoveFast : Theme.coverMove
        slide.easing.bezierCurve = fast ? Theme.curveCoverFast : Theme.curveCoverMove
        // La place de currentIndex la plus proche de là où en est le carrousel (interruptible).
        slide.to = position + offset(currentIndex)
        slide.restart()
    }
    NumberAnimation {
        id: slide
        target: root; property: "position"
        easing.type: Easing.BezierSpline
        onStopped: root.layAll()        // (…et prennent leur place à l'arrivée)
    }
    Component.onCompleted: {
        lastIndex = currentIndex
        position = currentIndex
        completed = true
    }
    // (count vaut 0 tant que le modèle n'est pas chargé : ne pas y perdre la sélection.)
    // Un Repeater compte ses éléments un à un pendant qu'on remplit le modèle : attendre la
    // fin du remplissage avant de ramener la sélection dans la liste.
    // Puis la position retombe sur la sélection : libre en boucle (un tour : 10 pour la jaquette
    // 0), elle ne vaut plus rien dans une autre liste (RB / LB) quand la sélection ne change pas.
    // Toutes restaient alors hors de vue jusqu'au cran suivant, ou une autre se mettait au centre
    // (signalé par Marco). (Sous un changement de catégorie, le saut ne se voit pas : slideIn.)
    // Pendant le remplissage, chaque jeu ajouté se croit près du centre : son image attend le tour suivant (`settle`).
    property int turn: 0
    onCountChanged: { layAll(); Qt.callLater(settle) }
    function settle() {
        turn++
        layAll(count)
        if (count > 0 && currentIndex >= count) currentIndex = count - 1
        // (là où va le carrousel ; juste, un glissement en cours continue : pas de saut)
        var o = currentIndex - (slide.running ? slide.to : position)
        if (looping) o = ((o % count) + count + count / 2) % count - count / 2
        if (Math.abs(o) < 0.001) return
        slide.stop()
        position = currentIndex
    }

    // Déplace la sélection d'un cran ; en bout de liste, le carrousel bute (sauf en boucle).
    function move(dir) {
        var next = currentIndex + dir
        if (looping && count > 0) next = (next + count) % count
        if (next < 0 || next >= count) {
            bumpAnim.stop()
            bumpOut.to = -dir * Theme.coverBump
            bumpAnim.start()
            Sounds.play("edge")
            return
        }
        currentIndex = next
        Sounds.play(fast ? "nav_move_fast" : "nav_move", "nav_move")   // même vibration (cues.json)
    }
    SequentialAnimation {
        id: bumpAnim
        NumberAnimation {
            id: bumpOut
            target: root; property: "bump"
            duration: Theme.coverBumpOut
            easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveCoverFast
        }
        NumberAnimation {
            target: root; property: "bump"; to: 0
            duration: Theme.coverBumpBack
            easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveCoverFast
        }
    }

    // --- Saut alphabétique (RT / LT, CasLimites) : au-delà de Theme.coverJumpMin jeux, à la
    //     première jaquette de la lettre suivante (ou de la précédente). ---
    function initial(i) {
        var name = repeater.itemAt(i) ? repeater.itemAt(i).name : ""
        var c = name.normalize("NFD").replace(/[̀-ͯ]/g, "").charAt(0).toUpperCase()
        return /[A-Z]/.test(c) ? c : "#"
    }
    function jump(dir) {
        if (count < Theme.coverJumpMin)
            return
        var letter = initial(currentIndex)
        var i = currentIndex
        while (i + dir >= 0 && i + dir < count && initial(i + dir) === letter)
            i += dir
        i += dir
        if (i < 0 || i >= count) {
            move(dir)                    // plus de lettre de ce côté : la butée
            return
        }
        if (dir < 0) {                   // la première jaquette de la lettre précédente
            var previous = initial(i)
            while (i > 0 && initial(i - 1) === previous)
                i--
        }
        currentIndex = i
        letterBox.letter = initial(i)
        letterBox.flash()
        Sounds.play("tab_switch", "category_next")
    }

    // --- Changement de catégorie (MotionCategories) : le carrousel arrive du côté demandé ---
    property real slideX: 0
    property real slideBlur: 0
    property real slideOpacity: 1
    function slideIn(dir) {
        if (Theme.reducedMotion) return
        categoryAnim.stop()
        slideX = dir * Theme.categorySlide
        slideBlur = Theme.categoryBlur
        slideOpacity = 0
        categoryAnim.start()
    }
    ParallelAnimation {
        id: categoryAnim
        NumberAnimation {
            target: root; property: "slideX"; to: 0
            duration: Theme.categoryEnterMove
            easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveMain
        }
        SequentialAnimation {
            PauseAnimation { duration: Theme.categoryEnterDelay }
            ParallelAnimation {
                NumberAnimation { target: root; property: "slideOpacity"; to: 1; duration: Theme.categoryEnterFade }
                NumberAnimation { target: root; property: "slideBlur"; to: 0; duration: Theme.categoryEnterFade }
            }
        }
    }

    // --- Balayage de la jaquette centrale (cocoSheen) ---
    property real sheen: -2
    SequentialAnimation on sheen {
        running: root.shown && root.visible && root.lively && !Theme.reducedMotion && !Theme.lite   // (accueil caché, veille, repos : il ne tourne pas)
        loops: Animation.Infinite
        PropertyAction { value: -1.6 }
        PauseAnimation { duration: Theme.sheenPeriod * 0.55 }
        NumberAnimation {
            to: 4.2; duration: Theme.sheenPeriod * 0.3
            easing.type: Easing.BezierSpline; easing.bezierCurve: [0.42, 0, 0.58, 1, 1, 1]
        }
        PauseAnimation { duration: Theme.sheenPeriod * 0.15 }
    }

    // Emplacement à la distance k (0 à 4, fractionnaire) : interpolé entre ceux de Theme.
    function slotAt(k) {
        var i = Math.min(Math.floor(k), 3), f = k - i
        var a = Theme.coverSlots[i], b = Theme.coverSlots[i + 1]
        var mix = function(j) { return a[j] + (b[j] - a[j]) * f }
        return { w: mix(0), h: mix(1), dx: mix(2), brightness: mix(3),
                 angle: Theme.coverAngles[i] + (Theme.coverAngles[i + 1] - Theme.coverAngles[i]) * f }
    }
    // perspective(900px) rotateY(deg), autour du centre d'un élément w × h (comme en CSS), posé en (x, y). `zoom` : autour
    // du même centre ; sx, sy : l'élément est dessiné à une autre taille (w / sx × h / sy), la matrice l'y amène.
    function tilt(w, h, deg, x = 0, y = 0, zoom = 1, sx = 1, sy = 1) {
        var a = deg * Math.PI / 180, c = Math.cos(a), s = Math.sin(a) / Theme.coverPerspective
        var cx = w / 2, cy = h / 2, r = 1 - s * cx
        var m00 = c + (cx + x) * s, m03 = cx - c * cx - cx * cx * s + x * r, m10 = (cy + y) * s, m13 = y * r - cy * cx * s
        var dx = cx * (1 - zoom)
        return Qt.matrix4x4(m00 * zoom * sx, 0, 0, m03 + m00 * dx,
                            m10 * zoom * sx, zoom * sy, 0, m13 + m10 * dx + cy * (1 - zoom),
                            0, 0, 1, 0,
                            s * zoom * sx, 0, 0, r + s * dx)
    }

    // --- Manette et clavier ---
    PadRepeat {
        id: pad
        keys: [Qt.Key_Left, Qt.Key_Right]
        interval: Theme.navFastStep
        minimum: Theme.navFastStep
        step: 0
        onTriggered: function(key) {
            root.fast = pad.repeats > 0
            root.move(key === Qt.Key_Left ? -1 : 1)
        }
        onHeldKeyChanged: if (heldKey === 0) root.fast = false
    }
    // Roulette (cercles au stick droit, InputStatus.stickTurned) : un cran par jaquette. Des crans
    // rapprochés passent en pas rapides, comme la flèche maintenue, jusqu'à un instant après le dernier.
    function spin(steps) {
        fast = spinRest.running || Math.abs(steps) > 1
        spinRest.restart()
        for (var i = 0; i < Math.abs(steps); i++)
            move(steps > 0 ? 1 : -1)
    }
    Timer {
        id: spinRest
        interval: Theme.navFastStep
        onTriggered: if (pad.heldKey === 0) root.fast = false
    }
    Keys.onPressed: function(event) {
        if ((event.key === Qt.Key_Left || event.key === Qt.Key_Right) && (event.modifiers & Qt.ShiftModifier)) {
            event.accepted = true
            root.jump(event.key === Qt.Key_Left ? -1 : 1)
            return
        }
        if (event.key === Qt.Key_PageUp || event.key === Qt.Key_PageDown) {
            event.accepted = true
            if (!event.isAutoRepeat) root.collectionRequested(event.key === Qt.Key_PageUp ? -1 : 1)
            return
        }
        pad.press(event)
    }
    Keys.onReleased: function(event) {
        pad.release(event)
        if (pressing && !event.isAutoRepeat && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)) {
            if (count > 0) root.launchRequested(currentIndex)   // (d'abord : un lancement garde le bouton enfoncé)
            pressing = false
        }
    }
    Keys.onUpPressed: root.upRequested()
    Keys.onDownPressed: if (count > 0) root.detailsRequested()
    Keys.onReturnPressed: function(event) { if (!event.isAutoRepeat) pressing = true }
    Keys.onEnterPressed: function(event) { if (!event.isAutoRepeat) pressing = true }
    onActiveFocusChanged: if (!activeFocus) { pad.stop(); pressing = false }

    // Molette : une jaquette par cran (les pavés tactiles s'additionnent).
    property real wheelRest: 0
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.NoButton
        onWheel: function(wheel) {
            var delta = wheel.angleDelta.x !== 0 ? -wheel.angleDelta.x : wheel.angleDelta.y
            root.wheelRest += delta
            while (Math.abs(root.wheelRest) >= 120) {
                root.move(root.wheelRest > 0 ? -1 : 1)
                root.wheelRest -= root.wheelRest > 0 ? 120 : -120
            }
        }
    }

    // --- Les jaquettes ---
    Item {
        id: strip
        width: root.width
        height: Theme.coverAreaHeight
        x: root.slideX
        opacity: (root.shown ? 1 : 0) * root.slideOpacity * (1 - (1 - Theme.offlineCovers) * root.grey)
        Behavior on opacity { enabled: !categoryAnim.running; NumberAnimation { duration: Theme.entryCardFade } }
        // Flou d'ensemble seulement le temps d'un saut de lettre, d'un changement de catégorie ou
        // d'un défilement rapide (flèche maintenue : « jaquettes floutées en mouvement »).
        property real fastBlur: root.fast && !Theme.reducedMotion ? Theme.coverFastBlur : 0
        Behavior on fastBlur { NumberAnimation { duration: Theme.coverFastBlurFade } }
        readonly property real blurPx: Math.max(root.slideBlur, letterBox.shown ? Theme.letterBlur : 0, fastBlur)
        layer.enabled: (blurPx > 0 || root.grey > 0) && !Theme.lite && GraphicsInfo.api !== GraphicsInfo.Software
        // À la taille de l'écran, pas du canevas de 800 px que HomeScreen agrandit : sinon les
        // jaquettes floutées en défilant sont pixellisées (cf. cocoos-ui, couches et `scale`).
        layer.textureSize: Qt.size(Math.ceil(width * Theme.scale * Math.max(1, Screen.devicePixelRatio)), Math.ceil(height * Theme.scale * Math.max(1, Screen.devicePixelRatio)))
        layer.smooth: true
        layer.effect: MultiEffect {
            blurEnabled: strip.blurPx > 0; blurMax: 16; blur: strip.blurPx / 16
            saturation: -root.grey
            brightness: Theme.offlineCoverDim * root.grey
        }

        Repeater {
            id: repeater
            delegate: Item {
                id: slot

                required property int index
                required property var model
                readonly property string name: model.name || ""
                readonly property url art: model.cover ? model.cover : (model.boxart || "")
                readonly property bool loading: model.loading === true
                property bool artFailed: false
                onArtChanged: artFailed = false
                readonly property bool pictured: loading || (art.toString() !== "" && !artFailed)     // sinon, le verre
                onIndexChanged: lay(root.look)       // (rang changé sans que le nombre de jeux change)
                // Posés par `lay` :
                property bool near: false            // à `far` crans du centre au plus
                property real o: root.far + 1        // distance au centre, signée
                property int born: -1                // tour de sa création (root.turn)
                property bool fetched: false         // assez près pour charger son image
                onFetchedChanged: if (fetched) made = true
                property bool made: false            // sa jaquette est fabriquée ; ensuite elle ressert, vide quand elle s'éloigne
                property bool seen: false            // déjà passée à l'écran : ses ombres sont chargées
                property bool central: false         // fiche ouverte : la centrale va en place, les autres s'écartent

                // Toujours à la taille de la place centrale : une seule matrice (`turn`) la pose, l'agrandit et l'incline. Ses ombres,
                // son reflet et son image ne bougent pas par rapport à elle : rien à recalculer pour eux en défilant.
                width: root.look.slots[0][0]
                height: root.look.slots[0][1]

                // Lancement : `away` 0 → 1 écarte (ou, au retour, `gather`, rapproche), `faded` efface.
                readonly property bool leaving: root.launching
                property bool gather: false
                property real away: 0
                property real faded: 0
                onLeavingChanged: {
                    gather = leaving ? root.leaveGather : faded > 0.99
                    var target = leaving && !central ? 1 : 0
                    awayAnim.stop()
                    var k = Math.min(Math.abs(o), 4)
                    awayWait.duration = leaving ? (root.leaveGather ? Math.max(0, 3 - k) : Math.max(0, k - 1)) * Theme.launchCoverStagger
                                      : gather && !Theme.reducedMotion ? root.gatherDelay + k * root.gatherStagger : 0
                    awayMove.to = awayFade.to = target
                    awayMove.duration = leaving ? Theme.launchCoverMove : root.gatherMove
                    awayFade.duration = Theme.reducedMotion ? Theme.reducedSpring.duration
                                      : leaving ? Theme.launchCoverFade : root.gatherFade
                    awayAnim.start()
                }
                // (créée pendant que l'accueil est caché, au démarrage : déjà partie, prête à revenir)
                Component.onCompleted: {
                    born = root.turn
                    marked = favorite
                    lay(root.look)
                    if (leaving && !central) { away = 1; faded = 1 }
                }
                SequentialAnimation {
                    id: awayAnim
                    PauseAnimation { id: awayWait }
                    ParallelAnimation {
                        NumberAnimation {
                            id: awayMove; target: slot; property: "away"
                            easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveMain
                        }
                        NumberAnimation { id: awayFade; target: slot; property: "faded" }
                    }
                }
                readonly property real moved: near && !Theme.reducedMotion ? away : 0
                onMovedChanged: lay(root.look)
                onGatherChanged: lay(root.look)
                onFadedChanged: lay(root.look)
                transform: Matrix4x4 { id: turn }

                // Sa place, sa taille, son inclinaison et sa lumière, d'après `position` ; t : root.look ; moving : entre deux crans.
                function lay(t, moving) {
                    var detail = root.detail
                    if (!moving) {
                        var rank = Math.abs(root.offset(index, root.centre)), shown = (rank < 0.5 || detail < 1) && faded < 1
                        near = rank <= root.far
                        if (!near) {
                            o = root.far + 1
                            visible = false
                            fetched = false
                            return
                        }
                        seen = true
                        central = rank < 0.5
                        // `fetched` avant `visible` : une image déjà en mémoire est là d'emblée, même si un grand saut montre la
                        // jaquette aussitôt. Visibilité et ordre ne changent qu'une fois par cran, tous à la même image (`centre`) : à
                        // chaque fois, Qt reparcourt tous les éléments de la fenêtre. Entre-temps, une jaquette effacée est à
                        // l'opacité 0.
                        fetched = rank < root.far && shown && born >= 0 && born < root.turn
                        visible = rank <= 4 && shown
                        if (visible) z = 10 - rank
                        // La largeur de sa place : suivre la jaquette remettrait le texte en page à chaque image.
                        label.width = t.slots[Math.max(1, Math.min(rank, 4))][0] - 2 * Theme.coverTitleInset
                    }
                    var at = root.offset(index), sign = Math.sign(at), far = Math.min(Math.abs(at), 4)
                    var middle = far < 0.5, open = middle ? detail : 0
                    o = at
                    opacity = (far <= 3 ? 1 : 4 - far) * (middle ? 1 : 1 - detail) * (1 - faded)
                    if (!visible || far === 4) return
                    // Emplacement à cette distance : entre deux de Theme.coverSlots (comme slotAt, sans objet à créer).
                    var i = Math.min(Math.floor(far), 3), f = far - i, a = t.slots[i], b = t.slots[i + 1], c = t.fiche
                    var w = a[0] + (b[0] - a[0]) * f, h = a[1] + (b[1] - a[1]) * f, dx = a[2] + (b[2] - a[2]) * f
                    var light = a[3] + (b[3] - a[3]) * f, angle = t.angles[i] + (t.angles[i + 1] - t.angles[i]) * f
                    var bw = w + (c.width - w) * open, bh = h + (c.height - h) * open
                    var shift = moved === 0 ? 0 : gather ? -sign * dx * root.gatherAmount * moved : sign * t.launch * moved
                    var x0 = root.width / 2 + sign * (dx + t.spread * detail) + shift + root.bump - w / 2, y0 = t.floor - h
                    var lit = light + (t.ficheBrightness - light) * open, edge = Math.min(far, 1), tilt = -sign * angle * (gather ? 1 - moved : 1)
                    turn.matrix = root.tilt(bw, bh, tilt + ((open > 0 ? root.sway : 0) - tilt) * open,
                                            x0 + (c.x + root.ficheShift - x0) * open, y0 + (c.y - y0) * open,
                                            gather ? 1 - (1 - root.gatherScale) * moved : 1, bw / width, bh / height)

                    cast.opacity = (1 - edge) * t.shadow
                    sideCast.opacity = edge * t.shadow
                    plate.scale = width / bw
                    label.opacity = edge
                    if (edge > 0)
                        label.color = Qt.rgba(t.ink.r * lit + t.back.r * (1 - lit), t.ink.g * lit + t.back.g * (1 - lit),
                                              t.ink.b * lit + t.back.b * (1 - lit), 1)
                    if (picture.item) picture.item.lay(t, bw, bh, open, edge, lit)
                }

                // Ombres portées (pré-rendues), centrale et latérale en fondu. `pad` : leur débord autour de la jaquette.
                component Cast: Image {
                    property size full          // l'image entière ; hors de sourceClipRect elle est vide : ni chargée ni peinte
                    property real pad
                    readonly property real kx: (slot.width + 2 * pad) / full.width
                    readonly property real ky: (slot.height + 2 * pad) / full.height
                    x: sourceClipRect.x * kx - pad; y: sourceClipRect.y * ky - pad
                    width: sourceClipRect.width * kx; height: sourceClipRect.height * ky
                }
                Cast {
                    id: cast
                    full: Qt.size(1080, 1280); sourceClipRect: Qt.rect(78, 158, 925, 1122)
                    pad: root.look.pad
                    source: slot.seen ? "shadows/cover.png" : ""
                }
                Cast {
                    id: sideCast
                    full: Qt.size(660, 818); sourceClipRect: Qt.rect(42, 82, 577, 736)
                    pad: root.look.sidePad * slot.width / root.look.slots[1][0]     // (dessinée pour la première latérale)
                    source: slot.seen ? "shadows/coverSide.png" : ""
                }

                // Deux jaquettes d'avance de chaque côté, chargées hors de vue : en défilant vite,
                // celle qui entre est déjà prête au lieu d'apparaître en se défloutant.
                Loader {
                    id: picture
                    anchors.fill: parent
                    onLoaded: if (slot.visible) slot.lay(root.look)
                    active: slot.made
                    sourceComponent: slot.pictured ? artCover : glassCover
                }
                // Titre des latérales, sur le dégradé bas (au centre, le titre est juste dessous). Le texte garde sa taille :
                // `plate`, au coin bas gauche, annule l'échelle de la jaquette.
                Item {
                    id: plate
                    y: slot.height
                    transformOrigin: Item.TopLeft
                    Text {
                        id: label
                        textFormat: Text.PlainText
                        x: Theme.coverTitleInset; y: -Theme.coverTitleInset - height
                        text: slot.name
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.coverTitleSize
                        font.weight: Font.DemiBold
                        lineHeight: Theme.coverTitleLineHeight
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                }

                // Favori (MotionFavori) : pastille cœur en haut à droite de la jaquette centrale ;
                // à l'ajout, un anneau accent s'en élargit.
                readonly property bool favorite: model.favorite === true
                readonly property bool badgeShown: favorite && central && root.detail < 0.01 && root.shown
                onFavoriteChanged: {
                    if (favorite) marked = true
                    if (favorite && central && !Theme.reducedMotion) badge.item.pulse()
                }
                // (créée au premier favori seulement : presque aucune jaquette n'en a besoin)
                property bool marked: false
                Loader {
                    id: badge
                    anchors.fill: parent
                    active: slot.marked
                    sourceComponent: Component {
                        Item {
                            id: mark
                            property bool ready: false          // (fausse d'abord : le tout premier favori s'anime aussi)
                            readonly property bool shown: ready && slot.badgeShown
                            Component.onCompleted: ready = true
                            function pulse() { ringAnim.restart() }
                            Rectangle {
                                id: ring
                                x: parent.width - Theme.favBadgeInset - width; y: Theme.favBadgeInset
                                width: Theme.favBadgeSize; height: width; radius: width / 2
                                color: "transparent"
                                border.width: 2; border.color: Theme.accent
                                opacity: 0
                                SequentialAnimation {
                                    id: ringAnim
                                    PropertyAction { target: ring; property: "opacity"; value: 0.8 }
                                    PropertyAction { target: ring; property: "scale"; value: 1 }
                                    ParallelAnimation {
                                        NumberAnimation { target: ring; property: "opacity"; to: 0; duration: Theme.favRingMove; easing.type: Easing.OutQuad }
                                        NumberAnimation {
                                            target: ring; property: "scale"; to: Theme.favRingScale; duration: Theme.favRingMove
                                            easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveMain
                                        }
                                    }
                                }
                            }
                            Rectangle {
                                x: parent.width - Theme.favBadgeInset - width; y: Theme.favBadgeInset
                                width: Theme.favBadgeSize; height: width; radius: width / 2
                                color: Theme.favBadgeFill
                                border.color: Theme.favBadgeStroke
                                visible: opacity > 0
                                opacity: mark.shown ? 1 : 0
                                scale: mark.shown ? 1 : 0.2
                                Behavior on opacity { NumberAnimation { duration: mark.shown ? 150 : Theme.durExit } }
                                Behavior on scale {
                                    NumberAnimation {
                                        duration: mark.shown ? Theme.favBadgeIn : Theme.favBadgeOut
                                        easing.type: Easing.BezierSpline
                                        easing.bezierCurve: mark.shown ? Theme.curveFavIn : Theme.curveExit
                                    }
                                }
                                Heart { anchors.centerIn: parent; size: Theme.favHeartSize; filled: true }
                            }
                        }
                    }
                }

                // Jaquette d'après son image : un passage de shader (et un pour son reflet).
                Component {
                    id: artCover
                    Item {
                        id: cover
                        property real reveal: 0
                        property real zoom: 1
                        property real blurPx: 0
                        property real shimmer: -1.2
                        // Taille à l'écran et recadrage, puis lumière : tout tient en deux écritures par effet.
                        function lay(t, w, h, open, side, light) {
                            var ratio = art.implicitHeight > 0 ? art.implicitWidth / art.implicitHeight : w / h
                            // Une image d'un autre format (fond en paysage) est recadrée au centre.
                            var box = Qt.vector4d(w, h, Math.min(1, w / h / ratio), Math.min(1, ratio * h / w))
                            face.box = box
                            face.tone = Qt.vector4d(1 - light, t.gloss + (t.ficheGloss - t.gloss) * open, t.shade * side,
                                                    t.ring * (1 - side) + (t.ficheRing - t.ring * (1 - side)) * open)
                            var span = t.reflectSpan + (t.ficheSpan - t.reflectSpan) * open
                            mirror.box = box
                            mirror.tone = Qt.vector4d(1 - light, t.reflect + (t.ficheReflect - t.reflect) * open, span, 0)
                            mirror.y = cover.height * (1 + t.reflectGap / h)
                            mirror.height = cover.height * span
                        }
                        Image {
                            id: art
                            // (hors de vue : posée en arrivant, pas au milieu d'une mise en place)
                            onImplicitWidthChanged: if (slot.visible) slot.lay(root.look)
                            onImplicitHeightChanged: if (slot.visible) slot.lay(root.look)
                            source: slot.loading || !slot.fetched ? "" : root.sized(slot.art)
                            visible: false
                            asynchronous: true
                            smooth: true
                            mipmap: true
                            sourceSize.width: Math.round(Theme.coverSlots[0][0] * Math.max(1, Theme.scale) * 1.5)
                            // Déjà là (cache) : aucune apparition ; sinon le fondu de MotionJaquettes.
                            function checkError() {
                                if (status === Image.Error) {
                                    var self = art
                                    Qt.callLater(function() { if (self && self.status === Image.Error) slot.artFailed = true })
                                }
                            }
                            Component.onCompleted: {
                                if (status === Image.Ready) cover.reveal = 1
                                else checkError()
                            }
                            onStatusChanged: {
                                // (défilement rapide : nette tout de suite, le flou léger du carrousel suffit)
                                if (status === Image.Null) { appear.stop(); cover.reveal = 0; cover.zoom = 1; cover.blurPx = 0 }
                                else if (status === Image.Ready && cover.reveal === 0 && (root.fast || !slot.visible || slot.opacity === 0)) cover.reveal = 1
                                else if (status === Image.Ready && cover.reveal === 0) appear.start()
                                else checkError()
                            }
                        }
                        ParallelAnimation {
                            id: appear
                            NumberAnimation { target: cover; property: "reveal"; from: 0; to: 1; duration: Theme.coverRevealFade }
                            NumberAnimation {
                                target: cover; property: "zoom"; from: Theme.coverRevealZoom; to: 1
                                duration: Theme.coverRevealMove
                                easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveMain
                            }
                            NumberAnimation { target: cover; property: "blurPx"; from: Theme.coverRevealBlur; to: 0; duration: Theme.coverRevealFade }
                        }
                        NumberAnimation on shimmer {
                            running: cover.reveal < 1 && root.shown && root.visible && slot.visible && !Theme.reducedMotion && !Theme.lite
                            from: -1.2; to: 2.6; loops: Animation.Infinite
                            duration: Theme.shimmerPeriod; easing.type: Easing.InOutSine
                        }

                        ShaderEffect {
                            id: face
                            anchors.fill: parent
                            property vector4d box
                            property vector4d tone
                            readonly property real radius: Theme.radiusCover
                            readonly property real sheen: slot.central ? root.sheen : -2
                            readonly property real shimmer: cover.shimmer
                            readonly property real reveal: cover.reveal
                            readonly property real zoom: cover.zoom
                            readonly property real blurPx: cover.blurPx
                            readonly property real mirror: 0
                            readonly property var source: art
                            fragmentShader: Theme.lite ? "shaders/CoverLite.frag.qsb" : "shaders/Cover.frag.qsb"
                        }
                        ShaderEffect {
                            id: mirror
                            visible: !Theme.lite
                            width: cover.width
                            property vector4d box
                            property vector4d tone
                            readonly property real radius: Theme.radiusCover
                            readonly property real sheen: -2
                            readonly property real shimmer: -2
                            readonly property real reveal: cover.reveal
                            readonly property real zoom: 1
                            readonly property real blurPx: 0
                            readonly property real mirror: 1
                            readonly property var source: art
                            fragmentShader: "shaders/Cover.frag.qsb"
                        }
                    }
                }

                // Sans image (absente, ou qui n'a pas pu se charger) : le squelette de verre du
                // chargement (DESIGN_SYSTEM, glass-group), immobile ; rien n'y tourne au repos.
                // Sur un fond plein : l'ombre portée ne transparaît pas (une tache grise, en clair).
                Component {
                    id: glassCover
                    Rectangle {
                        function lay(t, w, h, open, side, light) {
                            pane.opacity = light
                            pane.border.color = Theme.wash(t.ring * (1 - side))
                        }
                        radius: Theme.radiusCover * plate.scale
                        color: Theme.background
                        Rectangle {
                            id: pane
                            anchors.fill: parent
                            radius: parent.radius
                            color: Theme.glassGroup
                            border.width: 1
                        }
                    }
                }
            }
        }
    }
    // L'image figée du fondu enchaîné (Réduire les animations) ; créée seulement alors, sur le
    // rendu GPU (le rendu logiciel des tests n'en veut pas).
    Loader {
        id: frozenLoader
        x: strip.x; y: strip.y
        width: strip.width; height: strip.height
        active: Theme.reducedMotion && GraphicsInfo.api !== GraphicsInfo.Software && GraphicsInfo.api !== GraphicsInfo.Unknown
        sourceComponent: ShaderEffectSource {
            id: frozen
            property int pending: -1
            property alias fade: crossfade
            property real shown: 0          // le fondu (1 → 0) ; `opacity` garde sa liaison : une affectation la détruirait
            sourceItem: strip
            live: false
            // (une image invisible n'est pas rendue : présente, presque transparente, le temps de la capture)
            opacity: pending >= 0 ? 0.001 : shown
            visible: opacity > 0
            onScheduledUpdateCompleted: {
                if (pending < 0) return
                var next = pending
                shown = 1
                pending = -1
                root.position = next
                crossfade.restart()
            }
            NumberAnimation {
                id: crossfade
                target: frozen; property: "shown"; to: 0
                duration: Theme.reducedSpring.duration
            }
        }
    }

    // Fondus noirs des bords (pas sur la fiche).
    Rectangle {
        opacity: 1 - root.detail
        width: Theme.coverEdgeFade; height: Theme.canvasHeight    // jusqu'en bas : sinon, une coupure sur la photo
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: Theme.scrim(Theme.coverEdgeFadeAlpha) }
            GradientStop { position: 1; color: "transparent" }
        }
    }
    Rectangle {
        opacity: 1 - root.detail
        x: root.width - width
        width: Theme.coverEdgeFade; height: Theme.canvasHeight    // jusqu'en bas : sinon, une coupure sur la photo
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "transparent" }
            GradientStop { position: 1; color: Theme.scrim(Theme.coverEdgeFadeAlpha) }
        }
    }

    // Lettre du saut alphabétique, dans un carré de verre au centre.
    Rectangle {
        id: letterBox
        property string letter: ""
        property bool shown: false
        function flash() { shown = true; letterHide.restart() }
        Timer { id: letterHide; interval: Theme.letterShow; onTriggered: letterBox.shown = false }

        width: Theme.letterBoxSize; height: width
        radius: Theme.letterBoxRadius
        x: (root.width - width) / 2
        y: Theme.coverFloor - Theme.coverSlots[0][1] / 2 - height / 2
        z: 20
        color: Theme.glassDialog
        border.color: Theme.hairlineStrong
        opacity: shown ? 1 : 0
        scale: shown ? 1 : 0.86
        Behavior on opacity { NumberAnimation { duration: Theme.durFocus } }
        Behavior on scale { NumberAnimation { duration: Theme.durFocus; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.curveSpring } }
        Text {
            anchors.centerIn: parent
            text: letterBox.letter
            color: Theme.ink
            font.family: Theme.fontUi
            font.pixelSize: Theme.letterSize
            font.weight: Font.DemiBold
            font.letterSpacing: -0.03 * Theme.letterSize
        }
    }
}
