import QtQuick
import QtTest
import "../../../../app/gui/console"

// ConsoleDialog : B pendant le rebond d'un appui maintenu n'exécute rien ; Y seul lance le
// raccourci (ni X, ni Start) ; un appui validé ne laisse pas la ligne écrasée.
Item {
    width: 1280; height: 800

    ConsoleDialog {
        id: dlg
        anchors.fill: parent
        title: "Quitter ?"
        confirmLabel: "Quitter"
        holdToConfirm: true
    }
    ConsoleDialog {
        id: menu
        anchors.fill: parent
        actions: [ { label: "Veille", key: "sleep" }, { label: "Éteindre", key: "off" } ]
        yKey: "sleep"
        property bool start: false
        startDown: function() { return start }
    }
    SignalSpy { id: confirmed; target: dlg; signalName: "confirmed" }
    SignalSpy { id: closed; target: dlg; signalName: "closed" }
    SignalSpy { id: chosen; target: menu; signalName: "chosen" }
    SignalSpy { id: menuClosed; target: menu; signalName: "closed" }

    TestCase {
        name: "ConsoleDialog"
        when: windowShown

        function init() { confirmed.clear(); closed.clear(); chosen.clear(); menuClosed.clear() }

        function test_cancelDuringHoldBounceDoesNotConfirm() {
            dlg.open()
            keyClick(Qt.Key_Down)
            keyPress(Qt.Key_Return)
            tryVerify(function() { return dlg.pressing }, 500)
            wait(Theme.holdDuration + 100)              // plein : le rebond tourne
            keyRelease(Qt.Key_Return)
            keyClick(Qt.Key_Escape)
            compare(dlg.opened, false)
            compare(closed.count, 1)
            wait(Theme.springBouncy.duration + 150)
            compare(confirmed.count, 0)
        }

        function test_heldToTheEndConfirms() {
            dlg.open()
            keyClick(Qt.Key_Down)
            keyPress(Qt.Key_Return)
            wait(Theme.holdDuration + Theme.springBouncy.duration + 300)
            keyRelease(Qt.Key_Return)
            compare(confirmed.count, 1)
            compare(dlg.pressing, false)                // la ligne n'est plus écrasée
            compare(closed.count, 1)
        }

        function test_onlyYTriggersTheShortcut() {
            menu.open()
            keyClick(Qt.Key_Menu)                       // X
            compare(chosen.count, 0)
            compare(menu.opened, true)
            menu.start = true
            keyClick(Qt.Key_Hangup)                     // Start : la même touche Qt que Y
            compare(chosen.count, 0)
            compare(menu.opened, true)
            menu.start = false
            keyClick(Qt.Key_Hangup)                     // Y
            compare(chosen.count, 1)
            compare(chosen.signalArguments[0][0], "sleep")
            compare(menu.opened, false)
            compare(menuClosed.count, 1)
        }

        function test_releaseWhenClosedIsIgnored() {
            dlg.close()
            keyRelease(Qt.Key_Return)
            compare(confirmed.count, 0)
        }
    }
}
