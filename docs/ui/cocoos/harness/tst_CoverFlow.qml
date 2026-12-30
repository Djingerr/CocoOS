import QtQuick
import QtTest
import "../../../../app/gui/console"

// Carrousel 3D (CoverFlow) : emplacements de la maquette, déplacement interruptible, butée,
// saut de lettre au-delà de 30 jeux, A au relâché, rien à lancer sans jeu.
Item {
    width: 1280; height: 800

    ListModel { id: games }
    CoverFlow { id: flow; anchors.fill: parent; model: games; focus: true }
    CoverFlow { id: hiddenFlow; width: 100; height: 100; model: games; visible: false }
    SignalSpy { id: launches; target: flow; signalName: "launchRequested" }
    SignalSpy { id: details; target: flow; signalName: "detailsRequested" }

    TestCase {
        name: "CoverFlow"
        when: windowShown

        function fill(names) {
            games.clear()
            names.forEach(function(n) { games.append({ name: n, boxart: "", cover: "", publisher: "", loading: false, favorite: false }) })
            flow.currentIndex = 0
            flow.position = 0
            wait(0)                                     // (la sélection se borne après le remplissage)
        }
        function init() {
            fill(["Hades", "Celeste", "Hollow Knight", "Minecraft", "Forza Horizon 5", "Stardew Valley", "Elden Ring"])
            flow.currentIndex = 3
            flow.position = 3
            launches.clear(); details.clear()
        }

        // Au repos : les emplacements d'AccueilCarrousel (renderVals), au pixel près.
        function test_slotsMatchTheMockup() {
            var center = flow.slotAt(0), side = flow.slotAt(1), far = flow.slotAt(3)
            compare([center.w, center.h, center.dx, center.brightness, center.angle], [240, 340, 0, 1, 0])
            compare([side.w, side.h, side.dx, side.brightness, side.angle], [190, 269, 250, 0.6, 38])
            compare([far.w, far.h, far.dx, far.brightness, far.angle], [140, 198, 580, 0.2, 50])
            var half = flow.slotAt(0.5)                 // entre deux : interpolé
            compare(half.w, 215)
            compare(half.angle, 19)
            compare(flow.activeRect, Qt.rect(520, 165, 240, 340))
        }

        // Le reflet qui balaie la jaquette centrale ne tourne pas tant que le carrousel est caché
        // (veille) : il part dès qu'il réapparaît.
        function test_sheenSleepsWhileHidden() {
            tryCompare(flow, "sheen", -1.6, Theme.sheenPeriod)     // (en plein balayage selon la durée des tests d'avant)
            compare(hiddenFlow.sheen, -2)
            hiddenFlow.visible = true
            tryCompare(hiddenFlow, "sheen", -1.6)
            hiddenFlow.visible = false
        }

        // perspective(900px) rotateY : le bord le plus loin rétrécit, le centre ne bouge pas.
        function test_tiltMatchesCss() {
            var m = flow.tilt(190, 269, -38)
            var at = function(x, y) {
                var v = m.times(Qt.vector4d(x, y, 0, 1))
                return Qt.point(v.x / v.w, v.y / v.w)
            }
            var c = at(95, 134.5)
            fuzzyCompare(c.x, 95, 0.01); fuzzyCompare(c.y, 134.5, 0.01)
            var left = at(0, 0), right = at(190, 0)
            verify(right.y < left.y)                    // rotateY(-38°) : le bord droit est le plus proche
        }

        // Un nouvel appui repart de la position courante (MotionInterruption).
        function test_moveIsInterruptible() {
            keyClick(Qt.Key_Right)
            compare(flow.currentIndex, 4)
            wait(Theme.coverMove / 3)
            var mid = flow.position
            verify(mid > 3.2 && mid < 4.2)
            keyClick(Qt.Key_Left)
            compare(flow.currentIndex, 3)
            // Pas de saut : l'animation repart d'où elle en est (elle n'est pas revenue à 3).
            verify(flow.position > 3.2, "position " + flow.position)
            tryCompare(flow, "position", 3, Theme.coverMove + 200)
        }

        // Roulette (stick droit) : un cran par jaquette ; des crans rapprochés passent en pas
        // rapides, qui s'arrêtent un instant après le dernier.
        function test_spinMovesOneCoverPerStep() {
            flow.spin(2)
            compare(flow.currentIndex, 5)
            verify(flow.fast)
            flow.spin(-1)
            compare(flow.currentIndex, 4)
            verify(flow.fast)
            tryCompare(flow, "fast", false, Theme.navFastStep + 300)
            flow.spin(1)                                // un cran isolé : pas normal
            compare(flow.currentIndex, 5)
            verify(!flow.fast)
        }

        // Grande bibliothèque : seules les 13 jaquettes proches du centre suivent le mouvement image
        // par image ; les autres attendent, sinon le coût d'une image grandit avec le nombre de jeux.
        function fillWide() {
            var names = []
            for (var i = 0; i < 214; i++) names.push("Jeu " + i)
            fill(names)
            wait(Theme.coverMove + 100)                 // (le glissement de fill fini)
            flow.position = 0
        }
        function covers(item) {
            var found = []
            for (var i = 0; i < item.children.length; i++) {
                var c = item.children[i]
                if (c.near !== undefined) found.push(c)
                else found = found.concat(covers(c))
            }
            return found
        }
        function test_wideLibraryMovesNearCoversOnly() {
            fillWide()
            var near = function() {
                return covers(flow).filter(function(c) {
                    if (!c.near) compare(c.o, flow.far + 1)     // immobile
                    return c.near
                }).map(function(c) { return c.index }).sort(function(a, b) { return a - b }).join(" ")
            }
            compare(near(), "0 1 2 3 4 5 6 208 209 210 211 212 213")
            flow.position = 100.4
            compare(near(), "94 95 96 97 98 99 100 101 102 103 104 105 106")
        }
        // Lancement annulé aussitôt, puis saut au loin : les jaquettes qui arrivent sont là, pas effacées.
        function test_wideLibraryJumpAfterCancelledLaunch() {
            fillWide()
            flow.launching = true
            wait(100)
            flow.launching = false
            flow.currentIndex = 40
            wait(300)
            covers(flow).forEach(function(c) { if (Math.abs(c.o) < 3) verify(c.visible, "jaquette " + c.index) })
        }

        // En bout de liste : la sélection reste, le carrousel recule puis revient.
        function test_edgeBumps() {
            flow.currentIndex = 6
            keyClick(Qt.Key_Right)
            compare(flow.currentIndex, 6)
            tryVerify(function() { return flow.bump < -10 }, Theme.coverBumpOut + 100)
            tryCompare(flow, "bump", 0, Theme.coverBumpOut + Theme.coverBumpBack + 200)
        }

        // Autre catégorie (RB / LB) sans changement de sélection : la position, libre en boucle
        // (un tour, des catégories en boucle : 10 pour la jaquette 0), retombe sur la jaquette
        // choisie. Sinon, en liste, toutes restaient hors de vue jusqu'au cran suivant ; en
        // boucle, une autre se mettait au centre (signalé par Marco).
        function test_otherListKeepsTheSelectionInView() {
            fill(["A", "B", "C", "D", "E", "F", "G", "H", "I", "J"])
            wait(Theme.coverMove + 100)                 // (le glissement de fill fini)
            flow.position = 10
            compare(Math.round(flow.offset(0)), 0)
            games.remove(9)                             // 9 jeux, toujours en boucle
            wait(0)
            compare(flow.currentIndex, 0)
            compare(flow.offset(0), 0)
            flow.position = 9
            games.remove(3, 6)                          // 3 jeux : une liste
            wait(0)
            compare(flow.currentIndex, 0)
            compare(flow.offset(0), 0)
        }

        // 8 jeux ou plus : en boucle (autant de jeux de chaque côté), par le chemin le plus court.
        function test_loopsFromEightCovers() {
            verify(!flow.looping)                       // 7 jeux : une liste
            fill(["A", "B", "C", "D", "E", "F", "G", "H"])
            verify(flow.looping)
            tryVerify(function() { return Math.abs(flow.offset(0)) < 0.001 }, Theme.coverMove * 3)
            compare(Math.round(flow.offset(7)), -1)                 // la dernière, à gauche de la première
            compare(Math.round(flow.offset(1)), 1)
            flow.currentIndex = 7                       // (par la gauche : un cran)
            tryVerify(function() { return Math.abs(flow.offset(7)) < 0.001 }, Theme.coverMove * 3)
            var start = flow.position
            keyClick(Qt.Key_Right)
            compare(flow.currentIndex, 0)
            compare(flow.bump, 0)                       // pas de butée
            wait(Theme.coverMove / 3)
            verify(flow.position > start && flow.position < start + 1.3, "position " + flow.position)   // un cran à droite
            tryVerify(function() { return Math.abs(flow.offset(0)) < 0.001 }, Theme.coverMove + 200)
            keyClick(Qt.Key_Left)
            compare(flow.currentIndex, 7)
        }

        function test_aLaunchesOnReleaseAndDownOpensDetails() {
            keyPress(Qt.Key_Return)
            compare(launches.count, 0)
            verify(flow.pressing)
            keyRelease(Qt.Key_Return)
            compare(launches.count, 1)
            compare(launches.signalArguments[0][0], 3)
            keyClick(Qt.Key_Down)
            compare(details.count, 1)
        }

        // Saut de lettre : rien sous 31 jeux, sinon la première jaquette de la lettre voisine.
        // Le fournisseur de jaquettes réduites (CoverProvider) : les fichiers seulement, adresse encodée.
        function test_coversGoThroughTheProvider() {
            compare(flow.sized("file:///a b.png"), "file:///a b.png")       // aucun : l'image d'origine
            flow.artProvider = "image://jaquette/"
            compare(flow.sized("file:///é #1.png"), "image://jaquette/" + encodeURIComponent("file:///é #1.png"))
            compare(flow.sized("http://pc/a.png"), "http://pc/a.png")
            compare(flow.sized(""), "")
            flow.artProvider = ""
        }

        // Chaque jaquette est à la place de son rang (`lay` les pose : rien ne les y ramène tout seul).
        function checkPlaces(expected) {
            var seen = 0
            for (var i = 0; i < flow.children.length; i++)
                for (var j = 0; j < flow.children[i].children.length; j++) {
                    var c = flow.children[i].children[j]
                    if (!c.near) continue
                    compare(c.o, flow.offset(c.index), c.name)
                    seen++
                }
            compare(seen, expected)
        }
        // Un jeu change de rang (mis en favori) sans que leur nombre change.
        function test_reorderedCoversMove() {
            fill(["A", "B", "C", "D", "E", "F", "G", "H", "I", "J"])
            wait(Theme.coverMove + 100)
            games.move(3, 0, 1)
            wait(0)
            checkPlaces(10)
        }
        // Un huitième jeu arrive : la liste passe en boucle, les derniers passent à gauche du premier.
        function test_eighthGameStartsTheLoop() {
            fill(["A", "B", "C", "D", "E", "F", "G"])
            wait(Theme.coverMove + 100)
            checkPlaces(7)
            games.append({ name: "H", cover: "", boxart: "" })
            wait(0)
            checkPlaces(8)
        }

        function fetched() {
            var n = 0
            for (var i = 0; i < flow.children.length; i++)
                for (var j = 0; j < flow.children[i].children.length; j++)
                    if (flow.children[i].children[j].fetched === true) n++
            return n
        }
        // Une longue liste se remplit : seules les onze jaquettes proches du centre se chargent, une fois la liste posée.
        function test_fillingLoadsOnlyTheNearCovers() {
            wait(Theme.coverMove + 100)                 // (le glissement de fill fini : entre deux crans, douze sont proches)
            games.clear()
            for (var i = 0; i < 214; i++) games.append({ name: "Jeu " + i, boxart: "", cover: "", publisher: "", loading: false })
            compare(fetched(), 0)
            wait(0)
            compare(fetched(), 11)
        }

        // Visibilité et ordre : tous à la même image, une fois par cran (à chaque fois, Qt reparcourt toute la fenêtre).
        function test_stackingChangesOncePerNotch() {
            fillWide()
            var state = function() { return covers(flow).map(function(c) { return c.visible + " " + (c.near ? c.z : "") }).join() }
            var last = "", changes = 0
            for (var p = 100; p <= 103; p += 0.1) {
                flow.position = p
                if (last !== "" && state() !== last) changes++
                last = state()
            }
            compare(changes, 3)
        }

        // Une jaquette partie au loin rend son image ; revenue, elle la montre de nouveau, sans être refabriquée.
        function test_coverComesBackWithItsImage() {
            fillWide()
            games.setProperty(0, "cover", Qt.resolvedUrl("art/mc-cover.png").toString())
            var slot = covers(flow).filter(function(c) { return c.index === 0 })[0]
            var face = function() { return find(slot, function(i) { return i.shimmer !== undefined && i.reveal !== undefined }) }
            tryVerify(function() { return face() !== null && face().reveal === 1 }, 3000)
            var first = face()
            flow.position = 100
            compare(slot.fetched, false)
            tryCompare(first, "reveal", 0)
            flow.position = 0
            tryCompare(first, "reveal", 1, Theme.coverRevealFade + 1500)
            verify(face() === first)
        }

        // La pastille « favori » n'existe que sur les jaquettes passées favorites ; la première s'anime aussi.
        function test_favoriteBadgeIsMadeOnDemand() {
            games.clear()
            for (var i = 0; i < 5; i++)
                games.append({ name: "Jeu " + i, boxart: "", cover: "", publisher: "", loading: false, favorite: i === 4 })
            flow.currentIndex = 1
            wait(Theme.coverMove + 100)                 // (au centre, à l'arrêt)
            var badge = function(i) {
                var slot = covers(flow).filter(function(c) { return c.index === i })[0]
                for (var j = 0; j < slot.children.length; j++)
                    if (slot.children[j].item && slot.children[j].item.pulse) return slot.children[j].item
                return null
            }
            compare([badge(0) !== null, badge(1) !== null, badge(4) !== null], [false, false, true])
            games.setProperty(1, "favorite", true)
            var mark = badge(1), heart = mark.children[1]
            verify(mark.shown)
            verify(heart.opacity < 1)                   // (elle arrive, elle n'est pas posée d'un coup)
            tryCompare(heart, "opacity", 1)
            games.setProperty(1, "favorite", false)
            verify(!mark.shown)
            tryCompare(heart, "opacity", 0)             // et s'efface de même
        }

        function test_letterJump() {
            flow.jump(1)
            compare(flow.currentIndex, 3)               // 7 jeux : pas de saut
            var names = []
            for (var i = 0; i < 40; i++)
                names.push(String.fromCharCode(65 + Math.floor(i / 4)) + " jeu " + i)   // A×4, B×4…
            fill(names)
            flow.currentIndex = 5                       // un « B »
            flow.jump(1)
            compare(flow.currentIndex, 8)               // le premier « C »
            flow.jump(-1)
            compare(flow.currentIndex, 4)               // le premier « B »
            flow.jump(-1)
            compare(flow.currentIndex, 0)               // le premier « A »
        }

        // Fiche ouverte : la jaquette centrale va à la place de la fiche, les autres s'effacent.
        function test_detailMovesTheCentralCover() {
            flow.detailOpen = true
            // (exactement 1 : tryCompare compare les nombres à peu près)
            tryVerify(function() { return flow.detail === 1 }, Theme.ficheOpen + 200)
            var central = null, other = null
            for (var i = 0; i < flow.children.length && !central; i++) {
                var strip = flow.children[i]
                for (var j = 0; j < strip.children.length; j++) {
                    var c = strip.children[j]
                    if (c.central === true) central = c
                    else if (c.central === false && c.visible !== undefined) other = c
                }
            }
            verify(central)
            // Ses quatre coins à l'écran : la place de la fiche, inclinée de `sway` (qui oscille).
            var place = Theme.ficheCover, m = flow.tilt(place.width, place.height, flow.sway, place.x, place.y)
            for (var n = 0; n < 4; n++) {
                var u = n & 1, v = n >> 1, p = m.times(Qt.vector4d(u * place.width, v * place.height, 0, 1))
                var got = central.mapToItem(flow, u * central.width, v * central.height)
                fuzzyCompare(got.x, p.x / p.w, 0.01); fuzzyCompare(got.y, p.y / p.w, 0.01)
            }
            compare(other.opacity, 0)
            flow.detailOpen = false
            tryVerify(function() { return Math.abs(flow.detail) < 0.001 }, Theme.ficheClose + 200)
        }

        // Sans jeu (Favoris vide) : A et bas ne font rien.
        function test_emptyDoesNothing() {
            fill([])
            keyClick(Qt.Key_Return)
            keyClick(Qt.Key_Down)
            compare(launches.count, 0)
            compare(details.count, 0)
        }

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

        // QML-1-12 : une image en erreur bascule vers la carte de verre immobile (suggestion de
        // design 2 : ni éditeur, ni nom en double, ni balayage) ; le shimmer dort caché.
        function test_errorFallsBackToGlassCardAndShimmerSleeps() {
            games.clear()
            games.append({ name: "Jeu cassé", boxart: "", cover: Qt.resolvedUrl("art/introuvable.png").toString(),
                           publisher: "Studio Repli", loading: false })
            flow.currentIndex = 0
            flow.position = 0
            tryVerify(function() {
                return find(flow, function(i) { return i.color !== undefined && Qt.colorEqual(i.color, Theme.glassGroup) }) !== null
            }, 3000)
            verify(find(flow, function(i) { return i.shimmer !== undefined }) === null)      // rien n'y tourne
            verify(find(flow, function(i) { return i.text === "STUDIO REPLI" }) === null)

            // Rechargement vers une vraie jaquette : le repli cède la place à l'image.
            games.setProperty(0, "loading", true)
            flow.shown = false
            var coverItem = null
            tryVerify(function() {
                coverItem = find(flow, function(i) { return i.shimmer !== undefined && i.reveal !== undefined })
                return coverItem !== null
            }, 3000)
            var s0 = coverItem.shimmer
            wait(120)
            compare(coverItem.shimmer, s0)
            flow.shown = true

            games.setProperty(0, "cover", Qt.resolvedUrl("art/mc-cover.png").toString())
            games.setProperty(0, "loading", false)
            tryCompare(coverItem, "reveal", 1, Theme.coverRevealFade + 1500)
        }
    }
}
