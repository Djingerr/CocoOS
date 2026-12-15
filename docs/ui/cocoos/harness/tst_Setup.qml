import QtQuick
import QtTest
import "../../../../app/gui/console"
import "../../../../app/gui/console/setup"

// Tests de la première configuration (audit de nuit, lot FIX-SETUP).
Item {
    id: root
    width: 1280; height: 800

    SetupFlow {
        id: flow
        anchors.fill: parent
        shown: true
        padReady: true
        languages: [ { label: "Français" }, { label: "English" } ]
        wifiAvailable: true
        networks: [
            { ssid: "Net-1", secured: true, bars: 4, frequency: 5180, active: false },
            { ssid: "Net-2", secured: true, bars: 3, frequency: 2437, active: false }
        ]
        hosts: [
            { name: "PC-1", detail: "Apollo", pill: { text: "Prêt", accent: true } }
        ]
        installUrl: "https://example.invalid/"
        installQr: ["101", "010", "101"]
        library.rows: [
            { key: "accent", label: "Couleur", options: ["Orange", "Blanc"], index: 0, group: "prefs", section: "Préférences" }
        ]
        onHomeReturn: shown = false
    }
    SignalSpy { id: pairCancelSpy; target: flow; signalName: "pairCancelled" }
    SignalSpy { id: finishedSpy; target: flow; signalName: "finished" }

    SetupPair {
        id: pair
        width: 1280; height: 800
        y: 900
        mode: "companion"
        hostName: "PC-Test"
    }
    SignalSpy { id: continuedSpy; target: pair; signalName: "continued" }

    SetupLibrary {
        id: lib43
        width: 1024; height: 800
        y: 1800
        covers: [Qt.resolvedUrl("file:///nonexistent_cover_fix_setup.png")]
        rows: [
            { key: "accent", label: "Couleur d’accent", options: ["Orange", "Blanc"], index: 0,
              swatches: Theme.accentChoices, group: "prefs", section: "Préférences" },
            { key: "sounds", label: "Sons de l’interface", toggle: true, options: ["Coupés", "Activés"], index: 1, group: "prefs" }
        ]
    }

    SetupLibrary {
        id: lib1610
        width: 1280; height: 800
        y: 2700
        rows: [
            { key: "accent", label: "Couleur d’accent", options: ["Orange"], index: 0, group: "prefs", section: "Préférences" }
        ]
    }

    SetupHello {
        id: hello
        width: 1280; height: 800
        y: 3600
        running: true
    }

    SetupFinish {
        id: fin
        width: 1280; height: 800
        y: 4500
    }

    TestCase {
        name: "Setup"
        when: windowShown

        function findAll(item, pred, out) {
            out = out || []
            if (!item) return out
            if (pred(item)) out.push(item)
            var kids = item.children || []
            for (var i = 0; i < kids.length; i++) findAll(kids[i], pred, out)
            return out
        }
        function find(item, pred) {
            var list = findAll(item, pred)
            return list.length > 0 ? list[0] : null
        }
        function findAnims(item) {
            var res = []
            function walk(obj) {
                if (!obj) return
                var r = obj.resources || []
                for (var i = 0; i < r.length; i++) res.push(r[i])
                var kids = obj.children || []
                for (var j = 0; j < kids.length; j++) walk(kids[j])
            }
            walk(item)
            return res
        }

        function init() {
            Sounds.enabled = false
            Theme.scale = 1
            flow.shown = true
            flow.firstStep = "hello"
            flow.go("hello")
            wait(20)
        }

        // VIS-D-1 / LOG-09 #1 / GPT-12 D-001 / GPT-12 D-003 / GPT-12 D-009
        function test_finishLocksInputAndReopensWithContent() {
            flow.go("library")
            wait(50)
            flow.forceActiveFocus()
            flow.focusStep()
            wait(20)

            // D-003 : Start maintenu dans Bibliothèque, puis B vers PC, puis Start relâché ne finit pas.
            keyPress(Qt.Key_Hangup)
            verify(flow.library.pressing)
            keyClick(Qt.Key_Escape)
            compare(flow.step, "accounts")
            verify(!flow.library.pressing)
            keyRelease(Qt.Key_Hangup)
            verify(!flow.finishing)

            // VIS-D-1 : pendant la fin, B / Start ne doivent plus changer l'étape.
            flow.go("library")
            wait(30)
            finishedSpy.clear()
            flow.finish()
            verify(flow.finishing)
            keyClick(Qt.Key_Escape)
            compare(flow.step, "library")
            keyClick(Qt.Key_Hangup)
            compare(flow.step, "library")

            // D-009 : le contenu sortant déclenche un flou pendant `leaving`.
            var contentItem = find(flow, function(c) { return c.blurPx !== undefined })
            verify(contentItem !== null, "content doit exposer blurPx pour le flou de sortie")
            tryCompare(contentItem, "blurPx", Theme.finBlur, Theme.finLeave + Theme.finFade + 400)

            // D-001 : une fois refermé puis rouvert, content revient à opacité 1 et échelle 1.
            tryCompare(flow, "shown", false, 5000)
            tryCompare(flow, "visible", false, 1500)
            // Revue croisée : la fin de la séquence émet bien finished() (l'accueil reprend la manette).
            tryCompare(finishedSpy, "count", 1, 2000)
            flow.firstStep = "pc"
            flow.go("pc")
            flow.shown = true
            wait(50)
            compare(contentItem.opacity, 1)
            compare(contentItem.scale, 1)
            compare(contentItem.blurPx, 0)
        }

        // LOG-09 #2 : B sur pair quand done=true ne doit pas annuler ; Return sur install ne recule pas.
        function test_pairDoneBlocksBackAndInstallIgnoresReturn() {
            pairCancelSpy.clear()
            flow.go("pair")
            flow.pair.done = true
            wait(20)
            flow.forceActiveFocus()
            flow.focusStep()
            keyClick(Qt.Key_Escape)
            compare(flow.step, "pair")
            compare(pairCancelSpy.count, 0)

            flow.pair.done = false
            flow.go("install")
            wait(20)
            flow.forceActiveFocus()
            flow.focusStep()
            keyClick(Qt.Key_Return)
            compare(flow.step, "install")
        }

        // GPT-12 D-002 : listes Wi-Fi et PC bornées au-dessus de la légende et défilantes.
        function test_longWifiAndPcListsScroll() {
            var nets = []
            for (var i = 0; i < 12; i++)
                nets.push({ ssid: "Wifi-" + i, secured: true, bars: 3, frequency: 5180, active: false })
            flow.networks = nets
            flow.go("wifi")
            wait(30)
            var lists = findAll(flow, function(c) { return c.rows !== undefined && c.revealCurrent !== undefined })
            var wifiList = lists.find(function(l) { return l.rows.length === 13 })
            verify(wifiList !== undefined)
            verify(wifiList.height < wifiList.contentHeight,
                   "wifiList.height (" + wifiList.height + ") doit être < contentHeight (" + wifiList.contentHeight + ")")
            flow.forceActiveFocus()
            flow.focusStep()
            for (var k = 0; k < 12; k++) keyClick(Qt.Key_Down)
            compare(wifiList.current, 12)
            wait(Theme.sheetFocusMove + 80)
            verify(wifiList.scroll > 0)
            verify(wifiList.rowY(12) + wifiList.rowHeight(12) - wifiList.scroll <= wifiList.height + 1)

            var hosts = []
            for (var j = 0; j < 8; j++)
                hosts.push({ name: "PC-" + j, detail: "Apollo", pill: { text: "Prêt", accent: true } })
            flow.hosts = hosts
            flow.go("pc")
            wait(30)
            var pcList = lists.find(function(l) { return l.rows.length >= 9 })
            verify(pcList !== undefined)
            verify(pcList.height < pcList.contentHeight)
            flow.forceActiveFocus()
            flow.focusStep()
            for (var m = 0; m < pcList.rows.length - 1; m++) keyClick(Qt.Key_Down)
            wait(Theme.sheetFocusMove + 80)
            verify(pcList.scroll > 0)
            verify(pcList.rowY(pcList.current) + pcList.rowHeight(pcList.current) - pcList.scroll <= pcList.height + 1)
        }

        // GPT-12 D-006 : scan Wi-Fi vide et terminé ne reste pas « Recherche des réseaux… » avec roue.
        function test_wifiEmptyAfterScanDoesNotSpin() {
            flow.networks = []
            flow.wifiScanning = false
            flow.go("wifi")
            wait(30)
            var lists = findAll(flow, function(c) { return c.rows !== undefined && c.revealCurrent !== undefined })
            var wifiList = lists.find(function(l) { return l.rows.some(function(r) { return r.key === "other" }) })
            verify(wifiList !== undefined)
            var noneRow = wifiList.rows.find(function(r) { return r.key === "none" })
            compare(noneRow, undefined)
            compare(wifiList.rows.some(function(r) { return r.sectionBusy === true }), false)
        }

        // VIS-D-4 / GPT-12 D-007 / GPT-12 I-001
        function test_libraryLayout43AndErrorTile() {
            var lists1610 = findAll(lib1610, function(c) { return c.rows !== undefined && c.revealCurrent !== undefined })
            var prefs1610 = lists1610[0]
            var btn1610 = find(lib1610, function(c) { return c.glyph === "≡" })
            compare(prefs1610.x, Theme.libPrefsLeft)
            compare(prefs1610.width, Theme.libPrefsWidth)
            compare(btn1610.x + btn1610.width, Theme.libPrefsLeft + Theme.libPrefsWidth)

            var lists43 = findAll(lib43, function(c) { return c.rows !== undefined && c.revealCurrent !== undefined })
            var prefs43 = lists43[0]
            var btn43 = find(lib43, function(c) { return c.glyph === "≡" })
            verify(prefs43.x + prefs43.width <= lib43.width, "prefs déborde en 4:3")
            verify(btn43.x + btn43.width <= lib43.width, "Commencer déborde en 4:3")
            var imgs43 = findAll(lib43, function(c) { return c.parent && c.parent.art !== undefined && c.asynchronous !== undefined })
            verify(imgs43.length === Theme.libTiles)
            var gridContainer = imgs43[0].parent.parent
            var lastColRight = gridContainer.x + imgs43[Theme.libColumns - 1].parent.x + imgs43[Theme.libColumns - 1].parent.width
            verify(prefs43.x > lastColRight, "prefs chevauche la grille des jaquettes")

            // D-007 : image en erreur arrête le reflet de chargement.
            tryCompare(imgs43[0], "status", Image.Error, 2000)
            var shine0 = find(imgs43[0].parent, function(c) { return c.shimmers !== undefined })
            verify(shine0 !== null)
            compare(shine0.shimmers, false)
            compare(shine0.visible, false)
            var x0 = shine0.x
            wait(120)
            compare(shine0.x, x0)

            // I-001 : active=false arrête aussi les reflets des plaques vides.
            var shine1 = find(imgs43[1].parent, function(c) { return c.shimmers !== undefined })
            verify(shine1 !== null)
            verify(shine1.shimmers)
            lib43.active = false
            compare(shine1.shimmers, false)
            var x1 = shine1.x
            wait(120)
            compare(shine1.x, x1)
            lib43.active = true
        }

        // GPT-13 D-003 / D-004 / I-001 / LOG-09 #4
        function test_pairCtaWaitAndTitleSwap() {
            pair.reset()
            pair.forceActiveFocus()
            continuedSpy.clear()
            wait(20)

            var ring = find(pair, function(c) { return c.spinning !== undefined && c.stroke !== undefined })
            var cta = find(pair, function(c) { return c.glyph === "A" && c.label === qsTr("Continuer") })
            var swaps = findAll(pair, function(c) { return c.blurPx !== undefined && c.shift !== undefined && c.title !== undefined })
            verify(ring !== null)
            verify(cta !== null)
            compare(swaps.length, 2)
            var askTitle = swaps[0]

            // D-004 : anneau immobile tant que la ligne d'attente est masquée.
            compare(ring.spinning, false)

            // I-001 : au montage, « Associez votre PC » est posé (opacity 1, shift 0).
            compare(askTitle.opacity, 1)
            compare(askTitle.shift, 0)

            // D-003 : appui commencé avant done=true puis relâché après ne doit pas continuer.
            keyPress(Qt.Key_Return)
            pair.done = true
            keyRelease(Qt.Key_Return)
            compare(continuedSpy.count, 0)

            // D-003 : bouton Continuer non cliquable tant qu'il est invisible.
            compare(cta.enabled, false)
            mouseClick(cta)
            compare(continuedSpy.count, 0)

            // D-004 : anneau arrêté quand done=true.
            compare(ring.spinning, false)

            // Attendre que le bouton devienne visible, puis continuer.
            tryVerify(function() { return cta.opacity > 0.1 }, Theme.pairCtaDelay + Theme.pairCtaFade + 200)
            verify(cta.enabled)
            keyClick(Qt.Key_Return)
            compare(continuedSpy.count, 1)

            // I-001 : le titre a glissé vers le haut (-pairSwapShift).
            tryCompare(askTitle, "shift", -Theme.pairSwapShift, Theme.pairSwapMove + 200)

            // LOG-09 #4 : à la 2e entrée (reset), le titre repart bien à shift=0, opacity=1.
            pair.reset()
            compare(askTitle.shift, 0)
            compare(askTitle.opacity, 1)

            // D-002 (côté SetupPair) : une erreur en mode moonlight affiche aussitôt la ligne sans roue.
            pair.mode = "moonlight"
            pair.reset()
            pair.errorText = "PIN refusé"
            verify(ring.parent.opacity > 0 || ring.parent.waiting)
            compare(ring.visible, false)
            compare(ring.spinning, false)
            pair.mode = "companion"
        }

        // GPT-12 D-008 / GPT-13 D-005 : textureSize suit Theme.scale.
        function test_layerTextureSizeFollowsScale() {
            Theme.scale = 2
            wait(10)
            var word = find(hello, function(c) { return c.blurPx !== undefined && c.zoom !== undefined })
            verify(word !== null)
            verify(word.layer.textureSize.width >= word.width * 2)

            var msg = find(fin, function(c) { return c.blurPx !== undefined && c.shift !== undefined })
            verify(msg !== null)
            verify(msg.layer.textureSize.width >= msg.width * 2)

            var img = find(lib1610, function(c) { return c.parent && c.parent.art !== undefined && c.asynchronous !== undefined })
            verify(img !== null)
            verify(img.layer.textureSize.width >= img.width * 2)

            var swap = find(pair, function(c) { return c.blurPx !== undefined && c.shift !== undefined && c.title !== undefined })
            verify(swap !== null)
            verify(swap.layer.textureSize.width >= swap.width * 2)
            Theme.scale = 1
        }
    }
}
