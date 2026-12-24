import QtQuick
import QtTest
import "../../../../app/gui/console"

// L'île de notification de la barre haute : elle s'ouvre sur un événement système, se
// referme seule (ou avec B), une nouvelle notification remplace l'ancienne sans refermer ;
// rien quand les notifications ne sont pas permises (entrée, panneau, lancement, veille).
Item {
    width: Theme.canvasWidth; height: 200

    StatusBar { id: bar; width: parent.width; hostName: "Djinger"; connected: true }
    SignalSpy { id: activations; target: bar; signalName: "activated" }
    Image { id: islandShadow; source: "../../../../app/gui/console/shadows/island.png" }

    TestCase {
        name: "StatusBar"
        when: windowShown

        // État de départ posé sans notification (permise ensuite).
        function init() {
            bar.dismiss()
            tryCompare(bar, "islandOpen", false, 1000)
            bar.notificationsAllowed = false
            bar.connected = true; bar.hostLost = false
            bar.hostName = "Djinger"; bar.hostState = ""
            bar.signalStrength = -1; bar.wifiChangeable = false
            bar.controllerCount = 0; bar.controllerBattery = -1
            bar.batteryPercent = 80; bar.charging = false
            bar.companionMissing = false
            wait(50)
            bar.notificationsAllowed = true
        }

        // L'ombre pré-calculée (make-shadows.py) correspond à l'île de Theme.qml.
        function test_shadowMatchesTheIsland() {
            tryCompare(islandShadow, "status", Image.Ready)
            compare(islandShadow.implicitWidth, 2 * (Theme.islandSize.width + 2 * Theme.islandShadowPad))
            compare(islandShadow.implicitHeight, 2 * (Theme.islandSize.height + 2 * Theme.islandShadowPad))
        }

        function test_opensThenClosesByItself() {
            bar.notify({ icon: "pad", title: "Essai" })
            verify(bar.islandOpen && bar.islandContentShown)
            wait(Theme.islandHold - 300)
            verify(bar.islandOpen)
            tryCompare(bar, "islandOpen", false, 1000)
        }

        function test_replacesWithoutClosing() {
            bar.notify({ icon: "pad", title: "Première" })
            wait(500)
            bar.notify({ icon: "host", title: "Seconde" })
            verify(bar.islandOpen)
            compare(bar.notification.title, "Première")        // le temps que l'ancienne sorte…
            tryCompare(bar, "islandContentShown", true, Theme.islandSwap + 200)
            compare(bar.notification.title, "Seconde")         // …puis la nouvelle
            verify(bar.islandOpen)
        }

        function test_bCloses() {
            bar.notify({ icon: "pad", title: "Essai" })
            verify(bar.dismiss())
            verify(!bar.islandContentShown)
            tryCompare(bar, "islandOpen", false, Theme.islandCloseDelay + 300)
            verify(!bar.dismiss())                              // déjà fermée : B fait autre chose
        }

        function test_systemEvents() {
            bar.controllerCount = 1; bar.controllerFamily = "playstation"
            tryCompare(bar, "islandOpen", true, 200)
            compare(bar.notification.title, "Manette connectée")
            compare(bar.notification.text, "PlayStation")
            bar.dismiss()

            bar.connected = false
            tryVerify(function() { return bar.islandContentShown && bar.notification.title === "Djinger perdu" }, 500)
            bar.connected = true
            tryVerify(function() { return bar.islandContentShown && bar.notification.title === "Djinger retrouvé" }, 500)
            bar.dismiss()

            bar.batteryPercent = 15
            tryVerify(function() { return bar.islandContentShown && bar.notification.title === "Batterie faible" }, 500)
            compare(bar.notification.value, "15 %")
        }

        // Trois alertes d'affilée : la dernière arrivée reste, l'ancienne ne la réécrase pas.
        function test_latestNotificationWinsDuringSwap() {
            bar.notify({ icon: "pad", title: "A" })
            wait(500)
            bar.notify({ icon: "pad", title: "B" })            // le remplacement de A par B commence
            bar.notify({ icon: "host", title: "C" })
            tryCompare(bar, "islandContentShown", true, Theme.islandSwap + 300)
            compare(bar.notification.title, "C")
            wait(Theme.islandSwap + 100)
            compare(bar.notification.title, "C")
        }

        // Le PC répond, son Companion non : dit après le délai de reconnexion, pas avant ;
        // rien si le PC lui-même est hors ligne (« perdu » le dit déjà).
        function test_companionMissing() {
            bar.connected = false
            wait(100)
            bar.dismiss()
            tryCompare(bar, "islandOpen", false, 1000)
            bar.companionMissing = true
            wait(Theme.companionWait + 300)
            verify(!bar.islandOpen, "PC hors ligne : pas de message Companion")
            bar.connected = true
            tryVerify(function() { return bar.islandContentShown
                                   && bar.notification.title === "Informations du PC indisponibles" },
                      Theme.companionWait + 1000)
            bar.dismiss()
            bar.companionMissing = false
            for (const [tooOld, title] of [["host", "Mettez à jour HostCompanion sur le PC"], ["console", "Mettez à jour la console"]]) {
                tryCompare(bar, "islandOpen", false, 1000)
                bar.companionTooOld = tooOld
                bar.companionMissing = true
                tryVerify(function() { return bar.islandContentShown && bar.notification.title === title }, Theme.companionWait + 1000)
                bar.dismiss()
                bar.companionMissing = false
            }
            bar.companionTooOld = ""                            // reconnecté avant le délai : rien
            bar.companionMissing = true
            wait(Theme.companionWait / 2)
            bar.companionMissing = false
            wait(Theme.companionWait / 2 + 300)
            verify(!bar.islandContentShown)
        }

        // « retrouvé » ne parle que du PC dont la perte a été vue.
        function test_foundIsAboutTheLostHost() {
            bar.connected = false
            tryVerify(function() { return bar.islandContentShown && bar.notification.title === "Djinger perdu" }, 500)
            bar.dismiss()
            tryCompare(bar, "islandOpen", false, Theme.islandCloseDelay + 500)
            bar.hostName = "Bureau"                             // un autre PC, lui aussi hors ligne
            wait(100)
            bar.connected = true
            wait(300)
            verify(!bar.islandOpen, "« Bureau retrouvé » sans qu'il ait été perdu")
        }

        // Le Wi-Fi disparaît pendant qu'il est choisi : la sélection se rabat, A n'agit pas dessus.
        function test_selectionFollowsTheIcons() {
            bar.signalStrength = 3; bar.wifiChangeable = true
            bar.selected = "wifi"
            activations.clear()
            bar.signalStrength = -1
            compare(bar.keys.indexOf(bar.selected) >= 0, true)
            compare(bar.selected, "settings")
            bar.activate("wifi")
            compare(activations.count, 0)
        }

        function findTexts(item, prefix, out) {
            if (item.text !== undefined && String(item.text).indexOf(prefix) === 0) out.push(item)
            var kids = item.children || []
            for (var i = 0; i < kids.length; i++) findTexts(kids[i], prefix, out)
            return out
        }

        // Un nom de PC démesuré est élidé, y compris dans « Réveil de … » : la phrase reste lisible.
        function test_longHostNameIsElided() {
            bar.hostName = "Le-PC-de-Jean-Christophe-au-rez-de-chaussee-XYZ"
            bar.hostState = "waking"
            var t = findTexts(bar, "Réveil de", [])
            compare(t.length, 1)
            verify(t[0].text.indexOf("…") > 0 && t[0].text.indexOf("XYZ") < 0)
            verify(t[0].implicitWidth < Theme.hostNameMaxWidth + 120, "texte : " + t[0].implicitWidth)
            var label = findTexts(bar, "Le-PC", [])
            verify(label.length > 0)
            verify(label[0].width <= Theme.hostNameMaxWidth)
        }

        function test_nothingWhenNotAllowed() {
            bar.notificationsAllowed = false
            bar.controllerCount = 2
            bar.connected = false
            wait(200)
            verify(!bar.islandOpen)
            bar.notificationsAllowed = true                     // et pas de rattrapage après coup
            wait(200)
            verify(!bar.islandOpen)
        }
    }
}
