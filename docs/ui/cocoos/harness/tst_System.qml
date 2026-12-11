import QtQuick
import QtTest
import "../../../../app/gui/console"

// Écrans système (audit de nuit, lot FIX-IDLE-2) : recharge (niveau borné, second branchement),
// extinction et salon sous « Réduire les animations ».
Item {
    width: 1280; height: 800

    ChargingScreen { id: charge; anchors.fill: parent }
    ShutdownScreen { id: shutdown; anchors.fill: parent; origin: Qt.rect(520, 230, 240, 340) }
    SignalSpy { id: shutdownDone; target: shutdown; signalName: "finished" }

    TestCase {
        name: "System"
        when: windowShown

        function cleanup() {
            Theme.reducedMotion = false
            charge.shown = false
            charge.fill = 0
        }

        // VIS-D-5 : -1 (batterie absente) et 140 ne sortent pas de 0–100 %.
        function test_chargeLevelIsClamped() {
            charge.level = 140
            charge.plug()
            tryVerify(function() { return charge.fill >= 1 }, 3000)
            compare(charge.fill, 1)
            charge.shown = false
            charge.level = -1
            charge.plug()
            wait(1400)
            compare(charge.fill, 0)
        }

        // VIS-D-5 : rebrancher pendant l'affichage ne ramène pas l'anneau à zéro.
        function test_secondPlugKeepsTheRing() {
            charge.level = 80
            charge.plug()
            tryVerify(function() { return charge.fill > 0.3 }, 3000)
            var before = charge.fill
            charge.plug()
            verify(charge.fill >= before)
        }

        // VIS-D-2 : l'extinction, mêmes étapes mais en fondus de 200 ms (≈ 2 s au lieu de ≈ 6,5 s).
        function test_shutdownReducedMotionIsShort() {
            Theme.reducedMotion = true
            shutdownDone.clear()
            shutdown.start()
            shutdownDone.wait(3500)
            compare(shutdownDone.count, 1)
        }
    }
}
