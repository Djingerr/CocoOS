import QtQuick
import QtTest
import "../../../../app/gui/console"

// GamePage : A valide au relâché d'un appui fait sur la fiche (pas sur un simple relâché), les
// boutons s'écrasent tant que A est tenu, et le focus ne reste pas sur un bouton disparu.
Item {
    width: 1280; height: 800

    GamePage { id: page; canUninstall: true; description: "Une description." }
    SignalSpy { id: played; target: page; signalName: "playRequested" }
    SignalSpy { id: removed; target: page; signalName: "uninstallRequested" }

    TestCase {
        name: "GamePage"
        when: windowShown

        function init() {
            played.clear(); removed.clear()
            page.canUninstall = true
            page.open()
            page.forceActiveFocus()
        }

        function findText(item, value) {
            if (item.text === value && item.textFormat !== undefined) return item
            for (var i = 0; i < item.children.length; ++i) {
                var found = findText(item.children[i], value)
                if (found) return found
            }
            return null
        }

        function test_titleIsPlainText() {
            var title = '<img src="http://example.invalid/x">'
            page.title = title
            var label = findText(page, title)
            verify(label !== null)
            compare(label.textFormat, Text.PlainText)
            page.title = ""
        }

        function test_releaseWithoutPressDoesNothing() {
            keyRelease(Qt.Key_Return)
            compare(played.count, 0)
        }

        function test_pressThenReleasePlays() {
            keyPress(Qt.Key_Return)
            compare(page.pressing, true)
            keyRelease(Qt.Key_Return)
            compare(page.pressing, false)
            compare(played.count, 1)
        }

        function test_uninstallButtonWentAway() {
            page.step(1)                                // pas de défilement : sur « Désinstaller »
            compare(page.onButton, true)
            page.canUninstall = false
            compare(page.onButton, false)
            keyClick(Qt.Key_Return)
            compare(played.count, 1)
            compare(removed.count, 0)
        }

        function test_uninstallOnButton() {
            page.step(1)
            compare(page.onButton, true)
            keyClick(Qt.Key_Return)
            compare(removed.count, 1)
            compare(played.count, 0)
        }
    }
}
