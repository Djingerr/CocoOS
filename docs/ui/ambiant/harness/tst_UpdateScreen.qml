import QtQuick
import QtTest
import "../../../../app/gui/console"

// UpdateScreen : l'avancement ne recrée pas les messages (ils gardent leurs fondus), il en
// change seulement le texte.
Item {
    width: 1280; height: 800

    UpdateScreen {
        id: update
        anchors.fill: parent
        version: "CocoOS 1.2"
        phase: "installing"
    }

    TestCase {
        name: "UpdateScreen"
        when: windowShown

        // Les colonnes de messages (celles qui ont un `sub`), où qu'elles soient dans l'arbre.
        function columns(item, found) {
            for (var i = 0; i < item.children.length; i++) {
                var c = item.children[i]
                if (c.sub !== undefined) found.push(c)
                columns(c, found)
            }
            return found
        }

        function test_progressKeepsTheDelegates() {
            var before = columns(update, [])
            compare(before.length, 3)
            update.progress = 0.1
            compare(before[0].sub, "Installation · 10 %")
            update.progress = 0.42
            compare(before[0].sub, "Installation · 42 %")
            compare(before[0].title, "Mise à jour vers CocoOS 1.2")
            var after = columns(update, [])
            compare(after.length, 3)
            for (var i = 0; i < 3; i++)
                verify(after[i] === before[i], "les messages ont été recréés")
        }
    }
}
