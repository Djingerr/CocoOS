import QtQuick
import QtTest
import "../../../../app/gui/console"

// Pièces de l'accueil (audit de nuit, lot FIX-HOME-1) : « Quitter la partie » annulé pendant le
// rebond, titre borné à la colonne, onglets qui suivent la manette, pivot de l'écrasement,
// aide qui ne tourne ni ne se clique cachée, point de veille annulé, favoris vides.
Item {
    width: 1280; height: 800

    HeroBlock { id: hero; running: true; focus: true }
    SignalSpy { id: heroQuit; target: hero; signalName: "quitRequested" }

    CategoryTabs { id: tabs; labels: ["Tout", "Favoris"]; currentIndex: 0 }
    CategoryTabs { id: lateTabs; y: 100; labels: []; currentIndex: 0 }

    HomeHelp { id: help; y: 200; opacity: 0; visible: opacity > 0 }
    HomeHelp { id: shownHelp; y: 240 }

    ListModel { id: games }
    HomeScreen {
        id: home
        anchors.fill: parent
        model: games
        ready: true
        favoritesEmpty: true
        z: -1
    }
    SignalSpy { id: homeSearch; target: home; signalName: "searchRequested" }

    EmptyFavorites { id: empty; anchors.fill: parent; z: -2 }
    BackdropLayer { id: backdrop; width: 640; height: 400; z: -3; source: Qt.resolvedUrl("art/ha-bg.png") }

    TestCase {
        name: "HomeParts"
        when: windowShown

        function find(item, test) {
            if (!item) return null
            if (test(item)) return item
            var kids = item.children || []
            for (var i = 0; i < kids.length; i++) {
                var r = find(kids[i], test)
                if (r) return r
            }
            return null
        }
        function findText(item, substr) {
            return find(item, function(i) { return i.text !== undefined && String(i.text).indexOf(substr) >= 0 })
        }

        // QML-1-02 : changer de bouton pendant le rebond final annule « Quitter la partie ».
        function test_quitCancelledDuringBounce() {
            heroQuit.clear()
            hero.forceActiveFocus()
            keyClick(Qt.Key_Right)
            compare(hero.selected, 1)
            keyPress(Qt.Key_Return)
            wait(Theme.holdDuration + 100)
            keyRelease(Qt.Key_Return)
            keyClick(Qt.Key_Left)
            compare(hero.selected, 0)
            wait(Theme.springBouncy.duration + 150)
            compare(heroQuit.count, 0)
        }
        // Revue croisée : la remise à zéro différée de la 1re tentative annulée ne doit pas couper la 2e.
        function test_quitSecondAttemptAfterCancel() {
            heroQuit.clear()
            hero.forceActiveFocus()
            keyClick(Qt.Key_Right)
            keyPress(Qt.Key_Return)
            wait(Theme.holdDuration + 100)
            keyRelease(Qt.Key_Return)
            keyClick(Qt.Key_Left)               // annule pendant le rebond
            keyClick(Qt.Key_Right)
            wait(Theme.quitResetDelay - Theme.holdDuration / 2)   // l'ancienne remise à zéro tombe en plein maintien
            keyPress(Qt.Key_Return)             // 2e tentative, tenue jusqu'au bout
            wait(Theme.holdDuration + Theme.springBouncy.duration + 250)
            keyRelease(Qt.Key_Return)
            compare(heroQuit.count, 1)
            wait(Theme.quitResetDelay + Theme.quitResetFade + 100)
        }
        // …mais tenu jusqu'au bout sans rien d'autre, il part toujours.
        function test_quitStillCompletes() {
            heroQuit.clear()
            hero.forceActiveFocus()
            keyClick(Qt.Key_Right)
            keyPress(Qt.Key_Return)
            wait(Theme.holdDuration + Theme.springBouncy.duration + 250)
            keyRelease(Qt.Key_Return)
            compare(heroQuit.count, 1)
            wait(Theme.quitResetDelay + Theme.quitResetFade + 100)   // (la coche se vide ensuite)
        }

        // QML-1-10 / VIS-A-1 : le titre ne dépasse pas la colonne de Theme.homeTitleWidth.
        function test_titleIsBoundedToTheColumn() {
            hero.title = "The Incredibly Long Subtitle Edition With Many Extra Words That Exceed Six Hundred Forty Pixels Easily Here"
            wait(50)
            var t = findText(hero, "Incredibly")
            verify(t !== null)
            verify(t.width <= Theme.homeTitleWidth)
            verify(Math.abs(t.mapToItem(hero, t.width / 2, 0).x - hero.width / 2) < 1)   // (toujours centré)
            // (deux lignes qui ne tiennent pas, ou un mot unique : « … » à la colonne, pas de ligne vide)
            var two = hero.fitTitle("Le Seigneur des Anneaux : La Guerre du Nord — Édition Collector Définitive Remastérisée Deluxe "
                                    + "Le Seigneur des Anneaux : La Guerre du Nord — Édition Collector Définitive Remastérisée Deluxe")
            var one = hero.fitTitle("SupercalifragilisticexpialidociousMegaUltraLongGameTitleWithoutSpaces")
            compare(one.text.indexOf("\n"), -1)
            two.text.split("\n").concat(one.text).forEach(function(line) {
                verify(line.slice(-1) === "…")
                verify(hero.advance(line, two.size) <= Theme.homeTitleWidth)
            })
        }

        // QML-1-06 : LB / RB suivent la manette.
        function test_tabsFollowTheLayout() {
            Theme.buttonLayout = "playstation"
            verify(findText(tabs, "L1") !== null)
            verify(findText(tabs, "R1") !== null)
            verify(findText(tabs, "LB") === null)
            Theme.buttonLayout = "nintendo"
            verify(findText(tabs, "L") !== null && findText(tabs, "LB") === null)
            Theme.buttonLayout = "xbox"
            verify(findText(tabs, "LB") !== null)
        }

        function pill(item) { return find(item, function(i) { return i.target !== undefined && i.radius !== undefined }) }

        // VIS-A-5 : l'écrasement pivote autour du centre de la pastille, pas de la rangée.
        function test_squashPivotIsThePillCentre() {
            var p = pill(tabs)
            verify(p !== null)
            tryVerify(function() { return p.width > 0 })
            compare(p.transform[0].origin.x, p.width / 2)
        }

        // QML-1-19 : la pastille est posée d'emblée quand les onglets arrivent après la création.
        function test_pillIsPlacedWithoutAnimation() {
            var p = pill(lateTabs)
            compare(p.width, 0)
            lateTabs.labels = ["Tout", "Favoris", "Récents"]
            wait(40)
            verify(p.width > 0)
            compare(p.width, p.target.width)
            lateTabs.currentIndex = -1                  // (aucun onglet : pas d'itemAt(-1))
            compare(p.target, null)
            lateTabs.currentIndex = 0
        }

        // QML-1-11 : la flèche ne s'anime pas cachée ; D-001 : « Rechercher » non plus ne se clique pas.
        function test_hiddenHelpIsInert() {
            var arrow = find(help, function(i) { return i.nudge !== undefined && i.angle === 90 })
            verify(arrow !== null)
            compare(help.visible, false)
            var n1 = arrow.nudge
            wait(120)
            compare(arrow.nudge, n1)
            var shown = find(shownHelp, function(i) { return i.nudge !== undefined && i.angle === 90 })
            var m1 = shown.nudge
            wait(120)
            verify(shown.nudge !== m1)
        }
        function test_homeSearchNotClickableWhenHelpHidden() {
            var h = find(home, function(i) { return i.searchRequested !== undefined && i.lit !== undefined })
            verify(h !== null)
            tryCompare(h, "opacity", 0)                 // (favoris vides : l'aide est effacée)
            homeSearch.clear()
            var p = h.mapToItem(home, h.width - 20, h.height / 2)
            mouseClick(home, p.x, p.y)
            compare(homeSearch.count, 0)
        }

        // D-002 : une veille annulée avant que le point ne s'allume ne l'allume pas.
        function test_sleepDotCancelled() {
            var dot = find(home, function(i) { return i.width === Theme.sleepDot && i.height === Theme.sleepDot && i.radius > 0 })
            verify(dot !== null)
            home.napping = true
            wait(Theme.sleepDotDelay / 2)
            home.napping = false
            wait(Theme.sleepDotDelay + Theme.sleepDotIn + 100)
            compare(dot.opacity, 0)
        }

        // QML-1-05 : la consigne des favoris nomme le bon bouton.
        function test_favoriteHintNamesTheButton() {
            Theme.buttonLayout = "nintendo"
            verify(findText(empty, "<b>Y</b>") !== null)
            Theme.buttonLayout = "playstation"
            verify(findText(empty, "<b>□</b>") !== null)
            Theme.buttonLayout = "xbox"
            verify(findText(empty, "<b>X</b>") !== null)
        }

        // QML-1-07 : l'ancien fond reste sous le nouveau jusqu'à la fin du fondu croisé (il
        // était vidé après Theme.backdropHold, 200 ms trop tôt : à-coup sombre).
        function test_backdropKeepsThePreviousUntilTheFadeEnds() {
            tryVerify(function() { return backdrop.front >= 0 }, 3000)
            wait(Theme.backdropFade + 100)
            var first = backdrop.layers[backdrop.front]
            backdrop.source = Qt.resolvedUrl("art/mc-bg.png")
            tryVerify(function() { return backdrop.layers[backdrop.front] !== first }, 3000)
            var second = backdrop.layers[backdrop.front]
            verify(second.z > first.z, "le nouveau calque doit passer devant l'ancien")
            wait(Theme.backdropHold + 50)
            verify(first.opacity > 0 && first.status === Image.Ready, "ancien fond vidé trop tôt : " + first.opacity)
            tryVerify(function() { return first.opacity === 0 && first.status === Image.Null }, Theme.backdropFade + 1500)

            // Retour sur le premier calque (layerB -> layerA) : il passe aussi devant l'ancien.
            backdrop.source = Qt.resolvedUrl("art/ce-bg.png")
            tryVerify(function() { return backdrop.layers[backdrop.front] === first }, 3000)
            verify(first.z > second.z, "layerA doit repasser devant layerB")
            wait(Theme.backdropHold + 50)
            verify(second.opacity > 0 && second.status === Image.Ready, "ancien fond (layerB) vidé trop tôt : " + second.opacity)
            tryVerify(function() { return second.opacity === 0 && second.status === Image.Null }, Theme.backdropFade + 1500)

            // Effacement vers vide : l'ancien s'estompe jusqu'à la fin sans coupure.
            backdrop.source = ""
            tryVerify(function() { return backdrop.layers[backdrop.front] === second }, 3000)
            wait(Theme.backdropHold + 50)
            verify(first.opacity > 0 && first.status === Image.Ready, "fond vidé trop tôt sur effacement : " + first.opacity)
            tryVerify(function() { return first.opacity === 0 && first.status === Image.Null }, Theme.backdropFade + 1500)
        }
    }
}
