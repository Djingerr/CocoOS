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

            verify(menu.releaseHold() === false)
            verify(!menu.holding)
            menu.hold = 0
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
    }
}
