import QtQuick
import QtTest
import "../../../../app/gui/console"

// MessageScreen : la ligne d'état reste dans la colonne du titre, même longue.
Item {
    width: 1280; height: 800

    MessageScreen {
        id: message
        shown: true
        title: "Recherche du PC"
        status: "Impossible de joindre le PC : vérifiez qu'il est allumé, relié au même réseau et que le service Apollo tourne."
    }

    TestCase {
        name: "MessageScreen"
        when: windowShown

        function find(item, text) {
            for (var i = 0; i < item.children.length; i++) {
                var c = item.children[i]
                if (c.text === text) return c
                var r = find(c, text)
                if (r) return r
            }
            return null
        }

        function test_longStatusWraps() {
            var line = find(message, message.status)
            verify(line, "ligne d'état introuvable")
            compare(line.width, Theme.heroWidth)
            verify(line.contentWidth <= Theme.heroWidth, "la ligne d'état déborde de la colonne")
            verify(line.lineCount > 1)
        }
    }
}
