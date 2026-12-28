import QtQuick
import InputStatus 1.0
import CompanionClient 1.0
import WifiSetup 1.0
import SystemStatus 1.0
import SystemProperties 1.0
import "../../../../app/gui/console"

// Le VRAI ConsoleHome (logique et overlays compris), branché sur de faux modules
// Moonlight (stubs/) : un PC en ligne et appairé, les jeux de démo. Sert à voir
// l'accueil tel que l'application l'assemble, sans PC hôte.
//
//   qml-qt6 -I stubs Harness.qml -- view=ConsoleHomeDemo
//   ./shot.sh /tmp/a.png view=ConsoleHomeDemo delay=2500
//
// Arguments du harnais :
//   do     actions jouées à `at` ms, séparées par des virgules et espacées de
//          150 ms : left, right, down, up, a, hold / release (A tenu / lâché), pin (bouton X), home (bouton Home), sleep,
//          wifi (liste des réseaux), net:<réseau> (le choisir), hosts (« Jouer depuis »), launch (bouton A),
//          details (bas sur l'étagère : la fiche du jeu ; Elden Ring en a une de démo),
//          rb / lb (catégorie suivante / précédente : Favoris, Récents, Apps…),
//          forgot (avec profiles=1 : le code de Léa, puis « Code oublié », PC éteint ; après
//          linked, PC allumé : son code à 6 chiffres), badcode (ce code refusé),
//          manage (sur la fiche : le menu « Gérer le jeu »),
//          art:cover / art:bg (sur la fiche : le choix de la jaquette ou du fond)
//          reconnect (Steam à reconnecter), hostupdate (mise à jour du PC), tooold:<host|console> (versions incompatibles), report (rapport de dépannage), relay (relais d'alimentation réglé et éprouvé), poweroff (« Éteindre la console »), settings:<page> (pc, screen…)
//   at     instant de `do`, en ms (300 par défaut)
//   profiles=1  trois profils (Marco, Léa avec photo, Sam), pour le bouton de profil et « Qui joue ? »
//   noart  noms de jeux (séparés par des virgules) privés de jaquette
//   badart noms de jeux dont la jaquette ne se charge pas (fichier absent)
//   offline=1  le PC est hors ligne (la console tente de le réveiller)
//   nogames=1  aucun jeu : l'écran de recherche
//   running    nom du jeu en cours sur le PC (sa vignette porte aussi le rôle `running` : Reprendre / Quitter)
//   logos=1    un logo pour Elden Ring (art/logo-elden.png), comme le Companion en sert
//   setup=1    premier démarrage (bienvenue)
//   light=1    thème clair (réglage « Apparence »)
//   lite=1     graphismes allégés (COCOOS_LITE) ; arm=1 : un processeur ARM (leur réglage est montré)
//   nowifi=1   aucun réseau Wi-Fi listé (Réglages › Wi-Fi : « Aucun réseau trouvé »)
//   nonet=1    la console n'est pas en ligne (premier démarrage : le choix du réseau)
//   do=dlerror:<CODE>  (avec download=1) Celeste : CANCELLED avec cette erreur (le toast) ;
//          do=uninstallfail:<CODE> : refus d'une désinstallation d'Elden Ring ;
//          do=dl:<pourcentage> : Celeste en est là (7,4 Go en tout)
//   download=1 deux jeux du PC pas encore installés en fin d'étagère, l'un en téléchargement (42 %)
//   boot=0     sans l'animation de démarrage (~8 s) : l'accueil est prêt aussitôt
//   idle=<état> avec do=sleep : la veille sur les données de démo (game, gameDownload, download, rest)
//   lang=en    (shot.sh, film.sh) l'interface en anglais
Item {
    id: demo
    property var args: ({})
    Component.onCompleted: if (args.boot === "0")
        Qt.callLater(function() { demo.find(home.Window.window.contentItem, "systemReady").finishNow() })

    // ConsoleHome empile ses écrans de stream sur le `stackView` de main.qml.
    QtObject {
        id: stackView
        function push(item) { console.info("[demo] stackView.push(" + item + ")") }
    }

    ConsoleHome {
        id: home
        anchors.fill: parent
        focus: true
        Component.onCompleted: {
            if (demo.args.profiles === "1") {
                ensureProfiles()
                var first = profileList[0].id
                renameProfile(first, "Marco")
                addProfile("Léa")
                setProfilePhoto(activeProfileInfo.id, Qt.resolvedUrl("art/hollow.jpg").toString())
                addProfile("Sam")
                switchProfile(first)
            }
            setupDone = demo.args.setup !== "1"
            if (demo.args.light === "1") appearance = "light"
            if (demo.args.lite === "1") SystemStatus.environment = { COCOOS_LITE: "1" }
            if (demo.args.arm === "1") SystemProperties.friendlyNativeArchName = "ARM64"
            if (demo.args.nonet === "1") WifiSetup.online = false
            if (demo.args.nowifi === "1") { WifiSetup.currentNetwork = ""; WifiSetup.networks = [] }
            if (demo.args.pads === "1")     // deux manettes branchées (ReglagesManettes)
                InputStatus.controllers = [ { name: "Manette intégrée", family: "xbox", battery: -1 },
                                            { name: "Xbox Wireless Controller", family: "xbox", battery: 2 } ]
            if (demo.args.logos === "1") {
                CompanionClient.logos = { "game-1": Qt.resolvedUrl("art/logo-elden.png").toString() }
                CompanionClient.libraryChanged()
            }
            if (demo.args.download === "1") {
                CompanionClient.extraGames = [
                    { id: "dl-1", name: "Celeste", isInstalled: false, downloadable: true,
                      cover: Qt.resolvedUrl("art/hollow.jpg").toString() },
                    { id: "dl-2", name: "Stardew Valley", isInstalled: false, downloadable: true,
                      cover: Qt.resolvedUrl("art/sot.jpg").toString() }
                ]
                CompanionClient.libraryChanged()
                CompanionClient.downloadStateChanged("dl-1", "DOWNLOADING", 3.1e9, 7.4e9, "")
            }
        }
    }

    // Premier élément, sous `from`, qui porte la propriété `property`.
    function find(from, property) {
        for (var i = 0; i < from.children.length; i++) {
            var c = from.children[i]
            if (c[property] !== undefined) return c
            var deeper = find(c, property)
            if (deeper) return deeper
        }
        return null
    }

    Connections {
        target: home
        function onAppModelChanged() {
            var noArt = (demo.args.noart || "").split(",")
            for (var i = 0; home.appModel && i < home.appModel.count; i++)
                if (noArt.indexOf(home.appModel.get(i).name) >= 0)
                    home.appModel.setProperty(i, "boxart", "")
            var badArt = (demo.args.badart || "").split(",")
            for (var b = 0; home.appModel && b < home.appModel.count; b++)
                if (badArt.indexOf(home.appModel.get(b).name) >= 0)
                    home.appModel.setProperty(b, "boxart", Qt.resolvedUrl("art/absente.jpg").toString())
            if (home.appModel && demo.args.nogames === "1")
                home.appModel.clear()
            if (home.appModel && demo.args.running)
                home.appModel.runningName = demo.args.running
            if (home.appModel && demo.args.running)
                for (var j = 0; j < home.appModel.count; j++)
                    if (home.appModel.get(j).name === demo.args.running) home.appModel.setProperty(j, "running", true)
        }
        function onComputerModelChanged() {
            if (demo.args.offline === "1")
                home.computerModel.setProperty(0, "online", false)
        }
    }

    property var script: (args["do"] || "").split(",").filter(function(a) { return a !== "" })
    Timer {
        interval: Number(demo.args.at || 300)
        running: demo.script.length > 0
        onTriggered: scriptStep.start()
    }
    Timer {
        id: scriptStep
        interval: 150
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            if (demo.script.length === 0) { stop(); return }
            var action = demo.script.shift()
            var screen = demo.find(home, "ready")
            if (action === "right") screen.currentIndex++
            else if (action === "micro-preview") home.settingAction("mic:preview")
            else if (action === "mute") CompanionClient.mic.toggleMuted()
            else if (action === "left") screen.currentIndex--
            else if (action === "pin") home.toggleFavorite()
            else if (action === "home") InputStatus.homePressed()
            else if (action === "sleep") {
                if (demo.args.idle) {
                    SystemStatus.environment = Object.assign({ COCOOS_IDLE_MOCK: "1", COCOOS_IDLE_STATE: demo.args.idle }, SystemStatus.environment)
                    home.useIdleMock()
                }
                demo.find(home.Window.window.contentItem, "asleep").sleep()
            }
            else if (action === "launch") screen.launchRequested(screen.currentIndex)
            else if (action === "details") screen.detailsRequested()
            else if (action === "rb") home.switchCollection(1)
            else if (action === "lb") home.switchCollection(-1)
            else if (action === "manage") demo.find(home, "manageable").manageRequested()
            else if (action.indexOf("art:") === 0) { var gp = demo.find(home, "manageable"); home.openArtPicker(gp.info, action.slice(4)) }
            else if (action === "wifi") home.openWifi()
            else if (action === "hosts") home.openHostPicker()
            else if (action === "who") home.openWhoPlays()
            else if (action === "code") home.newProfileNamed("Zoé")   // le code d'un nouveau profil (PinPad)
            else if (action === "linked") CompanionClient.eventsConnected = CompanionClient.paired = true
            else if (action === "badcode") CompanionClient.pairingFailed("PAIR_CODE_INVALID", 0)
            else if (action === "forgot") {
                CompanionClient.paired = true
                var lea = home.profileList[1].id
                home.setProfilePin(lea, "1234")
                home.requestProfile(lea)
                home.forgotPin()
            }
            else if (action === "steam") home.pickSteamAccount(home.activeProfileInfo.id)   // le menu des comptes Steam
            else if (action === "steamstep") home.enterSteamStep()   // configuration : « Votre compte Steam » (avec setup=1)
            else if (action === "steamkey") home.openSteamKeyPrompt()   // le code QR de la clé d'API Steam
            else if (action.indexOf("setupgo:") === 0) demo.find(home, "firstStep").go(action.slice(8))   // configuration : aller à une étape (setup=1)
            else if (action === "pairdone") demo.find(home, "firstStep").pair.done = true   // l'écran du code : « … est associé »
            else if (action === "micon") { CompanionClient.mic.supported = true; CompanionClient.mic.sending = true }
            else if (action.indexOf("dl:") === 0) CompanionClient.downloadStateChanged("dl-1", "DOWNLOADING", Number(action.slice(3)) * 7.4e7, 7.4e9, "")
            else if (action.indexOf("dlerror:") === 0) CompanionClient.downloadStateChanged("dl-1", "CANCELLED", 0, 0, action.slice(8))
            else if (action.indexOf("uninstallfail:") === 0) CompanionClient.uninstallFailed("game-1", action.slice(14))
            else if (action === "relay") home.saveRelay({ address: "dietpi", machine: "PC", host: home.activeHostName, proven: true })
            else if (action === "reconnect") CompanionClient.reconnect = ["Steam"]   // Steam déconnecté sur le PC
            else if (action === "hostupdate") CompanionClient.hostUpdate = { current: "0.2.0", available: "0.3.0", notes: "Lancement des jeux plus rapide.", automatic: true, state: "available" }
            else if (action.indexOf("tooold:") === 0) { CompanionClient.paired = true; CompanionClient.hostVersion = "0.1.0"; CompanionClient.tooOld = action.slice(7) }
            else if (action === "report") { home.openReport(); CompanionClient.reportReady("/tmp/rapport.txt") }   // (après settings:general)
            else if (action === "poweroff") home.powerAction("poweroff")   // (avec relay : le PC aussi ?)
            else if (action.indexOf("settings:") === 0) home.openSettings(action.slice(9))
            else if (action === "options") screen.options.open()
            else if (action === "tab") screen.options.switchTab(1)
            else if (action.indexOf("settings:") === 0) home.openSettings(action.slice(9))   // Réglages, sur cette rubrique
            else if (action === "content") demo.find(home, "contentFocused").focusContent(true)
            else if (action.indexOf("net:") === 0) home.chooseNetwork(action.slice(4))
            else if (action === "hold" || action === "release") {      // A tenu / lâché (appui maintenu)
                var held = home.Window.activeFocusItem
                while (held && held.pressing === undefined) held = held.parent
                if (held) held.pressing = action === "hold"
            }
            else if (action === "down" || action === "up" || action === "a") {
                var target = home.Window.activeFocusItem
                while (target && target.step === undefined) target = target.parent
                if (target && action !== "a") target.step(action === "down" ? 1 : -1)
                else if (target) target.activate()
            }
        }
    }
}
