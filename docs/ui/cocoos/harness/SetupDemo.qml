import QtQuick
import "../../../../app/gui/console"
import "../../../../app/gui/console/setup"
import SystemStatus 1.0

// Première configuration (phase 8) sans backend, sur les données des maquettes.
//
//   ./shot.sh /tmp/s.png view=SetupDemo step=wifi delay=1500
//   ./filmstrip.sh /tmp/p.png 10000 view=SetupDemo step=pair paired=5200
//
// step : hello | language | wifi | pc | install | pair | speed | accounts | library ; paired=ms (le PC accepte le code à tant),
// companion=1 (le code à 6 chiffres à saisir), finish=ms (« Commencer » à tant : MotionSetupFin),
// covers=n (jaquettes déjà là, 11 par défaut). Au clavier comme à la manette.
Item {
    id: demo
    property var args: ({})
    width: 1280; height: 800

    Rectangle { anchors.fill: parent; color: "black" }

    readonly property var art: ["mc", "hk", "fh", "ce", "sv", "er", "ha", "zl", "p2"]

    SetupFlow {
        id: setup
        anchors.fill: parent
        z: 1
        shown: true
        padReady: true
        languages: [ { label: "Français" }, { label: "English" } ]
        regionText: "Région France · clavier AZERTY · format 24 h"
        networks: [
            { ssid: "Livebox-7A3C", secured: true, bars: 4, frequency: 5180, active: false },
            { ssid: "Livebox-7A3C_2.4G", secured: true, bars: 4, frequency: 2437, active: false },
            { ssid: "Bbox-41F2", secured: true, bars: 2, frequency: 2412, active: false },
            { ssid: "FreeWifi_secure", secured: true, bars: 1, frequency: 2462, active: false } ]
        wifiScanning: true
        lanName: "LIVEBOX-7A3C"
        hostScanning: true
        hosts: [ { name: "PC-Salon", detail: "Apollo · HostCompanion · Playnite · 192.168.1.20", pill: { text: "Prêt", accent: true } },
                 { name: "PC-Bureau", detail: "Apollo seulement · installez HostCompanion pour la bibliothèque", pill: { text: "Sans jaquettes" } } ]
        installUrl: "https://github.com/Djingerr/HostCompanion/releases"
        installQr: SystemStatus.qrRows(installUrl)
        libraryText: "214 jeux trouvés dans Playnite sur PC-Salon. Réglez quelques préférences pendant le chargement."
        library.covers: {
            var n = Number(demo.args.covers || 11), list = []
            for (var i = 0; i < n; i++) list.push(Qt.resolvedUrl("art/" + demo.art[i % demo.art.length] + "-cover.png"))
            return list
        }
        library.done: 132
        library.total: 214
        library.rows: [
            { key: "appearance", label: "Apparence", options: ["Sombre", "Clair"], index: 0, group: "prefs", section: "Préférences" },
            { key: "accent", label: "Couleur d’accent", options: ["Orange", "Blanc", "Bleu", "Vert", "Rose"], index: 0,
              swatches: Theme.accentChoices, group: "prefs" },
            { key: "buttons", label: "Boutons à l’écran", sub: "Manette reconnue : PlayStation",
              options: ["Auto", "Xbox", "PlayStation", "Nintendo"], index: 0, group: "prefs" },
            { key: "sounds", label: "Sons de l’interface", toggle: true, options: ["Coupés", "Activés"], index: 1, group: "prefs" },
            { key: "uninstalled", label: "Jeux non installés", sub: "Les afficher dans la bibliothèque", toggle: true,
              options: ["Masqués", "Affichés"], index: 0, group: "prefs" },
            { key: "sleep", label: "Mise en veille", options: ["Après 5 min"], index: 0, group: "prefs" },
            { key: "mic:send", label: "Micro de la console", toggle: true, options: ["Désactivé", "Activé"], index: 1,
              group: "mic", section: "Micro", height: Theme.micRowTwoLine, sub: "PC-Salon l'entend : chat vocal, jeux, appels" },
            { key: "images", label: "Plus belles images", action: true, group: "images", section: "Images des jeux",
              sub: "Facultatif · une clé gratuite SteamGridDB, depuis le téléphone" } ]
        speedRows: [
            { key: "quality", label: "Qualité d'image", sub: "Latence 8 ms · débit 85 Mb/s · conseillé : Qualité", height: Theme.micRowTwoLine,
              options: ["Équilibré", "Qualité", "Compétitif", "Éco"], index: 1, group: "speed", section: "Connexion" },
            { key: "continue", label: "Continuer", action: true, group: "next" } ]
        accountRows: [
            { key: "lib:1", label: "Steam", sub: "Connecté", check: true, chevron: false, group: "libs", section: "Magasins sur PC-Salon" },
            { key: "lib:2", label: "Epic Games", sub: "Non connecté · A : se connecter sur PC-Salon", action: true, chevron: false, group: "libs" },
            { key: "lib:3", label: "GOG", sub: "Connexion ouverte sur l'écran de PC-Salon", action: true, chevron: false, group: "libs" },
            { key: "lib:4", label: "Ubisoft Connect", sub: "Jeux lus sur le PC, sans compte", chevron: false, group: "libs" },
            { key: "continue", label: "Continuer", action: true, group: "next" } ]
        pair.hostName: "PC-Salon"
        pair.code: demo.args.companion === "1" ? "" : "4827"
        pair.mode: demo.args.companion === "1" ? "companion" : "moonlight"
        onHostChosen: go("pair")
        onNetworkChosen: go("pc")
        pair.onSubmitted: function(code) { pair.done = true }
        onHomeReturn: { home.opacity = 1; shown = false }
        Component.onCompleted: if (demo.args.step) go(demo.args.step)
    }
    // (l'accueil qui revient à la fin)
    Image {
        id: home
        anchors.fill: parent
        source: Qt.resolvedUrl("../reference/png/AccueilCarrousel.png")
        opacity: 0
        Behavior on opacity { NumberAnimation { duration: 1400 } }
    }
    Timer { running: demo.args.paired !== undefined; interval: Number(demo.args.paired || 0); onTriggered: setup.pair.done = true }
    Timer { running: demo.args.finish !== undefined; interval: Number(demo.args.finish || 0); onTriggered: setup.finish() }

    Component.onCompleted: Sounds.enabled = false
}
