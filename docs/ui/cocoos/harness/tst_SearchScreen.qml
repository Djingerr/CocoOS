import QtQuick
import QtTest
import "../../../../app/gui/console"

// Recherche (SearchScreen) et clavier compact (KeyboardPanel) : l'Entrée d'un vrai clavier qui
// valide la saisie n'ouvre pas le premier jeu en se relâchant ; le globe est collé à droite et ↓
// y mène vers les touches de droite .
//
//   QML_XHR_ALLOW_FILE_READ=1 QT_QPA_PLATFORM=offscreen qmltestrunner-qt6 -import ../../ambiant/harness/stubs -input tst_SearchScreen.qml
Item {
    width: 1280; height: 800

    SearchScreen {
        id: search
        anchors.fill: parent
        games: [ { name: "Hollow Knight", developers: ["Team Cherry"], genres: [], cover: "", background: "" },
                 { name: "Horizon Zero Dawn", developers: ["Guerrilla"], genres: [], cover: "", background: "" } ]
        recent: ["celeste"]
    }
    SignalSpy { id: chosen; target: search; signalName: "chosen" }

    KeyboardPanel {
        id: wifiKeys
        y: 400
        globe: true
        chips: [".com", ".fr"]
    }

    TestCase {
        name: "SearchScreen"
        when: windowShown

        function init() {
            Sounds.enabled = false
            chosen.clear()
            search.open()
            search.panel.setText("ho")
        }

        // Entrée (touche à texte) : valide la saisie, donc donne la main aux résultats. Son relâché
        // ne choisit rien ; une nouvelle Entrée complète, elle, ouvre le jeu.
        function test_enterOfARealKeyboardDoesNotOpenTheFirstGame() {
            keyClick(Qt.Key_Return)
            compare(search.zone, "results")
            compare(chosen.count, 0)
            keyClick(Qt.Key_Return)
            compare(chosen.count, 1)
            compare(chosen.signalArguments[0][0], 0)
        }

        // Un appui sur un autre contrôle puis un relâché dans les résultats : rien non plus.
        function test_releaseWithoutPressDoesNothing() {
            search.toResults()
            keyRelease(Qt.Key_Return)
            compare(chosen.count, 0)
        }

        // La touche en focus grandit : la barre d'espace, pas plus que les autres (en pixels).
        function test_wideKeyDoesNotSpillOverItsNeighbours() {
            var find = function(item) {
                if (item.objectName === "spot") return item
                for (var i = 0; i < item.children.length; i++) {
                    var found = find(item.children[i])
                    if (found) return found
                }
                return null
            }
            var spot = find(wifiKeys)
            wifiKeys.forceActiveFocus()
            var bottom = wifiKeys.keys.length - 1
            for (var row = 0; row <= bottom; row++)
                for (var col = 0; col < wifiKeys.keys[row].length; col++) {
                    wifiKeys.row = row; wifiKeys.col = col
                    wait(Theme.kbSpotMove.duration + 20)
                    var grown = spot.width * (spot.xZoom - 1)
                    verify(grown <= 8, "rangée " + row + " colonne " + col + " : +" + grown + " px")
                }
        }

        // Le globe est à droite de la rangée : ↓ en part vers la touche voisine de droite.
        function test_globeIsOnTheRightForNavigation() {
            var last = wifiKeys.keys[0].length - 1
            compare(wifiKeys.keys[0][last].cmd, "globe")
            compare(wifiKeys.keyX(0, last) + wifiKeys.keyWidth(wifiKeys.keys[0][last]), Theme.kbWidth - 2 * Theme.kbPad)
            wifiKeys.row = 0; wifiKeys.col = last
            wifiKeys.moveRow(1)
            compare(wifiKeys.row, 1)
            verify(wifiKeys.col >= wifiKeys.keys[1].length - 2)     // « p » ou « m », pas « a »
        }
    }
}
