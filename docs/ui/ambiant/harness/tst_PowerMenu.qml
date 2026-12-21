import QtQuick
import QtTest
import "../../../../app/gui/console"

Item {
    width: Theme.canvasWidth
    height: Theme.canvasHeight

    PowerMenu {
        id: menu
        anchors.fill: parent
        actions: ["suspend", "reboot", "poweroff"]
        header: "Batterie 82 % · environ 3 h 10"
        streaming: true                  // la carte complète, avec sa note sur le stream
    }

    SignalSpy { id: chosenSpy; target: menu; signalName: "chosen" }
    SignalSpy { id: closedSpy; target: menu; signalName: "closed" }

    TestCase {
        name: "PowerMenu"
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

        function test_01_ignoreClicksAndKeysBeforeOpen() {
            chosenSpy.clear()
            closedSpy.clear()

            menu.startHold()
            verify(menu.holding)
            verify(!menu.opened)
            wait(50)

            // Clic dans la zone invisible du premier disque (suspend) pendant l'appui long.
            var cx = menu.width / 2 - Theme.powerItem - Theme.powerGap
            var cy = Theme.powerTop + Theme.powerItemsTop + Theme.powerDisc / 2
            mouseClick(menu, cx, cy)
            compare(chosenSpy.count, 0)

            // Appel direct ou touche pendant la phase pastille seule.
            menu.confirm(2)
            compare(chosenSpy.count, 0)
            menu.move(1)
            compare(menu.current, 0)

            // Clic dans la zone de la légende (Annuler / Confirmer) avant ouverture.
            var legend = find(menu, function(i) { return i.hints !== undefined })
            verify(legend !== null)
            mouseClick(legend, legend.width / 2, legend.height / 2)
            compare(chosenSpy.count, 0)
            compare(closedSpy.count, 0)

            tryVerify(function() { return menu.hold > 0 }, 500)
            verify(menu.releaseHold() === false)
            verify(!menu.holding)
            // VIS-D-8 : l'anneau ne retombe pas à 0 d'un coup au relâchement anticipé.
            verify(menu.hold > 0)
            tryCompare(menu, "hold", 0, Theme.powerChipFade + 300)
        }

        function test_02_openAcceptsClickAndIgnoresFadeOutClick() {
            chosenSpy.clear()
            closedSpy.clear()

            menu.open()
            verify(menu.opened)
            wait(Theme.powerSpring + 50)

            // Clic sur la troisième pastille (poweroff) une fois le menu ouvert.
            var cx = menu.width / 2 + Theme.powerItem + Theme.powerGap
            var cy = Theme.powerTop + Theme.powerItemsTop + Theme.powerDisc / 2
            mouseClick(menu, cx, cy)
            compare(chosenSpy.count, 1)
            compare(chosenSpy.signalArguments[0][0], "poweroff")
            verify(!menu.opened)

            // Un second clic immédiat pendant le fondu de sortie ne doit rien déclencher.
            mouseClick(menu, cx, cy)
            compare(chosenSpy.count, 1)
            wait(Theme.powerOut + 50)
        }

        function test_03_noHeaderShiftsItemsAndShrinksCard() {
            chosenSpy.clear()
            closedSpy.clear()

            var savedHeader = menu.header
            menu.header = ""
            try {
                var card = find(menu, function(i) { return i.radius === Theme.powerRadius })
                verify(card !== null)
                var expectedShift = Theme.powerItemsTop - Theme.powerPadTop
                compare(card.height, Theme.powerHeight - expectedShift)
                compare(card.y, Theme.powerTop + Math.round(expectedShift / 2))

                menu.open()
                verify(menu.opened)
                wait(Theme.powerSpring + 50)

                // Clic sur la pastille centrale (reboot) à sa position remontée sans en-tête.
                var cx = menu.width / 2
                var cy = card.y + Theme.powerPadTop + Theme.powerDisc / 2
                mouseClick(menu, cx, cy)
                compare(chosenSpy.count, 1)
                compare(chosenSpy.signalArguments[0][0], "reboot")
                verify(!menu.opened)
                wait(Theme.powerOut + 50)
            } finally {
                menu.header = savedHeader
            }
        }

        function test_04_reducedMotion() {
            var prev = Theme.reducedMotion
            Theme.reducedMotion = true
            try {
                menu.open()
                menu.move(1)
                wait(Theme.reducedSpring.duration + 50)

                var card = find(menu, function(i) { return i.radius === Theme.powerRadius })
                verify(card !== null)
                compare(card.scale, 1)

                var disc = find(card, function(i) { return i.radius === Theme.powerDisc / 2 && Qt.colorEqual(i.color, Theme.ink) })
                verify(disc !== null)
                compare(disc.scale, 1)

                menu.close(false)
                wait(Theme.reducedSpring.duration + 50)
                compare(card.scale, 1)
            } finally {
                Theme.reducedMotion = prev
            }
        }

        // Aucun jeu en cours : la note sur le stream serait fausse, elle part et la carte raccourcit.
        function test_04_noStreamHidesNote() {
            var card = find(menu, function(i) { return i.radius === Theme.powerRadius })
            compare(card.height, Theme.powerHeight)
            menu.streaming = false
            verify(card.height < Theme.powerHeight)
            menu.open()
            wait(Theme.powerSpring + 50)
            var note = find(menu, function(i) { return i.text === "Le stream en cours sera fermé proprement avant l'arrêt." })
            verify(!note.visible)
            menu.streaming = true
            verify(note.visible)
            menu.close(false)
            wait(Theme.powerOut + 50)
        }
    }
}
