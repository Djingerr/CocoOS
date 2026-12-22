import QtQuick
import QtTest
import "../../../../app/gui/console"

// CompanionPairing : pendant la vérification (busy), le code envoyé ne bouge plus.
Item {
    width: 1280; height: 800

    CompanionPairing { id: pairing; anchors.fill: parent; shown: true; focus: true }
    SignalSpy { id: cancelled; target: pairing; signalName: "cancelled" }

    TestCase {
        name: "CompanionPairing"
        when: windowShown

        function init() { pairing.reset(); pairing.forceActiveFocus() }

        function test_digitsEditWhenIdle() {
            keyClick(Qt.Key_Up)
            keyClick(Qt.Key_Right)
            compare(pairing.code, "100000")
            compare(pairing.active, 1)
        }

        function test_inputFrozenWhileBusy() {
            keyClick(Qt.Key_Up)
            pairing.busy = true
            keyClick(Qt.Key_Up)
            keyClick(Qt.Key_Down)
            keyClick(Qt.Key_Right)
            keyClick(Qt.Key_5)
            keyClick(Qt.Key_Backspace)
            compare(pairing.code, "100000")
            compare(pairing.active, 0)
        }

        // Le même refus deux fois de suite se redit (secousse, son) : la validation efface le premier.
        function test_sameRefusalTwice() {
            pairing.errorText = "Code incorrect"
            keyClick(Qt.Key_Return)
            verify(pairing.busy)
            compare(pairing.errorText, "")
        }

        // LOG-05 : B quitte la liaison (plus tard), même pendant la vérification.
        function test_bLeaves() {
            pairing.busy = true
            keyClick(Qt.Key_Escape)
            compare(cancelled.count, 1)
            compare(pairing.hints[pairing.hints.length - 1].glyph, "B")
        }
    }
}
