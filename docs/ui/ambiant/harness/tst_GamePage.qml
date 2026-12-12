import QtQuick
import QtTest
import "../../../../app/gui/console"

// GamePage : A valide au relâché d'un appui fait sur la fiche (pas sur un simple relâché), les
// boutons s'écrasent tant que A est tenu, et le focus ne reste pas sur un bouton disparu.
Item {
    width: 1280; height: 800

    GamePage { id: page; manageable: true; description: "Une description." }
    SignalSpy { id: played; target: page; signalName: "playRequested" }
    SignalSpy { id: managed; target: page; signalName: "manageRequested" }

    TestCase {
        name: "GamePage"
        when: windowShown

        function init() {
            played.clear(); managed.clear()
            page.manageable = true
            page.uninstalling = false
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

        function test_manageButtonWentAway() {
            page.step(1)                                // pas de défilement : sur « Gérer le jeu »
            compare(page.onButton, true)
            page.manageable = false
            compare(page.onButton, false)
            keyClick(Qt.Key_Return)
            compare(played.count, 1)
            compare(managed.count, 0)
        }

        function test_manageOnButton() {
            page.step(1)
            compare(page.onButton, true)
            keyClick(Qt.Key_Return)
            compare(managed.count, 1)
            compare(played.count, 0)
            page.uninstalling = true                    // « Désinstallation… » : rien à ouvrir
            keyClick(Qt.Key_Return)
            compare(managed.count, 1)
        }
    }
}
