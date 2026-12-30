import QtQuick
import QtCore
// Nécessaire pour la propriété attachée StackView.onActivated
import QtQuick.Controls

import ComputerModel 1.0
import AppModel 1.0
import ComputerManager 1.0
import StreamingPreferences 1.0
import SystemProperties 1.0
import CompanionClient 1.0
import PhoneUpload 1.0
import SystemStatus 1.0
import InputStatus 1.0
import WifiSetup 1.0

import "idle"
import "settings"
import "setup"
import "Format.js" as Format
import "Library.js" as Library
import "Search.js" as Search
import "StreamProfiles.js" as StreamProfiles
import "Profiles.js" as Profiles
import "BootTimeline.js" as Boot

// Écran d'accueil de la console : la logique. La présentation est ailleurs :
// HomeScreen.qml (fond, barre haute, bloc héros, étagère, panneau d'options) et
// LaunchScreen.qml (lancement d'un jeu).
// Branché sur les vrais modèles Moonlight (ComputerModel + AppModel) :
//  - découverte du host (mDNS, polling lancé par main.qml) ;
//  - appairage automatique style "app TV" (code affiché, accept côté PC) ;
//  - lancement direct si le host est en mode direct-launch (cf. AppView.qml) ;
//  - bouton Jouer = vraie session via StreamSegue.qml ;
//  - bouton Y = options du flux, lues et écrites dans les préférences Moonlight.
FocusScope {
    id: home
    focus: true

    implicitWidth: 1280
    implicitHeight: 720

    // --- Modèles Moonlight ---
    // Liste des hosts connus (mDNS + manuels).
    // IMPORTANT : initialize() remplit le modèle SANS émettre de reset ;
    // il faut donc créer + initialiser AVANT d'assigner la propriété (sinon
    // les vues se lient à un modèle vu comme vide, pour toujours).
    property var computerModel: null

    // Index du host actif (= premier online+paired, fallback 0, -1 si vide).
    // Calculé via l'Instantiator `hostScanner` plus bas.
    property int activeComputerIndex: -1

    // Liste des jeux du host actif. Recréée à chaque changement de host.
    property var appModel: null

    // Représentation "vue" du host actif (lu via l'Instantiator).
    property string activeHostName: ""
    property bool   activeHostOnline: false
    property bool   activeHostPaired: false
    property bool   activeHostStatusUnknown: true
    property bool   activeHostWakeable: false     // adresse MAC connue : réveil à distance possible

    // --- État de l'appairage automatique ---
    property string pairingPin: ""
    property bool   manualPinNeeded: false
    property bool   pairingInFlight: false
    property string pairingError: ""

    // Lancement direct (mode "direct launch" du host) : une seule fois par session.
    property bool directLaunchDone: false

    // Première configuration (setup/SetupFlow) tant que `setupDone` est faux ; ensuite seulement
    // la recherche du PC et les liaisons. `addingHost` : « Ajouter un PC » (ChoixPC) la rouvre sur
    // le choix du PC. `setupHost` : le PC choisi pendant la configuration, appairé ou non.
    property alias setupDone: consoleConfig.setupDone
    property alias preferredHost: consoleConfig.preferredHost   // PC choisi (ChoixPC)
    property alias appearance: consoleConfig.appearance         // dark (défaut) ou light
    property bool addingHost: false
    property string setupHost: ""

    ConsoleConfig { id: consoleConfig; category: "ConsoleUi" }
    component ConsoleConfig: Settings {
        // Le profil de stream par défaut n'est appliqué qu'au premier démarrage
        // console ; ensuite le panneau d'options (bouton Y) fait foi.
        property bool streamProfileInitialized: false
        property bool sounds: true          // réglage « Sons » du panneau d'options
        property bool reduceMotion: false   // « Réduire les animations » (Theme.reducedMotion)
        property string lite: "auto"        // « Graphismes allégés » (Theme.lite) : auto, on, off
        // « Vibrations » : intensité des motifs de la manette (InputStatus.feedback, haptics.json) :
        // 0 coupées, 0,6 légères, 1 fortes. L'ancienne clé booléenne `rumble` est ignorée.
        property real haptics: 0.6
        property string lastGame: ""        // dernier jeu lancé : l'accueil s'ouvre dessus
        property string favorites: "[]"     // jeux épinglés (X), le dernier épinglé en tête (JSON)
        property string recentGames: "{}"   // date de la dernière partie lancée d'ici, par jeu (JSON, ms)
        // Veille après tant de secondes d'inactivité ; 0 = jamais. (Remplace `sleepMinutes`, en
        // minutes et à 5 par défaut : tout le monde repart des 120 s de l'écran de veille.)
        property int idleSeconds: Theme.idleSeconds
        // « Fermer le jeu après » : minutes d'écran de veille avec un jeu ouvert ; 0 = jamais.
        property int closeGameMinutes: Theme.closeGameMinutes
        property string buttonLayout: "auto"   // glyphes : auto (la manette branchée), xbox, playstation, nintendo
        property bool setupDone: false      // première configuration faite (setup/SetupFlow)
        property string accent: "#F2802A"   // couleur d'accent choisie (SetupBibliotheque, Réglages › Général)
        property string appearance: "dark"  // « Apparence » (Réglages › Général) : dark ou light (Theme.light)
        property bool showUninstalled: true // jeux non installés (téléchargeables) en fin d'étagère
        property string gameProfiles: "{}"  // réglages de flux propres à un jeu, par nom (JSON)
        // Profil de flux des réglages communs (StreamProfiles.js) ; « manual » : les réglages
        // tels quels. Un jeu à réglages à part garde le sien dans gameProfiles.
        property string streamProfile: StreamProfiles.DEFAULT
        // « Réglages avancés » (onglet Flux) : les réglages du flux un à un, les chiffres des
        // profils, les réglages à part d'un jeu. Éteint, l'essentiel seulement.
        property bool advancedSettings: false
        property string recentSearches: "[]"   // recherches récentes, la dernière en tête (JSON)
        property string hiddenGames: "[]"      // jeux masqués (« Gérer le jeu » de la fiche), par nom (JSON)
        property string volumeHud: "left"      // indicateur du volume : left, center, right
        property string preferredHost: ""      // PC choisi (ChoixPC) ; vide : le premier trouvé
        // Le relais d'alimentation (PowerRelay) : { address, machine, host, proven }, JSON. `host` : le PC qu'il
        // allume ; `proven` : il l'a déjà allumé pour de bon, la console peut donc proposer de l'éteindre.
        property string powerRelay: "{}"
        property string consoleName: ""        // le nom choisi (Réglages › Général) ; vide : celui de la machine
        // Profils (« Qui joue ? », Profiles.js) : la liste [{ id, name, color }], l'actif, et les
        // réglages rangés des autres (JSON).
        property string profiles: "[]"
        property string activeProfile: ""
        property string profileData: "{}"
        property bool steamHintShown: false       // l'île « Liez votre compte Steam » a déjà été montrée
        property string reconnectShown: "[]"      // magasins à reconnecter déjà annoncés (JSON)
        property string hostUpdateShown: ""       // version de HostCompanion déjà annoncée
    }

    Component.onCompleted: {
        StreamingPreferences.connectionWarnings = false     // la bannière « Réseau instable » le dit déjà
        micSeenMuted = !!mic && mic.muted
        micSeenHeadset = !!mic && mic.headset
        micSeenReceiving = mic ? mic.hostReceiving : 0
        if (SystemStatus.env("COCOOS_MIC_PREVIEW") === "1") {
            Qt.callLater(function() {
                home.openSettings("mic"); home.settingAction("mic:preview")
                micPreview.moveScene(Number(SystemStatus.env("COCOOS_MIC_PREVIEW_SCENE")) || 0)
            })
        }
        // Développement : COCOOS_SHOT="ms:fichier.png,ms:fichier.png" capture la fenêtre du vrai binaire.
        SystemStatus.env("COCOOS_SHOT").split(",").forEach(function(shot) {
            var at = shot.indexOf(":")
            if (at > 0) devShots.push({ ms: Number(shot.slice(0, at)), file: shot.slice(at + 1) })
        })
        if (devShots.length > 0) devShot.start()
        useIdleMock()
        ensureProfiles()
        hideUpstreamChrome()
        Sounds.enabled = consoleConfig.sounds
        Theme.reducedMotion = consoleConfig.reduceMotion

        // Démarre la découverte du HostCompanion (mDNS _hostcompanion._tcp).
        // Si un host appairé est déjà connu, le client se reconnecte tout seul
        // (events + bibliothèque) dès qu'il est joignable.
        CompanionClient.startDiscovery()
        refreshCompanionGames()

        // Profil de stream "console" par défaut : 1080p60, 30 Mbps (cible §7 :
        // 30–50 Mbps stables ; le défaut Moonlight pour du 1080p60 est en
        // dessous). Appliqué une seule fois — modifiable ensuite via le
        // bouton Y (options du flux).
        firstStreamProfile()
        refreshOptions()

        var m = Qt.createQmlObject(
            'import ComputerModel 1.0; ComputerModel {}', home, '')
        m.initialize(ComputerManager)
        m.pairingCompleted.connect(handlePairingCompleted)
        computerModel = m
    }

    // StreamSegue/QuitSegue ré-affichent la toolbar upstream en se dépilant :
    // on re-masque le chrome à chaque retour sur l'accueil.
    StackView.onActivated: returnedHome()

    function returnedHome() {
        hideUpstreamChrome()
        var fromGame = streamStarted
        if (streamStarted) {
            streamStarted = false
            Sounds.play("back")
            homeGuardUntil = Date.now() + Theme.homeGuard   // Home peut être encore enfoncé
        }
        // Ce que le menu en jeu a demandé en partant ; sinon, un flux coupé est relancé.
        var exit = InputStatus.takeStreamExit()
        if (exit === "gone") {   // aucune action demandée : le PC a fermé le jeu
            exit = ""
            markClosing(8000)
        }
        var reconnect = streamLost && exit === ""
        // Flux perdu : la liaison avec le Companion a pu mourir sans le dire (pendant le flux,
        // l'interface ne tourne pas) ; on la rouvre avant de relancer, comme au réveil.
        if (streamLost) CompanionClient.resync()
        else if (fromGame) CompanionClient.refreshLibrary()   // on a pu installer ou retirer un jeu sur le PC
        streamLost = false
        if (exit !== "") reconnectTries = 0
        // Un échec dit (ou une nouvelle tentative) pendant que la page de flux était au-dessus
        // reste à l'écran.
        var keptScreen = reconnect || reconnectTries > 0 || launchScreen.covering && launchScreen.failed
        if (!keptScreen) endLaunch()
        if (reconnect) reconnectLater()
        refreshOptions()   // (la résolution « native » n'est connue qu'une fois à l'écran)
        if (keptScreen) launchScreen.forceActiveFocus()    // A Réessayer, B Annuler
        else homeScreen.forceActiveFocus()
        homeScreen.wake()
        rearmSleep()
        // Retour d'un jeu : le rideau CocoOS, posé au début du flux, couvre l'accueil.
        // Il fait la suite de l'action choisie dans le menu en jeu (StreamMenu), puis
        // se lève et l'accueil rentre (« Retour à l'accueil » : le jeu tourne encore).
        if (!fromGame || !streamCurtain.covering) {
            if (fromGame && exit === "quit") quitRunningGame()
            else if (fromGame && SystemStatus.powerActions.indexOf(exit) >= 0) SystemStatus.power(exit)
        } else if (exit === "quit" && appModel) {
            streamCurtain.reveal(qsTr("Fermeture de %1…").arg(appModel.getRunningAppName()), true)
            closeRunningGame()   // le rideau se lève à la réponse du PC (onQuitAppCompleted)
        } else if (SystemStatus.powerActions.indexOf(exit) >= 0) {
            streamCurtain.reveal("")
            SystemStatus.power(exit)
            if (exit === "suspend") streamCurtain.dismiss()
            else curtainPowerGuard.restart()   // redémarrer, éteindre : il reste (au pire le délai de garde)
        } else {
            if (exit !== "") streamCurtain.reveal("")
            streamCurtain.dismiss()   // flux fini autrement (connexion perdue…) : il se lève aussitôt
        }
    }

    // logind a accepté l'extinction ou le redémarrage mais rien n'a lieu (aucun powerFailed) : le
    // rideau ne reste pas fermé, comme shutdownFallback pour l'écran d'extinction.
    Timer {
        id: curtainPowerGuard
        interval: Theme.shutdownFallback
        onTriggered: if (streamCurtain.covering) streamCurtain.dismiss()
    }

    function hideUpstreamChrome() {
        // Mode console : masquer la barre d'outils Material de main.qml
        // (élément "bureau" interdit par le principe zéro-friction).
        // Fait d'ici pour ne pas modifier le fichier upstream. Détachée de la fenêtre,
        // pas seulement cachée : StreamSegue la ré-affiche en se dépilant, et on la
        // voyait en haut du rideau jusqu'à la fin de la transition.
        var win = home.Window.window
        if (win && win.header)
            win.header = null
    }

    // --- Boutons console au niveau de l'accueil ---
    // Y/Start (Hangup) ouvrent NOS options ; sans ça, les événements remonteraient
    // à main.qml qui ouvrirait la SettingsView Material du bureau. X (Menu) épingle
    // le jeu (géré par l'étagère) ; ici, il est consommé pour la même raison.
    // B (Échap) est consommé : rien derrière l'accueil.
    Keys.onMenuPressed: { /* X hors de l'étagère : rien */ }
    // Start (≡) arrive avec la même touche que Y : la recherche, plutôt que les options.
    // PC hors ligne : ≡ ouvre les réglages du réseau, Y le choix d'un autre PC.
    Keys.onHangupPressed: {
        var start = InputStatus.startHeld()
        if (homeScreen.hostOffline) start ? openWifi() : openHostPicker()
        else start ? openSearch() : homeScreen.options.open()
    }
    // Au clavier, la touche Origine (Home) tient lieu du bouton Home de la manette.
    Keys.onPressed: function(event) {
        if (event.key === Qt.Key_Home || event.key === Qt.Key_HomePage) {
            event.accepted = true
            homeButton()
        }
    }
    Keys.onEscapePressed: homeScreen.dismissNotification()     // accueil : sinon rien à fermer
    // Touches de volume de la console (dans le jeu : keyboard.cpp) : ±5 %, et la capsule (MotionHud).
    Shortcut { sequence: "Volume Up"; autoRepeat: true; onActivated: home.volumeKey(1) }
    Shortcut { sequence: "Volume Down"; autoRepeat: true; onActivated: home.volumeKey(-1) }
    function volumeKey(direction) {
        if (SystemStatus.volume < 0) return
        var value = SystemStatus.volume
        var floor = Math.floor(value / 5) * 5
        var next = Math.max(0, Math.min(100, direction > 0 ? floor + 5 : (value === floor ? floor - 5 : floor)))
        volumeHud.level = next / 100
        volumeHud.press(direction, next === value)
        if (next === value) {
            Sounds.play("volume_limit")
            return
        }
        SystemStatus.setVolume(next)
        Sounds.play("volume_tick")
        rearmSleep()
    }
    // Ctrl + Maj + Alt + Tab : le bouton Home au clavier, d'où que soit le focus (aussi en
    // jeu : keyboard.cpp). Avec Maj, Qt reçoit Tab comme Backtab.
    Shortcut {
        sequences: ["Ctrl+Alt+Shift+Tab", "Ctrl+Alt+Shift+Backtab"]
        onActivated: home.homeButton()
    }

    onActiveComputerIndexChanged: rebuildAppModel()
    // (l'objet du PC choisi peut ne pas exister encore à ce moment-là : son nom arrive ensuite)
    onActiveHostNameChanged: if (!appModel) rebuildAppModel()
    onActiveHostPairedChanged: maybeStartPairing()

    function rebuildAppModel() {
        afterQuitAppId = -1
        var previous = appModel
        var host = activeComputerIndex >= 0 ? hostScanner.objectAt(activeComputerIndex) : null
        if (host) {
            // Même contrainte que pour computerModel : initialiser AVANT
            // d'assigner, sinon les vues se lient à un modèle "vide".
            var m = Qt.createQmlObject(
                'import AppModel 1.0; AppModel {}', home, '')
            m.initialize(ComputerManager, host.hostUuid, false)
            appModel = m
        } else {
            appModel = null
        }
        if (previous) previous.destroy()
    }

    // NB : AppModel/ComputerModel (C++) n'exposent PAS de propriété `count` ;
    // on passe toujours par le count des Instantiator (appViewer/hostScanner).
    // L'app (objet d'appViewer) du jeu sélectionné sur l'étagère.
    function currentApp() {
        if (shelfModel.count === 0 || appViewer.count === 0) return null
        var idx = Math.max(0, Math.min(homeScreen.currentIndex, shelfModel.count - 1))
        return appViewer.objectAt(shelfModel.get(idx).appIndex) || null
    }

    // La vignette sélectionnée (élément de shelfModel) : une app du PC, ou un jeu pas
    // encore installé (appIndex < 0, gameId du Companion).
    function currentTile() {
        if (shelfModel.count === 0) return null
        return shelfModel.get(Math.max(0, Math.min(homeScreen.currentIndex, shelfModel.count - 1)))
    }

    // --- Étagère : les apps du PC sans les utilitaires, favoris puis jeux récents ---
    // Ses index ne sont PAS ceux d'AppModel : chaque élément porte son `appIndex`.
    ListModel { id: shelfModel }        // name, appIndex, boxart, cover, publisher, favorite, gameId, pending, progress
    property int shelfRevision: 0       // change à chaque réordonnancement (liaisons)
    // Collection de l'étagère affichée (Library.collection) et celles qu'on peut choisir.
    property string collection: "all"
    // Aucun jeu à montrer (pas seulement une catégorie vide, comme Favoris) : PC à trouver,
    // bibliothèque à charger.
    readonly property bool libraryEmpty: shelfModel.count === 0 && collection === "all"
    property var collections: ["all"]
    readonly property var collectionNames: ({ all: qsTr("Tout"), installed: qsTr("Installés"), favorites: qsTr("Favoris"),
                                              recent: qsTr("Récents"), unplayed: qsTr("À découvrir"), apps: qsTr("Apps") })

    // LB / RB sur le carrousel : la catégorie voisine ; le carrousel arrive de ce côté.
    function switchCollection(dir) {
        var next = collections.indexOf(collection) + dir
        if (next < 0 || next >= collections.length) {
            Sounds.play("edge")
            return
        }
        homeScreen.categoryStart(dir)
        collection = collections[next]
        Sounds.play(dir > 0 ? "category_next" : "category_prev")
        rebuildShelf(true)
        homeScreen.shelf.slideIn(dir)
    }
    // Jeu que le PC vient de fermer : Apollo le dit « en cours » jusqu'à son prochain relevé. Tout
    // l'accueil l'ignore d'ici là (au plus closedGameExpiry), pour ne pas proposer un jeu mort.
    property string closedGame: ""
    Timer { id: closedGameExpiry; interval: 8000; onTriggered: { home.closedGame = ""; home.quitting = false } }
    property bool quitting: false       // fermeture demandée, pas encore confirmée par le PC
    function markClosing(ms) {
        closedGame = appModel ? appModel.getRunningAppName() : ""
        closedGameExpiry.interval = ms
        closedGameExpiry.restart()
    }
    function runningName() {
        var name = appModel ? appModel.getRunningAppName() : ""
        return name === closedGame ? "" : name
    }
    function runningId() {
        if (!appModel || closedGame !== "" && appModel.getRunningAppName() === closedGame) return 0
        return appModel.getRunningAppId()
    }

    // Le jeu en cours sur le PC (son nom ; vide = aucun) : un point sur sa vignette.
    // (appViewer.revision : la liste rechargée au même nombre de jeux remplace les objets lus ici.)
    readonly property string runningGame: {
        appViewer.revision
        for (var i = 0; i < appViewer.count; i++) {
            var app = appViewer.objectAt(i)
            if (app && app.running) return app.name
        }
        return ""
    }

    function favoriteNames() { return Library.parse(consoleConfig.favorites, []) }

    // Dernière partie, en ms : lancée d'ici, ou d'après le Companion (jouée sur le PC).
    function lastPlayedTime(name, recent) {
        var info = companionGames[name.toLowerCase()]
        var companion = info && info.lastPlayed ? Date.parse(info.lastPlayed) : 0
        return Math.max(recent[name] || 0, companion || 0)
    }

    // `switching` : on vient de changer de collection ; si le jeu affiché n'y est pas, la
    // sélection repart du premier.
    function rebuildShelf(switching) {
        var apps = []
        // Désinstallé du PC : son app traîne encore dans la liste de Moonlight, on ne l'affiche plus.
        var removed = activeHostOnline && consoleConfig.showUninstalled ? Library.removedNames(companionList) : {}
        var hidden = Library.parse(consoleConfig.hiddenGames, [])
        for (var i = 0; i < appViewer.count; i++) {
            var it = appViewer.objectAt(i)
            if (!it || removed[it.name.toLowerCase()] === true && !it.running) continue
            if (Library.isHidden(it.name)) continue     // serveur de test, outil : pas un jeu
            if (hidden.indexOf(it.name) >= 0 && !it.running) continue   // masqué par l'utilisateur
            var art = it.boxart.toString()
            // (Moonlight donne une icône générique aux apps sans jaquette : l'étagère
            // dessine plutôt son propre repli.)
            apps.push({ name: it.name, appIndex: i, boxart: art === "qrc:/res/no_app_image.png" ? "" : art })
        }
        // Son app est arrivée : le téléchargement fini a fait son office.
        apps.forEach(function(a) {
            var i = companionGames[a.name.toLowerCase()]
            if (i && i.isInstalled && downloads[i.id] && downloads[i.id].state === "DONE") forgetDownload(i.id)
        })
        var favorites = favoriteNames()
        var recent = Library.parse(consoleConfig.recentGames, {})
        var ordered = Library.order(apps, function(name) { return home.lastPlayedTime(name, recent) })

        // Le jeu affiché le reste : la sélection le suit à sa nouvelle place. Au
        // chargement, avant l'entrée de l'accueil, c'est le dernier jeu lancé.
        var selected = homeScreen.ready && homeScreen.currentIndex < shelfModel.count
                       ? shelfModel.get(homeScreen.currentIndex).name : consoleConfig.lastGame
        // Puis, en fin d'étagère, les jeux du PC pas encore installés (téléchargeables) — PC en
        // ligne seulement : hors ligne, l'accueil doit rester sur l'écran de recherche / réveil.
        var pending = activeHostOnline && consoleConfig.showUninstalled
            ? Library.pendingTiles(companionList, apps.map(function(a) { return a.name }), downloads)
                     .filter(function(g) { return hidden.indexOf(g.name) < 0 }) : []
        // Jaquette : celle de Playnite (Companion, 600 × 848, le format du carrousel) d'abord,
        // celle d'Apollo (600 × 800) à défaut.
        var info = function(name) { return companionGames[name.toLowerCase()] || null }
        var all = ordered.map(function(a) {
            var i = info(a.name)
            return { name: a.name, appIndex: a.appIndex, boxart: a.boxart, cover: i ? i.cover || i.background || "" : "",   // sans vraie jaquette : le fond, recadré
                     publisher: i ? Format.publisher(i) : "",
                     utility: Library.isUtility(a.name) || (!!i && i.isApplication === true),   // Steam : pas un jeu
                     favorite: favorites.indexOf(a.name) >= 0, gameId: "", pending: false, progress: -1 }
        }).concat(pending.map(function(g) {
            return { name: g.name, appIndex: -1, boxart: "", cover: g.cover || g.background || "", publisher: Format.publisher(g),
                     favorite: favorites.indexOf(g.name) >= 0, gameId: g.id, pending: true,
                     progress: home.downloadFraction(g.id) }
        }))
        // La collection affichée ; vidée (dernier favori détaché), on revient à tout.
        var played = function(name) { return home.lastPlayedTime(name, recent) }
        collections = Library.collections(all, played)
        if (collections.indexOf(collection) < 0) {
            collection = "all"
            switching = true
        }
        allTiles = all
        var items = Library.collection(all, collection, played)
        Library.sync(shelfModel, items)
        shelfRevision++
        var index = items.findIndex(function(a) { return a.name === selected })
        if (index >= 0)
            homeScreen.currentIndex = index
        else if (switching)
            homeScreen.currentIndex = 0
        maybeDirectLaunch()
    }

    property var allTiles: []           // tous les jeux de l'étagère, toutes catégories (recherche)

    // --- Recherche (≡ à l'accueil) : titres, éditeurs et genres de toute la bibliothèque ---
    function openSearch() {
        findScreen.games = allTiles.map(function(t) {
            var i = companionGames[t.name.toLowerCase()] || {}
            return { name: t.name, developers: i.developers || [], publishers: i.publishers || [],
                     genres: i.genres || [], features: i.features || [], releaseDate: i.releaseDate || "",
                     cover: t.cover || t.boxart || "", background: i.background || "",
                     installed: !t.pending, utility: !!t.utility || Library.isUtility(t.name) }
        })
        findScreen.open()
    }
    // Un résultat choisi : la recherche est retenue, l'accueil montre le jeu (catégorie Tout).
    function searchChosen(index, query) {
        consoleConfig.recentSearches = JSON.stringify(Search.remember(Library.parse(consoleConfig.recentSearches, []), query))
        var name = findScreen.games[index].name
        if (collection !== "all") {
            collection = "all"
            rebuildShelf(true)
        }
        selectInShelf(name)
    }
    function selectInShelf(name) {
        for (var i = 0; i < shelfModel.count; i++)
            if (shelfModel.get(i).name === name) { homeScreen.currentIndex = i; return true }
        return false
    }

    // Reprise rapide : au réveil de la console, l'accueil se place sur le jeu qui tourne encore
    // sur le PC (le héros dit « Reprendre la partie »). L'état du PC peut arriver un peu après
    // le réveil : on l'attend Theme.companionWait, pas plus (la manette a pu bouger entre-temps).
    property bool resumeFocusPending: false
    function focusRunningGame() {
        resumeFocusPending = false
        if (runningGame === "" || selectInShelf(runningGame)) return
        collection = "all"                  // pas dans la catégorie affichée (Favoris, Apps…)
        rebuildShelf(true)
        selectInShelf(runningGame)
    }
    onRunningGameChanged: if (resumeFocusPending && runningGame !== "") focusRunningGame()
    Timer { interval: Theme.companionWait; running: home.resumeFocusPending; onTriggered: home.resumeFocusPending = false }

    function shelfIndexOf(appIndex) {
        for (var i = 0; i < shelfModel.count; i++)
            if (shelfModel.get(i).appIndex === appIndex) return i
        return -1
    }

    // X : épingle le jeu en tête de l'étagère, ou le détache.
    // X : ajoute le jeu aux favoris, ou l'en retire (bannière de MotionFavori).
    function toggleFavorite() {
        var tile = currentTile()
        if (!tile) return
        var favorites = Library.toggled(favoriteNames(), tile.name)
        consoleConfig.favorites = JSON.stringify(favorites)
        rebuildShelf()
        homeScreen.favoriteFeedback(favorites.indexOf(tile.name) >= 0)
    }

    // Un jeu vient d'être lancé : il passe en tête des jeux récents.
    function markPlayed(name) {
        var recent = Library.parse(consoleConfig.recentGames, {})
        recent[name] = Date.now()
        consoleConfig.recentGames = JSON.stringify(recent)
        consoleConfig.lastGame = name
        Qt.callLater(rebuildShelf)
    }

    // --- Appairage automatique ("silent pair" côté console, cf CLAUDE.md §9 6b) ---
    // Dès qu'un host en ligne mais non appairé devient actif, on génère un PIN
    // et on lance l'appairage en arrière-plan. L'utilisateur ne voit qu'un code
    // de liaison (pinScreen), à saisir une fois côté PC.
    // À terme, le host auto-acceptera et cet écran ne s'affichera jamais.
    //
    // Garde-fou : au boot, le host passe online AVANT que son pairState soit
    // confirmé (statusUnknown / bref "non appairé" le temps du serverinfo
    // HTTPS). On exige donc un état "online + non appairé" STABLE pendant
    // 2,5 s avant de déclencher — sinon on enverrait une demande de PIN
    // parasite à un host déjà appairé.
    function maybeStartPairing() {
        if (pairingNeeded())
            pairingArmTimer.start()
        else
            pairingArmTimer.stop()
    }

    function pairingNeeded() {
        return !pairingInFlight
            && (!setupFlow.shown || setupFlow.step === "pair")     // configuration : le PC choisi seulement
            && activeComputerIndex >= 0
            && activeHostOnline
            && !activeHostPaired
            && !activeHostStatusUnknown
    }

    Timer {
        id: pairingArmTimer
        interval: 2500
        onTriggered: {
            if (!home.pairingNeeded()) return
            home.pairingError = ""
            home.manualPinNeeded = false
            home.pairingPin = home.computerModel.generatePinString()
            home.pairingInFlight = true
            console.info("[console-ui] Appairage automatique avec \"" + home.activeHostName + "\"")
            home.computerModel.pairComputer(home.activeComputerIndex, home.pairingPin)
            // Si le Companion est déjà appairé, il soumet le PIN à Apollo à notre
            // place → l'utilisateur n'a rien à faire côté PC (§6.4). Sinon, repli :
            // pinScreen affiche le PIN à saisir sur le PC.
            if (CompanionClient.paired)
                CompanionClient.submitMoonlightPin(home.pairingPin)
        }
    }

    function handlePairingCompleted(error) {
        pairingInFlight = false
        manualPinNeeded = false
        if (error !== undefined && error !== null) {
            // Échec (refus, timeout, jeu en cours…) : nouvelle tentative avec
            // un nouveau code après une courte pause.
            pairingError = "" + error
            pairingRetryTimer.restart()
        } else {
            pairingPin = ""
            pairingError = ""
        }
    }

    Timer {
        id: pairingRetryTimer
        interval: 5000
        onTriggered: home.maybeStartPairing()
    }

    // --- Scanner caché des hosts : met à jour activeComputerIndex en continu ---
    Instantiator {
        id: hostScanner
        model: home.computerModel
        delegate: QtObject {
            readonly property bool isOnline: model.online
            readonly property bool isPaired: model.paired
            readonly property bool isUnknown: model.statusUnknown
            readonly property bool isWakeable: model.wakeable
            readonly property string hostName: model.name
            readonly property string hostUuid: model.uuid
            // Chaque changement de rôle relance la sélection : un host qui
            // passe online (même non appairé) doit rafraîchir l'affichage.
            onIsOnlineChanged: home.pickActiveComputer()
            onIsPairedChanged: home.pickActiveComputer()
            onIsUnknownChanged: home.pickActiveComputer()
            onHostNameChanged: home.pickActiveComputer()
        }
        onObjectAdded: function(index, obj) { home.pickActiveComputer() }
        onObjectRemoved: function(index, obj) { home.pickActiveComputer() }
    }

    function pickActiveComputer() {
        if (forgettingHost) return          // forgetHost() choisit juste après
        // Premier candidat online+paired, sinon premier online, sinon 0, sinon -1.
        var fallback = hostScanner.count > 0 ? 0 : -1
        var firstOnline = -1
        // Le PC choisi pendant la configuration, appairé ou non.
        for (var c = 0; c < hostScanner.count && setupHost !== ""; c++) {
            var chosen = hostScanner.objectAt(c)
            if (chosen && chosen.hostName === setupHost) {
                if (activeComputerIndex !== c) activeComputerIndex = c
                updateActiveHostView(chosen)
                return
            }
        }
        // Le PC choisi (ChoixPC), même hors ligne : l'accueil dit alors qu'il l'est. Apollo réinstallé, le
        // PC revient à côté sous le même nom, en ligne et à réappairer : lui plutôt que l'ancien, éteint.
        var chosenRow = -1
        for (var p = 0; p < hostScanner.count && consoleConfig.preferredHost !== ""; p++) {
            var pref = hostScanner.objectAt(p)
            if (!pref || pref.hostName !== consoleConfig.preferredHost) continue
            var best = chosenRow >= 0 ? hostScanner.objectAt(chosenRow) : null
            if (!best || pref.isOnline && !best.isOnline
                    || pref.isOnline === best.isOnline && pref.isPaired && !best.isPaired) chosenRow = p
        }
        var chosenPc = chosenRow >= 0 ? hostScanner.objectAt(chosenRow) : null
        if (chosenPc && (chosenPc.isPaired || knownPaired(chosenPc.hostName))) {
            if (activeComputerIndex !== chosenRow) activeComputerIndex = chosenRow
            updateActiveHostView(chosenPc)
            return
        }
        for (var i = 0; i < hostScanner.count; i++) {
            var it = hostScanner.objectAt(i)
            if (!it) continue
            if (it.isOnline && it.isPaired) {
                if (activeComputerIndex !== i) activeComputerIndex = i
                updateActiveHostView(it)
                return
            }
            if (firstOnline < 0 && it.isOnline) firstOnline = i
        }
        var pick = firstOnline >= 0 ? firstOnline : fallback
        if (activeComputerIndex !== pick) activeComputerIndex = pick
        var sel = pick >= 0 ? hostScanner.objectAt(pick) : null
        updateActiveHostView(sel)
    }

    // Un PC de ce nom a déjà été appairé (peut-être sous une ancienne identité).
    function knownPaired(name) {
        for (var i = 0; i < hostScanner.count; i++) {
            var it = hostScanner.objectAt(i)
            if (it && it.hostName === name && it.isPaired) return true
        }
        return false
    }

    // Réveillable : par son adresse MAC, ou par le relais d'alimentation.
    function canWake(it) { return it.isWakeable || powerRelay.ready && relayInfo.host === it.hostName }
    function updateActiveHostView(it) {
        if (it) {
            activeHostName = it.hostName
            activeHostOnline = it.isOnline
            activeHostPaired = it.isPaired
            activeHostStatusUnknown = it.isUnknown
            activeHostWakeable = canWake(it)
        } else {
            activeHostName = ""
            activeHostOnline = false
            activeHostPaired = false
            activeHostStatusUnknown = true
            activeHostWakeable = false
        }
        maybeStartPairing()
        if (launchIndex >= 0 && (activeHostName !== launchHost || appModel !== launchModel
                                 || (!launchWaking && !activeHostOnline)))
            launchFailed("")
    }

    // Instantiator pour exposer les rôles d'AppModel à currentApp() / launchApp().
    Instantiator {
        id: appViewer
        model: home.appModel
        delegate: QtObject {
            readonly property string name: model.name
            readonly property bool running: model.running && name !== home.closedGame
            readonly property int appid: model.appid
            readonly property url boxart: model.boxart
            // (les jaquettes arrivent après la liste)
            onNameChanged: Qt.callLater(home.rebuildShelf)
            onBoxartChanged: Qt.callLater(home.rebuildShelf)
        }
        // Reconstruite une fois la liste arrivée (Qt.callLater regroupe les appels).
        property int revision: 0
        onObjectAdded: { revision++; Qt.callLater(home.rebuildShelf) }
        onObjectRemoved: { revision++; Qt.callLater(home.rebuildShelf) }
    }

    // Lancement direct éventuel (§9 6a), une fois l'étagère construite.
    function maybeDirectLaunch() {
        if (directLaunchDone || !appModel) return
        var idx = appModel.getDirectLaunchAppIndex()
        if (idx >= 0) {
            directLaunchDone = true
            var shelfIndex = shelfIndexOf(idx)
            if (shelfIndex >= 0)
                homeScreen.currentIndex = shelfIndex
            launchApp(idx)
        }
    }

    // Bibliothèque du Companion indexée par nom de jeu (en minuscules) : fournit au
    // bloc héros la source, la dernière session et le temps de jeu. Vide sans Companion.
    property var companionGames: ({})
    property var companionList: []      // la même, en liste : ses jeux à installer finissent l'étagère

    function refreshCompanionGames() {
        var byName = {}
        var games = CompanionClient.games()
        for (var i = 0; i < games.length; i++) {
            var key = (games[i].name || "").toLowerCase()
            if (Object.prototype.hasOwnProperty.call(byName, key)) byName[key] = null
            else byName[key] = games[i]
        }
        // Installé puis retiré (d'ici ou sur le PC) : le « téléchargement fini » d'avant ne vaut plus.
        companionList.forEach(function(old) {
            var d = downloads[old.id]
            var now = byName[(old.name || "").toLowerCase()]
            if (d && d.state === "DONE" && old.isInstalled === true && now && now.isInstalled === false)
                forgetDownload(old.id)
        })
        // La bibliothèque arrive alors que l'accueil est déjà là (MotionJaquettes) : son signal.
        if (games.length > 0 && companionList.length === 0 && homeScreen.entered)
            Sounds.play("library_ready")
        companionList = games
        companionGames = byName
        Qt.callLater(rebuildShelf)          // l'ordre suit aussi les parties jouées sur le PC
    }

    // --- Téléchargement à distance d'un jeu pas encore installé (Companion, /v1/downloads) ---
    // Par gameId : { state, bytesDone, bytesTotal } (DOWNLOAD_STATE). DONE reste jusqu'à ce que
    // le jeu soit installé : sa vignette disparaît alors, son app arrive (~30 s au plus).
    property var downloads: ({})

    function forgetDownload(gameId) {
        var all = Object.assign({}, downloads)
        delete all[gameId]
        downloads = all
    }

    function setDownload(gameId, state, bytesDone, bytesTotal) {
        var all = Object.assign({}, downloads)
        if (state === "") delete all[gameId]
        else all[gameId] = { state: state, bytesDone: bytesDone, bytesTotal: bytesTotal }
        downloads = all
        Qt.callLater(rebuildShelf)
    }

    // Avancement 0..1 (barre de la vignette) ; -1 : pas de téléchargement en cours. En attente
    // (QUEUED) ou taille encore inconnue : barre vide, jamais de division par zéro.
    function downloadFraction(gameId) {
        var d = downloads[gameId]
        if (!d || d.state === "DONE") return -1
        return d.state !== "QUEUED" && d.bytesTotal > 0 ? d.bytesDone / d.bytesTotal : 0
    }

    // Le PC télécharge mais n'a encore rien mesuré (Steam redémarre, ou un petit jeu dont la taille
    // n'est pas encore écrite) : la barre va et vient au lieu de rester figée à 0 %.
    function downloadBusy(gameId) {
        var d = downloads[gameId]
        return !!d && d.state === "DOWNLOADING" && !(d.bytesDone > 0 && d.bytesTotal > 0)
    }

    // L'état d'un téléchargement en toutes lettres, à côté de la barre : « 42 % · 504 Mo / 1,2 Go »,
    // « En pause · 42 % … », « En attente », « Préparation… ».
    function downloadText(gameId) {
        var d = downloads[gameId]
        if (!d || d.state === "DONE") return ""
        if (d.state === "QUEUED") return qsTr("En attente")
        var known = d.bytesTotal > 0 && d.bytesDone > 0
        var amount = known ? qsTr("%1 % · %2 / %3").arg(Math.floor(100 * Math.min(1, d.bytesDone / d.bytesTotal)))
                                                   .arg(humanSize(d.bytesDone)).arg(humanSize(d.bytesTotal))
                   : d.bytesTotal > 0 ? qsTr("0 % · %1").arg(humanSize(d.bytesTotal)) : ""
        if (d.state === "PAUSED") return amount !== "" ? qsTr("En pause · %1").arg(amount) : qsTr("En pause")
        return amount !== "" ? amount : qsTr("Préparation…")
    }

    function downloadPercent(d) {
        return d.state !== "QUEUED" && d.bytesTotal > 0 ? qsTr("%1 % de %2").arg(Math.floor(100 * d.bytesDone / d.bytesTotal))
                                                    .arg(humanSize(d.bytesTotal)) : ""
    }

    // Qui fait attendre un téléchargement en file : Steam pour un jeu Steam (ou de source inconnue),
    // sinon le PC (legendary, gogdl).
    function steamGame(info) { return !info || !info.source || info.source === "steam" }

    // Note du héros pour un jeu pas encore installé. Elle ne change qu'avec l'état (elle
    // s'anime à chaque changement) : le pourcentage vit dans la barre de la vignette.
    function pendingNote(gameId, info) {
        var d = downloads[gameId]
        if (info && info.isInstalled || d && d.state === "DONE") return qsTr("Installé — prêt dans un instant")
        if (!d) return info && info.installSizeBytes > 0 ? qsTr("Non installé · %1").arg(humanSize(info.installSizeBytes))
                                                         : qsTr("Non installé")
        return d.state === "PAUSED" ? qsTr("Téléchargement en pause")
             : d.state === "QUEUED" ? (steamGame(info) ? qsTr("En attente — Steam termine d'autres téléchargements")
                                                       : qsTr("En attente — le PC termine d'autres téléchargements"))
             : qsTr("Téléchargement en cours")
    }

    // A sur un jeu pas encore installé : le télécharger tout de suite (zéro friction), ou
    // ouvrir le menu de son téléchargement.
    function pendingAction(gameId, name) {
        var d = downloads[gameId]
        var info = companionGames[name.toLowerCase()]
        if (info && info.isInstalled || d && d.state === "DONE") {
            homeScreen.toast(qsTr("%1 arrive dans un instant").arg(name))
            return
        }
        if (!d) {
            CompanionClient.download(gameId)
            setDownload(gameId, "DOWNLOADING", 0, 0)    // le PC prépare (Steam redémarre)
            Sounds.play("select")
            homeScreen.toast(qsTr("Téléchargement de %1 lancé sur %2").arg(name).arg(activeHostName))
            return
        }
        var paused = d.state === "PAUSED"
        var queued = d.state === "QUEUED"
        var amount = downloadPercent(d)
        downloadMenu.gameId = gameId
        downloadMenu.title = name
        downloadMenu.message = paused
            ? (amount !== "" ? qsTr("En pause à %1.").arg(amount) : qsTr("En pause."))
            : queued ? (steamGame(info) ? qsTr("En attente : Steam termine d'autres téléchargements sur le PC.")
                                        : qsTr("En attente : le PC termine d'autres téléchargements."))
            : (amount !== "" ? qsTr("Téléchargement : %1.").arg(amount) : qsTr("Le PC prépare le téléchargement."))
        downloadMenu.actions = [
            paused ? { label: qsTr("Reprendre"), key: "resume" } : { label: qsTr("Mettre en pause"), key: "pause" },
            { label: qsTr("Annuler le téléchargement"), key: "cancel" }
        ]
        downloadMenu.open()
    }

    function downloadMenuChosen(key) {
        var gameId = downloadMenu.gameId
        var name = downloadMenu.title
        if (key === "resume") {
            CompanionClient.download(gameId)
        } else if (key === "pause") {
            CompanionClient.pauseDownload(gameId)
        } else if (key === "cancel") {
            confirmDialog.ask(qsTr("Annuler le téléchargement ?"),
                              qsTr("Les fichiers déjà téléchargés de %1 seront supprimés du PC.").arg(name),
                              qsTr("Annuler le téléchargement"), function() { CompanionClient.cancelDownload(gameId) },
                              qsTr("Téléchargement annulé"))
        }
    }

    // --- Désinstallation à distance (fiche du jeu, Companion) ---
    // Par gameId : "UNINSTALLING" tant que le PC y travaille (UNINSTALL_STATE).
    property var uninstalls: ({})

    // Le PC doit confirmer (UNINSTALL_STATE DONE ou FAILED) dans ce délai, sinon la console cesse
    // d'attendre : un Companion redémarré ou une connexion coupée ne laissent pas « en cours » à vie.
    property int uninstallTimeoutMs: 20 * 60000
    property var uninstallStarts: ({})      // gameId → Date.now() de l'ordre

    function setUninstall(gameId, state) {
        var all = Object.assign({}, uninstalls)
        var starts = Object.assign({}, uninstallStarts)
        if (state === "") { delete all[gameId]; delete starts[gameId] }
        else {
            if (!all[gameId]) starts[gameId] = Date.now()     // un UNINSTALLING répété ne relance pas le délai
            all[gameId] = state
        }
        uninstalls = all
        uninstallStarts = starts
    }

    Timer {
        interval: Math.min(60000, home.uninstallTimeoutMs)
        repeat: true
        running: Object.keys(home.uninstalls).length > 0
        onTriggered: {
            for (var id in home.uninstallStarts) {
                if (Date.now() - home.uninstallStarts[id] < home.uninstallTimeoutMs) continue
                home.setUninstall(id, "")
                homeScreen.toast(qsTr("Le PC n'a pas confirmé la désinstallation de %1.").arg(home.gameName(id)))
            }
        }
    }

    // L'échec d'un téléchargement, dit dans une bulle qui suit la sélection : « Réessayez avec A »
    // seulement tant que ce jeu est le sélectionné.
    function downloadErrorToast(gameId, code) {
        var name = gameName(gameId)
        homeScreen.toast(function() {
            return Format.downloadError(code, name, home.activeHostName, !!homeScreen.tile && homeScreen.tile.gameId === gameId)
        })
    }

    function gameName(gameId) {
        var game = companionList.find(function(g) { return g.id === gameId })
        return game ? game.name : ""
    }

    // --- « Gérer le jeu » (fiche) : jaquette, fond, masquer, désinstaller ---
    function openGameMenu(info) {
        if (!info) return
        var actions = []
        if (info.coverChoices) actions.push({ label: qsTr("Changer la jaquette"), key: "cover" })
        if (info.backgroundChoices) actions.push({ label: qsTr("Changer le fond"), key: "bg" })
        actions.push({ label: qsTr("Masquer ce jeu"), key: "hide" })
        if (info.uninstallable === true) actions.push({ label: qsTr("Désinstaller du PC"), key: "uninstall" })
        gameMenu.info = info
        gameMenu.title = info.name
        gameMenu.actions = actions
        gameMenu.open()
    }
    function gameMenuChosen(key) {
        var info = gameMenu.info
        if (key === "uninstall") confirmUninstall(info)
        else if (key === "hide") hideGame(info.name)
        else if (key === "cover" || key === "bg") Qt.callLater(function() { home.openArtPicker(info, key) })
    }
    function hideGame(name) {
        var hidden = Library.parse(consoleConfig.hiddenGames, [])
        if (hidden.indexOf(name) < 0) consoleConfig.hiddenGames = JSON.stringify(hidden.concat([name]))
        gamePage.close()
        rebuildShelf()
        homeScreen.toast(qsTr("%1 est masqué. Réglages › Général pour le réafficher.").arg(name))
    }
    // Les aperçus arrivent un à un (CompanionClient.artChoiceReady).
    function openArtPicker(info, kind) {
        var choices = kind === "cover" ? info.coverChoices : info.backgroundChoices
        artPicker.gameId = info.id
        artPicker.open(info.name, kind, choices.length, (kind === "cover" ? info.coverChoice : info.backgroundChoice) || 0)
        // (une image de l'utilisateur se reconnaît à son dossier sur le PC, protocol.md)
        artPicker.mine = choices.map(function(source) { return /[\\\/]userart[\\\/]/.test(source) })
        for (var i = 0; i < choices.length; i++) CompanionClient.fetchArtChoice(info.id, kind, i)
        CompanionClient.fetchArtProvider()
    }
    Connections {
        target: PhoneUpload
        function onImageReceived(path) {
            if (!artPicker.opened && photoFor !== "") {
                home.setProfilePhoto(photoFor, path)
                photoFor = ""
                home.closeSetupPhone()
                return
            }
            if (!artPicker.opened) return
            artPicker.busy = true
            CompanionClient.uploadArt(artPicker.gameId, artPicker.kind, path)
        }
        function onTextReceived(text) {
            if (setupPhone.opened && home.phoneTextFor === "steamkey") {
                setupPhone.busy = true
                CompanionClient.setSteamApiKey(text)
                return
            }
            if (setupPhone.opened) {
                setupPhone.busy = true
                CompanionClient.setArtProviderKey(text)
                return
            }
            if (!artPicker.opened) return
            artPicker.busy = true
            CompanionClient.setArtProviderKey(text)
        }
        function onUrlChanged() {      // expirée (10 min) : le code disparaît
            if (PhoneUpload.url === "" && setupPhone.opened && !setupPhone.busy) home.closeSetupPhone()
            if (PhoneUpload.url === "" && !artPicker.busy) artPicker.uploadUrl = ""
        }
    }
    Connections {
        target: CompanionClient
        function onArtRemoved(gameId, index, ok) {
            if (gameId !== artPicker.gameId) return
            if (ok) artPicker.removed(index)
            else artPicker.busy = false
            homeScreen.toast(ok ? qsTr("Image supprimée.") : qsTr("Le PC n’a pas pu supprimer l’image."))
        }
        function onArtProvider(configured) {
            if (artPicker.opened) artPicker.bankOffer = !configured
        }
        function onArtProviderSet(ok) {
            if (setupPhone.opened || home.typedArtKey) {
                home.typedArtKey = false
                home.setupArtBank = ok ? 1 : -1
                home.closeSetupPhone()
                return
            }
            artPicker.busy = false
            artPicker.uploadUrl = ""
            homeScreen.toast(ok ? qsTr("Banque d’images activée : de nouvelles images arrivent.")
                                : qsTr("Cette clé n’a pas été acceptée."))
            if (ok) artPicker.close()
        }
        function onArtChoiceReady(gameId, kind, index, url) {
            if (!artPicker.opened || gameId !== artPicker.gameId || kind !== artPicker.kind) return
            var list = artPicker.previews.slice()
            list[index] = url !== "" ? url : "-"   // (« - » : indisponible)
            artPicker.previews = list
        }
        function onArtChosen(gameId, ok) {
            if (gameId === artPicker.gameId) artPicker.uploadUrl = ""
            if (gameId !== artPicker.gameId) return
            artPicker.busy = false
            if (!ok) {
                homeScreen.toast(qsTr("Le PC n’a pas pu changer l’image."))
                return
            }
            homeScreen.toast(artPicker.kind === "cover" ? qsTr("Jaquette changée.") : qsTr("Fond changé."))
            artPicker.close()
        }
    }

    function confirmUninstall(info) {
        var size = info.installSizeBytes > 0 ? humanSize(info.installSizeBytes) : ""
        confirmDialog.ask(qsTr("Désinstaller %1 ?").arg(info.name),
                          size !== "" ? qsTr("Le jeu sera supprimé du PC (%1 libérés). Vous pourrez le retélécharger depuis la console.").arg(size)
                                      : qsTr("Le jeu sera supprimé du PC. Vous pourrez le retélécharger depuis la console."),
                          qsTr("Désinstaller"), function() {
                              CompanionClient.uninstall(info.id)
                              home.setUninstall(info.id, "UNINSTALLING")
                          }, qsTr("Désinstallation lancée"))
    }

    // Réseau vers le PC : sondé seulement quand l'accueil est à l'écran et le PC en ligne.
    readonly property string probedHost: onTop && activeHostOnline ? activeHostName : ""
    onProbedHostChanged: probedHost !== "" ? SystemStatus.probeHost(ComputerManager, probedHost)
                                           : SystemStatus.stopProbing()

    // Glyphes des boutons : ceux de la manette branchée, sauf réglage contraire.
    Binding {
        target: Theme; property: "buttonLayout"
        value: consoleConfig.buttonLayout !== "auto" ? consoleConfig.buttonLayout
             : InputStatus.layout !== "" ? InputStatus.layout : "xbox"
    }

    // L'animation de démarrage (tests : la finir d'office).
    readonly property alias splash: bootSplash
    readonly property alias unfold: bootUnfold      // (tests : défilement pendant le dépliage)

    // Sortie de veille (écran, ou suspension du système) : l'accueil rentre, le logo
    // de la barre haute respire (BOOT_ANIMATION.md §7).
    function playWake() {
        if (!bootSplash.done) return
        bootSplash.mode = "wake"
        bootSplash.start()
    }
    Connections {
        target: SystemStatus
        function onResumed() {
            CompanionClient.resync()    // la liaison avec le PC n'a pas survécu à la veille
            homeScreen.napping ? home.wakeConsole() : home.playWake()
            if (home.runningGame !== "") home.focusRunningGame()
            else home.resumeFocusPending = true
        }
    }

    // --- Animation de démarrage : l'accueil sait-il quoi montrer ? ---
    // Prêt : des jeux sur l'étagère, ou un écran qui n'attend plus le réseau (première
    // configuration, codes de liaison, PC hors ligne confirmé,
    // aucun PC connu passé un délai de découverte). Sinon, le O fait le chargeur.
    property bool discoveryGrace: false
    Timer { interval: Theme.bootDiscoveryGrace; running: true; onTriggered: home.discoveryGrace = true }
    // PC en ligne mais aucun jeu reçu (bibliothèque vide côté PC) : ne pas bloquer le démarrage sur le O.
    property bool libraryGrace: false
    Timer { interval: Theme.bootLibraryGrace; running: home.activeHostOnline && home.libraryEmpty && !home.libraryGrace; onTriggered: home.libraryGrace = true }
    // « Aucun jeu sur ce PC », A : le PC relit sa bibliothèque (Companion ; Apollo redemande la liste
    // de ses apps à chaque relevé tant qu'elle est vide), et l'écran redit « Chargement » le temps du délai.
    function reloadLibrary() {
        libraryGrace = false
        CompanionClient.refreshLibrary()
    }
    // Le délai repart de zéro si des jeux arrivent ou si le PC se déconnecte (sinon « Aucun jeu » au retour).
    Connections {
        target: home
        function onLibraryEmptyChanged() { if (!home.libraryEmpty) home.libraryGrace = false }
        function onActiveHostOnlineChanged() { if (!home.activeHostOnline) home.libraryGrace = false }
    }
    readonly property bool bootReady: !libraryEmpty || setupFlow.shown
        || companionPairing.shown || pinScreen.shown
        || (searchScreen.shown && ((activeComputerIndex >= 0 && !activeHostOnline && !activeHostStatusUnknown)
                                   || (hostScanner.count === 0 && discoveryGrace)
                                   || (activeHostOnline && libraryGrace)))
    readonly property string bootStep: hostScanner.count === 0 && !discoveryGrace ? qsTr("Démarrage des services")
        : !activeHostOnline ? qsTr("Recherche de l’hôte")
        : !activeHostPaired || (CompanionClient.paired && !CompanionClient.eventsConnected) ? qsTr("Connexion à l’hôte")
        : qsTr("Chargement de la bibliothèque")

    // --- Veille de l'écran ---
    // Sans action à l'accueil pendant consoleConfig.idleSeconds, l'écran passe au
    // noir. Jamais pendant un lancement (ni pendant un flux : Qt est alors suspendu).
    readonly property bool onTop: StackView.view === null || StackView.status === StackView.Active
    readonly property bool sleepAllowed: onTop && !launchScreen.active && consoleConfig.idleSeconds > 0
    onSleepAllowedChanged: rearmSleep()
    property var focusBeforeSleep: null

    function rearmSleep() {
        if (sleepAllowed && !sleepScreen.asleep)
            idleTimer.restart()
        else
            idleTimer.stop()
    }
    Timer {
        id: idleTimer
        interval: consoleConfig.idleSeconds * 1000
        onTriggered: {
            console.info("[console-ui] Veille après " + consoleConfig.idleSeconds + " s d'inactivité (" + home.idleStatus.state + ")")
            home.focusBeforeSleep = home.Window.activeFocusItem
            sleepScreen.sleep()
        }
    }

    // --- Bouton Home ---
    // À l'accueil : ouvre (ou referme) le menu Home. En veille : réveille. Pendant un
    // jeu, c'est la session qui le reçoit : elle rend la main à l'accueil (gamepad.cpp).
    property double homeGuardUntil: 0

    // Vibrations : la manette suit certains sons (butée, refus, confirmation, lancement).
    Connections {
        target: Sounds
        function onPlayed(name) { InputStatus.feedback(name, consoleConfig.haptics) }
    }

    Connections {
        target: InputStatus
        function onActivity() { home.rearmSleep(); homeScreen.wake() }
        function onHomePressed() { home.homeButton() }
        // LB / RB, LT / RT, R3 : lus dans SDL (la navigation upstream ne les traduit pas).
        function onBumperPressed(direction) {
            if (micPreview.opened) micPreview.moveScene(direction)
            else if (keyboard.opened) keyboard.moveCursor(direction)
            else if (findScreen.opened) findScreen.panel.moveCursor(direction)
            else if (settingsScreen.opened) settingsScreen.focusContent(!settingsScreen.contentFocused)
            else if (homeScreen.options.opened) homeScreen.options.switchTab(direction)
            else if (homeScreen.shelf.activeFocus) home.switchCollection(direction)
        }
        function onTriggerPressed(direction) {
            if (keyboard.opened) { if (direction < 0) keyboard.shift() }
            else if (findScreen.opened) { if (direction < 0) findScreen.panel.shift() }
            else if (homeScreen.shelf.activeFocus) homeScreen.shelf.jump(direction)
        }
        function onStickPressed(side) {
            if (keyboard.opened && side > 0) keyboard.toggleReveal()
        }
        // Roulette : des cercles au stick droit font défiler le carrousel, et lui seul.
        function onStickTurned(steps) {
            if (homeScreen.shelf.activeFocus) homeScreen.shelf.spin(steps)
        }
    }
    // À l'ouverture, le panneau suit le jeu sélectionné (ligne de ses réglages à part).
    Connections {
        target: homeScreen.options
        function onOpenedChanged() { if (homeScreen.options.opened) home.refreshOptions() }
    }
    // Luminosité ou volume changés ailleurs (touches de la console) : le panneau suit.
    Connections {
        target: SystemStatus
        function onChanged() { if (homeScreen.options.opened) home.refreshOptions() }
    }

    // --- Données de l'écran de veille (idle/, docs/design/idle/) ---
    // Ce que la console sait déjà : le PC, le réseau, la batterie, le jeu qui tourne sur le PC
    // (sa jaquette Apollo, et l'heure de son lancement d'ici), le dernier jeu lancé.
    // TODO(HostCompanion) : téléchargements, jaquettes Playnite, début réel de la partie.
    // COCOOS_IDLE_MOCK=1 (+ COCOOS_IDLE_STATE=game|gameDownload|download|rest, COCOOS_IDLE_NETWORK=
    // 4g|5g) : les données de test des maquettes, pour voir les quatre écrans sur la console.
    // TODO(module 5G) : la 4G / 5G réelle (kind "4g" / "5g", qualité) viendra de ModemManager.
    function tileByName(name) {
        for (var i = 0; i < shelfModel.count; i++)
            if (shelfModel.get(i).name === name) return shelfModel.get(i)
        return null
    }
    function idleGame(name) {
        var tile = tileByName(name)
        var info = companionGames[name.toLowerCase()]
        return { title: name, coverUrl: tile ? tile.boxart : "",
                 publisher: info && info.publishers && info.publishers.length ? info.publishers[0] : "",
                 genre: info && info.genres && info.genres.length ? info.genres[0] : "" }
    }
    IdleStatus {
        id: liveIdleStatus
        readonly property var recent: Library.parse(consoleConfig.recentGames, {})
        host: ({ name: home.activeHostName, reachable: home.activeHostOnline,
                 inGame: home.runningGame !== "", sleeping: false })
        network: SystemStatus.wifi.ssid !== undefined
                 ? { kind: "wifi", latencyMs: SystemStatus.latencyMs,
                     // Force NetworkManager (%) → dBm, à peu près : 2 × (dBm + 100).
                     rssiDbm: SystemStatus.wifi.strength / 2 - 100 }
                 : { kind: "ethernet", latencyMs: SystemStatus.latencyMs }
        battery: ({ percent: SystemStatus.batteryPercent, charging: SystemStatus.charging,
                    minutesLeft: SystemStatus.batteryDetails.minutes !== undefined ? SystemStatus.batteryDetails.minutes : -1 })
        session: home.runningGame !== ""
                 ? { active: true, game: home.idleGame(home.runningGame),
                     connectedAt: recent[home.runningGame] ? new Date(recent[home.runningGame]) : null,
                     closeAt: home.gameCloseAt }
                 : { active: false }
        lastGame: consoleConfig.lastGame !== "" && recent[consoleConfig.lastGame]
                  ? { title: consoleConfig.lastGame, coverUrl: home.idleGame(consoleConfig.lastGame).coverUrl,
                      lastPlayedAt: new Date(recent[consoleConfig.lastGame]) }
                  : null
    }
    property IdleStatus idleStatus: liveIdleStatus
    function useIdleMock() {
        if (SystemStatus.env("COCOOS_IDLE_MOCK") !== "1") return
        var mock = Qt.createQmlObject('import "idle"; IdleStatusMock {}', home, "IdleStatusMock")
        mock.scenario = SystemStatus.env("COCOOS_IDLE_STATE") || "game"
        mock.networkKind = SystemStatus.env("COCOOS_IDLE_NETWORK")       // "4g", "5g"…
        idleStatus = mock
    }

    function homeButton() {
        if (Date.now() < homeGuardUntil || streamCurtain.covering) return
        if (sleepScreen.asleep) {
            sleepScreen.wake()
            return
        }
        if (micPreview.opened) { micPreview.close(); return }
        if (homeBlocked || micIntro.opened) return
        if (homeMenu.opened) {
            homeMenu.close()
            return
        }
        if (powerMenu.opened) {
            powerMenu.close(false)
            return
        }
        // Les questions et les choix en cours (Qui joue ? compris, que le menu propose) se referment
        // comme par B ; un écran (Réglages, recherche, fiche…) reste dessous et reprend la manette à
        // la fermeture du menu (refocus).
        [homeScreen.options, confirmDialog, gameMenu, profileMenu, accountMenu, micSourceMenu,
         downloadMenu, accountDialog, relayMenu, powerGameDialog, resetDialog, whoPlays].forEach(function(d) { d.close() })
        openHomeMenu()
    }
    // Ni menu Home ni menu d'alimentation : pendant la première configuration, un lancement, le
    // démarrage, l'extinction, ou une saisie (clavier, code : B d'abord).
    readonly property bool homeBlocked: !onTop || streamCurtain.covering || launchScreen.active || updateDialog.opened
                                        || shutdownScreen.active || !bootSplash.done || setupFlow.shown
                                        || keyboard.opened || pinPad.opened || pinPairing.opened

    function openHomeMenu() {
        var running = runningName()
        var actions = []
        if (running !== "") {
            actions.push({ label: qsTr("Reprendre %1").arg(running), key: "resume" })
            actions.push({ label: qsTr("Quitter %1").arg(running), key: "quit" })
        }
        // L'alimentation : le menu de MenuAlimentation (directement, sans partie en cours).
        var power = SystemStatus.powerActions.length > 0
        var profiles = profileList.length > 1
        if (running === "" && !profiles && !SystemStatus.desktopApp) {
            if (power) powerMenu.open()
            return
        }
        if (profiles) actions.push({ label: qsTr("Changer de profil"), key: "profiles" })
        if (power) actions.push({ label: qsTr("Alimentation"), key: "power" })
        if (SystemStatus.desktopApp) actions.push({ label: qsTr("Quitter CocoOS"), key: "app" })
        homeMenu.message = running !== "" ? qsTr("%1 est en cours sur %2.").arg(running).arg(activeHostName) : ""
        homeMenu.actions = actions
        homeMenu.open()
    }

    // --- Touche power (MotionAlimentation, MotionVeille) : appui court, la veille ; long, le menu ---
    Connections {
        target: InputStatus
        function onPowerKey(pressed) {
            // LOG-04 : ni menu ni veille sous une couche supérieure (la veille rendrait le focus à l'accueil).
            // (pas sous la recherche du PC : c'est là qu'on éteint la console quand le PC ne répond pas)
            var blocked = home.homeBlocked || settingsScreen.opened
            if (pressed) {
                if (homeScreen.napping) home.wakeConsole()
                else if (sleepScreen.asleep) sleepScreen.wake()
                else if (!powerMenu.opened && !blocked) powerMenu.startHold()
                return
            }
            if (powerMenu.holding && !powerMenu.releaseHold())
                home.powerAction("suspend")
        }
    }
    // Une action d'alimentation (menu, touche power) ; la veille et l'extinction s'animent.
    function powerAction(key) {
        if (SystemStatus.powerActions.indexOf(key) < 0) return
        console.info("[console-ui] Alimentation : " + key)
        if (key === "suspend") return sleepConsole()
        if (!powerAsks(key)) return shutDown(key)
        // Un jeu reste ouvert sur le PC : le fermer aussi ? (la console éteinte, il tournerait pour rien)
        // Le PC lui-même, si le relais sait le rallumer. Le premier choix n'éteint jamais le PC.
        var game = runningName()
        var off = key === "poweroff" && canPowerOffPc
        powerGameDialog.powerKey = key
        powerGameDialog.title = key === "reboot" ? qsTr("Redémarrer la console") : qsTr("Éteindre la console")
        powerGameDialog.message = game !== "" ? qsTr("%1 est encore ouvert sur %2. Toute progression non sauvegardée du jeu sera perdue si vous le fermez.")
                                                    .arg(game).arg(activeHostName)
                                              : qsTr("%1 est encore allumé.").arg(activeHostName)
        powerGameDialog.actions = [].concat(
            game !== "" && companionLive ? [ { label: qsTr("Fermer %1 aussi").arg(game), key: "close" } ] : [],
            game !== "" ? [ { label: qsTr("Le laisser ouvert"), key: "keep" } ] : [ { label: qsTr("Éteindre la console seule"), key: "keep" } ],
            off ? [ { label: game !== "" ? qsTr("Fermer %1 et éteindre le PC").arg(game) : qsTr("Éteindre aussi le PC"), key: "pc" } ] : [])
        powerGameDialog.open()
    }
    readonly property bool companionLive: CompanionClient.paired && CompanionClient.eventsConnected
    // Cette action pose une question (jeu ouvert, PC à éteindre) avant d'agir.
    function powerAsks(key) { return runningName() !== "" && companionLive || key === "poweroff" && canPowerOffPc }
    // « Éteindre le PC » avec un jeu ouvert : il est fermé d'abord, proprement (onGameQuitDone).
    property var afterGameQuit: null

    // --- Extinction et redémarrage (MotionExtinction) : l'animation, puis logind ---
    property bool bootHidden: true       // jusqu'au dépliement du O (BootUnfold)
    property string shutdownAction: ""
    function shutDown(key) {
        if (shutdownScreen.active) return
        shutdownAction = key
        homeScreen.leaveStyle = "collapse"
        var tile = shelfModel.count > 0 ? shelfModel.get(Math.min(homeScreen.currentIndex, shelfModel.count - 1)) : null
        shutdownScreen.origin = homeScreen.activeThumbRect
        shutdownScreen.cover = tile ? (tile.cover || tile.boxart || "") : ""
        shutdownScreen.status = key === "reboot" ? qsTr("Redémarrage…") : ""
        shutdownScreen.start()
    }

    function cancelShutdown() {
        if (!shutdownScreen.active) return
        console.info("[console-ui] Alimentation : " + shutdownAction + " sans effet, retour à l'accueil")
        homeScreen.returnStyle = "wake"
        homeScreen.leaveStyle = "spread"
        shutdownScreen.active = false
        refocus()
    }

    // --- Fermeture du jeu après inactivité ---
    // L'écran de veille couvre un jeu ouvert sur le PC : il y est fermé après
    // consoleConfig.closeGameMinutes (0 = jamais), comme par « Quitter ». Le réveil (toute
    // touche) annule ; s'il a été fermé, un toast le dit au réveil.
    readonly property bool closeCountdown: sleepScreen.asleep && runningGame !== "" && consoleConfig.closeGameMinutes > 0
    property var gameCloseAt: null      // date prévue de la fermeture (écran de veille), null sinon
    property string closedWhileAsleep: ""
    property int closeGameDelay: consoleConfig.closeGameMinutes * 60000   // ms (les tests l'abrègent)
    onCloseCountdownChanged: gameCloseAt = closeCountdown ? new Date(Date.now() + closeGameDelay) : null
    Timer {
        interval: home.closeGameDelay
        running: home.closeCountdown
        onTriggered: {
            console.info("[console-ui] " + home.runningGame + " fermé après " + home.closeGameDelay / 60000 + " min de veille")
            home.closedWhileAsleep = home.runningGame
            home.quitRunningGame()
        }
    }

    // --- Mise en veille et réveil (MotionVeille) ---
    // L'accueil s'efface, le point s'éteint, puis la veille du système ; au réveil (logind, ou
    // une touche si la veille n'a pas eu lieu), l'accueil revient en cascade.
    property bool sleeping: false        // l'accueil est caché (comme sous un jeu)
    function sleepConsole() {
        if (homeScreen.napping) return
        Sounds.play("sleep")
        focusBeforeSleep = home.Window.activeFocusItem   // rendu au réveil (LOG-04)
        homeScreen.napping = true
        sleepHide.restart()
        sleepGo.restart()
    }
    function wakeConsole() {
        if (!homeScreen.napping) return
        sleepHide.stop()
        sleepGo.stop()
        Sounds.play("wake")
        homeScreen.returnStyle = "wake"
        homeScreen.napping = false
        sleeping = false
        var item = home.focusBeforeSleep
        home.focusBeforeSleep = null
        if (item && item.visible) item.forceActiveFocus()
        else refocus()
        rearmSleep()
    }
    Timer { id: sleepHide; interval: Theme.sleepFade; onTriggered: home.sleeping = true }
    Timer { id: sleepGo; interval: Theme.sleepAfter; onTriggered: SystemStatus.power("suspend") }
    Connections {
        target: InputStatus
        enabled: homeScreen.napping
        // (la veille n'a pas eu lieu : une touche, après le temps de l'animation, réveille ;
        // le Timer suit l'horloge monotone, pas l'heure civile qu'un changement d'heure déplace)
        function onActivity() { if (!sleepGo.running) home.wakeConsole() }
    }
    readonly property string powerHeader: {
        var d = SystemStatus.batteryDetails || {}
        if (SystemStatus.batteryPercent < 0) return ""
        var minutes = d.minutes
        if (SystemStatus.charging || !(minutes > 0))
            return qsTr("Batterie %1 %").arg(SystemStatus.batteryPercent)
        var life = minutes < 60 ? qsTr("%1 min").arg(minutes)
                 : qsTr("%1 h %2").arg(Math.floor(minutes / 60)).arg(("0" + minutes % 60).slice(-2))
        return qsTr("Batterie %1 % · environ %2").arg(SystemStatus.batteryPercent).arg(life)
    }

    // Batterie très faible (5 %, hors charge) : l'île le dit, puis la veille au bout de 2 min si la
    // console n'est toujours pas branchée (dans le jeu, streammenu fait de même).
    readonly property bool batteryCritical: SystemStatus.batteryPercent >= 0 && !SystemStatus.charging
                                            && SystemStatus.batteryPercent <= Theme.batteryCritical
    onBatteryCriticalChanged: {
        if (!batteryCritical) return criticalSleep.stop()
        homeScreen.notify({ icon: "battery", accent: true,
                            title: qsTr("Batterie très faible · %1 %").arg(SystemStatus.batteryPercent),
                            text: qsTr("Mise en veille dans 2 min") })
        criticalSleep.restart()
    }
    Timer {
        id: criticalSleep
        interval: Theme.batteryCriticalSleep
        onTriggered: if (home.batteryCritical && SystemStatus.powerActions.indexOf("suspend") >= 0) {
            console.info("[console-ui] Batterie très faible : mise en veille")
            SystemStatus.power("suspend")
        }
    }

    function homeMenuChosen(key) {
        var running = runningName()
        if (key === "profiles") {
            Qt.callLater(openWhoPlays)
        } else if (key === "resume") {
            var index = findAppIndexByName(running)
            if (index >= 0) launchApp(index)
        } else if (key === "quit") {
            confirmDialog.ask(qsTr("Quitter %1 ?").arg(running),
                              qsTr("Toute progression non sauvegardée sera perdue."),
                              qsTr("Quitter"), function() { home.quitRunningGame() }, qsTr("Fermeture du jeu"))
        } else if (key === "app") {
            console.info("[console-ui] Quitter CocoOS")
            Qt.quit()                       // (un jeu ouvert le reste sur le PC, comme « Le laisser ouvert »)
        } else if (key === "power") {
            Qt.callLater(powerMenu.open)    // (après la fermeture du menu Home, qui rend la manette à l'accueil)
        } else if (key === "suspend") {
            SystemStatus.power("suspend")
        } else if (key === "reboot" || key === "poweroff") {
            // Comme le menu d'alimentation : l'animation d'extinction, et un jeu encore ouvert sur
            // le PC fait poser la question (qui sert alors de confirmation).
            if (powerAsks(key))
                Qt.callLater(function() { home.powerAction(key) })
            else if (key === "reboot")
                confirmDialog.ask(qsTr("Redémarrer la console ?"), "", qsTr("Redémarrer"),
                                  function() { home.powerAction("reboot") }, qsTr("Redémarrage"))
            else
                confirmDialog.ask(qsTr("Éteindre la console ?"), "", qsTr("Éteindre"),
                                  function() { home.powerAction("poweroff") }, qsTr("Extinction"))
        }
    }

    property int afterQuitAppId: -1    // jeu à lancer sur le modèle courant après confirmation du PC
    function quitRunningGame() {
        if (!appModel) return
        homeScreen.toast(qsTr("Fermeture de %1…").arg(appModel.getRunningAppName()))
        // Pendant la fermeture (jusqu'à ~8 s sur le PC), l'accueil ne propose plus ce jeu : ni
        // « Reprendre » ni une seconde fermeture (refusée par le PC : 409).
        markClosing(20000)
        quitting = true
        closeRunningGame()
    }
    // L'app Apollo lance le jeu détaché : fermée par Moonlight seul, elle laisserait le jeu
    // tourner sur le PC. Le Companion le ferme d'abord (onGameQuitDone) ; sans lui, Moonlight.
    function closeRunningGame() {
        launchLog("fermeture du jeu demandée")
        if (CompanionClient.paired && CompanionClient.eventsConnected) CompanionClient.quitGame()
        else appModel.quitRunningApp()
    }
    Connections {
        target: ComputerManager
        function onQuitAppCompleted(error) {
            home.launchLog("PC sans jeu en cours" + (error ? " (erreur : " + error + ")" : ""))
            home.quitting = false
            if (streamCurtain.waiting) streamCurtain.dismiss()
            if (error !== undefined && error !== null) {
                home.afterQuitAppId = -1
                home.closedGame = ""            // toujours ouvert : l'accueil le propose de nouveau
                homeScreen.toast(qsTr("Le jeu n'a pas pu être fermé."))
                return
            }
            Sounds.play("quit_game")
            if (home.afterQuitAppId < 0 || !home.appModel || home.appModel.getRunningAppId() !== 0) return
            var id = home.afterQuitAppId
            home.afterQuitAppId = -1
            for (var i = 0; i < appViewer.count; i++) {
                var app = appViewer.objectAt(i)
                if (app && app.appid === id) return home.launchApp(i)
            }
        }
    }

    // --- Réveil du PC (Wake-on-LAN) ---
    // PC connu (adresse MAC) mais hors ligne : la console l'allume elle-même, une fois
    // d'office peu après le démarrage, puis avant tout lancement et à la demande (A)
    // sur l'écran de recherche.
    property bool waking: false          // réveil envoyé, on attend que le PC réponde
    property bool wakeFailed: false      // il n'a pas répondu à temps
    property bool autoWakeDone: false
    property bool hostJustWoke: false    // « … est en ligne » dans la pastille
    Timer { id: justWoke; interval: Theme.hostOnlineShow; onTriggered: home.hostJustWoke = false }

    // La pastille du PC (StatusBar.hostState) et l'état « PC hors ligne » de l'accueil : connu,
    // appairé, hors ligne, et ni réveillable ni en train de se réveiller (EtatHorsLigne). En
    // veille : réveillable, le carrousel reste tel quel et A le réveille en lançant le jeu.
    readonly property bool hostKnownOffline: activeHostName !== "" && activeHostPaired && !activeHostOnline
                                             && !activeHostStatusUnknown
    readonly property string hostState: activeHostOnline ? (hostJustWoke ? "online" : "")
        : waking ? "waking"
        : !hostKnownOffline ? ""
        : activeHostWakeable && !wakeFailed ? "asleep" : "offline"
    readonly property bool hostOffline: hostState === "offline" && !libraryEmpty

    // EtatHorsLigne : A réveille le PC (ou, sans réveil possible, refuse).
    function wakeFromOffline() {
        if (!activeHostWakeable) {
            homeScreen.offline.refuse()
            Sounds.play("deny")
            return
        }
        Sounds.play("select")
        wakeHost(true)
    }

    // `byUser` : demandé (et non d'office au démarrage) : sons du réveil (MotionReveilPC).
    function wakeHost(byUser) {
        if (activeComputerIndex < 0 || !activeHostWakeable || activeHostOnline) return
        console.info("[console-ui] Réveil de \"" + activeHostName + "\"")
        if (byUser) {
            Sounds.play("host_wake_send")
            if (!launchScreen.active) Sounds.play("connecting_loop")
        }
        var again = wakeFailed
        waking = true
        wakeFailed = false
        wakeTimeout.restart()
        sendWake(byUser === true, again)
    }
    // Le relais d'abord s'il y en a un, sinon (ou s'il ne répond pas) le paquet de la console. `again` : le
    // réveil d'avant n'a rien donné, les deux.
    function sendWake(byUser, again) {
        relayWaking = false
        if (!relayActive) return computerModel.wakeComputer(activeComputerIndex)
        var host = activeHostName
        powerRelay.wake(function(ok) {
            if (host !== activeHostName || activeHostOnline) return
            if (!ok || again) computerModel.wakeComputer(activeComputerIndex)
            if (!ok && byUser) homeScreen.toast(qsTr("Le relais ne répond pas : réveil envoyé par la console seule."))
            // Éteint, puis en ligne après sa seule demande : le relais sait allumer ce PC.
            if (ok && !again && !relayInfo.proven) powerRelay.machines(powerRelay.address, function(list) {
                relayWaking = waking && !!list && list.some(function(m) { return m.name === powerRelay.machine && !m.on })
            })
        })
    }

    // --- Relais d'alimentation (Réglages › PC et streaming) ---
    readonly property var relayInfo: Library.parse(consoleConfig.powerRelay, {})
    readonly property bool relayActive: powerRelay.ready && activeHostName !== "" && relayInfo.host === activeHostName
    // Éteindre le PC d'ici : seulement si le relais l'a déjà rallumé (loin de la maison, il resterait éteint).
    readonly property bool canPowerOffPc: relayActive && relayInfo.proven === true && activeHostOnline
    property bool relayWaking: false     // le réveil en cours ne tient qu'au relais
    property PowerRelay powerRelay: PowerRelay {
        address: home.relayInfo.address || ""
        machine: home.relayInfo.machine || ""
    }
    function saveRelay(info) {
        consoleConfig.powerRelay = JSON.stringify(info)
        pickActiveComputer()                // (réveillable ou non : l'accueil le dit)
        if (settingsScreen.opened) refreshSettings()
    }
    // Ce que devient une demande au relais : sous sa ligne dans les Réglages (ils couvrent l'accueil), sinon en toast.
    property string relayNotice: ""
    function relaySays(text) {
        if (!settingsScreen.opened) return homeScreen.toast(text)
        relayNotice = text
        refreshSettings()
    }
    // L'adresse saisie ; vide : plus de relais.
    function setRelayAddress(text) {
        if (text.trim() === "") {
            saveRelay({})
            relaySays(qsTr("Relais retiré."))
            return
        }
        var address = powerRelay.clean(text)
        if (address === "") {
            relaySays(qsTr("Cette adresse n'est pas valable."))
            Sounds.play("deny")
            return
        }
        relaySays(qsTr("Recherche du relais…"))
        powerRelay.machines(address, function(list) {
            if (!list || list.length === 0) {
                relaySays(list ? qsTr("Ce relais ne connaît aucune machine : ajoutez d'abord le PC dans LAN Panel.")
                               : qsTr("Aucun relais ne répond à cette adresse."))
                Sounds.play("deny")
                return
            }
            relayMenu.address = address
            if (list.length === 1) return chooseRelayMachine(list[0].name)
            relayMenu.actions = list.map(function(m) { return { label: m.name, key: m.name } })
            relayMenu.open()
        })
    }
    function chooseRelayMachine(name) {
        var same = relayInfo.address === relayMenu.address && relayInfo.machine === name && relayInfo.host === activeHostName
        saveRelay({ address: relayMenu.address, machine: name, host: activeHostName, proven: same && relayInfo.proven === true })
        relaySays(qsTr("Relais prêt : il allumera %1.").arg(activeHostName))
        Sounds.play("select")
    }
    // Éteint le PC, puis `then()` ; refusé ou sans réponse : rien d'autre ne se passe, et la console le dit.
    function powerOffPc(then) {
        var host = activeHostName
        console.info("[console-ui] Extinction de \"" + host + "\" par le relais")
        relaySays(qsTr("Extinction de %1…").arg(host))
        powerRelay.shutdown(function(ok) {
            if (ok) { if (then) then(); return }
            relaySays(qsTr("%1 est resté allumé : le relais ne répond pas.").arg(host))
            Sounds.play("deny")
        })
    }

    Timer {
        id: autoWake
        interval: Theme.autoWakeDelay
        running: !home.autoWakeDone && home.activeComputerIndex >= 0
                 && home.activeHostWakeable && !home.activeHostOnline
        onTriggered: {
            home.autoWakeDone = true
            home.wakeHost()
        }
    }
    Timer {
        id: wakeTimeout
        interval: Theme.wakeTimeout
        onTriggered: {
            home.waking = false
            home.wakeFailed = true
            if (!launchScreen.active) Sounds.stop("connecting_loop")
            if (home.launchWaking)
                home.launchFailed("")
        }
    }
    onActiveHostOnlineChanged: {
        maybeStartPairing()
        Qt.callLater(rebuildShelf)          // les jeux à télécharger suivent l'état du PC
        if (!activeHostOnline) {
            afterQuitAppId = -1
            if (launchIndex >= 0 && !launchWaking) launchFailed("")
            return
        }
        // Il a répondu : le réveil d'office a fait son temps. Éteint plus tard (d'ici, d'un téléphone,
        // sur place), le PC le reste : la console ne le rallume plus d'elle-même.
        autoWakeDone = true
        // Il vient de se réveiller : « PC-Salon est en ligne », un instant (MotionReveilPC).
        if (waking) {
            companionDue = Date.now() + Theme.companionBoot
            if (relayWaking) saveRelay(Object.assign({}, relayInfo, { proven: true }))
            hostJustWoke = true
            justWoke.restart()
            if (!launchScreen.active) {
                Sounds.stop("connecting_loop")
                Sounds.play("host_online")
            }
        }
        waking = false
        relayWaking = false
        wakeFailed = false
        wakeTimeout.stop()
        if (launchWaking)
            companionWait.restart()
    }
    // Le PC réveillé répond (Apollo) : le Companion, s'il est appairé, n'arrive qu'un peu après lui.
    // Jusqu'à `companionDue`, un lancement l'attend, sinon il partirait en direct : le bureau de Windows
    // à l'écran au lieu de l'écran de lancement, et personne pour suivre la partie.
    property double companionDue: 0
    function companionBooting() {
        return activeHostOnline && CompanionClient.paired && !CompanionClient.eventsConnected && Date.now() < companionDue
    }
    Timer {
        id: companionWait
        interval: 250
        repeat: true
        onTriggered: {
            if (!home.companionBooting()) {
                stop()
                home.resumeLaunchAfterWake()
            }
        }
    }

    // --- Lancement d'un jeu ---
    // A enfonce le bouton Jouer, puis LaunchScreen s'ouvre par-dessus l'accueil. Le
    // flux Moonlight ne démarre que lorsque l'hôte est prêt (tout de suite en
    // lancement direct, au READY du Companion sinon) ET que l'écran a fini de s'ouvrir.
    property var launchModel: null        // modèle et jeu visés au début du lancement
    property string launchHost: ""
    property int launchAppId: -1
    property int launchIndex: -1         // jeu en cours de lancement, -1 sinon
    property bool launchResume: false    // il tourne déjà sur le PC : on reprend
    property bool launchCompanion: false   // lancé par le Companion : le rideau du flux attend le jeu (StreamMenu)
    property bool launchReady: false     // l'hôte est prêt
    property bool launchOpened: false    // LaunchScreen couvre l'écran
    property bool streamStarted: false   // le flux a démarré : au retour, son de retour
    property bool streamLost: false      // …et il a été coupé : au retour, on relance
    property int reconnectTries: 0       // > 0 : reconnexion en cours
    property bool launchWaking: false    // le PC dormait : le lancement attend son réveil
    property int lastLaunchIndex: -1     // dernier jeu lancé (Réessayer après un échec)
    // Mesures du lancement et de la sortie (journal : « [launch] ») : temps depuis l'appui sur A,
    // et l'heure absolue, la même que la « première image du flux » de streammenu.cpp.
    property double launchT0: 0
    function launchLog(step) {
        var now = Date.now()
        console.info("[launch] t=" + now + " +" + (launchT0 > 0 ? now - launchT0 : 0) + " ms : " + step)
    }
    // Les images figées de l'écran de lancement (fil GUI bloqué), pour le rapport de friction.
    FrameAnimation {
        running: launchScreen.active
        onTriggered: if (frameTime > 0.05) home.launchLog("image figée " + Math.round(frameTime * 1000) + " ms")
    }

    // Le PC signale une mise à jour en attente (GameInfo.updateRequired) : le bouton A dit
    // « Mettre à jour », et le lancement l'accepte sans redemander. Pas pour un jeu déjà ouvert.
    function updatePending(info, app) {
        return !!info && info.updateRequired === true && info.isInstalled !== false && !(app && app.running)
    }
    property bool launchUpdateKnown: false
    property string launchGameId: ""                // gameId du Companion du lancement en cours (vide : direct)
    property bool launchPhantomCancelled: false     // session fantôme du PC déjà annulée pour ce lancement

    // Codes LAUNCH_ERROR (protocol.md §3) : le message du PC n'est qu'une note de débogage en
    // français, gardée dans le journal.
    function launchErrorText(code, detail) {
        var pc = launchHost || activeHostName
        if (code === "SESSION_ACTIVE" && detail)
            return qsTr("%1 est encore ouvert sur %2. Fermez-le, puis réessayez.").arg(detail).arg(pc)
        switch (code) {
        case "UPDATE_FAILED": return qsTr("Steam n'a pas pu mettre le jeu à jour sur %1. Réessayez dans un instant.").arg(pc)
        case "LAUNCH_TIMEOUT": return qsTr("Le jeu ne s'est pas ouvert sur %1.").arg(pc)
        case "SESSION_ACTIVE": return qsTr("Un autre jeu est déjà en cours sur %1.").arg(pc)
        case "GAME_NOT_INSTALLED": return qsTr("Ce jeu n'est plus installé sur %1.").arg(pc)
        case "APOLLO_UNAVAILABLE":
        case "PLAYNITE_UNAVAILABLE": return qsTr("%1 n'est pas encore prêt à lancer des jeux. Réessayez dans un instant.").arg(pc)
        default: return qsTr("%1 n'a pas pu ouvrir le jeu. Réessayez dans un instant.").arg(pc)
        }
    }

    function findAppIndexByName(name) {
        for (var i = 0; i < appViewer.count; i++) {
            var it = appViewer.objectAt(i)
            if (it && it.name === name) return i
        }
        return -1
    }

    function humanSize(bytes) {
        if (!bytes || bytes <= 0) return ""
        var u = [qsTr("o"), qsTr("Ko"), qsTr("Mo"), qsTr("Go"), qsTr("To")]
        var i = 0; var v = bytes
        while (v >= 1024 && i < u.length - 1) { v /= 1024; i++ }
        return (i >= 2 ? v.toLocaleString(Qt.locale(english ? "en_US" : "fr_FR"), "f", 1) : Math.round(v)) + " " + u[i]
    }

    // --- Micro (docs/design/micro/SPEC.md) : à l'accueil, l'île et la barre d'état ---
    readonly property var mic: CompanionClient.mic
    readonly property bool micReady: !!mic && mic.supported && mic.sending
    property bool micPreviewOnly: false
    readonly property bool micSimulation: micPreviewOnly || !mic || !mic.supported
    readonly property var settingsMic: micSimulation ? simulatedMic : mic
    // Sans PC compatible : état de présentation uniquement. Jamais transmis au backend audio.
    QtObject {
        id: simulatedMic
        property bool sending: true
        property bool muted: false
        property real gain: 0.7
        property real levelDb: muted || gain <= 0 ? -90 : -11 + 20 * Math.log(gain) / Math.LN10
        property real peakDb: levelDb + 3.2
        property int levelState: levelDb < -60 ? 0 : levelDb < -24 ? 1 : levelDb < -9 ? 2 : levelDb < -3 ? 3 : 4
        property bool monitoring: false
        property int source: 0
        property int hostReceiving: 0
        property bool badge: true
        property bool voiceAlert: true
        function setMonitoring(on) { monitoring = on && !muted; return monitoring }
    }
    property var devShots: []
    property double devShotStart: Date.now()
    Timer {
        id: devShot
        interval: 50; repeat: true
        onTriggered: {
            while (home.devShots.length > 0 && Date.now() - home.devShotStart >= home.devShots[0].ms) {
                var file = home.devShots.shift().file
                home.grabToImage(function(result) {
                    console.info("[console-ui] Capture " + file + " : " + result.saveToFile(file))
                })
            }
            if (home.devShots.length === 0) stop()
        }
    }
    // Développement : COCOOS_AUTOLAUNCH="Garry's Mod" lance ce jeu une fois, dès que l'accueil, le
    // PC et le Companion sont prêts (mesures de scripts/dev/auto-launch.sh, sans manette).
    Timer {
        id: devLaunch
        property string game: SystemStatus.env("COCOOS_AUTOLAUNCH")
        interval: 1000; repeat: true
        running: game !== ""
        property int ticks: 0
        onTriggered: {
            if (++ticks % 10 === 0)
                console.info("[launch] auto : en attente (accueil " + bootSplash.done + "/" + home.onTop + ", PC "
                             + home.activeHostOnline + ", Companion " + CompanionClient.eventsConnected + ", "
                             + appViewer.count + " apps)")
            if (!bootSplash.done || !home.onTop || !home.activeHostOnline || !CompanionClient.eventsConnected) return
            for (var i = 0; i < appViewer.count; i++) {
                var item = appViewer.objectAt(i)
                if (item && item.name === game) {
                    stop()
                    home.launchApp(i)
                    return
                }
            }
        }
    }
    // Développement : COCOOS_FRAMES=1 dit chaque 5 s combien d'images ont été dessinées et
    // d'activités reçues (une animation qui tourne au repos redessine tout l'écran).
    property int devFrames: 0
    property int devActivity: 0
    Connections {
        target: SystemStatus.env("COCOOS_FRAMES") === "1" ? home.Window.window : null
        function onFrameSwapped() { home.devFrames++ }
    }
    Connections {
        target: SystemStatus.env("COCOOS_FRAMES") === "1" ? InputStatus : null
        function onActivity() { home.devActivity++ }
    }
    Timer {
        interval: 5000; repeat: true; running: SystemStatus.env("COCOOS_FRAMES") === "1"
        onTriggered: {
            console.info("[console-ui] images " + home.devFrames + ", activité " + home.devActivity
                         + ", repos " + !homeScreen.lively)
            if (home.devFrames > 100)
                console.info("[console-ui] animations : " + SystemStatus.runningAnimations(home.Window.window).join(" | "))
            home.devFrames = 0; home.devActivity = 0
        }
    }
    // Copie du dernier état annoncé, pas une liaison vers la valeur courante.
    property bool micSeenMuted: false
    property bool micSeenHeadset: false
    property int micSeenReceiving: 0
    Connections {
        target: home.mic
        function onChanged() {
            // La touche micro du système (KDE, PipeWire) coupe le micro même sans PC qui le reçoit :
            // l'île le montre toujours ; elle ne nomme le PC que s'il reçoit vraiment le micro.
            if (home.mic.muted !== home.micSeenMuted) {
                console.info("[console-ui] Micro " + (home.mic.muted ? "coupé" : "activé"))
                var host = home.activeHostName
                var heard = home.micReady && host !== ""
                homeScreen.notify(home.mic.muted
                    ? { icon: "mic-off", sound: "mic_off", title: qsTr("Micro coupé"), text: heard ? qsTr("%1 ne vous entend plus").arg(host) : "" }
                    : { icon: "mic", sound: "mic_on", accent: true, title: qsTr("Micro activé"), text: heard ? qsTr("%1 vous entend").arg(host) : "" })
            }
            if (home.micReady && home.mic.headset !== home.micSeenHeadset) {
                homeScreen.notify(home.mic.headset
                    ? { icon: "headset", title: qsTr("Micro du casque"), text: qsTr("Casque branché · le son et le micro passent par le casque") }
                    : { icon: "headset", title: qsTr("Micro de la console"), text: qsTr("Casque débranché · le micro intégré reprend") })
            }
            // E4 et E5 : 2 ne reçoit pas, 1 reçoit (MicController::HostReceiving).
            if (home.micReady && home.mic.hostReceiving !== home.micSeenReceiving) {
                if (home.mic.hostReceiving === 2) {
                    homeScreen.notify({ icon: "mic-off", title: qsTr("%1 ne reçoit pas le micro").arg(home.activeHostName),
                                        text: qsTr("Le jeu continue sans micro. Réessayez depuis le menu en jeu.") })
                } else if (home.mic.hostReceiving === 1 && home.micSeenReceiving === 2) {
                    homeScreen.notify({ icon: "mic", accent: true, title: qsTr("Micro rétabli"),
                                        text: qsTr("%1 vous entend à nouveau").arg(home.activeHostName) })
                }
            }
            home.micSeenMuted = home.mic.muted
            home.micSeenHeadset = home.mic.headset
            home.micSeenReceiving = home.mic.hostReceiving
            if (settingsScreen.opened) home.refreshSettings()
        }
    }
    // M'écouter et le niveau : seulement sur la page Micro des Réglages (SPEC §6.4).
    readonly property bool micSettingsShown: settingsScreen.opened && onTop && visible
                                         && !sleepScreen.asleep && !sleeping && !homeScreen.napping
                                         && !launchScreen.active && !streamCurtain.covering && !shutdownScreen.active
                                         && !micPreview.opened
                                         && Qt.application.state === Qt.ApplicationActive
                                         && !!settingsPages[settingsScreen.page] && settingsPages[settingsScreen.page].key === "mic"
    // (la première configuration montre aussi le niveau du micro, sur sa page Bibliothèque)
    readonly property bool micPageShown: (micSettingsShown && !micSimulation)
                                         || (setupFlow.shown && setupFlow.step === "library" && onTop && !!mic)
    onMicSettingsShownChanged: if (!micSettingsShown) simulatedMic.monitoring = false
    onMicPageShownChanged: {
        if (!mic) return
        mic.setMonitorContext(micPageShown ? 2 : 0)
        mic.setObserved(micPageShown)
    }
    readonly property var micSourceLabels: [qsTr("Automatique · casque si branché"), qsTr("Micro de la console"), qsTr("Micro du casque")]
    function openMicSource() {
        micSourceMenu.actions = micSourceLabels.map(function(label, index) { return { label: label, key: index } })
        micSourceMenu.open()
        micSourceMenu.focusedButton = settingsMic.source
    }
    // E1 : une seule fois, à l'accueil, juste avant le premier flux qui envoie le micro.
    property int micIntroIndex: -1
    function micIntroChosen(key) {
        var index = micIntroIndex
        micIntroIndex = -1
        mic.introShown = true
        if (key === "settings") openSettings("mic")
        else if (index >= 0) launchApp(index)
    }

    function launchApp(index) {
        if (!appModel || afterQuitAppId >= 0) return
        if (quitting) {                 // un jeu se ferme sur le PC : celui-ci part juste après
            var next = appViewer.objectAt(index)
            if (!next) return
            afterQuitAppId = next.appid
            homeScreen.toast(qsTr("%1 se lancera après la fermeture.").arg(next.name))
            return
        }
        if (launchIndex >= 0 || launchScreen.active) return   // un lancement est déjà en cours
        if (micReady && !mic.introShown) {
            micIntroIndex = index
            micIntro.message = qsTr("%1 entend le micro de la console : chat vocal, jeux, appels. Coupez-le à tout moment avec le bouton micro.").arg(activeHostName)
            micIntro.actions = [ { label: qsTr("Compris"), key: "ok" }, { label: qsTr("Réglages du micro"), key: "settings" } ]
            micIntro.open()
            return
        }
        var item = appViewer.objectAt(index)
        if (!item) return
        launchT0 = Date.now()
        launchLog("A sur " + item.name)
        launchModel = appModel
        launchHost = activeHostName
        launchAppId = item.appid

        // PC éteint : on le réveille d'abord, l'écran de lancement en première étape. Tout juste réveillé :
        // la même étape, le temps que son Companion arrive.
        var booting = companionBooting()
        if ((!activeHostOnline && activeHostWakeable) || booting) {
            launchIndex = index
            lastLaunchIndex = index
            launchWaking = true
            launchResume = false
            launchReady = false
            launchOpened = false
            launchScreen.image = homeScreen.backdrop
            setLaunchOrigin(index)
            launchScreen.steps = wakeSteps(item.name)
            launchScreen.step = 0
            launchScreen.progress = -1
            launchScreen.cancellable = true
            if (booting) companionWait.restart()
            else wakeHost()
            Sounds.play("launch")
            homeScreen.pressed = true
            launchPress.start()
            return
        }

        // PC injoignable et impossible à réveiller : pas de session vers une adresse vide
        // (« Host not found (Error 3) ») ; on l'attend un instant, puis l'échec (MotionEchec).
        if (!activeHostOnline) {
            launchScreen.image = homeScreen.backdrop
            setLaunchOrigin(index)
            reachHost(index)
            Sounds.play("launch")
            homeScreen.pressed = true
            launchPress.start()
            return
        }

        // Un AUTRE jeu tourne déjà sur le host : demander confirmation
        // (équivalent console du quitAppDialog de AppView.qml). Chemin direct.
        var runningId = home.runningId()
        if (runningId !== 0 && runningId !== item.appid) {
            var confirmedModel = appModel
            confirmDialog.ask(qsTr("Un jeu est déjà en cours"),
                              qsTr("%1 est en cours sur votre PC. Le fermer et lancer %2 ? Toute progression non sauvegardée sera perdue.")
                                  .arg(appModel.getRunningAppName()).arg(item.name),
                              qsTr("Fermer et jouer"), function() {
                                  if (home.appModel === confirmedModel && item && appViewer.objectAt(index) === item
                                          && confirmedModel.getRunningAppId() === runningId) home.quitAndLaunch(index)
                              }, qsTr("C'est parti"))
            return
        }

        beginLaunch(index, false, false)
        Sounds.play("launch")
        homeScreen.pressed = true
        launchPress.start()
    }

    // « Réveil de PC-Salon… », « Lancement de Minecraft… » (MotionLancement).
    function wakeSteps(game) {
        return [qsTr("Réveil de %1…").arg(activeHostName), qsTr("Lancement de %1…").arg(game)]
    }

    // États et départ du lancement. `afterWake` : l'écran est déjà ouvert sur l'état du
    // réveil, qui est fait ; `kept` : il est déjà ouvert (Réessayer, après un échec).
    function beginLaunch(index, afterWake, kept) {
        var item = appViewer.objectAt(index)
        if (!item) return
        // Chemin Companion = LE différenciateur : POST /v1/launch → (maj si besoin)
        // → READY → stream. On NE démarre PAS le stream nous-mêmes ici (§4 host).
        // Repli direct si le Companion est absent ou ne connaît pas ce jeu.
        var gameId = CompanionClient.paired && CompanionClient.eventsConnected
                     ? CompanionClient.gameIdForName(item.name) : ""
        var runningId = home.runningId()

        launchIndex = index
        lastLaunchIndex = index
        launchResume = runningId === item.appid
        closedGame = ""   // ce qu'on lance maintenant n'est plus « fermé »
        launchCompanion = gameId !== ""
        launchReady = gameId === ""
        launchUpdateKnown = gameId !== "" && !launchResume && updatePending(companionGames[item.name.toLowerCase()], null)
        launchGameId = gameId
        launchPhantomCancelled = false
        if (!afterWake && !kept) {
            launchOpened = false
            launchScreen.image = homeScreen.backdrop
            setLaunchOrigin(index)
        }
        launchScreen.steps = (afterWake ? [launchScreen.steps[0]] : [])
            .concat(gameId !== "" ? [qsTr("Préparation de %1…").arg(activeHostName)] : [])
            .concat([
                launchResume ? qsTr("Reprise de %1…").arg(item.name) : qsTr("Lancement de %1…").arg(item.name),
                qsTr("Connexion au flux vidéo…")
            ])
        launchScreen.step = afterWake ? 1 : 0
        launchScreen.progress = -1
        launchScreen.cancellable = gameId !== ""
        if (gameId !== "")
            CompanionClient.launch(gameId)
        maybeStartStream()
    }

    // L'écran de lancement grandit depuis la vignette, si c'est bien le jeu
    // sélectionné sur l'étagère (pas une reprise depuis le menu Home).
    function setLaunchOrigin(appIndex) {
        var selected = shelfModel.count > 0 ? shelfModel.get(Math.min(homeScreen.currentIndex, shelfModel.count - 1)) : null
        var fromShelf = selected !== null && selected.appIndex === appIndex
        launchScreen.origin = fromShelf ? homeScreen.activeThumbRect : Qt.rect(0, 0, 0, 0)
        launchScreen.thumbnail = fromShelf ? (selected.cover || selected.boxart) : ""
        var item = appViewer.objectAt(appIndex)
        launchScreen.title = item ? item.name : ""
    }

    function resumeLaunchAfterWake() {
        if (!launchWaking) return
        launchWaking = false
        var index = launchIndex
        var item = index >= 0 && index < appViewer.count ? appViewer.objectAt(index) : null
        if (!appModel || appModel !== launchModel || activeHostName !== launchHost
                || !activeHostOnline || !item || item.appid !== launchAppId) {
            launchFailed("")
            return
        }
        launchIndex = -1
        beginLaunch(index, true, false)
    }

    Timer {
        id: launchPress
        interval: Theme.launchPress
        onTriggered: {
            homeScreen.leaveStyle = "spread"
            homeScreen.returnStyle = "game"
            launchScreen.open()
            if (updateDialog.opened) updateDialog.forceActiveFocus()
        }
    }

    // Démarre la session Moonlight (page StreamSegue d'origine, cachée sous
    // LaunchScreen) dès que l'hôte est prêt et que l'écran de lancement est en place.
    function maybeStartStream() {
        if (launchIndex < 0 || launchWaking || !launchReady || !launchOpened) return
        var index = launchIndex
        var item = index < appViewer.count ? appViewer.objectAt(index) : null
        if (!appModel || appModel !== launchModel || activeHostName !== launchHost
                || !activeHostOnline || !item || item.appid !== launchAppId) {
            launchFailed("")
            return
        }
        launchIndex = -1
        launchLog("ouverture du flux")
        if (item)
            applyGameProfile(item.name)     // (remis par endLaunch)
        var streamHost = activeHostName
        var streamAddress = SystemStatus.hostAddress(ComputerManager, streamHost)
        var session = appModel.createSessionForApp(launchAppId)
        if (!session) return launchFailed("")     // (l'app vient de disparaître du PC)
        prepareStreamMenu(item ? item.name : "")
        if (item)
            markPlayed(item.name)

        // Dernier état : « Connexion au flux vidéo… ».
        launchScreen.cancellable = false
        launchScreen.progress = -1
        launchScreen.step = launchScreen.steps.length - 1
        // Moonlight fige l'interface pendant qu'il prépare son décodeur : l'écran
        // de lancement reste immobile jusqu'à la première étape de connexion.
        launchScreen.frozen = true
        watchSession(session)

        var component = Qt.createComponent("qrc:/gui/StreamSegue.qml")
        stackView.push(component.createObject(stackView, {
            "appName": item ? item.name : "",
            "session": session,
            "isResume": launchResume
        }))
    }

    // Une session de flux, d'où qu'elle vienne. Ses erreurs s'affichent chez nous : avant le
    // flux, l'écran de lancement les dit (MotionEchec) ; en pleine partie, on relance.
    function watchSession(session) {
        var streamHost = activeHostName
        var streamAddress = SystemStatus.hostAddress(ComputerManager, streamHost)
        var failure = ""
        var startedAt = 0
        session.stageStarting.connect(function() { launchScreen.frozen = false })
        session.stageFailed.connect(function(stage, errorCode) {
            failure = qsTr("La connexion au flux a échoué (%1, erreur %2).").arg(stage).arg(errorCode)
        })
        session.displayLaunchError.connect(function(text) { failure = text })
        session.connectionStarted.connect(function() {
            home.launchLog("passage de l'écran de lancement au flux")
            home.streamStarted = true
            startedAt = Date.now()
            micDuringStream(session, streamHost, streamAddress)
            // Le flux garde l'écran de lancement jusqu'au jeu (StreamMenu, qui sonne « prêt » quand il
            // paraît) : ni anneau plein ni son ici. Après une coupure, le son est aussi à lui (« rétabli »).
            if (launchScreen.active && !home.holdsUntilGame()) {
                launchScreen.complete()
                if (home.reconnectTries === 0) Sounds.play("ready")
            }
            keepHomeUnderStream(session)
            launchScreen.close(false)
        })
        session.sessionFinished.connect(function() {
            home.launchLog("fin du flux" + (failure !== "" ? " (" + failure + ")" : ""))
            if (failure === "") {                   // fin voulue
                home.endLaunch()
                return
            }
            streamSegueErrorDialog.text = ""        // pas de dialogue « bureau »
            if (!home.streamStarted) {
                home.launchFailed(failure)          // (pendant une reconnexion : on réessaie)
                return
            }
            if (Date.now() - startedAt >= Theme.reconnectSteady) home.reconnectTries = 0
            home.streamLost = true                  // returnedHome() relance le jeu
        })
    }

    // Le flux démarre. La page d'origine (StreamSegue) cachait la fenêtre dès la connexion,
    // avant que celle du flux n'existe : on voyait le bureau entre les deux. Notre
    // gestionnaire passe avant le sien (branché plus tôt) et le débranche : la fenêtre reste,
    // le rideau noir, sous celle du flux, tout le temps du flux (au retour, rien
    // à réafficher : le flux se ferme sur elle).
    // Micro vers le PC pendant tout le flux, jeu du Companion ou non (Discord sur le bureau…),
    // seulement si le Companion appairé est sur le PC du flux (même adresse ou même nom).
    function micDuringStream(session, streamHost, streamAddress) {
        CompanionClient.setStreamActive(CompanionClient.paired && home.companionOf(streamHost, streamAddress))
        session.sessionFinished.connect(function() { CompanionClient.setStreamActive(false) })
    }

    function keepHomeUnderStream(session) {
        var segue = stackView.currentItem
        var kept = !!(segue && segue.connectionStarted)
        if (kept)
            session.connectionStarted.disconnect(segue.connectionStarted)
        console.info("[console-ui] Lancement : fenêtre de l'accueil " + (kept ? "gardée sous le flux" : "cachée par StreamSegue"))
        streamCurtain.image = launchScreen.image
        streamCurtain.thumbnail = launchScreen.thumbnail
        streamCurtain.origin = launchScreen.origin
        streamCurtain.title = launchScreen.title
        streamCurtain.cover()
        streamCurtain.reveal("")
    }

    // Le menu en jeu (bouton Home pendant le flux) : son titre, ses actions, ses glyphes.
    // L'en-tête du centre de contrôle : jaquette, PC, latence, début de la partie (lancée d'ici).
    function holdsUntilGame() { return launchCompanion && !launchResume }

    function prepareStreamMenu(game) {
        var tile = null
        for (var i = 0; i < allTiles.length && game !== ""; i++)
            if (allTiles[i].name === game) tile = allTiles[i]
        var recent = Library.parse(consoleConfig.recentGames, {})
        InputStatus.prepareStreamMenu(game, SystemStatus.powerActions, Theme.buttonLayout, SystemStatus, {
            cover: tile ? String(tile.cover || tile.boxart || "") : "",
            host: activeHostName,
            accent: String(Theme.accent),
            latency: SystemStatus.latencyMs,
            startedAt: launchResume && recent[game] ? recent[game] : Date.now(),  // (une reprise : depuis son lancement)
            lite: Theme.lite,
            // Jeu lancé par le Companion : à la première image, le flux garde l'écran de lancement
            // (son image, l'anneau, le nom) jusqu'à ce que le PC voie le jeu à l'écran.
            holdUntilGame: holdsUntilGame(),
            // Relancé après une coupure : « Stream rétabli », joué par StreamMenu (Qt est suspendu
            // pendant le flux : un son lancé d'ici risquerait d'être coupé).
            restored: reconnectTries > 0,
            launchImage: String(launchScreen.image || ""),
            // Toute la partie : le flux se ferme dès que le PC finit la session (jeu quitté).
            watchSession: launchCompanion
        })
    }

    // Retour à l'accueil : fin du jeu, échec, annulation.
    function endLaunch() {
        reconnectTimer.stop()
        reconnectTries = 0
        if (updateDialog.opened) { updateDialog.answered = true; updateDialog.close() }
        restoreCommonSettings()
        launchPress.stop()
        companionWait.stop()
        reachTimer.stop()
        launchWaking = false
        launchIndex = -1
        launchScreen.close(true)
        homeScreen.pressed = false
    }

    // Échec du lancement (MotionEchec). PC injoignable : « PC-Salon ne répond pas », sinon
    // « Le lancement a échoué » et la raison.
    property int failedIndex: -1         // le jeu à relancer (Réessayer)
    function launchFailed(reason) {
        if (updateDialog.opened) { updateDialog.answered = true; updateDialog.close() }
        failedIndex = lastLaunchIndex
        launchPress.stop()
        companionWait.stop()
        launchWaking = false
        launchIndex = -1
        restoreCommonSettings()
        if (reconnectTries > 0 && reconnectTries < Theme.reconnectTries) return reconnectLater()
        var lost = reconnectTries > 0
        reconnectTries = 0
        reconnectTimer.stop()
        if (!launchScreen.covering) launchScreen.open()
        launchScreen.cancellable = false
        launchScreen.canWake = !activeHostOnline && activeHostWakeable
        if (lost) {
            launchScreen.errorTitle = qsTr("Connexion perdue")
            launchScreen.error = qsTr("Impossible de rejoindre %1.\nLe jeu reste ouvert sur le PC.").arg(launchHost || activeHostName)
        } else if (!activeHostOnline) {
            launchScreen.errorTitle = qsTr("%1 ne répond pas").arg(launchHost || activeHostName)
            launchScreen.error = qsTr("Vérifiez que le PC est allumé et relié au même réseau,\nou réveillez-le à distance.")
        } else {
            launchScreen.errorTitle = qsTr("Le lancement a échoué")
            launchScreen.error = reason || qsTr("Le lancement a échoué")
        }
    }
    // Flux coupé : l'écran de lancement revient, et le même jeu est relancé dès que le PC répond.
    function reconnectLater() {
        reconnectTries++
        if (!launchScreen.covering) launchScreen.open()
        launchScreen.steps = [qsTr("Reconnexion à %1…").arg(activeHostName)]
        launchScreen.step = 0
        launchScreen.progress = -1
        launchScreen.frozen = false
        launchScreen.cancellable = true
        reconnectTimer.restart()
    }
    Timer {
        id: reconnectTimer
        interval: Theme.reconnectDelay
        onTriggered: {
            if (home.activeHostOnline && appViewer.objectAt(home.lastLaunchIndex)) {
                home.launchOpened = true
                home.beginLaunch(home.lastLaunchIndex, false, true)
            } else {
                home.launchFailed("")       // compte la tentative, ou abandonne
            }
        }
    }

    // PC hors ligne, sans réveil possible : « Connexion à PC-Salon… », « Nouvelle tentative… »,
    // puis l'échec s'il ne répond toujours pas ; s'il répond, le lancement reprend.
    function reachHost(index) {
        launchIndex = index
        lastLaunchIndex = index
        launchWaking = true
        launchReady = false
        launchResume = false
        launchScreen.steps = [qsTr("Connexion à %1…").arg(activeHostName), qsTr("Nouvelle tentative…")]
        launchScreen.step = 0
        launchScreen.progress = -1
        launchScreen.cancellable = true
        reachTimer.tries = 0
        reachTimer.restart()
    }
    Timer {
        id: reachTimer
        interval: Theme.reachRetry
        repeat: true
        property int tries: 0
        onTriggered: {
            if (!home.launchWaking || home.activeHostOnline) return stop()
            if (++tries === 1) {
                launchScreen.step = 1
            } else {
                stop()
                home.launchFailed("")
            }
        }
    }

    // A Réessayer : le même jeu, sans refermer l'écran (le PC est réveillé d'abord s'il dort).
    function retryLaunch() {
        // Le PC ou le jeu ont changé depuis l'échec : retour à l'accueil, comme avant.
        if (!appModel || appModel !== launchModel || activeHostName !== launchHost) return endLaunch()
        var index = -1
        for (var i = 0; i < appViewer.count; i++) {
            var candidate = appViewer.objectAt(i)
            if (candidate && candidate.appid === launchAppId) { index = i; break }
        }
        if (index < 0) return endLaunch()
        launchScreen.error = ""
        launchOpened = true
        if (!activeHostOnline && activeHostWakeable) {
            launchIndex = index
            lastLaunchIndex = index
            launchWaking = true
            launchReady = false
            launchScreen.steps = wakeSteps(launchScreen.title)
            launchScreen.step = 0
            launchScreen.cancellable = true
            wakeHost()
        } else if (!activeHostOnline) {
            reachHost(index)
        } else {
            beginLaunch(index, false, true)
        }
    }

    // Un dialogue d'erreur d'origine (élément « bureau ») n'est jamais montré, quel que soit le
    // chemin qui l'ouvre (décodeur refusé, fermeture refusée) : son texte va à notre écran.
    function swallowDialog(dialog) {
        var text = dialog.text
        dialog.opacity = 0
        dialog.dim = false
        Qt.callLater(function() { dialog.close() })
        // Aucun décodeur, même logiciel : la sonde de Moonlight laisse une taille invalide (-1 x -1).
        if (dialog === streamSegueErrorDialog && SystemProperties.maximumResolution.width < 0)
            text = qsTr("Cette console n'a aucun décodeur vidéo.\nInstallez FFmpeg avec le H.264, puis relancez CocoOS.")
        launchFailed(text)
    }
    Connections {
        target: streamSegueErrorDialog          // main.qml
        ignoreUnknownSignals: true
        function onAboutToShow() { home.swallowDialog(streamSegueErrorDialog) }
    }

    // Le signal du PC reprend launchApp : même profil, même rideau et même attente
    // de READY que pour un lancement depuis l'étagère.
    function quitAndLaunch(nextIndex) {
        if (!appModel || !activeHostOnline || afterQuitAppId >= 0) return
        var item = appViewer.objectAt(nextIndex)
        if (!item) return
        afterQuitAppId = item.appid
        quitRunningGame()
    }

    // --- Options (bouton Y) : onglets Flux et Console ---
    // Les choix proposés par ligne du panneau, et les onglets eux-mêmes. Tout est lu
    // dans les préférences Moonlight, la conf console ou le système, et y est écrit
    // aussitôt : pas d'état à part.
    property var optionChoices: ({})
    // Glyphes des boutons : Réglages et première configuration.
    readonly property var buttonChoices: [ { label: qsTr("Auto"), value: "auto" }, { label: "Xbox", value: "xbox" },
                                           { label: "PlayStation", value: "playstation" }, { label: "Nintendo", value: "nintendo" } ]
    property var optionTabs: []
    property bool optionAutoBitrate: false   // le débit suit résolution et fréquence
    // Curseur du débit, en Mb/s : bornes et crans marqués.
    readonly property var bitrateRange: [5, 150]
    readonly property var bitrateStops: [10, 20, 40, 80]
    // Curseurs en % (luminosité, volume) : crans marqués, et la luminosité jamais sous 5 %
    // (SystemStatus.setBrightness : on ne verrait plus rien pour remonter).
    readonly property var percentStops: [25, 50, 75]
    readonly property int brightnessMin: 5

    // Langue de l'interface : le réglage de Moonlight, dont la traduction est chargée au
    // démarrage (languages/qml_en.ts). « Auto » (jamais choisie) suit la langue du système.
    readonly property bool english: StreamingPreferences.language === StreamingPreferences.LANG_EN
        || StreamingPreferences.language === StreamingPreferences.LANG_AUTO && Qt.locale().name.indexOf("en") === 0

    function refreshOptions() {
        var p = StreamingPreferences
        // Réglages de flux affichés : ceux du jeu sélectionné s'il en a, sinon les communs.
        var game = homeScreen.app ? homeScreen.app.name : ""
        var own = game !== "" && gameProfiles()[game] !== undefined
        var s = settingsFor(own ? game : "")
        // Sous un profil automatique, les lignes montrent ce qu'il choisira au lancement.
        var context = profileContext()
        var chosen = StreamProfiles.launchSettings(s.profile, context)
        var e = chosen ? Object.assign({}, s, chosen) : s

        // Résolution : 720p, celle de l'écran, 1080p (et l'actuelle si elle n'y est pas).
        var panel = nativeResolution()
        var nativeW = panel.width
        var nativeH = panel.height
        // (« 1440p » pour une définition courante, « Natif 1280×800 » pour celle de l'écran)
        var resLabel = function(w, h) {
            return w === nativeW && h === nativeH ? qsTr("Natif %1×%2").arg(w).arg(h)
                 : StreamProfiles.STANDARD.some(function(r) { return r.width === w && r.height === h }) ? h + "p"
                 : w + "×" + h
        }
        var res = [ { label: "720p", w: 1280, h: 720 }, { label: "1080p", w: 1920, h: 1080 } ]
        var same = function(w, h) { return function(r) { return r.w === w && r.h === h } }
        if (nativeW > 0 && !res.some(same(nativeW, nativeH)))
            res.push({ label: resLabel(nativeW, nativeH), w: nativeW, h: nativeH })
        if (!res.some(same(e.width, e.height)))
            res.push({ label: resLabel(e.width, e.height), w: e.width, h: e.height })
        res.sort(function(a, b) { return a.w * a.h - b.w * b.h })     // ← plus petite, → plus grande

        var fps = [30, 60, 90, 120]
        if (fps.indexOf(e.fps) < 0)
            fps.push(e.fps)
        fps.sort(function(a, b) { return a - b })

        // Débit : automatique (la valeur que Moonlight calcule pour la résolution et la
        // fréquence, montrée grisée sur le curseur), ou réglé au curseur.
        optionAutoBitrate = s.autoAdjustBitrate
                && s.bitrateKbps === p.getDefaultBitrate(s.width, s.height, s.fps, p.enableYUV444)
        var mbps = Math.round(e.bitrateKbps / 1000)

        var codec = [ { label: qsTr("Auto"), value: p.VCC_AUTO }, { label: "H.264", value: p.VCC_FORCE_H264 },
                      { label: "HEVC", value: p.VCC_FORCE_HEVC }, { label: "AV1", value: p.VCC_FORCE_AV1 } ]
        var codecIndex = codec.findIndex(function(c) { return c.value === s.videoCodecConfig })
        var hdr = [ { label: qsTr("Désactivé"), value: false }, { label: qsTr("Activé"), value: true } ]

        // Console : réglages du système et de la conf console (ConsoleUi).
        var sleep = [ { label: qsTr("30 s"), value: 30 }, { label: qsTr("1 min"), value: 60 },
                      { label: qsTr("2 min"), value: 120 }, { label: qsTr("5 min"), value: 300 },
                      { label: qsTr("10 min"), value: 600 }, { label: qsTr("30 min"), value: 1800 },
                      { label: qsTr("Jamais"), value: 0 } ]
        var closeGame = [ { label: qsTr("15 min"), value: 15 }, { label: qsTr("30 min"), value: 30 },
                          { label: qsTr("60 min"), value: 60 }, { label: qsTr("Jamais"), value: 0 } ]
        var buttons = buttonChoices
        var sounds = [ { label: qsTr("Coupés"), value: false }, { label: qsTr("Activés"), value: true } ]
        var motion = [ { label: qsTr("Non"), value: false }, { label: qsTr("Oui"), value: true } ]
        var rumble = [ { label: qsTr("Off"), value: 0 }, { label: qsTr("Légères"), value: 0.6 },
                       { label: qsTr("Fortes"), value: 1 } ]
        // Chaque langue dans sa langue.
        var language = [ { label: "Français", value: p.LANG_FR }, { label: "English", value: p.LANG_EN } ]

        optionChoices = { res: res, fps: fps.map(function(f) { return { label: "" + f, value: f } }),
                          rateAuto: hdr, advanced: hdr, codec: codec, hdr: hdr,
                          sleep: sleep, closeGame: closeGame, buttons: buttons, sounds: sounds, rumble: rumble, motion: motion, language: language,
                          volumeHud: [ { label: qsTr("À gauche"), value: "left" }, { label: qsTr("Au centre"), value: "center" },
                                       { label: qsTr("À droite"), value: "right" } ] }
        // `toggle` : deux options [désactivé, activé], affichées en interrupteur.
        var row = function(key, label, index, toggle) {
            return { key: key, label: label, index: index, toggle: toggle === true,
                     options: optionChoices[key].map(function(c) { return c.label }) }
        }
        var consoleRows = []
        // Luminosité et volume : des curseurs (comme le débit), en %.
        var percentSlider = function(key, label, value, min) {
            return { key: key, label: label, slider: true, value: value, min: min, max: 100,
                     stops: percentStops, format: qsTr("%1 %"), group: "screen", section: qsTr("Écran et son") }
        }
        if (SystemStatus.brightness >= 0)
            consoleRows.push(percentSlider("brightness", qsTr("Luminosité"), SystemStatus.brightness, brightnessMin))
        if (SystemStatus.volume >= 0)
            consoleRows.push(percentSlider("volume", qsTr("Volume"), SystemStatus.volume, 0))
        consoleRows.push(row("sleep", qsTr("Veille après"),
                             Math.max(0, sleep.findIndex(function(c) { return c.value === consoleConfig.idleSeconds }))))
        consoleRows.push(row("sounds", qsTr("Sons"), consoleConfig.sounds ? 1 : 0, true))
        consoleRows.push(row("motion", qsTr("Réduire les animations"), consoleConfig.reduceMotion ? 1 : 0, true))
        var languageRow = row("language", qsTr("Langue"), english ? 1 : 0)
        languageRow.choice = true                   // (deux valeurs : toutes visibles, en segments)
        consoleRows.push(languageRow)
        consoleRows.push({ key: "settings", label: qsTr("Tous les réglages"), action: true })

        // (le reste de l'onglet : une carte « Console »)
        consoleRows.forEach(function(r) {
            if (r.group) return
            r.group = "console"
            r.section = qsTr("Console")
        })

        optionChoices.profile = [ { label: qsTr("Réglages communs"), value: false },
                                  { label: qsTr("Réglages à part"), value: true } ]
        var profileRow = game !== "" ? [ { key: "profile", label: game, index: own ? 1 : 0,
                                           options: optionChoices.profile.map(function(c) { return c.label }) } ]
                                     : []
        // Profil de flux : le sélecteur, et sous lui ce que le profil demandera.
        var profileNames = { competitive: qsTr("Compétitif"), balanced: qsTr("Équilibré"), quality: qsTr("Qualité"),
                             saver: qsTr("Éco"), manual: qsTr("Manuel") }
        var gigabytes = StreamProfiles.gigabytesPerHour(e.bitrateKbps)
        var gigabytesText = gigabytes.toLocaleString(Qt.locale(english ? "en_US" : "fr_FR"), "f", 1)
        var priority = { competitive: qsTr("Latence"), balanced: qsTr("Équilibre"), quality: qsTr("Image"),
                         saver: qsTr("≈ %1 Go/h").arg(gigabytesText), manual: qsTr("Vos réglages") }
        // Sans les réglages avancés : une phrase simple à la place des chiffres.
        var description = {
            competitive: qsTr("Le plus réactif : toutes les images de l'écran, pour les jeux rapides."),
            balanced: qsTr("Le meilleur compromis entre image et fluidité, adapté à votre réseau."),
            quality: qsTr("La plus belle image, quand le réseau suit."),
            saver: qsTr("Moins de données et de batterie : environ %1 Go par heure.").arg(gigabytesText),
            manual: qsTr("Vos propres réglages, dans les réglages avancés.") }
        var drop = chosen && s.profile !== "saver" ? StreamProfiles.networkDrop(context.quality) : 0
        var streamProfileRow = {
            key: "streamProfile", label: qsTr("Profil"), segments: true,
            group: "profile", section: qsTr("Profil de stream"),
            options: StreamProfiles.KEYS.map(function(k) { return profileNames[k] }),
            index: Math.max(0, StreamProfiles.KEYS.indexOf(s.profile)),
            // Manuel n'a de sens qu'avec les réglages avancés (ceux d'un jeu d'avant les profils
            // le gardent tant qu'on n'en choisit pas un autre).
            hiddenOptions: consoleConfig.advancedSettings || s.profile === "manual"
                           ? [] : [StreamProfiles.KEYS.indexOf("manual")],
            footnote: drop === 1 ? qsTr("Réseau moyen : le profil descend automatiquement d'un cran.")
                    : drop === 2 ? qsTr("Réseau faible : le profil descend automatiquement de deux crans.") : "",
            description: description[s.profile] || "",
            stats: [ { label: qsTr("Résolution"), value: e.height + "p" },
                     { label: qsTr("Images/s"), value: "" + e.fps },
                     { label: qsTr("Débit"), value: qsTr("%1 Mb/s").arg(mbps) },
                     { label: qsTr("Priorité"), value: priority[s.profile] || "" } ] }
        // Les lignes restent toutes là (aucune ne prend la place d'une autre) : `advanced`, elles
        // n'apparaissent qu'avec les réglages avancés ; `hidden`, elles restent repliées.
        // `auto` : grisées, choisies par le profil (les toucher passe en Manuel).
        var advanced = function(r) { r.advanced = true; r.group = "advanced"; return r }
        var byProfile = function(r) { r.auto = chosen !== null; return advanced(r) }
        var rateAuto = advanced(row("rateAuto", qsTr("Débit automatique"), optionAutoBitrate ? 1 : 0, true))
        rateAuto.hidden = chosen !== null
        // Oublier ce PC (son appairage Moonlight et Companion) : A maintenu.
        var forgetRow = activeHostName !== ""
            ? [ { key: "forget", label: qsTr("Oublier ce PC"), hold: true, doneLabel: qsTr("PC oublié"), group: "pc" } ] : []
        optionTabs = [
            { label: qsTr("Stream"), rows: [
                streamProfileRow,
                { key: "advanced", label: qsTr("Réglages avancés"), toggle: true, revealsAdvanced: true,
                  group: "advanced", section: qsTr("Avancé"),
                  index: consoleConfig.advancedSettings ? 1 : 0, options: optionChoices.advanced.map(function(c) { return c.label }) }
            ].concat(profileRow.map(advanced), [
                byProfile(row("res", qsTr("Résolution"), res.findIndex(same(e.width, e.height)))),
                byProfile(row("fps", qsTr("Images par seconde"), fps.indexOf(e.fps))),
                rateAuto,
                advanced({ key: "rate", label: qsTr("Débit"), slider: true, value: mbps, auto: chosen !== null || optionAutoBitrate,
                           min: bitrateRange[0], max: Math.max(bitrateRange[1], mbps), stops: bitrateStops,
                           format: qsTr("%1 Mb/s") }),
                // (un ancien réglage « HEVC HDR » est montré comme HEVC)
                advanced(row("codec", qsTr("Codec"), codecIndex >= 0 ? codecIndex : 2)),
                advanced(row("hdr", qsTr("HDR"), s.enableHdr ? 1 : 0, true))
            ], forgetRow) },
            { label: qsTr("Console"), rows: consoleRows }
        ]
    }

    function applyOption(key, index) {
        var p = StreamingPreferences
        var choice = optionChoices[key] ? optionChoices[key][index] : null    // (curseur : `index` est la valeur)
        // Console : rien à voir avec les préférences du flux.
        if (key === "advanced") {
            consoleConfig.advancedSettings = choice.value
            // Sans eux, plus de Manuel : le profil affiché repasse au profil par défaut (les
            // réglages manuels restent enregistrés, Manuel les retrouve).
            var shown = homeScreen.app ? homeScreen.app.name : ""
            if (shown === "" || gameProfiles()[shown] === undefined) shown = ""
            var current = settingsFor(shown)
            if (!choice.value && current.profile === "manual") {
                current.profile = StreamProfiles.DEFAULT
                writeSettings(shown, current)
            }
        } else if (key === "volumeHud") {
            consoleConfig.volumeHud = choice.value
            if (SystemStatus.volume >= 0) volumeHud.level = SystemStatus.volume / 100
            volumeHud.press(0, false)       // (pour la voir à sa place)
        } else if (key === "sounds") {
            consoleConfig.sounds = choice.value
            Sounds.enabled = choice.value
        } else if (key === "rumble") {
            consoleConfig.haptics = choice.value
            InputStatus.feedback("select", choice.value)   // pour la sentir
        } else if (key === "motion") {
            consoleConfig.reduceMotion = choice.value
            Theme.reducedMotion = choice.value
        } else if (key === "brightness") {          // les curseurs : `index` est la valeur, en %
            SystemStatus.setBrightness(index)
        } else if (key === "volume") {
            SystemStatus.setVolume(index)
        } else if (key === "sleep") {
            consoleConfig.idleSeconds = choice.value
            rearmSleep()
        } else if (key === "closeGame") {
            consoleConfig.closeGameMinutes = choice.value
        } else if (key === "buttons") {
            consoleConfig.buttonLayout = choice.value
        } else if (key === "language") {
            // Moonlight charge la traduction et rafraîchit les liaisons qsTr ; le reste
            // (onglets ci-dessous, menus, toasts) est recalculé à son prochain affichage.
            p.language = choice.value
            p.save()
            p.retranslate()
        }
        if (["advanced", "volumeHud", "sounds", "rumble", "motion", "brightness", "volume", "sleep", "closeGame", "buttons", "language"].indexOf(key) >= 0) {
            refreshOptions()
            return
        }
        // Flux : les réglages du jeu sélectionné s'il en a, sinon les communs.
        var game = homeScreen.app ? homeScreen.app.name : ""
        if (key === "profile") {
            setOwnProfile(game, choice.value)
            refreshOptions()
            return
        }
        var own = game !== "" && gameProfiles()[game] !== undefined
        var s = settingsFor(own ? game : "")
        if (key === "streamProfile") {
            s.profile = StreamProfiles.KEYS[index]
            writeSettings(own ? game : "", s)
            refreshOptions()
            return
        }
        // Un réglage du lancement touché sous un profil automatique : on passe en Manuel, à
        // partir de ce que le profil aurait choisi.
        var chosen = StreamProfiles.launchSettings(s.profile, profileContext())
        if (chosen && ["res", "fps", "rate", "rateAuto"].indexOf(key) >= 0) {
            Object.assign(s, chosen)
            s.profile = "manual"
            s.autoAdjustBitrate = false
            optionAutoBitrate = false
        }
        if (key === "res") {
            s.width = choice.w
            s.height = choice.h
        } else if (key === "fps") {
            s.fps = choice.value
        } else if (key === "rateAuto") {
            s.autoAdjustBitrate = choice.value
            optionAutoBitrate = choice.value
        } else if (key === "rate") {             // le curseur : un débit fixe, en Mb/s
            s.autoAdjustBitrate = false
            optionAutoBitrate = false
            s.bitrateKbps = index * 1000
        } else if (key === "codec") {
            s.videoCodecConfig = choice.value
        } else if (key === "hdr") {
            s.enableHdr = choice.value
        }
        if (optionAutoBitrate)
            s.bitrateKbps = p.getDefaultBitrate(s.width, s.height, s.fps, p.enableYUV444)
        writeSettings(own ? game : "", s)
        refreshOptions()
    }

    // --- Réglages de flux propres à un jeu ---
    // Un jeu peut avoir ses réglages de flux (ConsoleUi/gameProfiles, par nom) ; sinon
    // il suit les réglages communs, ceux des préférences Moonlight. Au lancement d'un
    // jeu qui en a, ils remplacent les communs le temps de la session, sans jamais
    // être enregistrés à leur place.
    readonly property var streamKeys: ["width", "height", "fps", "bitrateKbps", "autoAdjustBitrate",
                                       "videoCodecConfig", "enableHdr"]
    property var commonSaved: null      // réglages communs mis de côté pendant un jeu à profil

    function gameProfiles() { return Library.parse(consoleConfig.gameProfiles, {}) }

    function commonSettings() {
        var p = StreamingPreferences, s = { profile: consoleConfig.streamProfile }
        streamKeys.forEach(function(k) { s[k] = p[k] })
        return s
    }

    // Réglages de `game` (les siens, sinon les communs), avec leur profil de flux.
    function settingsFor(game) {
        var profile = game !== "" ? gameProfiles()[game] : undefined
        if (!profile) return commonSettings()
        var s = Object.assign({}, profile)
        if (!s.profile) s.profile = "manual"   // (réglages à part d'avant les profils)
        return s
    }

    // Ce avec quoi `game` partira : ses réglages, et, sous un profil automatique, ce que ce
    // profil choisit pour cet écran et ce réseau.
    function effectiveSettings(game) {
        var s = settingsFor(game)
        var chosen = StreamProfiles.launchSettings(s.profile, profileContext())
        return chosen ? Object.assign(s, chosen) : s
    }

    // La dalle, en vrais pixels. Screen.width × devicePixelRatio se trompe sous un bureau à
    // l'échelle (150 % : 3414×2134 pour une dalle 2560×1600, le PC encodait 1,8 fois trop).
    function nativeResolution() {
        var r = SystemProperties.getNativeResolution(0)
        if (!r.width) {
            SystemProperties.refreshDisplays()
            r = SystemProperties.getNativeResolution(0)
        }
        return r.width ? r : Qt.size(Math.round(Screen.width * Screen.devicePixelRatio),
                                     Math.round(Screen.height * Screen.devicePixelRatio))
    }

    // L'écran de la console et la qualité du réseau vers le PC (StreamProfiles.launchSettings).
    function profileContext() {
        var p = StreamingPreferences
        var panel = nativeResolution()
        return { width: panel.width || 1920,
                 height: panel.height || 1080,
                 refresh: SystemStatus.refreshRate > 0 ? SystemStatus.refreshRate : 60,
                 quality: activeHostOnline ? Format.networkQuality(SystemStatus.latencyMs, SystemStatus.jitterMs) : "",
                 defaultKbps: function(w, h, fps) { return p.getDefaultBitrate(w, h, fps, p.enableYUV444) } }
    }

    function writeSettings(game, s) {
        if (game !== "") {
            var profiles = gameProfiles()
            profiles[game] = s
            consoleConfig.gameProfiles = JSON.stringify(profiles)
        } else {
            var p = StreamingPreferences
            streamKeys.forEach(function(k) { p[k] = s[k] })
            p.save()
            if (s.profile) consoleConfig.streamProfile = s.profile
        }
    }

    // Réglages à part pour `game` (copie des communs), ou retour aux communs.
    function setOwnProfile(game, own) {
        var profiles = gameProfiles()
        if (own) profiles[game] = commonSettings()
        else delete profiles[game]
        consoleConfig.gameProfiles = JSON.stringify(profiles)
    }

    // Au lancement de `game` : ses réglages (et ce qu'en tire son profil) remplacent les
    // communs dans les préférences, sans être enregistrés ; restoreCommonSettings les remet.
    function applyGameProfile(game) {
        if (commonSaved) return
        var s = effectiveSettings(game)
        commonSaved = commonSettings()
        var p = StreamingPreferences
        streamKeys.forEach(function(k) { p[k] = s[k] })
    }

    function restoreCommonSettings() {
        if (!commonSaved) return
        var p = StreamingPreferences
        var saved = commonSaved
        commonSaved = null
        streamKeys.forEach(function(k) { p[k] = saved[k] })
    }

    // --- Accueil « Ambiant » ---
    HomeScreen {
        id: homeScreen
        anchors.fill: parent
        focus: true
        visible: !sleepScreen.covering && settingsScreen.opacity < 1    // caché sous la veille ou les Réglages : rien à dessiner
        artProvider: CompanionClient.coverProvider || ""       // (absent des bouchons du harnais)

        readonly property var app: { home.shelfRevision; return home.currentApp() }
        // La vignette sélectionnée : une app du PC, ou un jeu pas encore installé.
        readonly property var tile: { home.shelfRevision; return home.currentTile() }
        readonly property bool pending: tile !== null && tile.appIndex < 0
        // Fiche du jeu dans la bibliothèque du Companion (absente sans Companion).
        readonly property var info: tile ? (home.companionGames[tile.name.toLowerCase()] || null) : null
        hasDetails: info !== null           // (onDetailsRequested n'ouvre la fiche que pour lui)

        model: shelfModel
        // Une catégorie vide (Favoris) n'empêche pas l'accueil d'entrer : la bibliothèque est là.
        ready: !home.libraryEmpty
        favoritesEmpty: home.collection === "favorites" && shelfModel.count === 0
        onRecentRequested: if (home.collections.indexOf("recent") >= 0)
                               home.switchCollection(home.collections.indexOf("recent") - home.collections.indexOf(home.collection))
        title: tile ? tile.name : ""
        logo: info && info.logo ? info.logo : ""
        // Sous le titre : « Éditeur · Année · Genre » ; dans Récents, la dernière partie et le
        // temps de jeu (MotionCategories). Un champ absent disparaît avec son séparateur.
        meta: !info ? [] : home.collection === "recent"
              ? [Format.lastPlayed(info.lastPlayed, new Date()), Format.playtime(info.playtimeSeconds)].filter(Boolean)
              : Format.meta(info)
        pegi: info ? Format.pegi(info.ageRatings) : ""
        running: app ? app.running : false
        runningGame: home.runningGame
        collectionLabels: home.collections.map(function(c) { return home.collectionNames[c] })
        collectionIndex: home.collections.indexOf(home.collection)
        onCollectionRequested: function(direction) { home.switchCollection(direction) }
        playLabel: tile && (tile.utility || Library.isUtility(tile.name)) ? qsTr("Ouvrir")
                 : home.updatePending(info, app) ? qsTr("Mettre à jour")   // pas « Jouer » : il faudra attendre
                 : !pending || info && info.isInstalled ? ""
                 : !home.downloads[tile.gameId] ? qsTr("Télécharger")
                 : home.downloads[tile.gameId].state === "DONE" ? ""
                 : home.downloads[tile.gameId].state === "PAUSED" ? qsTr("Reprendre / Annuler") : qsTr("Pause / Annuler")
        updateNote: pending ? home.pendingNote(tile.gameId, info)
                  : info && home.uninstalls[info.id] ? qsTr("Désinstallation en cours")
                  : home.updatePending(info, app) ? (info.updateSizeBytes > 0
                        ? qsTr("Mise à jour disponible · %1").arg(home.humanSize(info.updateSizeBytes))
                        : qsTr("Mise à jour disponible"))
                  : ""
        downloadFraction: pending ? home.downloadFraction(tile.gameId) : -1
        downloadBusy: pending && home.downloadBusy(tile.gameId)
        downloadText: pending ? home.downloadText(tile.gameId) : ""
        favorite: tile ? home.favoriteNames().indexOf(tile.name) >= 0 : false
        source: info ? Format.sourceName(info.source) : ""
        lastPlayed: info ? Format.lastPlayed(info.lastPlayed, new Date()) : ""
        playtime: info ? Format.playtime(info.playtimeSeconds) : ""
        // L'image 16:9 du Companion (cache disque) ; à défaut, la jaquette du jeu,
        // recadrée. Pas de fond pour un jeu sans jaquette (Moonlight donne alors une
        // icône générique).
        backdrop: info && info.background ? info.background
                : app && app.boxart.toString() !== "qrc:/res/no_app_image.png" ? app.boxart
                : pending ? tile.boxart : ""
        hostName: home.activeHostName !== "" ? home.activeHostName : qsTr("Recherche…")
        connected: home.activeHostOnline && home.activeHostPaired
        companionMissing: CompanionClient.paired && !CompanionClient.eventsConnected
        companionTooOld: CompanionClient.tooOld
        hostState: home.hostState
        hostOffline: home.hostOffline
        // (« Qui joue ? » et le code ont leur légende en bas : l'aide de l'accueil s'efface aussi)
        menuShown: hostPicker.opened || powerMenu.opened || whoPlays.opened || pinPad.opened || pinPairing.opened
        waking: home.waking && !launchScreen.active
        // Batterie et Wi-Fi de la console (-1 : pas de donnée, indicateur masqué), et
        // réseau vers le PC, sondé tant que l'accueil est à l'écran.
        latencyMs: connected ? SystemStatus.latencyMs : -1
        jitterMs: connected ? SystemStatus.jitterMs : -1
        signalStrength: SystemStatus.signalStrength
        batteryPercent: SystemStatus.batteryPercent
        micMuted: !!home.mic && home.mic.muted
        charging: SystemStatus.charging
        batteryDetails: SystemStatus.batteryDetails
        wifi: SystemStatus.wifi
        wifiChangeable: WifiSetup.available
        profileName: home.activeProfileInfo ? home.activeProfileInfo.name : ""
        profilePhoto: home.activeProfileInfo ? (home.activeProfileInfo.photo || "") : ""
        profileColor: home.activeProfileInfo ? home.activeProfileInfo.color : Theme.accent
        onSystemRequested: function(key) {
            if (key === "profile") home.openWhoPlays()
            else if (key === "wifi") home.openWifi()
            else if (key === "host") home.openHostPicker()
            else if (key === "settings") home.openSettings()
        }
        onSearchRequested: home.openSearch()
        controllerBattery: InputStatus.controllerBattery
        controllerCount: InputStatus.controllerCount
        controllerFamily: InputStatus.layout
        notificationsAllowed: !sleepScreen.asleep && !streamCurtain.covering

        optionTabs: home.optionTabs
        // « PC-Salon · connecté · 4 ms » sous le titre de la feuille d'options.
        optionsSubtitle: home.activeHostName === "" ? ""
            : [home.activeHostName, connected ? qsTr("connecté") : qsTr("hors ligne")]
                .concat(connected && SystemStatus.latencyMs >= 0 ? [qsTr("%1 ms").arg(SystemStatus.latencyMs)] : [])
                .join(" · ")

        // L'accueil entre quand l'animation de démarrage en est à sa sortie ; le logo de
        // la barre haute n'apparaît qu'une fois celui du démarrage arrivé à sa place.
        // Démarrage (Demarrage) : l'accueil est là dès le départ, caché (`bootHidden`) ; BootUnfold
        // le fait revenir en éventail. La sortie de veille du système garde l'entrée d'Ambiant.
        entryAllowed: bootSplash.mode === "wake" ? bootSplash.entryOpen : true
        // Un jeu prend l'écran, ou en revient : l'accueil s'efface puis revient (MotionQuitter).
        // (sous l'écran de veille aussi : il revient en éventail à sa sortie, MotionReveil)
        launching: launchScreen.covering || streamCurtain.covering || home.sleeping || shutdownScreen.active
                   || sleepScreen.asleep || home.bootHidden || setupFlow.shown
        statusLogoShown: !bootSplash.visible || bootSplash.mode === "wake"

        staged: searchScreen.shown || pinScreen.shown || companionPairing.shown
        detailOpen: gamePage.shown
        panelOpen: confirmDialog.opened || homeMenu.opened || gameMenu.opened || settingsScreen.opened || findScreen.opened
                   || artPicker.opened
                   || hostPicker.opened || powerMenu.opened
                   || downloadMenu.opened || accountDialog.opened || micIntro.opened || micPreview.opened || micSourceMenu.opened

        onLaunchRequested: function(index) {
            if (home.hostOffline) return home.wakeFromOffline()
            if (index < 0 || index >= shelfModel.count) { gamePage.close(); return }
            var tile = shelfModel.get(index)
            var info = home.companionGames[tile.name.toLowerCase()]
            if (tile.appIndex < 0)
                home.pendingAction(tile.gameId, tile.name)
            else if (info && info.isInstalled === false) {   // désinstallé : l'app part au prochain relevé (~30 s)
                CompanionClient.refreshLibrary()    // ou la console a raté la mise à jour de sa bibliothèque
                homeScreen.toast(qsTr("%1 n'est plus installé").arg(tile.name))
            } else
                home.launchApp(tile.appIndex)
        }
        // Bas sur l'étagère : la fiche, si le Companion connaît le jeu.
        onDetailsRequested: {
            if (info) {
                CompanionClient.refreshLibrary()    // la fiche dit « installé » ou non : à jour
                gamePage.open()
            }
            else Sounds.play("edge")
        }
        onFavoriteRequested: home.toggleFavorite()
        onQuitRequested: home.quitRunningGame()
        onOptionChanged: function(key, index) { home.applyOption(key, index) }
        onOptionAction: function(key) {
            if (key === "settings") {
                options.close()
                home.openSettings("")
            }
        }
        onForgetRequested: {
            options.close()
            home.forgetHost()
        }
    }

    // --- Écrans de message, à la place du héros et de l'étagère ---
    // Un seul à la fois. Priorité à la liaison Companion : une fois faite, c'est
    // lui qui transmet le code Moonlight à Apollo (plus rien à saisir sur le PC).
    readonly property var legendOptions: [ { glyph: "Y", label: qsTr("Options") } ]

    // Recherche du PC (et son réveil), puis chargement de la bibliothèque.
    MessageScreen {
        id: searchScreen
        parent: homeScreen.stage
        shown: home.setupDone && home.libraryEmpty && !pinScreen.shown && !companionPairing.shown
        // Un PC connu et réveillable, mais hors ligne : A le réveille.
        readonly property bool canWake: !home.activeHostOnline && home.activeHostWakeable && !home.waking
        focus: shown && (canWake || noGames)
        // PC en ligne : « Chargement » puis, passé le délai (libraryGrace), la bibliothèque est vide pour de bon.
        readonly property bool noGames: home.activeHostOnline && home.libraryGrace
        title: noGames ? qsTr("Aucun jeu sur ce PC")
             : home.activeHostOnline ? qsTr("Chargement de vos jeux")
             : home.waking ? qsTr("Réveil de %1").arg(home.activeHostName)
             : home.wakeFailed ? qsTr("%1 ne répond pas").arg(home.activeHostName)
             : home.activeHostWakeable ? qsTr("%1 est hors ligne").arg(home.activeHostName)
             : qsTr("Recherche de votre PC")
        text: noGames ? qsTr("Ajoutez des jeux sur votre PC, ils apparaîtront ici.")
            : home.activeHostOnline ? ""
            : home.waking ? qsTr("Votre PC démarre, cela peut prendre une minute.")
            : home.wakeFailed ? qsTr("Vérifiez qu'il est branché et que le réveil à distance (Wake-on-LAN) est activé.")
            : home.activeHostWakeable ? qsTr("Il est peut-être éteint ou en veille.")
            : qsTr("Vérifiez qu'il est allumé et sur le même réseau que la console.")
        busy: !canWake && !noGames
        hints: canWake ? [ { glyph: "A", label: home.wakeFailed ? qsTr("Réessayer") : qsTr("Réveiller") } ]
                         .concat(home.legendOptions)
             : noGames ? [ { glyph: "A", label: qsTr("Rechercher à nouveau") } ].concat(home.legendOptions)
                       : home.legendOptions
        onActivated: {
            if (noGames) home.reloadLibrary()
            else home.wakeHost()
            Sounds.play("select")
        }
        onHintTriggered: function(glyph) { if (glyph === "Y") homeScreen.options.open() }
    }

    // Liaison Moonlight : le code à saisir une fois sur le PC (repli quand le
    // Companion n'est pas appairé, sinon il soumet ce code à Apollo tout seul).
    // Changement de compte Steam (passage à un profil) : l'étagère attend les jeux du compte.
    MessageScreen {
        id: accountScreen
        parent: homeScreen.stage
        shown: home.accountSwitching !== null
        focus: shown
        busy: true
        title: home.accountSwitching ? qsTr("Les jeux de %1 arrivent").arg(home.accountSwitching.name) : ""
        text: qsTr("Steam change de compte sur le PC. Quelques secondes…")
    }
    MessageScreen {
        id: pinScreen
        parent: homeScreen.stage
        shown: home.setupDone && home.activeHostOnline && !home.activeHostPaired && home.pairingPin !== ""
               && (!CompanionClient.paired || home.manualPinNeeded) && !companionPairing.shown
        title: qsTr("Liaison avec %1").arg(home.activeHostName !== "" ? home.activeHostName : qsTr("votre PC"))
        text: qsTr("Saisissez ce code sur votre PC. La console se connectera ensuite toute seule.")
        code: home.pairingPin
        status: home.pairingError !== "" ? qsTr("La liaison a échoué. Nouvelle tentative dans un instant…")
                                         : qsTr("En attente de votre PC…")
        error: home.pairingError !== ""
        busy: !error
        hints: home.legendOptions
        onHintTriggered: function(glyph) { if (glyph === "Y") homeScreen.options.open() }
    }

    // --- Accent : celui choisi (Réglages › Général), fixe ; il ne suit plus la jaquette (Coco) ---
    Binding { target: Theme; property: "accent"; value: Theme.accentColor(consoleConfig.accent) }
    // --- Graphismes allégés (Theme.lite). Automatique : un processeur ARM dont l'OpenGL est d'avant la
    // version 3 (Raspberry Pi 3). COCOOS_LITE=0 ou 1 l'emporte sur tout, pour essayer. ---
    readonly property bool x86: /^x(64|86)$/.test(SystemProperties.friendlyNativeArchName)
    readonly property var liteChoices: ["auto", "on", "off"]
    property int glMajor: 0                    // lue une fois (plus bas) ; 0 : pas encore, ou pas OpenGL
    Binding {
        target: Theme; property: "lite"
        value: {
            var forced = SystemStatus.env("COCOOS_LITE")
            return forced !== "" ? forced === "1"
                 : home.x86 ? false
                 : consoleConfig.lite !== "auto" ? consoleConfig.lite === "on"
                 : home.glMajor > 0 && home.glMajor < 3
        }
    }
    // --- Thème : Theme.light suit « Apparence ». Une fois l'écran affiché, tout changement (Réglages,
    // configuration, profil, réinitialisation) passe en fondu de 200 ms : une copie de l'écran, prise
    // avant le changement, s'efface par-dessus le nouveau thème, puis elle est libérée. ---
    property string appliedAppearance: ""      // le thème à l'écran ; "" avant la première image
    Binding { target: Theme; property: "light"; value: (home.appliedAppearance || consoleConfig.appearance) === "light" }
    Connections {
        target: home.Window.window
        enabled: home.appliedAppearance === ""
        function onFrameSwapped() {
            // (avant la première image, Qt annonce 2.0 partout ; il y revient quand la fenêtre perd son contexte)
            if (home.GraphicsInfo.api === GraphicsInfo.OpenGL) home.glMajor = home.GraphicsInfo.majorVersion
            home.appliedAppearance = consoleConfig.appearance
        }
    }
    Connections {
        target: consoleConfig
        function onAppearanceChanged() {
            if (home.appliedAppearance === "" || home.appliedAppearance === consoleConfig.appearance) return
            if (home.themeShot) home.themeShot.destroy()            // (un changement en plein fondu)
            home.themeShot = themeShotComponent.createObject(home)
        }
    }
    property Item themeShot: null
    Component {
        id: themeShotComponent
        ShaderEffectSource {
            id: shot
            anchors.fill: parent
            z: 1000                                 // par-dessus tout l'accueil ; ni focus ni souris
            sourceItem: home
            live: false                             // une seule copie…
            recursive: true                         // (elle est dans ce qu'elle copie : vide à ce moment-là)
            Component.onCompleted: scheduleUpdate()
            // …faite : le nouveau thème passe dessous, elle s'efface.
            onScheduledUpdateCompleted: {
                if (fade.running) return
                home.appliedAppearance = consoleConfig.appearance
                fade.start()
            }
            // (sans image rendue d'ici là, écran éteint par exemple : le thème change quand même)
            Timer { interval: 2 * Theme.themeFade; running: true; onTriggered: shot.scheduledUpdateCompleted() }
            NumberAnimation {
                id: fade
                target: shot; property: "opacity"; to: 0; duration: Theme.themeFade; easing.type: Theme.easeOut
                onFinished: { if (home.themeShot === shot) home.themeShot = null; shot.destroy() }
            }
        }
    }
    // Les fiches des jeux (description, genres) dans la langue de la console, quand le PC les a.
    Binding { target: CompanionClient; property: "language"; value: home.english ? "en" : "fr" }

    // --- Première configuration (setup/SetupFlow) ---
    // Les PC vus sur le réseau, pour SetupPC : nom, ce qu'il fait tourner, son état.
    property var setupHosts: []
    function refreshSetupHosts() {
        var list = []
        for (var i = 0; i < hostScanner.count; i++) {
            var it = hostScanner.objectAt(i)
            if (!it) continue
            var address = SystemStatus.hostAddress(ComputerManager, it.hostName)
            var companion = companionOf(it.hostName, address)
            var detail = !it.isOnline ? qsTr("Hors ligne")
                       : companion ? [qsTr("Apollo · HostCompanion · Playnite")].concat(address !== "" ? [address] : []).join(" · ")
                       : qsTr("Apollo seulement · installez HostCompanion pour la bibliothèque")
            list.push({ index: i, name: it.hostName, detail: detail,
                        pill: !it.isOnline ? undefined : companion ? { text: qsTr("Prêt"), accent: true } : { text: qsTr("Sans jaquettes") } })
        }
        setupHosts = list
    }
    // Le HostCompanion découvert est-il sur ce PC ? (même adresse, ou même nom)
    function companionOf(name, address) {
        if (CompanionClient.certFingerprint === "" && !CompanionClient.paired) return false
        return address !== "" && CompanionClient.hostAddress === address
            || (CompanionClient.paired && name !== "" && CompanionClient.hostName.toLowerCase() === name.toLowerCase())
    }
    // ponytail: relevé toutes les secondes sur l'écran du choix du PC (les rôles du modèle ne
    // sont pas observables d'ici) ; à brancher sur les changements si ça pèse.
    Timer {
        interval: 1000; repeat: true; triggeredOnStart: true
        running: setupFlow.shown && setupFlow.step === "pc"
        onTriggered: home.refreshSetupHosts()
    }
    Timer {
        interval: Theme.wifiRescan; repeat: true
        running: setupFlow.shown && setupFlow.step === "wifi"
        onTriggered: WifiSetup.scan()
    }

    // Un PC choisi : il devient celui de la console, puis son code (Companion d'abord, s'il y en
    // a un à appairer : il transmettra le code Moonlight à Apollo tout seul).
    function chooseSetupHost(row) {
        var host = setupHosts[row]
        if (!host) return
        var it = hostScanner.objectAt(host.index)
        if (it && !it.isOnline) {
            if (it.isWakeable) {
                Sounds.play("host_wake_send")
                computerModel.wakeComputer(host.index)
            }
            setupFlow.notice = qsTr("%1 est hors ligne. Allumez-le, puis réessayez.").arg(host.name)
            Sounds.play("deny")
            return
        }
        setupHost = host.name
        consoleConfig.preferredHost = host.name
        pickActiveComputer()
        var companionPairing = companionOf(host.name, SystemStatus.hostAddress(ComputerManager, host.name)) && !CompanionClient.paired
        setupFlow.pair.mode = companionPairing ? "companion" : "moonlight"
        setupFlow.pair.hostName = host.name
        setupFlow.go("pair")
        maybeStartPairing()
        if (companionPairing) CompanionClient.startPairing(consoleName)
        else if (setupPaired) setupFlow.pair.done = true        // déjà associé : la coche, tout de suite
    }
    function cancelSetupPairing() {
        setupHost = ""
        pairingArmTimer.stop()
        pickActiveComputer()
    }
    // Associé : Moonlight appairé, et le Companion s'il y en a un.
    readonly property bool setupPaired: setupHost !== "" && activeHostName === setupHost && activeHostPaired
        && (setupFlow.pair.mode !== "companion" || CompanionClient.paired)
    onSetupPairedChanged: if (setupPaired && setupFlow.step === "pair") {
        Sounds.play("pairing_success")
        setupFlow.pair.done = true
    }
    // Le Companion appairé : reste le code Moonlight, qu'il soumet lui-même à Apollo.
    Connections {
        target: CompanionClient
        enabled: setupFlow.step === "pair"
        function onPairingSucceeded() {
            setupFlow.pair.busy = false
            setupFlow.pair.mode = "moonlight"
            home.maybeStartPairing()
        }
    }
    function addHostAt(address) {
        setupFlow.notice = ""
        ComputerManager.addNewHostManually(address.trim())
    }
    Connections {
        target: ComputerManager
        enabled: setupFlow.shown
        function onComputerAddCompleted(success, detectedPortBlocking) {
            if (success) {
                Sounds.play("select")
                home.refreshSetupHosts()
            } else {
                Sounds.play("deny")
                setupFlow.notice = detectedPortBlocking
                    ? qsTr("Le PC répond, mais ses ports sont bloqués : vérifiez son pare-feu.")
                    : qsTr("Aucun PC ne répond à cette adresse.")
            }
        }
    }

    // Bibliothèque : jaquettes reçues sur jeux à montrer (Companion), sinon les apps d'Apollo.
    readonly property var setupLibrary: {
        var games = companionList.filter(function(g) { return g.isInstalled || g.downloadable })
        if (games.length > 0)
            return { total: games.length, done: games.filter(function(g) { return g.cover || !g.coverPath }).length, playnite: true }
        return { total: allTiles.length, done: allTiles.length, playnite: false }
    }
    readonly property var setupSleepChoices: [30, 60, 120, 300, 600, 1800, 0]
    // La grille de « Votre bibliothèque » : les jeux (pas les applications) installés d'abord, puis, grisés, des jeux pas encore
    // téléchargés (un tiers de la grille au plus si les installés la rempliraient ; « Jeux non
    // installés » décoché : aucun, l'étagère n'en a plus).
    readonly property var setupLibraryTiles: {
        var room = Theme.libTiles
        var games = allTiles.filter(function(t) { return !t.utility })   // (pas Desktop, Steam… : des jeux)
        var installed = games.filter(function(t) { return !t.pending })
        var pending = games.filter(function(t) { return t.pending })
        var p = Math.min(pending.length, installed.length >= room ? Math.floor(room / 3) : room - installed.length)
        return installed.slice(0, room - p).concat(pending.slice(0, p))
    }
    // --- Profils : qui joue ---
    readonly property var profileList: Library.parse(consoleConfig.profiles, [])
    readonly property var activeProfileInfo: profileList.filter(function(p) { return p.id === consoleConfig.activeProfile })[0] || null
    // Le premier profil, celui de toujours : « Joueur 1 », avec les réglages déjà là.
    function firstStreamProfile() {
        if (consoleConfig.streamProfileInitialized) return
        StreamingPreferences.width = 1920
        StreamingPreferences.height = 1080
        StreamingPreferences.fps = 60
        StreamingPreferences.bitrateKbps = Math.max(
            StreamingPreferences.getDefaultBitrate(1920, 1080, 60, StreamingPreferences.enableYUV444), 30000)
        StreamingPreferences.save()
        consoleConfig.streamProfileInitialized = true
    }
    function ensureProfiles() {
        if (profileList.length > 0) return
        consoleConfig.profiles = JSON.stringify([ { id: "p1", name: qsTr("Joueur 1"), color: Theme.accentChoices[0] } ])
        consoleConfig.activeProfile = "p1"
    }
    function profileValues() {
        var v = {}
        Profiles.KEYS.forEach(function(k) { v[k] = consoleConfig[k] })
        return v
    }
    function switchProfile(id) {
        if (id === consoleConfig.activeProfile || !profileList.some(function(p) { return p.id === id })) return
        var r = Profiles.swap(Library.parse(consoleConfig.profileData, {}), consoleConfig.activeProfile, profileValues(), id)
        Profiles.KEYS.forEach(function(k) { consoleConfig[k] = r.values[k] })
        consoleConfig.profileData = JSON.stringify(r.store)
        consoleConfig.activeProfile = id
        rebuildShelf()
        if (settingsScreen.opened) refreshSettings()
        homeScreen.toast(qsTr("Bonjour %1 !").arg(activeProfileInfo ? activeProfileInfo.name : ""))
        applyProfileAccount()
        if (pendingDelete !== "" && pendingDelete !== id) {
            removeProfile(pendingDelete)
            homeScreen.toast(qsTr("Profil supprimé."))
        }
        pendingDelete = ""
    }

    // --- Le compte Steam de chaque profil (protocol.md « Comptes de jeux par profil ») ---
    // Le profil garde l'id de son compte (`steam`) et son nom (`steamName`) ; passer au profil
    // demande au PC de basculer Steam sur ce compte, et la bibliothèque suit.
    property string accountPickFor: ""          // profil dont on choisit le compte
    property var accountSwitching: null         // { id, name } pendant une bascule
    function pickSteamAccount(id) {
        accountPickFor = id
        CompanionClient.fetchAccounts()
    }
    // La clé d'API Web Steam, collée depuis le téléphone (code QR) : le PC connaît alors les jeux
    // possédés par chaque compte (sinon, seulement ceux installés ou lancés en dernier par lui).
    property string phoneTextFor: ""            // "steamkey" : le texte reçu est la clé d'API Steam
    // Le code QR d'une clé, remplacé par le clavier à l'écran (Y) : la page du téléphone n'est servie
    // que sur le réseau local de la console.
    property bool typedArtKey: false            // la clé SteamGridDB vient du clavier (réponse attendue)
    function typeKeyInstead() {
        var steam = phoneTextFor === "steamkey"
        phoneTextFor = ""
        closeSetupPhone()
        openKeyboard(steam ? "keySteam" : "keyArt", steam ? qsTr("Clé d'API Steam") : qsTr("Clé SteamGridDB"))
    }
    function openSteamKeyPrompt() {
        if (!PhoneUpload.start(qsTr("Clé d'API Steam"),
                               qsTr("Connecté à Steam, créez une clé gratuite sur steamcommunity.com/dev/apikey (domaine : cocoos), puis collez-la ici."),
                               qsTr("Envoyer à la console"), qsTr("Clé envoyée. Regardez la console."), 0, 0)) {
            homeScreen.toast(qsTr("Pas de réseau : impossible d'afficher le code."))
            return
        }
        phoneTextFor = "steamkey"
        setupPhone.title = qsTr("Scannez pour coller votre clé d'API Steam")
        setupPhone.rows = SystemStatus.qrRows(PhoneUpload.url)
        setupPhone.busy = false
        setupPhone.url = PhoneUpload.url
        setupPhone.forceActiveFocus()
    }
    function applyProfileAccount(replayed) {
        var p = activeProfileInfo
        if (!p || !p.steam || accountSwitching) return
        accountSwitching = { id: p.steam, name: p.name, replayed: replayed === true }
        accountSwitchTimeout.restart()
        CompanionClient.switchAccount("steam", p.steam)
    }
    function accountSwitchEnded(message) {
        var ended = accountSwitching
        accountSwitching = null
        accountSwitchTimeout.stop()
        // Le profil a changé pendant la bascule (A, B, puis A) : le PC passe au compte du profil actif,
        // une fois (une bascule rejouée ne se rejoue pas : pas de boucle sur une erreur du PC).
        var p = activeProfileInfo
        if (ended && !ended.replayed && p && p.steam && p.steam !== ended.id) { applyProfileAccount(true); return }
        refocus()
        if (message !== "" && !setupFlow.shown) homeScreen.toast(message)
    }
    function accountError(code) {
        return code === "GAME_RUNNING" ? qsTr("Fermez d'abord le jeu en cours sur le PC : Steam garde l'ancien compte.")
             : code === "DOWNLOAD_IN_PROGRESS" ? qsTr("Un téléchargement Steam est en cours ou en pause : terminez-le ou annulez-le avant de changer de compte.")
             : code === "STEAM_LOGIN" ? qsTr("Steam n'a pas pu se connecter à ce compte : reconnectez-le (Ajouter un compte). Le compte précédent est revenu.")
             : code === "STEAM_BUSY" ? qsTr("Steam ne s'est pas fermé sur le PC : le compte n'a pas changé.")
             : code === "UNKNOWN_ACCOUNT" ? qsTr("Ce compte Steam n'est plus mémorisé sur le PC.")
             : code === "SWITCH_IN_PROGRESS" ? qsTr("Un changement de compte est déjà en cours sur le PC.")
             : code === "STEAM_UNAVAILABLE" || code === "UNREACHABLE" || code === "NOT_PAIRED"
               ? qsTr("Ce PC ne sait pas changer de compte Steam.")
             : qsTr("Le compte Steam n'a pas pu être changé.")
    }
    function accountMenuChosen(key) {
        var p = profileById(accountPickFor)
        accountPickFor = ""
        if (!p) return
        if (key === "add") { CompanionClient.addAccount("steam"); return }
        if (key === "steamkey") { openSteamKeyPrompt(); return }
        if (key === "none") { setProfileSteam(p.id, "", ""); return }
        chooseSteamAccount(p.id, key.slice(6), (accountMenu.names || {})[key.slice(6)] || "", true)
    }
    // Le compte `steamId` pour le profil `id` ; déjà celui d'un autre profil : on le confirme d'abord.
    // `now` : le PC bascule tout de suite si c'est le profil actif (sinon au passage à ce profil).
    function chooseSteamAccount(id, steamId, name, now) {
        var owner = profileList.filter(function(o) { return o.id !== id && o.steam === steamId })[0]
        var apply = function() {
            setProfileSteam(id, steamId, name)
            if (now && id === consoleConfig.activeProfile) applyProfileAccount()
        }
        if (!owner) { apply(); return }
        // Prendre le compte d'un autre profil : son code d'abord, s'il en a un.
        confirmDialog.ask(qsTr("%1 est déjà le compte de %2").arg(name).arg(owner.name),
                          qsTr("Les deux profils verront les mêmes jeux Steam, et joueront avec ce compte."),
                          qsTr("Utiliser aussi"), function() { home.unlockProfile(owner.id, apply) }, "", false)
    }
    function setProfileSteam(id, steamId, name) {
        consoleConfig.profiles = JSON.stringify(Profiles.update(profileList, id, { steam: steamId, steamName: name }))
        if (settingsScreen.opened) refreshSettings()
    }

    // --- « Votre compte Steam » : première configuration, et nouveau profil (« + » de Qui joue ?) ---
    // Le compte choisi ne bascule pas tout de suite : à l'écran Bibliothèque (configuration), ou en
    // refermant le nouveau profil — Steam et Playnite redémarrent sur le PC pendant 30 à 60 s.
    property bool addingProfile: false
    property var setupSteam: ({ state: "idle", accounts: [], keyConfigured: true })   // idle | loading | done
    property bool setupSteamMissing: false      // « Mon compte n'est pas dans la liste » ouvert
    property string steamFetchFor: ""           // "setup" : la réponse de GET /v1/accounts va à cet écran
    // Console configurée avant les comptes par profil : une fois, si le PC a des comptes Steam et que le
    // profil n'en a pas, on le dit (au démarrage).
    function maybeSteamHint() {
        var me = activeProfileInfo
        if (!setupDone || consoleConfig.steamHintShown || !me || me.steam || steamFetchFor !== "") return
        steamFetchFor = "hint"
        CompanionClient.fetchAccounts()
    }
    // Un magasin dont le compte s'est déconnecté sur le PC (Steam…) : ses jeux achetés mais pas installés
    // manquent. Dit une fois par déconnexion, l'accueil au repos (jamais pendant un lancement ou un jeu) ;
    // la ligne reste dans Réglages › PC et streaming tant qu'il n'est pas reconnecté.
    readonly property string reconnectStores: (CompanionClient.reconnect || []).join("\n")
    readonly property string reconnectNews: {
        if (!setupDone || setupFlow.shown || homeBlocked || homeScreen.launching || settingsScreen.opened
                || !homeScreen.toastAllowed || reconnectStores === "") return ""
        var shown = Library.parse(consoleConfig.reconnectShown, [])
        return reconnectStores.split("\n").filter(function(s) { return shown.indexOf(s) < 0 }).join(", ")
    }
    onReconnectStoresChanged: {
        // Reconnecté : une prochaine déconnexion se redira.
        var now = reconnectStores.split("\n"), shown = Library.parse(consoleConfig.reconnectShown, [])
        var kept = shown.filter(function(s) { return now.indexOf(s) >= 0 })
        if (kept.length !== shown.length) consoleConfig.reconnectShown = JSON.stringify(kept)
        if (settingsScreen.opened) refreshSettings()
    }
    onReconnectNewsChanged: if (reconnectNews !== "") Qt.callLater(announceReconnect)
    function announceReconnect() {
        if (reconnectNews === "") return
        homeScreen.toast(qsTr("%1 à reconnecter : vos derniers achats n'apparaissent plus. Réglages › PC et streaming.").arg(reconnectNews))
        consoleConfig.reconnectShown = JSON.stringify(reconnectStores.split("\n"))
    }
    // A sur la ligne des Réglages : la connexion s'ouvre sur l'écran du PC (l'id du magasin vient de sa liste).
    // Les Réglages couvrent l'accueil et ses bulles : la ligne dit elle-même où l'on en est.
    property string reconnectWanted: ""
    property bool reconnectPending: false
    property string reconnectNotice: ""         // sous la ligne de `reconnectWanted`
    onReconnectNoticeChanged: if (settingsScreen.opened) refreshSettings()
    function reconnectStore(name) {
        reconnectWanted = name
        reconnectPending = true
        reconnectNotice = qsTr("Ouverture sur l'écran de %1…").arg(activeHostName)
        CompanionClient.fetchLibraries()
    }
    Connections {
        target: CompanionClient
        enabled: home.reconnectPending
        function onLibraries(list, ok) {
            var store = list.find(function(l) { return l.name === home.reconnectWanted })
            if (ok && store) return CompanionClient.connectLibrary(store.pluginId)
            onLibraryConnect("", false)
        }
        function onLibraryConnect(pluginId, ok) {
            home.reconnectPending = false
            home.reconnectNotice = ok ? qsTr("Connexion ouverte sur l'écran de %1").arg(home.activeHostName)
                                      : qsTr("Le PC n'a pas pu ouvrir la connexion.")
        }
    }
    // Console et HostCompanion sans version du protocole en commun (CompanionClient.tooOld) : dit par l'île de la barre du haut,
    // ici en toutes lettres, et à la place du code d'appairage.
    readonly property string tooOldText: CompanionClient.tooOld === "host"
        ? qsTr("HostCompanion est trop ancien sur %1 pour cette console. Mettez-le à jour sur le PC.").arg(CompanionClient.hostName)
        : CompanionClient.tooOld === "console" ? qsTr("Cette console est trop ancienne pour %1. Mettez-la à jour.").arg(CompanionClient.hostName) : ""
    onTooOldTextChanged: if (settingsScreen.opened) refreshSettings()
    // Mise à jour de HostCompanion sur le PC. Il l'installe seul quand personne ne joue ; ici on peut la lancer, car un
    // PC allumé seulement pour jouer n'est jamais tranquille. Dite une fois par version, l'accueil au repos.
    readonly property var hostUpdate: CompanionClient.hostUpdate || ({})
    property string hostUpdateNotice: ""        // sous la ligne des Réglages
    property string hostUpdateWanted: ""        // la version demandée d'ici, jusqu'au retour du PC
    readonly property string hostUpdateNews: hostUpdate.state !== "available" || hostUpdate.available === consoleConfig.hostUpdateShown
            || !setupDone || setupFlow.shown || homeBlocked || homeScreen.launching || settingsScreen.opened
            || !homeScreen.toastAllowed || reconnectNews !== "" ? "" : hostUpdate.available
    onHostUpdateNewsChanged: if (hostUpdateNews !== "") Qt.callLater(announceHostUpdate)
    function announceHostUpdate() {
        if (hostUpdateNews === "") return
        homeScreen.toast(qsTr("Mise à jour disponible pour %1. Réglages › PC et streaming.").arg(activeHostName))
        consoleConfig.hostUpdateShown = hostUpdateNews
    }
    readonly property var hostUpdateRow: {
        var s = hostUpdate.state
        if (hostUpdateWanted === "" && s !== "available" && s !== "installing" && s !== "failed") return []
        var busy = hostUpdateWanted !== "" || s === "installing"
        return [ { key: "hostupdate", label: qsTr("Mettre à jour %1").arg(activeHostName), action: !busy, group: "hostupdate",
                   value: hostUpdateWanted || hostUpdate.available,
                   sub: busy ? qsTr("Installation… %1 revient dans quelques minutes").arg(activeHostName)
                      : hostUpdateNotice !== "" ? hostUpdateNotice
                      : s === "failed" ? qsTr("L'installation a échoué. Le PC réessaiera plus tard.")
                      : hostUpdate.notes || qsTr("Les jeux seront indisponibles pendant une à deux minutes") } ]
    }
    onHostUpdateRowChanged: if (settingsScreen.opened) refreshSettings()
    onHostUpdateChanged: {
        if (hostUpdateWanted === "" || hostUpdate.current !== hostUpdateWanted) return
        hostUpdateWanted = ""
        homeScreen.toast(qsTr("%1 est à jour").arg(activeHostName))
    }
    function installHostUpdate() {
        if (hostUpdateWanted !== "" || hostUpdate.state !== "available") return
        hostUpdateNotice = ""
        hostUpdateWanted = hostUpdate.available
        hostUpdateTimeout.restart()
        CompanionClient.installHostUpdate()
    }
    function hostUpdateStopped(text) {
        hostUpdateWanted = ""
        hostUpdateNotice = text
    }
    Timer {
        id: hostUpdateTimeout
        interval: 15 * 60000
        onTriggered: if (home.hostUpdateWanted !== "") home.hostUpdateStopped(qsTr("L'installation prend plus de temps que prévu. Regardez l'écran du PC."))
    }
    Connections {
        target: CompanionClient
        function onHostUpdateRefused(code) {
            home.hostUpdateStopped(code === "SESSION_ACTIVE" ? qsTr("Un jeu est ouvert sur le PC. Fermez-le, puis réessayez.")
                                 : code === "DOWNLOAD_BUSY" ? qsTr("Un jeu se télécharge. Réessayez quand ce sera fini.")
                                 : qsTr("Le PC n'a pas pu lancer la mise à jour."))
        }
    }
    function enterSteamStep() {
        setupSteamMissing = false
        refreshSetupSteam()
        setupFlow.go("steam")
    }
    function refreshSetupSteam() {
        setupSteam = { state: "loading", accounts: setupSteam.accounts || [], keyConfigured: setupSteam.keyConfigured }
        steamFetchFor = "setup"
        CompanionClient.fetchAccounts()
    }
    // Rien à choisir (PC sans Steam, Companion sans comptes) : l'écran passe tout seul.
    function setupSteamLoaded(steam, ok) {
        var list = ok && steam.accounts ? steam.accounts : []
        setupSteam = { state: "done", accounts: list, keyConfigured: steam.keyConfigured !== false }
        var me = activeProfileInfo
        if (list.length === 0) {
            if (setupFlow.shown && setupFlow.step === "steam" && setupFlow.forward) leaveSteamStep()
            return
        }
        // Un seul compte sur le PC : c'est le sien, déjà coché (sauf s'il est pris par un autre profil).
        if (me && !me.steam && list.length === 1
                && !profileList.some(function(o) { return o.id !== me.id && o.steam === list[0].id }))
            setProfileSteam(me.id, list[0].id, list[0].name)
    }
    function setupSteamAction(key) {
        var me = activeProfileInfo
        if (!me) return
        if (key === "refresh") refreshSetupSteam()
        else if (key === "missing") setupSteamMissing = !setupSteamMissing
        else if (key === "add") CompanionClient.addAccount("steam")
        else if (key === "steamkey") openSteamKeyPrompt()
        else if (key === "continue") leaveSteamStep()
        else if (key.indexOf("steam:") === 0) {
            var id = key.slice(6)
            var account = setupSteam.accounts.filter(function(a) { return a.id === id })[0]
            if (me.steam === id) setProfileSteam(me.id, "", "")        // A sur le compte coché : décoché
            else chooseSteamAccount(me.id, id, account ? account.name : "", false)
        }
    }
    function leaveSteamStep() {
        if (!addingProfile) { setupFlow.go("accounts"); return }
        addingProfile = false                   // le nouveau profil est prêt : la console bascule son compte
        applyProfileAccount()
    }
    readonly property var setupSteamRows: {
        var s = setupSteam, me = activeProfileInfo, host = activeHostName
        var section = qsTr("Comptes Steam de %1").arg(host)
        if (s.state !== "done")
            return [ { key: "loading", label: qsTr("Recherche des comptes Steam de %1…").arg(host), group: "steam", section: section },
                     { key: "continue", label: qsTr("Passer"), action: true, group: "next" } ]
        var rows = s.accounts.map(function(a, i) {
            var owner = profileList.filter(function(o) { return me && o.id !== me.id && o.steam === a.id })[0]
            return { key: "steam:" + a.id, label: a.name, check: !!me && me.steam === a.id, action: true, chevron: false,
                     sub: owner ? qsTr("Déjà le compte de %1").arg(owner.name) : undefined,
                     group: "steam", section: i === 0 ? section : undefined }
        })
        rows.push({ key: "missing", label: qsTr("Mon compte n'est pas dans la liste"), action: true, chevron: false,
                    sub: setupSteamMissing ? qsTr("Une fois, devant le PC : connectez-vous à Steam avec « Se souvenir de moi »") : undefined,
                    group: "steamMissing" })
        if (setupSteamMissing)
            rows.push({ key: "add", label: qsTr("Ouvrir Steam sur l'écran du PC"), sub: qsTr("Puis Y : actualiser la liste"),
                        action: true, group: "steamMissing" })
        if (s.accounts.length >= 2 && !s.keyConfigured)
            rows.push({ key: "steamkey", label: qsTr("Clé d'API Steam (facultatif)"),
                        sub: qsTr("Pour que chacun voie tous ses jeux · 2 min, depuis votre téléphone"),
                        action: true, group: "steamKey", section: qsTr("Plusieurs comptes sur ce PC") })
        rows.push({ key: "continue", label: me && me.steam ? qsTr("Continuer") : qsTr("Passer"), action: true, group: "next" })
        return rows
    }
    readonly property string setupSteamText: addingProfile && activeProfileInfo
        ? qsTr("Celui dont %1 verra les jeux.").arg(activeProfileInfo.name)
        : qsTr("Celui dont vous verrez les jeux. Les autres membres choisiront le leur dans leur profil.")
    // La fin de la configuration : qui, quel compte, combien de jeux.
    readonly property string setupSummary: {
        var me = activeProfileInfo
        if (!me) return ""
        var parts = [me.name]
        if (me.steamName) parts.push(qsTr("Steam : %1").arg(me.steamName))
        if (accountSwitching) parts.push(qsTr("vos jeux arrivent"))
        else if (allTiles.length > 0) parts.push(allTiles.length === 1 ? qsTr("1 jeu") : qsTr("%1 jeux").arg(allTiles.length))
        return parts.join(" · ")
    }
    Timer {
        id: accountSwitchTimeout
        interval: 200000                        // Steam et Playnite redémarrent : ~180 s au pire (fermeture 30, connexion 60, Playnite 90)
        onTriggered: home.accountSwitchEnded(qsTr("Le PC n'a pas confirmé le changement de compte Steam."))
    }
    Connections {
        target: CompanionClient
        function onAccounts(steam, ok) {
            if (home.steamFetchFor === "hint") {
                home.steamFetchFor = ""
                if (!ok || !steam.accounts || steam.accounts.length === 0) return
                consoleConfig.steamHintShown = true
                homeScreen.toast(qsTr("Liez votre compte Steam à votre profil : Réglages › Profils."))
                return
            }
            if (home.steamFetchFor === "setup") {
                home.steamFetchFor = ""
                home.setupSteamLoaded(steam, ok)
                return
            }
            var p = home.profileById(home.accountPickFor)
            if (!p) return
            if (!ok || !steam.accounts) {
                home.accountPickFor = ""
                homeScreen.toast(qsTr("Ce PC ne sait pas encore changer de compte Steam."))
                return
            }
            var names = {}
            steam.accounts.forEach(function(a) { names[a.id] = a.name })
            accountMenu.names = names
            accountMenu.title = qsTr("Compte Steam de %1").arg(p.name)
            accountMenu.message = qsTr("Les comptes déjà connectés une fois sur le PC, avec « Se souvenir de moi ».")
            accountMenu.actions = steam.accounts.map(function(a) {
                return { label: a.id === p.steam ? qsTr("%1 · actuel").arg(a.name) : a.name, key: "steam:" + a.id }
            }).concat([ { label: steam.keyConfigured ? qsTr("Changer la clé d'API Steam") : qsTr("Ajouter la clé d'API Steam"), key: "steamkey" },
                        { label: qsTr("Ajouter un compte sur le PC"), key: "add" },
                        { label: qsTr("Aucun : ne pas changer de compte"), key: "none" } ])
            accountMenu.open()
        }
        function onAccountSwitch(store, id, state, error) {
            if (!home.accountSwitching || id !== home.accountSwitching.id) return
            if (state === "DONE") home.accountSwitchEnded(qsTr("Les jeux de %1 sont là.").arg(home.accountSwitching.name))
            else if (state === "ERROR") home.accountSwitchEnded(home.accountError(error))
        }
        function onSteamApiKeySet(ok, code) {
            home.phoneTextFor = ""
            home.closeSetupPhone()
            if (ok && setupFlow.shown) home.refreshSetupSteam()
            homeScreen.toast(ok ? qsTr("Clé d'API Steam enregistrée : chaque profil voit les jeux de son compte.")
                           : code === "INVALID_KEY" ? qsTr("Steam a refusé cette clé.")
                           : qsTr("Le PC n'a pas pu vérifier la clé auprès de Steam."))
        }
        function onAccountAdd(ok) {
            homeScreen.toast(ok ? qsTr("Steam s'ouvre sur l'écran du PC : connectez-vous avec « Se souvenir de moi », puis choisissez le compte ici.")
                                : qsTr("Le PC n'a pas pu ouvrir Steam."))
        }
    }
    // `pin` : les 4 chiffres choisis à la création (gardés hachés).
    function addProfile(name, pin) {
        name = name.trim()
        if (name === "") return
        var id = Profiles.nextId(profileList)
        var used = profileList.map(function(p) { return p.color })
        var color = Theme.accentChoices.filter(function(c) { return used.indexOf(c) < 0 })[0] || Theme.accentChoices[0]
        consoleConfig.profileData = JSON.stringify(Profiles.fresh(Library.parse(consoleConfig.profileData, {}), id, profileValues()))
        var profile = { id: id, name: name, color: color }
        if (pin && Profiles.validPin(pin)) profile.pin = Profiles.pinHash(id, pin)
        consoleConfig.profiles = JSON.stringify(profileList.concat([ profile ]))
        switchProfile(id)
    }
    // Supprimer un profil ; le sien : on passe d'abord à un autre (avec son code), puis il part.
    property string pendingDelete: ""
    function deleteProfile(id) {
        if (profileList.length < 2) return
        if (id !== consoleConfig.activeProfile) {
            removeProfile(id)
            homeScreen.toast(qsTr("Profil supprimé."))
            return
        }
        pendingDelete = id
        var others = profileList.filter(function(p) { return p.id !== id })
        if (others.length === 1) requestProfile(others[0].id)
        else {
            whoPlays.profiles = others
            whoPlays.activeId = ""
            whoPlays.addable = false
            whoPlays.open()
        }
    }
    function profileById(id) { return profileList.filter(function(p) { return p.id === id })[0] || null }

    // --- Code à 4 chiffres des profils (PinPad) ---
    // `pinStep` : { check(code) → bool (null : tout code va), then(code), guarded }. Un mauvais code fait
    // trembler les cases et laisse réessayer ; B abandonne. `guarded` : l'id du profil dont on demande le
    // code, "" quand on en choisit un.
    property var pinStep: null
    // Le code d'un profil (`guarded`) : après 5 erreurs de suite, une attente avant le suivant (30 s,
    // puis le double à chaque erreur, 5 min au plus), affichée sur le pavé.
    // ponytail: compteur en mémoire, remis à zéro au redémarrage ; l'écrire dans consoleConfig s'il le faut.
    property int pinFailures: 0
    property double pinLockedUntil: 0
    function askPin(title, subtitle, check, then, guarded) {
        pinStep = { check: check, then: then, guarded: guarded || "" }
        pinPad.open(title, subtitle)
    }
    function pinEntered(code) {
        var step = pinStep
        if (!step) return
        if (step.check && !step.check(code)) {
            if (step.guarded && ++pinFailures >= 5)
                pinLockedUntil = Date.now() + Math.min(300000, 30000 * Math.pow(2, pinFailures - 5))
            pinPad.opened = true
            pinPad.forceActiveFocus()
            pinPad.refuse()
            return
        }
        if (step.guarded) pinFailures = 0
        pinStep = null
        step.then(code)
        refocus()
    }
    // Choisir un code : deux fois les mêmes 4 chiffres.
    function choosePin(name, then) {
        askPin(qsTr("Choisissez un code"), qsTr("4 chiffres, demandés pour passer au profil de %1").arg(name), null, function(first) {
            askPin(qsTr("Confirmez le code"), qsTr("Les mêmes 4 chiffres"), function(code) { return code === first },
                   function() { then(first) })
        })
    }
    // Code oublié (Y sur le pavé) : l'accès au PC fait foi. La liaison du Companion est refaite (le PC
    // affiche un code à 6 chiffres, `pinPairing`), puis un nouveau code se choisit et ce qui attendait le
    // code reprend. Échec ou abandon : retour au pavé, l'ancien code et l'attente après 5 erreurs restent,
    // et la console reste liée (CompanionClient ne remplace son jeton qu'une fois le nouveau reçu).
    function forgotPin() {
        if (!CompanionClient.paired) return pinForgottenFailed(qsTr("Il faut d'abord lier cette console à HostCompanion, sur votre PC."))
        if (!CompanionClient.eventsConnected) return pinForgottenFailed(pcSilentText)
        pinPad.opened = false
        pinPairing.reset()
        pinPairing.opened = true
        pinPairing.forceActiveFocus()
        Sounds.play("open")
        CompanionClient.startPairing(consoleName)
    }
    readonly property string pcSilentText: tooOldText !== "" ? tooOldText : qsTr("%1 ne répond pas. Il doit être allumé pour choisir un nouveau code.").arg(CompanionClient.hostName)
    // Retour au pavé ; `notice` vide : on a renoncé (B).
    function pinForgottenFailed(notice) {
        pinPairing.opened = false
        pinPad.opened = true
        pinPad.notice = notice
        pinPad.forceActiveFocus()
        Sounds.play(notice === "" ? "back" : "deny")
    }
    function pinForgottenProved() {
        var step = pinStep
        pinPairing.opened = false
        choosePin(profileById(step.guarded).name, function(pin) {
            setProfilePin(step.guarded, pin)
            pinFailures = 0
            pinLockedUntil = 0
            step.then(pin)
        })
    }
    // `pin` vide : le profil n'a plus de code.
    function setProfilePin(id, pin) {
        consoleConfig.profiles = JSON.stringify(Profiles.update(profileList, id, { pin: pin === "" ? "" : Profiles.pinHash(id, pin) }))
        if (settingsScreen.opened) refreshSettings()
    }
    // Le code du profil `id`, puis `then()` ; un profil sans code passe tout de suite.
    function unlockProfile(id, then) {
        var p = profileById(id)
        if (!p) return
        if (!Profiles.hasPin(p)) { then(); return }
        askPin(qsTr("Code de %1").arg(p.name), "", function(code) { return Profiles.checkPin(p, code) },
               function() { then() }, id)
    }
    function requestProfile(id) {
        if (id === consoleConfig.activeProfile) return
        unlockProfile(id, function() { switchProfile(id) })
    }
    // Nouveau profil : le profil actuel choisit d'abord son code s'il n'en a pas (sinon on y
    // reviendrait librement), puis le prénom du nouveau et son code.
    function startAddProfile() {
        var me = activeProfileInfo
        if (me && !Profiles.hasPin(me)) {
            choosePin(me.name, function(pin) {
                setProfilePin(me.id, pin)
                openKeyboard("profileName", qsTr("Prénom du nouveau profil"))
            })
            return
        }
        openKeyboard("profileName", qsTr("Prénom du nouveau profil"))
    }
    function newProfileNamed(name) {
        name = name.trim()
        if (name === "") return
        choosePin(name, function(pin) {
            addProfile(name, pin)
            addingProfile = true
            setupFlow.firstStep = "profile"
            setupFlow.go("profile")
        })
    }
    // Le menu d'un profil (Réglages › Profils) ; celui d'un autre demande son code d'abord.
    property string profileMenuFor: ""
    function openProfileMenu(id) {
        var p = profileById(id)
        if (!p) return
        var mine = id === consoleConfig.activeProfile
        var show = function() {
            profileMenuFor = id
            profileMenu.title = p.name
            profileMenu.actions = (mine ? [] : [ { label: qsTr("Passer à ce profil"), key: "switch" } ]).concat([
                { label: qsTr("Renommer"), key: "rename" },
                { label: qsTr("Changer la photo"), key: "photo" },
                { label: Profiles.hasPin(p) ? qsTr("Changer le code") : qsTr("Choisir un code"), key: "pin" },
                { label: qsTr("Compte Steam : %1").arg(p.steamName ? p.steamName : qsTr("aucun")), key: "steam" } ],
                profileList.length > 1 ? [ { label: qsTr("Supprimer ce profil"), key: "delete" } ] : [])
            profileMenu.open()
        }
        if (mine) show()
        else unlockProfile(id, show)
    }
    function profileMenuChosen(key) {
        var id = profileMenuFor, p = profileById(id)
        if (!p) return
        if (key === "switch") switchProfile(id)
        else if (key === "rename") { renameFor = id; openKeyboard("profileRename", qsTr("Prénom"), p.name) }
        else if (key === "photo") openProfilePhoto(id)
        else if (key === "pin") choosePin(p.name, function(pin) { setProfilePin(id, pin); homeScreen.toast(qsTr("Code changé.")) })
        else if (key === "steam") pickSteamAccount(id)
        else if (key === "delete")
            confirmDialog.ask(qsTr("Supprimer %1 ?").arg(p.name),
                              id === consoleConfig.activeProfile
                              ? qsTr("Ses favoris, jeux récents et préférences sont effacés de la console. Choisissez d'abord le profil qui prend la main.")
                              : qsTr("Ses favoris, jeux récents et préférences sont effacés de la console."),
                              qsTr("Supprimer"), function() { deleteProfile(id) }, "", false)
    }
    function removeProfile(id) {
        if (id === consoleConfig.activeProfile || profileList.length < 2) return
        var r = Profiles.remove(profileList, Library.parse(consoleConfig.profileData, {}), id)
        PhoneUpload.removeImage(id)
        consoleConfig.profileData = JSON.stringify(r.store)
        consoleConfig.profiles = JSON.stringify(r.list)
        if (settingsScreen.opened) refreshSettings()
    }
    // Le nom de la console : celui que montre le PC (« Désappairer une console »), 40 caractères comme lui.
    readonly property string consoleName: consoleConfig.consoleName !== "" ? consoleConfig.consoleName
        : /^(localhost.*)?$/.test(SystemStatus.deviceName) ? qsTr("Console") : SystemStatus.deviceName
    Binding { target: CompanionClient; property: "consoleName"; value: home.consoleName }
    function renameConsole(name) {
        consoleConfig.consoleName = name.trim().slice(0, 40)        // vide : le nom de la machine
        if (settingsScreen.opened) refreshSettings()
    }
    // Renommer un profil, lui donner sa photo (depuis le téléphone, par code QR).
    property string photoFor: ""           // le profil dont la photo est attendue
    property string renameFor: ""
    function renameProfile(id, name) {
        name = name.trim()
        if (name === "") return
        consoleConfig.profiles = JSON.stringify(Profiles.update(profileList, id, { name: name }))
        if (settingsScreen.opened) refreshSettings()
    }
    function openProfilePhoto(id) {
        if (!PhoneUpload.start(qsTr("Photo de profil"), qsTr("Choisissez une photo : elle sera recadrée en rond."),
                               qsTr("Envoyer à la console"), qsTr("Photo envoyée. Regardez la console."), 512, 512)) {
            homeScreen.toast(qsTr("Pas de réseau : la photo se fera plus tard, dans Réglages › Profils."))
            return
        }
        photoFor = id
        setupPhone.title = qsTr("Scannez pour envoyer votre photo")
        setupPhone.rows = SystemStatus.qrRows(PhoneUpload.url)
        setupPhone.busy = false
        setupPhone.url = PhoneUpload.url
        setupPhone.forceActiveFocus()
    }
    function setProfilePhoto(id, path) {
        var url = PhoneUpload.keepImage(path, id)
        if (url === "") { homeScreen.toast(qsTr("La photo n'a pas pu être rangée.")); return }
        consoleConfig.profiles = JSON.stringify(Profiles.update(profileList, id, { photo: url }))
        if (settingsScreen.opened) refreshSettings()
    }
    // Première configuration, étape « Qui êtes-vous ? » (le profil actif).
    function profileAction(key) {
        var me = activeProfileInfo
        if (!me) return
        if (key === "name") {
            renameFor = me.id
            openKeyboard("profileRename", qsTr("Votre prénom"), me.name)
        }
        else if (key === "photo") openProfilePhoto(me.id)
        else if (key === "pin") choosePin(me.name, function(pin) { setProfilePin(me.id, pin) })
        else if (key === "continue") {
            if (Profiles.hasPin(me)) enterSteamStep()
            else choosePin(me.name, function(pin) { setProfilePin(me.id, pin); enterSteamStep() })
        }
    }
    readonly property var setupProfileRows: [
        { key: "name", label: qsTr("Prénom"), value: activeProfileInfo ? activeProfileInfo.name : "", action: true,
          group: "profile", section: qsTr("Votre profil") },
        { key: "photo", label: qsTr("Photo"), value: activeProfileInfo && activeProfileInfo.photo ? qsTr("Ajoutée") : qsTr("Aucune"),
          sub: qsTr("Envoyée depuis votre téléphone, par code QR"), action: true, group: "profile" },
        { key: "pin", label: qsTr("Code à 4 chiffres"), value: Profiles.hasPin(activeProfileInfo) ? qsTr("Choisi") : qsTr("À choisir"),
          sub: qsTr("Demandé pour passer à votre profil"), action: true, group: "profile" },
        { key: "continue", label: qsTr("Continuer"), action: true, group: "next" } ]
    // « Qui joue ? » ne s'ouvre qu'à la demande (bouton de profil, menu Home), jamais au démarrage.
    function openWhoPlays() {
        pendingDelete = ""
        whoPlays.addable = true
        whoPlays.profiles = profileList
        whoPlays.activeId = consoleConfig.activeProfile
        whoPlays.open()
    }

    // --- Première configuration : test de connexion et comptes de jeux ---
    readonly property var setupProfileKeys: ["balanced", "quality", "competitive", "saver"]
    readonly property var setupProfileNames: ({ competitive: qsTr("Compétitif"), balanced: qsTr("Équilibré"),
                                                quality: qsTr("Qualité"), saver: qsTr("Éco") })
    property var setupSpeed: ({ state: "idle", mbps: -1, latency: -1, profile: "" })
    function startSetupSpeed() {
        if (setupSpeed.state === "testing") return
        setupSpeed = { state: "testing", mbps: -1, latency: -1, profile: "" }
        CompanionClient.speedTest()
    }
    function chooseSetupProfile(index) {
        var profile = setupProfileKeys[index]
        consoleConfig.streamProfile = profile
        setupSpeed = { state: setupSpeed.state, mbps: setupSpeed.mbps, latency: setupSpeed.latency, profile: profile,
                       recommended: setupSpeed.recommended }
    }
    readonly property var setupSpeedRows: {
        var s = setupSpeed, rows
        if (s.state === "testing" || s.state === "idle") {
            rows = [ { key: "testing", label: qsTr("Mesure en cours…"), sub: qsTr("Latence et débit vers %1").arg(activeHostName),
                       group: "speed", section: qsTr("Connexion") } ]
        } else {
            var facts = s.state === "failed" ? qsTr("Mesure impossible : profil %1").arg(setupProfileNames[s.recommended])
                : qsTr("Latence %1 · débit %2 Mb/s · conseillé : %3")
                      .arg(s.latency >= 0 ? s.latency + " ms" : "—").arg(Math.round(s.mbps)).arg(setupProfileNames[s.recommended])
            rows = [ { key: "quality", label: qsTr("Qualité d'image"), sub: facts, height: Theme.micRowTwoLine,
                       options: setupProfileKeys.map(function(k) { return setupProfileNames[k] }),
                       index: Math.max(0, setupProfileKeys.indexOf(s.profile)), group: "speed", section: qsTr("Connexion") } ]
        }
        return rows.concat([ { key: "continue", label: qsTr("Continuer"), action: true, group: "next" } ])
    }
    Connections {
        target: CompanionClient
        function onSpeedTestDone(mbps) {
            if (home.setupSpeed.state !== "testing") return
            var latency = SystemStatus.latencyMs
            var profile = StreamProfiles.recommend(mbps, latency)
            consoleConfig.streamProfile = profile           // conseillée, et appliquée tout de suite
            consoleConfig.streamProfileInitialized = true
            home.setupSpeed = { state: mbps >= 0 ? "done" : "failed", mbps: mbps, latency: latency,
                                profile: profile, recommended: profile }
        }
        function onLibraries(list, ok) {
            home.setupAccounts = { state: ok ? "done" : "failed", list: ok ? list : home.setupAccounts.list,
                                   opening: home.setupAccounts.opening }
            // Aucun autre magasin que Steam sur le PC : « Vos autres magasins » passe tout seul (en avançant).
            var others = list.filter(function(l) { return (l.clientInstalled || l.connected) && l.pluginId !== home.steamPluginId })
            if (ok && others.length === 0 && setupFlow.shown && setupFlow.step === "accounts" && setupFlow.forward)
                setupFlow.go("library")
        }
        function onLibraryConnect(pluginId, ok) {
            home.setupAccounts = { state: home.setupAccounts.state, list: home.setupAccounts.list,
                                   opening: ok ? pluginId : "" }
        }
    }
    property var setupAccounts: ({ state: "idle", list: [], opening: "" })
    function refreshSetupAccounts() {
        if (setupAccounts.state === "idle") setupAccounts = { state: "loading", list: [], opening: "" }
        CompanionClient.fetchLibraries()
    }
    function setupAccountAction(key) {
        if (key === "refresh") refreshSetupAccounts()
        else if (key.indexOf("lib:") === 0) CompanionClient.connectLibrary(key.slice(4))
    }
    // Pendant l'étape, la liste se relit seule (une connexion se termine sur le PC).
    Timer {
        interval: 5000; repeat: true
        running: setupFlow.shown && setupFlow.step === "accounts" && home.setupAccounts.state !== "loading"
        onTriggered: CompanionClient.fetchLibraries()
    }
    // Steam a son propre écran (« Votre compte Steam ») : « Vos autres magasins » ne le montre pas.
    readonly property string steamPluginId: "cb91dfc9-b977-43bf-8e70-55f46e410fab"
    readonly property var setupAccountRows: {
        var a = setupAccounts, host = activeHostName, rows
        if (a.state === "loading" || a.state === "idle") {
            rows = [ { key: "loading", label: qsTr("Recherche de vos comptes sur %1…").arg(host), group: "libs" } ]
        } else if (a.state === "failed" && a.list.length === 0) {
            rows = [ { key: "failed", label: qsTr("Comptes indisponibles"),
                       sub: qsTr("Playnite ne répond pas sur %1. Vous pourrez les connecter plus tard.").arg(host), group: "libs" } ]
        } else {
            rows = a.list.filter(function(l) { return (l.clientInstalled || l.connected) && l.pluginId !== home.steamPluginId }).map(function(l, i) {
                var sub = l.connected ? qsTr("Connecté")
                        : a.opening === l.pluginId ? qsTr("Connexion ouverte sur l'écran de %1").arg(host)
                        : l.canConnect ? qsTr("Non connecté · A : se connecter sur %1").arg(host)
                        : qsTr("Jeux lus sur le PC, sans compte")
                return { key: "lib:" + l.pluginId, label: l.name, sub: sub, check: l.connected,
                         action: l.canConnect && !l.connected, chevron: false, group: "libs",
                         section: i === 0 ? qsTr("Magasins sur %1").arg(host) : undefined }
            })
            if (rows.length === 0)
                rows = [ { key: "none", label: qsTr("Aucun magasin installé sur %1").arg(host), group: "libs" } ]
        }
        return rows.concat([ { key: "continue", label: qsTr("Continuer"), action: true, group: "next" } ])
    }
    property int setupArtBank: 0         // clé SteamGridDB pendant la configuration : 1 acceptée, -1 refusée
    function openSetupArtBank() {
        if (!PhoneUpload.start(qsTr("Banque d’images"),
                               qsTr("Créez une clé gratuite sur steamgriddb.com/profile/preferences/api (connexion avec Steam), puis collez-la ici."),
                               qsTr("Envoyer à la console"), qsTr("Clé envoyée. Regardez la console."), 0, 0)) {
            setupArtBank = -1
            return
        }
        setupPhone.title = qsTr("Scannez pour coller votre clé SteamGridDB")
        setupPhone.rows = SystemStatus.qrRows(PhoneUpload.url)
        setupPhone.busy = false
        setupPhone.url = PhoneUpload.url
        setupPhone.forceActiveFocus()
    }
    // Rapport de dépannage (Réglages › Général) : la console l'écrit, avec celui du PC, et le téléphone le prend par le code QR.
    property bool reportPending: false
    property bool phoneReport: false            // le code QR affiché est celui du rapport
    onReportPendingChanged: if (settingsScreen.opened) refreshSettings()
    function openReport() {
        if (reportPending) return
        reportPending = true
        CompanionClient.fetchReport()
    }
    Connections {
        target: CompanionClient
        function onReportReady(path) {
            if (!home.reportPending) return
            home.reportPending = false
            if (!settingsScreen.opened) return          // parti entre-temps
            if (path === "") return homeScreen.toast(qsTr("Le rapport n'a pas pu être écrit."))
            if (!PhoneUpload.offer(qsTr("Rapport de dépannage"),
                                   qsTr("Téléchargez-le, puis envoyez-le à la personne qui vous aide. Il cite vos jeux et vos appareils ; mots de passe et adresses e-mail en sont retirés."),
                                   qsTr("Télécharger le rapport"), path, "rapport-cocoos-" + Qt.formatDateTime(new Date(), "yyyyMMdd-HHmm") + ".txt"))
                return homeScreen.toast(qsTr("Pas de réseau : impossible d'afficher le code."))
            home.phoneReport = true
            setupPhone.title = qsTr("Scannez pour récupérer le rapport")
            setupPhone.rows = SystemStatus.qrRows(PhoneUpload.url)
            setupPhone.busy = false
            setupPhone.url = PhoneUpload.url
            setupPhone.forceActiveFocus()
        }
    }
    function closeSetupPhone() {
        phoneReport = false
        PhoneUpload.stop()
        setupPhone.url = ""
        setupPhone.busy = false
        refocus()
    }
    function sleepLabel(seconds) {
        return seconds === 0 ? qsTr("Jamais")
             : seconds < 60 ? qsTr("Après %1 s").arg(seconds) : qsTr("Après %1 min").arg(seconds / 60)
    }
    function applySetupPref(key, index) {
        if (key.indexOf("mic:") === 0) {
            applySetting(key, index)
        } else if (key === "appearance") {
            consoleConfig.appearance = index === 1 ? "light" : "dark"
        } else if (key === "buttons") {
            consoleConfig.buttonLayout = buttonChoices[index].value
        } else if (key === "accent") {
            consoleConfig.accent = Theme.accentChoices[index]
        } else if (key === "sounds") {
            consoleConfig.sounds = index === 1
            Sounds.enabled = consoleConfig.sounds
        } else if (key === "uninstalled") {
            consoleConfig.showUninstalled = index === 1
            rebuildShelf()
        } else if (key === "sleep") {
            consoleConfig.idleSeconds = setupSleepChoices[index]
            rearmSleep()
        }
    }

    // « Ajouter un PC » (ChoixPC) : la configuration, sur le choix du PC.
    function openAddHost() {
        addingHost = true
        setupFlow.firstStep = "pc"
        setupFlow.go("pc")
    }
    // La configuration s'en va : l'accueil revient en éventail (MotionSetupFin).
    function endSetup() {
        homeScreen.returnStyle = "boot"
        homeScreen.leaveStyle = "spread"
        setupDone = true
        addingHost = false
        setupHost = ""
        pickActiveComputer()
    }
    // Réinitialiser la console, pour la donner ou la vendre : PC (Moonlight et Companion), réglages, profils, photos,
    // journaux, images des jeux et réseaux Wi-Fi ajoutés ici, puis la première configuration. Le Wi-Fi part en dernier :
    // le PC doit d'abord apprendre que la console s'en va (hostForgotten, 10 s au plus).
    property bool erasing: false
    Component { id: freshConfig; ConsoleConfig { category: "ConsoleUiFresh" } }     // jamais écrite : les valeurs d'origine
    Connections {
        target: CompanionClient
        function onHostForgotten() {
            if (!home.erasing) return
            home.erasing = false
            WifiSetup.purgeForgotten()
            SystemStatus.eraseUserFiles()                   // ce que l'oubli du PC a encore écrit
        }
    }
    function resetConsole() {
        console.info("[console-ui] Réinitialisation de la console")
        erasing = true
        CompanionClient.forgetHost()
        CompanionClient.renewIdentity()                     // la clé que ce PC connaît ne vaut plus rien
        for (var i = hostScanner.count - 1; i >= 0; i--)
            computerModel.deleteComputer(hostScanner.objectAt(i).hostUuid)
        // Tous les réglages, sans les énumérer : un nouveau ne peut pas être oublié ici.
        var fresh = freshConfig.createObject(home)
        for (var key in fresh)
            if (typeof fresh[key] !== "function" && ["objectName", "category", "location", "setupDone"].indexOf(key) < 0)
                consoleConfig[key] = fresh[key]
        fresh.destroy()
        firstStreamProfile()
        Sounds.enabled = consoleConfig.sounds
        Theme.reducedMotion = consoleConfig.reduceMotion
        ensureProfiles()                                    // un seul profil, « Joueur 1 », de nouveau
        WifiSetup.forgetAdded()
        SystemStatus.eraseUserFiles()
        setupFlow.firstStep = "hello"
        setupFlow.go("hello")
        setupDone = false
    }

    // Oublier ce PC : son appairage Moonlight ET celui du Companion.
    // LOG-01 : l'AppModel est lâché avant (index -1), et le PC actif n'est choisi à nouveau qu'une
    // fois la ligne retirée, quand les index ne bougent plus.
    property bool forgettingHost: false
    function forgetHost() {
        CompanionClient.forgetHost()
        var host = activeComputerIndex >= 0 ? hostScanner.objectAt(activeComputerIndex) : null
        if (!host) return
        var uuid = host.hostUuid
        forgettingHost = true
        activeComputerIndex = -1            // rebuildAppModel() : plus de modèle sur cet hôte
        computerModel.deleteComputer(uuid)
        forgettingHost = false
        pickActiveComputer()
    }

    // --- Réglages plein écran (« Tous les réglages » des options) ---
    property var settingsPages: []
    function openSettings(key) {
        // Un hôte découvert pendant la revue visuelle ne doit pas démarrer une capture réelle.
        micPreviewOnly = !mic || !mic.supported
        relayNotice = reconnectNotice = hostUpdateNotice = ""
        refreshSettings()
        CompanionClient.refreshStorage()
        settingsScreen.open(key)
    }
    // Les rubriques et leurs lignes, lues dans la conf console, le système et les manettes.
    // Une rubrique sans réglage qui existe n'apparaît pas (Réseau mobile, Bibliothèque,
    // Notifications, Confidentialité : cf. next_steps.md).
    function refreshSettings() {
        if (!optionChoices.sleep) refreshOptions()
        var c = optionChoices, pages = []
        var indexOf = function(list, value) { return Math.max(0, list.findIndex(function(o) { return o.value === value })) }
        var labels = function(list) { return list.map(function(o) { return o.label }) }

        if (WifiSetup.available) {
            var rows = [], w = SystemStatus.wifi || {}
            if (WifiSetup.currentNetwork !== "") {
                var band = w.frequency > 5900 ? qsTr("6 GHz") : w.frequency > 4900 ? qsTr("5 GHz")
                         : w.frequency > 0 ? qsTr("2,4 GHz") : ""
                var quality = w.strength >= 70 ? qsTr("signal excellent") : w.strength >= 40 ? qsTr("signal bon")
                            : w.strength !== undefined ? qsTr("signal faible") : ""
                rows.push({ key: "wifi:current", info: true, label: WifiSetup.currentNetwork, group: "current",
                            tile: { color: Theme.setTileWifi, icon: "wifi" },
                            sub: [qsTr("Connecté"), band, quality].filter(Boolean).join(" · "),
                            stats: [ w.strength !== undefined ? { label: qsTr("Signal"), value: qsTr("%1 %").arg(w.strength) } : null,
                                     w.bitrate > 0 ? { label: qsTr("Lien"), value: qsTr("%1 Mb/s").arg(w.bitrate) } : null,
                                     SystemStatus.latencyMs >= 0 ? { label: qsTr("Vers le PC"), value: qsTr("%1 ms").arg(SystemStatus.latencyMs) } : null
                                   ].filter(Boolean) })
            }
            WifiSetup.networks.filter(function(n) { return !n.active }).forEach(function(n) {
                rows.push({ key: "wifi:" + n.ssid, label: n.ssid, action: true, chevron: false, lock: n.secured,
                            bars: n.bars, group: "others", section: qsTr("Autres réseaux"), sectionBusy: WifiSetup.scanning })
            })
            if (rows.length === 0)   // VIS-B-5 : ligne inerte (ni action ni info), comme dans la configuration
                rows.push({ key: "none", inert: true, group: "others", section: qsTr("Autres réseaux"), sectionBusy: WifiSetup.scanning,
                            label: WifiSetup.scanning ? qsTr("Recherche des réseaux…") : qsTr("Aucun réseau trouvé") })
            pages.push({ key: "wifi", label: qsTr("Wi-Fi"), tile: { color: Theme.setTileWifi, icon: "wifi" },
                         value: WifiSetup.currentNetwork, group: "network", rows: rows })
        }

        var pads = InputStatus.controllers.map(function(pad, i) {
            return { key: "pad:" + i, label: pad.name || qsTr("Manette"), sub: qsTr("Joueur %1").arg(i + 1),
                     tile: { color: Theme.setTilePads, icon: "gamepad" }, group: "pads", section: qsTr("Connectées"),
                     battery: pad.battery >= 0 ? Math.round(pad.battery / 3 * 100) : undefined }
        })
        pages.push({ key: "pads", label: qsTr("Bluetooth et manettes"), tile: { color: Theme.setTilePads, icon: "gamepad" },
                     value: pads.length > 0 ? "" + pads.length : "", group: "network",
                     rows: pads.concat([
                         { key: "buttons", label: qsTr("Glyphes à l'écran"), choice: true, options: labels(c.buttons),
                           index: indexOf(c.buttons, consoleConfig.buttonLayout), group: "controls", section: qsTr("Commandes") },
                         { key: "rumble", label: qsTr("Vibrations"), choice: true, options: labels(c.rumble),
                           index: indexOf(c.rumble, consoleConfig.haptics), group: "controls" } ]) })

        if (activeHostName !== "")
            pages.push({ key: "pc", label: qsTr("PC et streaming"), tile: { color: Theme.setTilePc, icon: "monitor" },
                         value: activeHostName, group: "pc",
                         rows: [ { key: "pc:host", label: activeHostName, group: "pc",
                                   sub: activeHostOnline ? [qsTr("Connecté")].concat(SystemStatus.latencyMs >= 0
                                                          ? [qsTr("%1 ms").arg(SystemStatus.latencyMs)] : []).join(" · ")
                                                       : qsTr("Hors ligne"),
                                   tile: { color: Theme.setTilePc, icon: "monitor" } } ].concat(
                                 (reconnectStores === "" ? [] : reconnectStores.split("\n")).map(function(s) {
                                     return { key: "reconnect:" + s, label: qsTr("Reconnecter %1").arg(s), action: true, group: "reconnect",
                                              sub: s === reconnectWanted && reconnectNotice || qsTr("Vos jeux achetés mais pas installés n'apparaissent plus") }
                                 }), tooOldText === "" ? [] : [ { key: "tooold", inert: true, group: "hostupdate", sub: tooOldText,
                                                                  label: CompanionClient.tooOld === "host" ? qsTr("HostCompanion à mettre à jour") : qsTr("Console à mettre à jour") } ],
                                 hostUpdateRow, [
                                 { key: "relay", label: qsTr("Relais d'alimentation"), action: true, group: "relay",
                                   value: relayActive ? relayInfo.address : qsTr("Aucun"),
                                   footnote: relayNotice !== "" ? relayNotice
                                           : !relayActive ? qsTr("Un Raspberry Pi avec LAN Panel, chez vous, allume le PC même quand vous êtes ailleurs.")
                                           : relayInfo.proven ? "" : qsTr("Dès qu'il aura allumé %1 une fois, vous pourrez aussi l'éteindre d'ici.").arg(activeHostName) } ],
                                 canPowerOffPc ? [ { key: "pcoff", label: qsTr("Éteindre %1").arg(activeHostName), hold: true,
                                                     doneLabel: qsTr("Extinction demandée"), group: "relay" } ] : [],
                                 [ { key: "forget", label: qsTr("Oublier ce PC"), hold: true, doneLabel: qsTr("PC oublié"), group: "pc" } ]) })

        var screenRows = []
        if (SystemStatus.brightness >= 0)
            screenRows.push({ key: "brightness", label: qsTr("Luminosité"), slider: true, icons: ["dot", "sun"],
                              value: SystemStatus.brightness, min: brightnessMin, max: 100, stops: percentStops,
                              format: qsTr("%1 %"), group: "screen", section: qsTr("Écran") })
        if (SystemStatus.volume >= 0)
            screenRows.push({ key: "volume", label: qsTr("Volume"), slider: true, icons: ["speaker-low", "speaker"],
                              value: SystemStatus.volume, min: 0, max: 100, stops: percentStops,
                              format: qsTr("%1 %"), group: "sound", section: qsTr("Son") })
        if (SystemStatus.volume >= 0)
            screenRows.push({ key: "volumeHud", label: qsTr("Indicateur du volume"), choice: true, options: labels(c.volumeHud),
                              index: indexOf(c.volumeHud, consoleConfig.volumeHud), group: "sound" })
        screenRows.push({ key: "sounds", label: qsTr("Sons de l'interface"), toggle: true, options: labels(c.sounds),
                          index: consoleConfig.sounds ? 1 : 0, group: "sound", section: qsTr("Son"),
                          footnote: qsTr("Les sons de l'interface ne s'entendent jamais par-dessus le jeu, sauf le volume, les captures et les alertes.") })
        pages.push({ key: "screen", label: qsTr("Écran et son"), tile: { color: Theme.setTileScreen, icon: "sun" },
                     group: "device", rows: screenRows })

        if (settingsMic) {
            var m = settingsMic
            var onOff = [qsTr("Désactivé"), qsTr("Activé")]
            pages.push({ key: "mic", label: qsTr("Micro"), tile: { color: Theme.setTileMic, icon: "mic" }, group: "device", metrics: Theme.listMicro,
                         value: micSimulation ? qsTr("Aperçu") : !m.sending ? qsTr("Désactivé") : m.muted ? qsTr("Coupé") : qsTr("Activé"),
                         rows: [ { key: "mic:send", label: qsTr("Envoyer le micro au PC"), height: Theme.micRowTwoLine, toggle: true, options: onOff,
                                   index: m.sending ? 1 : 0, group: "micSend", section: qsTr("Micro de la console"),
                                   sub: micSimulation ? qsTr("Aperçu uniquement — aucun son envoyé")
                                        : m.hostReceiving === 2 ? qsTr("%1 ne reçoit pas le micro").arg(activeHostName)
                                                                : qsTr("%1 · micro virtuel prêt").arg(activeHostName) },
                                 { key: "mic:source", label: qsTr("Source"), height: Theme.micRowSource, group: "micSend", action: true,
                                   value: micSourceLabels[m.source] },
                                 { key: "mic:level", label: micSimulation ? qsTr("Niveau d'entrée (simulé)") : qsTr("Niveau d'entrée"), meter: m, height: Theme.micRowHeight,
                                   group: "micLevel", section: qsTr("Niveau") },
                                 { key: "mic:gain", label: qsTr("Volume du micro"), slider: true, inline: true, height: Theme.micRowTwoLine, value: Math.round(m.gain * 100),
                                   min: 0, max: 100, step: 5, stops: percentStops, format: qsTr("%1 %"), group: "micLevel" },
                                 { key: "mic:listen", label: qsTr("M'écouter"), height: Theme.micRowListen, toggle: true, options: onOff, index: m.monitoring ? 1 : 0,
                                   group: "micLevel", sub: qsTr("Disponible ici et dans le panneau du micro. Jamais en jeu : s'arrête dès que vous quittez cette page.") },
                                 { key: "mic:badge", label: qsTr("Pastille en jeu"), height: Theme.micRowTwoLine, toggle: true, options: onOff, index: m.badge ? 1 : 0,
                                   group: "micAlerts", section: qsTr("Témoins et alertes"), sub: qsTr("Dans le coin de l'écran quand le micro est coupé") },
                                 { key: "mic:voice", label: qsTr("Prévenir si je parle micro coupé"), height: Theme.micRowTwoLine, toggle: true, options: onOff,
                                   index: m.voiceAlert ? 1 : 0, group: "micAlerts", sub: qsTr("« Vous parlez ? Votre micro est coupé. »") },
                                 { key: "mic:preview", label: qsTr("Aperçu de l'interface micro"), action: true,
                                   group: "micPreview", sub: qsTr("Panneau, coupure, témoins et alertes — sans lancer de jeu") } ] })
            if (micSimulation) {
                var micRows = pages[pages.length - 1].rows
                micRows.unshift(micRows.pop()) // accès visible immédiatement en mode aperçu
            }
        }

        if (SystemStatus.batteryPercent >= 0) {
            var d = SystemStatus.batteryDetails || {}, charging = SystemStatus.charging
            pages.push({ key: "battery", label: qsTr("Batterie"), tile: { color: Theme.setTileBattery, icon: "battery" },
                         value: qsTr("%1 %").arg(SystemStatus.batteryPercent), group: "device",
                         rows: [ { key: "battery:state", label: qsTr("État"), group: "battery",
                                   value: charging ? qsTr("En charge") : d.status === "Full" ? qsTr("Chargée")
                                        : d.status === "Not charging" ? qsTr("Branchée, sans charger") : qsTr("Sur batterie") },
                                 { key: "battery:time", label: charging ? qsTr("Pleine dans") : qsTr("Autonomie restante"),
                                   value: Format.duration(d.minutes), group: "battery", hidden: !(d.minutes >= 0) },
                                 { key: "battery:power", label: charging ? qsTr("Puissance de charge") : qsTr("Consommation"),
                                   value: d.watts > 0 ? qsTr("%1 W").arg(Format.decimal(d.watts)) : "",
                                   group: "battery", hidden: !(d.watts > 0) } ] })
        }

        var sleepIndex = indexOf(c.sleep, consoleConfig.idleSeconds)
        pages.push({ key: "sleep", label: qsTr("Mise en veille"), tile: { color: Theme.setTileSleep, icon: "moon" },
                     value: c.sleep[sleepIndex].label, group: "device",
                     rows: [ { key: "sleep", label: qsTr("Veille après"), options: labels(c.sleep), index: sleepIndex, group: "sleep" },
                             { key: "closeGame", label: qsTr("Fermer le jeu après"),
                               sub: qsTr("Un jeu resté ouvert sur l’écran de veille ; la partie non sauvegardée est perdue"),
                               options: labels(c.closeGame), index: indexOf(c.closeGame, consoleConfig.closeGameMinutes),
                               group: "sleep" } ] })

        var hiddenCount = Library.parse(consoleConfig.hiddenGames, []).length
        var profileRows = profileList.map(function(p, i) {
            var active = p.id === consoleConfig.activeProfile
            // (A ouvre ses options : la légende le dit, « A Modifier »)
            return { key: "profile:" + p.id, label: p.name, check: active, action: true, chevron: false, group: "profiles",
                     avatar: { name: p.name, photo: p.photo || "", color: p.color },
                     sub: active ? qsTr("Profil actuel") : undefined,
                     section: i === 0 ? qsTr("Qui utilise la console") : undefined }
        }).concat([ { key: "profile:add", label: qsTr("Ajouter un profil"), action: true, group: "profileAdd" } ])
        pages.push({ key: "profiles", label: qsTr("Profils"), tile: { color: Theme.setTileProfiles, icon: "person" },
                     value: activeProfileInfo ? activeProfileInfo.name : "", group: "system", rows: profileRows })
        pages.push({ key: "general", label: qsTr("Général"), tile: { color: Theme.setTileGeneral, icon: "general" },
                     group: "system",
                     rows: [ { key: "appearance", label: qsTr("Apparence"), choice: true, options: [qsTr("Sombre"), qsTr("Clair")],
                               index: consoleConfig.appearance === "light" ? 1 : 0, group: "look",
                               section: qsTr("Personnalisation") },
                             { key: "accent", label: qsTr("Couleur d’accent"), swatches: Theme.accentSwatches,
                               options: [qsTr("Orange"), Theme.light ? qsTr("Noir") : qsTr("Blanc"), qsTr("Bleu"), qsTr("Vert"), qsTr("Rose")],
                               index: Math.max(0, Theme.accentChoices.indexOf(consoleConfig.accent)), group: "look" } ]
                           .concat(x86 ? [] : [
                             { key: "lite", label: qsTr("Graphismes allégés"), choice: true, group: "look",
                               options: [qsTr("Automatique"), qsTr("Oui"), qsTr("Non")],
                               index: Math.max(0, liteChoices.indexOf(consoleConfig.lite)) } ])
                           .concat(hiddenCount > 0 ? [
                             { key: "hidden", label: qsTr("Réafficher les jeux masqués"), value: String(hiddenCount), hold: true,
                               doneLabel: qsTr("Jeux réaffichés"), group: "hidden", section: qsTr("Bibliothèque"),
                               footnote: Library.parse(consoleConfig.hiddenGames, []).join(" · ") } ] : [])
                           .concat([
                             { key: "name", label: qsTr("Nom de la console"), value: consoleName, action: true, group: "about",
                               section: qsTr("À propos") },
                             { key: "about:version", label: qsTr("Version"), group: "about",
                               value: qsTr("CocoOS %1 · moonlight-qt %2").arg(SystemStatus.version).arg(Qt.application.version) } ])
                           .concat(CompanionClient.hostVersion === "" ? [] : [
                             { key: "about:host", label: qsTr("HostCompanion sur %1").arg(CompanionClient.hostName), group: "about",
                               value: CompanionClient.hostVersion.split("+")[0] } ])
                           .concat([
                             { key: "report", label: qsTr("Rapport de dépannage"), action: !reportPending, group: "about",
                               sub: reportPending ? qsTr("Préparation…") : qsTr("Un fichier à envoyer à la personne qui vous aide") },
                             { key: "reset", label: qsTr("Réinitialiser la console"), hold: true,
                               doneLabel: qsTr("Réinitialisation"), group: "reset",
                               footnote: qsTr("À faire avant de donner la console : PC, profils, photos, réglages et Wi-Fi ajoutés ici sont effacés.") } ]) })
        pages.push({ key: "accessibility", label: qsTr("Accessibilité"), tile: { color: Theme.setTileAccessibility, icon: "accessibility" },
                     group: "system",
                     rows: [ { key: "motion", label: qsTr("Réduire les animations"), toggle: true, options: labels(c.motion),
                               index: consoleConfig.reduceMotion ? 1 : 0, group: "motion" } ] })
        settingsPages = pages
    }
    // Les réglages suivent ce qui change dessous tant qu'ils sont ouverts.
    Connections {
        target: SystemStatus
        enabled: settingsScreen.opened
        function onChanged() { home.refreshSettings() }
        function onNetworkChanged() { home.refreshSettings() }
    }
    Connections {
        target: InputStatus
        enabled: settingsScreen.opened
        function onControllersChanged() { home.refreshSettings() }
    }
    // SEC-C-09 : logind refuse ou ne répond pas (redémarrer, éteindre) : ne pas rester derrière
    // l'écran d'extinction ou le rideau d'un jeu quitté, revenir à l'accueil.
    Connections {
        target: SystemStatus
        function onPowerFailed(action, error) {
            console.warn("[console-ui] Alimentation refusée : " + action + " (" + error + ")")
            if (shutdownScreen.active && action === home.shutdownAction) home.cancelShutdown()
            if (streamCurtain.covering && action !== "suspend") streamCurtain.dismiss()
        }
    }
    Connections {
        target: WifiSetup
        enabled: settingsScreen.opened
        function onNetworksChanged() { home.refreshSettings() }
        function onStateChanged() { home.refreshSettings() }
    }
    function applySetting(key, value) {
        if (key.indexOf("mic:") === 0) {
            var m = settingsMic
            if (key === "mic:send") m.sending = value === 1
            else if (key === "mic:source") m.source = value
            else if (key === "mic:gain") m.gain = value / 100
            else if (key === "mic:listen") m.setMonitoring(value === 1)
            else if (key === "mic:badge") m.badge = value === 1
            else if (key === "mic:voice") m.voiceAlert = value === 1
            refreshSettings()
            return
        }
        if (key === "accent") {
            consoleConfig.accent = Theme.accentChoices[value]
            refreshSettings()
            return
        }
        if (key === "appearance") {
            consoleConfig.appearance = value === 1 ? "light" : "dark"
            refreshSettings()
            return
        }
        if (key === "lite") {
            consoleConfig.lite = liteChoices[value]
            refreshSettings()
            return
        }
        if (key === "reset") {
            if (SystemStatus.hasShots()) {          // elles peuvent compter : jamais effacées sans le demander
                resetDialog.open()
                return
            }
            settingsScreen.close()
            resetConsole()
            return
        }
        if (key === "hidden") {                     // « Réafficher les jeux masqués », maintenu
            consoleConfig.hiddenGames = "[]"
            rebuildShelf()
            refreshSettings()
            return
        }
        if (key === "forget") {
            settingsScreen.close()
            forgetHost()
            return
        }
        if (key === "pcoff") return powerOffPc()
        applyOption(key, value)
        refreshSettings()
    }
    function settingAction(key) {
        if (key === "profile:add") startAddProfile()
        else if (key.indexOf("profile:") === 0) openProfileMenu(key.slice(8))
        else if (key.indexOf("reconnect:") === 0) reconnectStore(key.slice(10))
        else if (key === "hostupdate") installHostUpdate()
        else if (key === "report") openReport()
        else if (key === "name") {
            openKeyboard("consoleName", qsTr("Nom de la console"), consoleName)
            keyboard.minLength = 0                  // vide : le nom de la machine
        }
        else if (key === "mic:preview") micPreview.open()
        else if (key === "mic:source") openMicSource()
        else if (key === "relay") {
            relayNotice = ""
            openKeyboard("relay", qsTr("Adresse du relais"), relayInfo.address || "")
            keyboard.minLength = 0                  // vide : plus de relais
        }
        else if (key.indexOf("wifi:") === 0) chooseNetwork(key.slice(5))
    }

    // --- Wi-Fi : la page Wi-Fi des réglages, puis le mot de passe ---
    property string wifiTarget: ""      // réseau en cours de connexion

    // L'état « PC hors ligne » à la souris.
    Connections {
        target: homeScreen.offline
        function onWakeRequested() { home.wakeFromOffline() }
        function onPickRequested() { home.openHostPicker() }
        function onNetworkRequested() { home.openWifi() }
    }

    // --- Choix du PC (ChoixPC) : la pastille du PC, ou Y à l'état « PC hors ligne » ---
    // Les PC appairés : connecté (coché), en ligne, en veille (réveillable), introuvable.
    function pickerHosts() {
        var list = []
        for (var i = 0; i < hostScanner.count; i++) {
            var it = hostScanner.objectAt(i)
            if (!it || !it.isPaired) continue
            var current = i === activeComputerIndex
            var games = current && allTiles.length > 0
                      ? (allTiles.length === 1 ? qsTr("1 jeu") : qsTr("%1 jeux").arg(allTiles.length)) : ""
            var state = it.isOnline ? (current ? "connected" : "online")
                      : canWake(it) ? "asleep" : "missing"
            var detail = state === "connected" ? [qsTr("Connecté")].concat(SystemStatus.latencyMs >= 0 ? [qsTr("%1 ms").arg(SystemStatus.latencyMs)] : [])
                       : state === "online" ? [qsTr("En ligne")]
                       : state === "asleep" ? [qsTr("En veille")] : [qsTr("Introuvable sur ce réseau")]
            if (games !== "" && state !== "missing") detail.push(games)
            list.push({ index: i, name: it.hostName, state: state, detail: detail.join(" · "), current: current })
        }
        return list
    }
    function openHostPicker() {
        var hosts = pickerHosts()
        hostPicker.hosts = hosts
        hostPicker.open(Math.max(0, hosts.findIndex(function(h) { return h.current })))
        homeScreen.statusBar.hostRing = true
    }
    // A Basculer : ce PC devient celui de l'accueil (retenu dans la conf) ; endormi, on le réveille.
    function chooseHost(row) {
        var host = hostPicker.hosts[row]
        hostPicker.close()
        if (!host) return
        companionPairingDismissed = ""         // PC choisi : sa liaison Companion peut revenir
        consoleConfig.preferredHost = host.name
        if (host.index !== activeComputerIndex) {
            pickActiveComputer()
        }
        if (!activeHostOnline && activeHostWakeable) wakeHost(true)
    }

    function openWifi() {
        WifiSetup.scan()
        openSettings("wifi")
        settingsScreen.focusContent(true)
    }

    function chooseNetwork(ssid) {
        var network = WifiSetup.networks.find(function(n) { return n.ssid === ssid })
        if (!network || network.active) return
        wifiTarget = ssid
        if (network.secured && !network.known) {
            openKeyboard("password", qsTr("Mot de passe de « %1 »").arg(ssid))   // (par-dessus les réglages : B sur le clavier vide y ramène)
        } else {
            connectWifi("")
        }
    }

    function connectWifi(password) {
        settingsScreen.close()
        if (setupFlow.shown) setupFlow.notice = ""
        else homeScreen.toast(qsTr("Connexion à %1…").arg(wifiTarget))
        WifiSetup.connectTo(wifiTarget, password)
    }
    // Le clavier à l'écran, pour : "password" (Wi-Fi), "ssid" (réseau masqué), "address" (IP d'un PC), "relay"…
    property string keyboardFor: "password"
    function openKeyboard(purpose, prompt, initial) {
        keyboardFor = purpose
        keyboard.prompt = prompt
        keyboard.masked = purpose === "password"
        keyboard.minLength = purpose === "password" ? 8 : 1      // WPA : 8 caractères au moins
        keyboard.context = setupFlow.shown ? qsTr("PREMIÈRE CONFIGURATION") : ""
        keyboard.open(initial || "")
    }
    // Réseau masqué : son nom, puis son mot de passe (vide : réseau ouvert).
    function askWifiPassword(ssid) {
        wifiTarget = ssid
        openKeyboard("password", qsTr("Mot de passe de « %1 »").arg(ssid))
        keyboard.minLength = 0
    }
    // La manette revient à la couche ouverte la plus haute (fermeture d'un menu, d'un écran, du
    // menu Home…) ; aucune : la première configuration, ou l'accueil.
    function refocus() {
        var top = [micPreview, confirmDialog, accountDialog, relayMenu, downloadMenu, micSourceMenu, micIntro, powerGameDialog, resetDialog,
                   homeMenu, powerMenu, gameMenu, accountMenu, profileMenu, pinPairing, pinPad, keyboard, whoPlays,
                   hostPicker, artPicker, findScreen, setupPhone, settingsScreen].find(function(l) { return l.opened })
        if (top) top.forceActiveFocus()
        else if (setupFlow.shown) setupFlow.focusStep()
        else homeScreen.forceActiveFocus()
    }

    Connections {
        target: WifiSetup
        function onConnectFinished(ok, error, badPassword) {
            if (setupFlow.shown) {
                if (ok) setupFlow.go("pc")
                else if (badPassword) home.openKeyboard("password", qsTr("Mot de passe de « %1 »").arg(home.wifiTarget))
                else setupFlow.notice = error
                return
            }
            if (ok) {
                homeScreen.toast(qsTr("Connecté à %1").arg(home.wifiTarget))
                return
            }
            homeScreen.toast(error)
            // Mauvais mot de passe : on le redemande aussitôt.
            if (badPassword)
                home.openKeyboard("password", qsTr("Mot de passe de « %1 »").arg(home.wifiTarget))
        }
    }

    // --- Confirmations (« un autre jeu tourne déjà », quitter le jeu, éteindre…) ---
    // Toutes destructives : confirmer demande de maintenir A.
    ConsoleDialog {
        id: confirmDialog
        anchors.fill: parent
        z: 1                            // au-dessus des écrans (Réglages, configuration) qui la demandent
        holdToConfirm: true
        property var pending: null
        // Pose la question ; `action` est appelée si l'on confirme (A maintenu), `doneLabel`
        // s'affiche alors à la place du libellé.
        // `hold` faux : un simple appui confirme (Supprimer / Annuler).
        function ask(title, message, confirmLabel, action, doneLabel, hold) {
            confirmDialog.holdToConfirm = hold !== false
            confirmDialog.title = title
            confirmDialog.message = message
            confirmDialog.confirmLabel = confirmLabel
            confirmDialog.doneLabel = doneLabel || ""
            pending = action
            open()
        }
        onConfirmed: if (pending) pending()
        onClosed: home.refocus()
    }

    // Réglages plein écran : sur le canevas, comme le panneau d'options.
    Item {
        width: home.width / Theme.scale
        height: Theme.canvasHeight
        scale: Theme.scale
        transformOrigin: Item.TopLeft

        // Première configuration : par-dessus l'accueil (qui attend dessous, `launching`).
        Seat { guest: setupFlow }
        SetupFlow {
            id: setupFlow
            anchors.fill: parent
            shown: !home.setupDone || home.addingHost || home.addingProfile
            padReady: InputStatus.controllerCount > 0
            startDown: function() { return InputStatus.startHeld() }
            languages: [ { label: "Français" }, { label: "English" } ]   // chaque langue dans sa langue
            languageIndex: home.english ? 1 : 0
            regionText: qsTr("Région France · clavier AZERTY · format 24 h")
            // (en ligne par câble : l'étape Wi-Fi est sautée)
            wifiAvailable: WifiSetup.available && !(WifiSetup.online && WifiSetup.currentNetwork === "")
            networks: WifiSetup.networks
            wifiScanning: WifiSetup.scanning
            hosts: home.setupHosts
            // ponytail: la page des versions de HostCompanion, en attendant l'installeur 1-clic
            // (étape 8 de la feuille de route) ; à remplacer par son adresse.
            installUrl: "https://github.com/Djingerr/HostCompanion/releases"
            installQr: SystemStatus.qrRows(installUrl)
            hostScanning: true
            lanName: WifiSetup.currentNetwork.toUpperCase()
            pair.code: home.pairingPin
            libraryReady: home.setupLibrary.total > 0 && home.setupLibrary.done >= home.setupLibrary.total
            libraryText: {
                var n = home.setupLibrary.total, pc = home.activeHostName
                if (n === 0) return qsTr("Recherche de vos jeux sur %1…").arg(pc)
                var games = n === 1 ? qsTr("1 jeu trouvé") : qsTr("%1 jeux trouvés").arg(n)
                return (home.setupLibrary.playnite ? qsTr("%1 dans Playnite sur %2.") : qsTr("%1 sur %2.")).arg(games).arg(pc)
                       + " " + qsTr("Réglez quelques préférences pendant le chargement.")
            }
            library.covers: !visible ? [] : home.setupLibraryTiles.map(function(t) { return t.cover || t.boxart || "" })
            library.dimmed: home.setupLibraryTiles.map(function(t) { return t.pending === true })
            library.done: home.setupLibrary.done
            library.total: home.setupLibrary.total
            library.rows: [
                { key: "appearance", label: qsTr("Apparence"), options: [qsTr("Sombre"), qsTr("Clair")],
                  index: consoleConfig.appearance === "light" ? 1 : 0, group: "prefs", section: qsTr("Préférences") },
                { key: "accent", label: qsTr("Couleur d’accent"), swatches: Theme.accentSwatches,
                  options: [qsTr("Orange"), Theme.light ? qsTr("Noir") : qsTr("Blanc"), qsTr("Bleu"), qsTr("Vert"), qsTr("Rose")],
                  index: Math.max(0, Theme.accentChoices.indexOf(consoleConfig.accent)), group: "prefs" },
                // La manette branchée est reconnue (Auto) ; on peut imposer ses glyphes.
                { key: "buttons", label: qsTr("Boutons à l’écran"),
                  sub: InputStatus.layout !== "" ? qsTr("Manette reconnue : %1").arg(home.buttonChoices.filter(function(b) { return b.value === InputStatus.layout }).map(function(b) { return b.label })[0] || InputStatus.layout) : "",
                  options: home.buttonChoices.map(function(b) { return b.label }),
                  index: Math.max(0, home.buttonChoices.map(function(b) { return b.value }).indexOf(consoleConfig.buttonLayout)), group: "prefs" },
                { key: "sounds", label: qsTr("Sons de l’interface"), toggle: true, options: [qsTr("Coupés"), qsTr("Activés")],
                  index: consoleConfig.sounds ? 1 : 0, group: "prefs" },
                { key: "uninstalled", label: qsTr("Jeux non installés"), sub: qsTr("Les afficher dans la bibliothèque"),
                  toggle: true, options: [qsTr("Masqués"), qsTr("Affichés")], index: consoleConfig.showUninstalled ? 1 : 0, group: "prefs" },
                { key: "sleep", label: qsTr("Mise en veille"), options: home.setupSleepChoices.map(home.sleepLabel),
                  index: Math.max(0, home.setupSleepChoices.indexOf(consoleConfig.idleSeconds)), group: "prefs" } ]
                // Le micro de la console (si le PC le reçoit) : l'activer, et parler pour voir le niveau.
                .concat(home.mic && home.mic.supported ? [
                    { key: "mic:send", label: qsTr("Micro de la console"), toggle: true, options: [qsTr("Désactivé"), qsTr("Activé")],
                      index: home.mic.sending ? 1 : 0, group: "mic", section: qsTr("Micro"), height: Theme.micRowTwoLine,
                      sub: qsTr("%1 l'entend : chat vocal, jeux, appels").arg(home.activeHostName) } ]
                    .concat(home.mic.sending ? [ { key: "mic:level", label: qsTr("Parlez pour l'essayer"), meter: home.mic,
                                                   height: Theme.micRowHeight, group: "mic" } ] : []) : [])
                // Plus belles jaquettes et fonds : la clé SteamGridDB, collée depuis le téléphone.
                .concat(CompanionClient.paired ? [ { key: "images", label: qsTr("Plus belles images"), action: true,
                    group: "images", section: qsTr("Images des jeux"),
                    sub: home.setupArtBank === 1 ? qsTr("Banque SteamGridDB activée")
                       : home.setupArtBank === -1 ? qsTr("Clé refusée : réessayez")
                       : qsTr("Facultatif · une clé gratuite SteamGridDB, depuis le téléphone") } ] : [])
            onLanguageChosen: function(index) {
                var p = StreamingPreferences
                p.language = index === 1 ? p.LANG_EN : p.LANG_FR
                p.save()
                p.retranslate()
            }
            onNetworkChosen: function(ssid) {
                var network = WifiSetup.networks.find(function(n) { return n.ssid === ssid })
                if (network && network.active) go("pc")
                else home.chooseNetwork(ssid)
            }
            onOtherNetwork: home.openKeyboard("ssid", qsTr("Nom du réseau"))
            onRescanNetworks: WifiSetup.scan()
            onHostChosen: function(index) { home.chooseSetupHost(index) }
            onAddHost: home.openKeyboard("address", qsTr("Adresse IP du PC"))
            onRescanHosts: {
                CompanionClient.startDiscovery()
                ComputerManager.startPolling()
                home.refreshSetupHosts()
            }
            onPairCancelled: home.cancelSetupPairing()
            pair.onSubmitted: function(code) { CompanionClient.confirmPairing(code) }
            onPrefChanged: function(key, index) { home.applySetupPref(key, index) }
            onPrefAction: function(key) { if (key === "images") home.openSetupArtBank() }
            profileRows: home.setupProfileRows
            profileName: home.activeProfileInfo ? home.activeProfileInfo.name : ""
            profilePhoto: home.activeProfileInfo ? (home.activeProfileInfo.photo || "") : ""
            profileColor: home.activeProfileInfo ? home.activeProfileInfo.color : Theme.accent
            onProfileAction: function(key) { home.profileAction(key) }
            steamRows: home.setupSteamRows
            steamText: home.setupSteamText
            onSteamAction: function(key) { home.setupSteamAction(key) }
            summary: home.setupSummary
            speedRows: home.setupSpeedRows
            accountRows: home.setupAccountRows
            onSpeedAction: function(key) { if (key === "retest") home.startSetupSpeed() }
            onSpeedChanged: function(key, index) { if (key === "quality") home.chooseSetupProfile(index) }
            onAccountAction: function(key) { home.setupAccountAction(key) }
            onStepChanged: {
                if (step === "speed" && home.setupSpeed.state === "idle") home.startSetupSpeed()
                if (step === "accounts") home.refreshSetupAccounts()
                if (step === "library" && !home.addingProfile) home.applyProfileAccount()   // le compte bascule pendant les réglages
            }
            onCloseRequested: { home.addingHost = false; home.addingProfile = false; home.cancelSetupPairing() }
            onHomeReturn: home.endSetup()
            onFinished: home.refocus()
            onShownChanged: shown ? Qt.callLater(focusStep) : home.refocus()
        }
        // Code QR de la configuration (clé SteamGridDB), par-dessus elle.
        PhonePrompt {
            id: setupPhone
            anchors.fill: parent
            z: setupFlow.z + 1
            onCancelled: { home.photoFor = ""; home.phoneTextFor = ""; home.closeSetupPhone() }
            typeable: home.photoFor === "" && !home.phoneReport     // une clé : aussi à la manette (téléphone sur un autre réseau)
            onTypeRequested: home.typeKeyInstead()
        }

        SettingsScreen {
            id: settingsScreen
            anchors.fill: parent
            pages: home.settingsPages
            deviceName: home.consoleName
            deviceInfo: {
                // La place qui compte est celle du PC : c'est là que les jeux s'installent.
                var free = opened && CompanionClient.paired ? CompanionClient.hostFreeBytes : -1
                return ["CocoOS"].concat(SystemStatus.batteryPercent >= 0 ? [qsTr("%1 %").arg(SystemStatus.batteryPercent)] : [],
                                         free >= 0 ? [qsTr("PC : %1 libres").arg(home.humanSize(free))] : []).join(" · ")
            }
            timeText: homeScreen.timeText
            signalStrength: SystemStatus.signalStrength
            batteryPercent: SystemStatus.batteryPercent
            onChanged: function(key, value) { home.applySetting(key, value) }
            onActionRequested: function(key) { home.settingAction(key) }
            onHoldCompleted: function(key) { home.applySetting(key, 0) }
            onClosed: home.refocus()
        }
        Seat { guest: findScreen }
        SearchScreen {
            id: findScreen
            anchors.fill: parent
            recent: Library.parse(consoleConfig.recentSearches, [])
            hostName: home.activeHostName
            connected: homeScreen.connected
            latencyMs: homeScreen.latencyMs
            jitterMs: homeScreen.jitterMs
            timeText: homeScreen.timeText
            signalStrength: SystemStatus.signalStrength
            batteryPercent: SystemStatus.batteryPercent
            charging: SystemStatus.charging
            qwerty: home.english
            startDown: function() { return InputStatus.startHeld() }
            onChosen: function(index, query) { home.searchChosen(index, query) }
            onClosed: home.refocus()
        }
        ArtPicker {
            id: artPicker
            property string gameId
            anchors.fill: parent
            onChosen: function(index) {
                CompanionClient.chooseArt(gameId, kind === "cover" ? index : -1, kind === "bg" ? index : -1)
            }
            onPhoneRequested: {
                var cover = kind === "cover"
                if (!PhoneUpload.start((cover ? qsTr("Jaquette · %1") : qsTr("Fond · %1")).arg(gameName),
                                       qsTr("Choisissez une image."), qsTr("Envoyer à la console"),
                                       qsTr("Image envoyée. Regardez la console."),
                                       cover ? 1200 : 3840, cover ? 1600 : 2160,
                                       qsTr("Image petite : elle sera un peu floue sur la télé."))) {
                    homeScreen.toast(qsTr("La console n’est sur aucun réseau local."))
                    return
                }
                showCode(qsTr("Scannez avec votre téléphone, sur le même Wi-Fi que la console"))
            }
            onBankRequested: {
                if (!PhoneUpload.start(qsTr("Banque d’images"),
                                       qsTr("Créez une clé gratuite sur steamgriddb.com/profile/preferences/api (connexion avec Steam), puis collez-la ici."),
                                       qsTr("Envoyer à la console"), qsTr("Clé envoyée. Regardez la console."), 0, 0)) {
                    homeScreen.toast(qsTr("La console n’est sur aucun réseau local."))
                    return
                }
                showCode(qsTr("Scannez pour coller votre clé SteamGridDB"))
            }
            function showCode(title) {
                uploadTitle = title
                uploadQr = SystemStatus.qrRows(PhoneUpload.url)
                uploadUrl = PhoneUpload.url
            }
            onRemoveRequested: function(index) { CompanionClient.removeArt(gameId, kind, index) }
            onPhoneCancelled: PhoneUpload.stop()
            onClosed: home.refocus()
        }
        VolumeHud {
            id: volumeHud
            z: 10
            position: consoleConfig.volumeHud
            level: SystemStatus.volume / 100
        }
        HostPicker {
            id: hostPicker
            anchors.fill: parent
            onChosen: function(row) { home.chooseHost(row) }
            // « Ajouter un PC » : le choix du PC de la première configuration (SetupPC).
            onAddRequested: { close(); home.openAddHost() }
            onClosed: {
                homeScreen.statusBar.hostRing = false
                home.refocus()
            }
        }
        // Tant que la page Wi-Fi est ouverte, la liste se met à jour.
        Timer {
            interval: Theme.wifiRescan; repeat: true
            running: !sleepScreen.asleep && settingsScreen.opened && settingsScreen.pages[settingsScreen.page] !== undefined
                     && settingsScreen.pages[settingsScreen.page].key === "wifi"
            onTriggered: WifiSetup.scan()
        }
    }

    Seat { guest: keyboard }
    OnScreenKeyboard {
        id: keyboard
        anchors.fill: parent
        qwerty: home.english
        minLength: 8                    // WPA : 8 caractères au moins
        startDown: function() { return InputStatus.startHeld() }
        onAccepted: function(text) {
            home.refocus()                  // le clavier fermé ne doit plus rien avaler
            if (home.keyboardFor === "profileName") home.newProfileNamed(text)
            else if (home.keyboardFor === "profileRename") home.renameProfile(home.renameFor, text)
            else if (home.keyboardFor === "consoleName") home.renameConsole(text)
            else if (home.keyboardFor === "keySteam") CompanionClient.setSteamApiKey(text.trim())
            else if (home.keyboardFor === "keyArt") { home.typedArtKey = true; CompanionClient.setArtProviderKey(text.trim()) }
            else if (home.keyboardFor === "ssid") home.askWifiPassword(text)
            else if (home.keyboardFor === "address") home.addHostAt(text)
            else if (home.keyboardFor === "relay") home.setRelayAddress(text)
            else home.connectWifi(text)
        }
        onCancelled: settingsScreen.opened || setupFlow.shown
                     || home.keyboardFor.indexOf("profile") === 0 || home.keyboardFor.indexOf("key") === 0
                     ? home.refocus() : home.openWifi()
    }

    // --- Qui joue ? (démarrage, menu Home) ---
    WhoPlays {
        id: whoPlays
        anchors.fill: parent
        onChosen: function(id) { home.requestProfile(id) }
        onAddRequested: home.startAddProfile()
        onDismissed: home.pendingDelete = ""            // B : la suppression du profil actuel est abandonnée
        onClosed: home.refocus()
    }
    // --- Code d'un profil, et son menu (Réglages › Profils) ---
    PinPad {
        id: pinPad
        anchors.fill: parent
        lockedUntil: home.pinStep && home.pinStep.guarded ? home.pinLockedUntil : 0
        forgettable: home.pinStep !== null && home.pinStep.guarded !== ""
        onForgotten: home.forgotPin()
        onEntered: function(code) { home.pinEntered(code) }
        onCancelled: { home.pinStep = null; home.pendingDelete = ""; home.refocus() }
    }
    // Code oublié : le code à 6 chiffres que le PC affiche (forgotPin), sur le même voile que le pavé.
    Item {
        visible: pinPairing.opened
        width: home.width / Theme.scale
        height: Theme.canvasHeight
        scale: Theme.scale
        transformOrigin: Item.TopLeft
        Rectangle { anchors.fill: parent; color: Theme.scrim(0.94) }
        MouseArea { anchors.fill: parent }
        CompanionPairing {
            id: pinPairing
            property bool opened: false
            shown: opened
            title: qsTr("Code oublié")
            text: qsTr("Saisissez les 6 chiffres affichés sur %1, puis choisissez un nouveau code.").arg(CompanionClient.hostName)
            backLabel: qsTr("Retour")
            onSubmitted: function(code) { CompanionClient.confirmPairing(code) }
            onCancelled: home.pinForgottenFailed("")
        }
    }
    ConsoleDialog {
        id: profileMenu
        anchors.fill: parent
        onChosen: function(key) { home.profileMenuChosen(key) }
        onClosed: home.refocus()
    }
    ConsoleDialog {
        id: accountMenu
        property var names: ({})                // id → nom affiché, du dernier relevé
        anchors.fill: parent
        onChosen: function(key) { home.accountMenuChosen(key) }
        onClosed: { home.accountPickFor = ""; home.refocus() }
    }

    // --- « Gérer le jeu » : le menu de la fiche ---
    ConsoleDialog {
        id: gameMenu
        property var info: null
        anchors.fill: parent
        onChosen: function(key) { home.gameMenuChosen(key) }
        onClosed: home.refocus()
    }

    // --- Menu Home : reprendre ou quitter le jeu en cours, veille, redémarrage, extinction ---
    ConsoleDialog {
        id: homeMenu
        anchors.fill: parent
        title: qsTr("Menu")
        onChosen: function(key) { home.homeMenuChosen(key) }
        onClosed: home.refocus()
    }

    Seat { guest: micPreview; z: 100 }
    MicUiPreview {
        id: micPreview
        anchors.fill: parent
        layout: InputStatus.layout
        renderer: function(state) { return InputStatus.renderMicPreview(state) }
        onClosed: settingsScreen.forceActiveFocus()
    }
    // Extinction avec un jeu ouvert sur le PC : le fermer aussi, ou le laisser (B : rien).
    ConsoleDialog {
        id: powerGameDialog
        anchors.fill: parent
        centered: true
        icon: "power-off"
        property string powerKey: ""
        onChosen: function(key) {
            var power = powerKey
            var stop = function() { home.shutDown(power) }
            var closing = home.runningName() !== "" && home.companionLive && key !== "keep"
            if (key === "pc" && closing) home.afterGameQuit = function() { home.powerOffPc(stop) }
            if (closing) {
                home.launchLog("fermeture du jeu avant l'extinction")
                CompanionClient.quitGame()
            }
            if (key !== "pc") Qt.callLater(stop)
            else if (!closing) home.powerOffPc(stop)
        }
        onClosed: if (!shutdownScreen.active) home.refocus()
    }
    // Réinitialiser la console quand il y a des captures d'écran : les garder ou non (B : rien n'est réinitialisé).
    ConsoleDialog {
        id: resetDialog
        anchors.fill: parent
        z: 1
        title: qsTr("Effacer aussi vos captures d'écran ?")
        message: qsTr("Les images prises en jeu sont dans le dossier CocoOS de vos images. Une fois effacées, elles sont perdues.")
        actions: [ { label: qsTr("Réinitialiser et les garder"), key: "keep" },
                   { label: qsTr("Réinitialiser et les effacer"), key: "erase" },
                   { label: qsTr("Annuler"), key: "cancel" } ]
        onChosen: function(key) {
            if (key === "cancel") return
            if (key === "erase") SystemStatus.eraseShots()
            settingsScreen.close()
            home.resetConsole()
        }
        onClosed: home.refocus()
    }
    ConsoleDialog {
        id: micIntro
        anchors.fill: parent
        centered: true
        title: qsTr("Votre micro est partagé")
        yKey: "settings"
        startDown: function() { return InputStatus.startHeld() }
        onChosen: function(key) { home.micIntroChosen(key) }
        onClosed: {
            home.micIntroIndex = -1
            if (!launchScreen.active) home.refocus()
        }
    }

    // Relais d'alimentation : laquelle de ses machines est ce PC (s'il en connaît plusieurs).
    ConsoleDialog {
        id: relayMenu
        property string address: ""
        anchors.fill: parent
        title: qsTr("Lequel est votre PC ?")
        onChosen: function(key) { home.chooseRelayMachine(key) }
        onClosed: home.refocus()
    }

    // « Source » de Réglages › Micro : un choix, jamais une capture en plus.
    ConsoleDialog {
        id: micSourceMenu
        anchors.fill: parent
        title: qsTr("Source")
        onChosen: function(key) { home.applySetting("mic:source", key) }
        onClosed: home.refocus()
    }

    // --- Téléchargement d'un jeu pas encore installé : pause / reprise, annulation ---
    ConsoleDialog {
        id: downloadMenu
        anchors.fill: parent
        property string gameId: ""
        onChosen: function(key) { home.downloadMenuChosen(key) }
        onClosed: home.refocus()
    }

    // --- Téléchargement refusé : Steam du PC connecté à un autre compte (STEAM_ACCOUNT_MISMATCH) ---
    ConsoleDialog {
        id: accountDialog
        anchors.fill: parent
        title: qsTr("Autre compte Steam sur le PC")
        actions: [{ label: qsTr("OK"), key: "ok" }]
        onClosed: home.refocus()
    }

    // Menu d'alimentation : par-dessus toutes les couches (Qui joue ?, clavier…), sur le canevas.
    Item {
        width: home.width / Theme.scale
        height: Theme.canvasHeight
        scale: Theme.scale
        transformOrigin: Item.TopLeft
        PowerMenu {
            id: powerMenu
            anchors.fill: parent
            actions: ["suspend", "reboot", "poweroff"].filter(function(k) { return SystemStatus.powerActions.indexOf(k) >= 0 })
            header: home.powerHeader
            streaming: home.runningGame !== ""     // (sinon sa note sur le stream est fausse)
            onChosen: function(key) { home.powerAction(key) }
            onClosed: home.refocus()
        }
    }

    // --- Au-dessus de la pile d'écrans de Moonlight ---
    // L'écran de lancement doit rester visible pendant que la page de connexion
    // d'origine (StreamSegue) travaille : lui et le dialog de mise à jour vivent
    // donc dans la fenêtre, pas dans cet écran-ci, que la pile masque alors.
    Item {
        id: topLayer
        parent: home.Window.window ? home.Window.window.contentItem : home
        anchors.fill: parent
        z: 100

        LaunchScreen {
            id: launchScreen
            anchors.fill: parent
            onOpened: {
                home.launchOpened = true
                home.maybeStartStream()
            }
            // B : annulation pendant la préparation par le Companion, ou fermeture
            // de l'écran après un échec.
            onCancelRequested: {
                if (error === "" && !home.launchWaking)
                    CompanionClient.cancelLaunch()
                Sounds.play("back")
                home.endLaunch()
                homeScreen.forceActiveFocus()
            }
            onRetryRequested: home.retryLaunch()
            // Y Réveiller le PC : retour à l'accueil, où la pastille du PC suit le réveil.
            onWakeRequested: {
                home.endLaunch()
                homeScreen.forceActiveFocus()
                home.wakeHost(true)
            }
        }

        // Sortie du démarrage : relais de BootSplash.
        BootUnfold {
            id: bootUnfold
            anchors.fill: parent
            z: 2
            onUnfolding: {
                homeScreen.returnStyle = "boot"
                homeScreen.leaveStyle = "spread"
                home.bootHidden = false
            }
            // (le conseil Steam attend que l'accueil soit net : sous le noir qui se lève, il se perdait)
            onFinished: Qt.callLater(home.maybeSteamHint)
            // La manette est à l'accueil dès la fin de BootSplash : s'il bouge pendant le dépliage,
            // ou si un écran s'ouvre par-dessus (lancement, Réglages, recherche), la copie figée
            // de la jaquette s'efface tout de suite (release) au lieu de rester devant ~2 s.
            readonly property bool covered: home.homeBlocked || settingsScreen.opened || findScreen.opened
            onCoveredChanged: if (covered && active) release()
        }
        Connections {
            target: homeScreen
            enabled: bootUnfold.active
            function onCurrentIndexChanged() { bootUnfold.release() }
            function onDetailOpenChanged() { bootUnfold.release() }
            function onPanelOpenChanged() { bootUnfold.release() }
        }

        // Extinction et redémarrage : par-dessus l'accueil.
        ShutdownScreen {
            id: shutdownScreen
            anchors.fill: parent
            z: 4
            onFinished: {
                console.info("[console-ui] Alimentation : " + home.shutdownAction)
                SystemStatus.power(home.shutdownAction)
                shutdownFallback.restart()
            }
        }
        // logind a refusé (droits, inhibiteur) : on ne reste pas devant un écran noir.
        Timer {
            id: shutdownFallback
            interval: Theme.shutdownFallback
            onTriggered: home.cancelShutdown()
        }

        // Animation de démarrage, le temps que l'accueil se mette en place.
        BootSplash {
            id: bootSplash
            anchors.fill: parent
            z: 2
            // Debug (BOOT_ANIMATION.md §10) : vitesse, variante, boucle, système en retard.
            speed: Number(SystemStatus.env("COCOOS_BOOT_SPEED")) || 1
            mode: SystemStatus.env("COCOOS_BOOT_MODE") === "wake" ? "wake" : "cold"
            loop: SystemStatus.env("COCOOS_BOOT_LOOP") === "1"
            readonly property real fakeDelay: Number(SystemStatus.env("COCOOS_BOOT_FAKE_DELAY_MS")) || 0
            systemReady: home.bootReady && t >= fakeDelay
            stepText: home.bootStep
            statusBarLogo: homeScreen.statusLogo
            unfold: true
            onExitStarted: {
                if (mode !== "cold") return
                if (!running) {                 // (fin immédiate : tests, rien à montrer)
                    home.bootHidden = false
                    return
                }
                var tile = shelfModel.count > 0 ? shelfModel.get(Math.min(homeScreen.currentIndex, shelfModel.count - 1)) : null
                // Premier allumage : la configuration est dessous ; le O se pose sur le A de Bonjour.
                bootUnfold.round = !home.setupDone
                bootUnfold.origin = !home.setupDone ? setupFlow.helloDiscRect()
                                  : tile && !homeScreen.staged ? homeScreen.activeThumbRect : Qt.rect(0, 0, 0, 0)
                bootUnfold.cover = home.setupDone && tile ? (tile.cover || tile.boxart || "") : ""
                bootUnfold.start(restLogo)
            }
            onSoundCue: function(name) { Sounds.play(mode === "wake" ? "wake" : "boot-" + name) }
            onFinished: {
                console.info("[console-ui] Démarrage (" + mode + ") : " + Math.round(t) + " ms"
                             + (mode === "cold" && readyAt > Boot.loaderShowAt ? ", avec chargeur (prêt à "
                                + Math.round(readyAt) + " ms)" : "")
                             + ", image la plus longue " + longestFrame.toFixed(1) + " ms")
                if (mode === "cold") {
                    home.refocus()
                    if (!bootUnfold.active) Qt.callLater(home.maybeSteamHint)   // (sinon : bootUnfold.onFinished)
                }
                // Plusieurs profils : qui joue ? (un seul : personne ne le voit jamais)
                // Leurs premiers relevés (D-Bus, synchrones) attendaient la fin de la
                // séquence : rien ne doit bloquer le fil GUI pendant l'animation.
                SystemStatus.start()
                WifiSetup.start()
            }
        }

        // Rideau CocoOS entre un jeu et l'accueil : par-dessus tout, animation de
        // démarrage comprise (il ne sert jamais en même temps qu'elle).
        StreamCurtain {
            id: streamCurtain
            anchors.fill: parent
            z: 3
            // (sauf coupure : l'écran de reconnexion, dessous, garde la manette)
            onLifted: if (!launchScreen.covering) homeScreen.forceActiveFocus()
        }

        // Veille de l'écran : par-dessus tout le reste.
        IdleOverlay {
            id: sleepScreen
            anchors.fill: parent
            z: 1
            status: home.idleStatus
            onAsleepChanged: if (asleep) homeScreen.returnStyle = "idle"
            onWoke: function(resuming) {
                var item = home.focusBeforeSleep
                home.focusBeforeSleep = null
                if (item) item.forceActiveFocus()
                else home.refocus()
                home.rearmSleep()
                if (home.closedWhileAsleep !== "" && home.runningGame !== home.closedWhileAsleep)
                    homeScreen.toast(qsTr("%1 a été fermé pendant la veille").arg(home.closedWhileAsleep))
                home.closedWhileAsleep = ""
                // A sur « Appuyez sur A pour reprendre » : le flux du jeu en cours repart.
                var index = resuming && home.runningGame !== "" ? home.findAppIndexByName(home.runningGame) : -1
                if (index >= 0) home.launchApp(index)
                else Sounds.play("idle_exit")       // l'accueil revient en éventail (returnStyle "idle")
            }
        }

        // Mise à jour requise (piloté par le Companion, §9.1)
        ConsoleDialog {
            id: updateDialog
            anchors.fill: parent
            confirmLabel: qsTr("Mettre à jour")
            cancelLabel: qsTr("Annuler")
            property string size: ""
            // Distingue « confirmé » de « simplement fermé » : ConsoleDialog émet
            // confirmed() PUIS closed() quand on valide → sans ce flag on enverrait
            // accept=true puis accept=false.
            property bool answered: false
            property string stepText: ""       // l'étape de la mise à jour (« Steam réessaie… » la remplace un temps)
            onConfirmed: accept()
            function accept() {
                answered = true
                CompanionClient.respondUpdate(true)
                // Une étape de plus, juste après la préparation.
                var steps = launchScreen.steps.slice()
                stepText = size !== "" ? qsTr("Mise à jour de %1 sur le PC…").arg(size)
                                       : qsTr("Mise à jour sur le PC…")
                steps.splice(1, 0, stepText)
                launchScreen.steps = steps
                launchScreen.progress = 0
                launchScreen.step = 1
            }
            onClosed: {
                if (!answered) {
                    CompanionClient.respondUpdate(false)   // refus = retour à l'accueil (§9.1 ABORTED)
                    home.endLaunch()
                    homeScreen.forceActiveFocus()
                } else {
                    launchScreen.forceActiveFocus()        // garde B actif pendant la maj
                }
            }
        }
    }

    // --- Fiche du jeu sélectionné (bas du pad) : à la place du héros, sur le fond du jeu ---
    // Fiche éditoriale du jeu (FicheEditoriale) : les champs du Companion qu'il connaît ; un
    // champ absent disparaît. Note critique et modes de jeu : pas dans l'API (next_steps.md, Q11).
    GamePage {
        id: gamePage
        parent: homeScreen.detailStage
        readonly property var info: visible ? homeScreen.info : null    // fermée : ses listes ne sont pas refaites à chaque cran
        title: homeScreen.title
        logo: homeScreen.logo
        label: info ? Format.publisher(info) : ""
        meta: info ? Format.ficheMeta(info) : ""
        tags: info && Format.pegi(info.ageRatings) !== "" ? [Format.pegi(info.ageRatings)] : []
        description: info ? Format.plainText(info.description) : ""
        stats: info ? Format.ficheStats(info, home.humanSize(info.installSizeBytes)) : []
        details: info ? Format.ficheDetails(info, Qt.locale(home.english ? "en_US" : "fr_FR"), new Date()) : []
        favorite: homeScreen.favorite
        facts: info ? Format.facts(info)
                          .concat(info.installSizeBytes > 0 ? [home.humanSize(info.installSizeBytes)] : [])
                          .join(" · ") : ""
        credits: info ? Format.credits(info) : ""
        manageable: !!info
        uninstalling: info ? home.uninstalls[info.id] === "UNINSTALLING" : false
        playLabel: homeScreen.playLabel                 // « Télécharger », « Pause / Annuler »… comme l'accueil
        downloadFraction: homeScreen.downloadFraction
        downloadBusy: homeScreen.downloadBusy
        lively: homeScreen.lively
        downloadText: homeScreen.downloadText
        banner: homeScreen.favoriteBanner
        onManageRequested: home.openGameMenu(info)
        onFavoriteRequested: home.toggleFavorite()
        onOptionsRequested: homeScreen.options.open()
        onPlayRequested: homeScreen.launchRequested(homeScreen.currentIndex)
    }

    // Companion introuvable par mDNS (PC derrière Tailscale…) : on le cherche à l'adresse du PC
    // Moonlight, port 47920. Appairé, startDiscovery() retente l'adresse de l'appairage.
    Timer {
        interval: 5000; repeat: true; triggeredOnStart: true
        running: home.activeHostOnline
                 && !(CompanionClient.paired ? CompanionClient.eventsConnected : CompanionClient.certFingerprint !== "")
        onTriggered: {
            var address = SystemStatus.hostAddress(ComputerManager, home.activeHostName)
            if (CompanionClient.paired || address === "") CompanionClient.startDiscovery()
            else CompanionClient.connectToHost(address)
        }
    }

    // --- Saisie du code d'appairage Companion (6 chiffres, host → console) ---
    // B la remet à plus tard pour ce Companion (son empreinte) : il revient si l'on choisit
    // le PC dans ChoixPC, par « Ajouter un PC », ou au prochain démarrage (LOG-05).
    property string companionPairingDismissed: ""
    CompanionPairing {
        id: companionPairing
        parent: homeScreen.stage
        focus: shown            // seul écran de message qui prend la manette
        // Une annonce seule ne sollicite pas le PC : il doit avoir été choisi et son adresse
        // doit correspondre. Pendant la configuration, chooseSetupHost pilote son propre écran.
        shown: home.setupDone && !setupFlow.shown && home.activeHostOnline
               && home.preferredHost !== "" && home.activeHostName === home.preferredHost
               && CompanionClient.certFingerprint !== "" && !CompanionClient.paired
               && CompanionClient.certFingerprint !== home.companionPairingDismissed
               && home.companionOf(home.activeHostName, SystemStatus.hostAddress(ComputerManager, home.activeHostName))
        hostName: home.activeHostName !== "" ? home.activeHostName : CompanionClient.hostName
        // À l'apparition : on demande au host de GÉNÉRER + AFFICHER son code (pair/start).
        // L'utilisateur le lit sur le PC et le saisit ici ; la validation = pair/confirm.
        onShownChanged: if (shown) {
            reset()
            CompanionClient.startPairing(consoleName)
        }
        onSubmitted: function(code) { CompanionClient.confirmPairing(code) }
        onCancelled: {
            home.companionPairingDismissed = CompanionClient.certFingerprint
            Sounds.play("back")
            homeScreen.forceActiveFocus()
        }
    }

    // --- Branchement des événements Companion (REST + WS) ---
    Connections {
        target: CompanionClient

        // Le Companion a fermé le jeu (ou ne le gère pas) : Moonlight suit, son état « jeu en
        // cours » retombe et onQuitAppCompleted fait la suite (rideau, son, jeu suivant).
        function onGameQuitDone(closed) {
            home.launchLog(closed ? "jeu fermé par le Companion" : "fermeture non faite par le Companion : Moonlight")
            if (home.appModel) home.appModel.quitRunningApp()
            var then = home.afterGameQuit
            home.afterGameQuit = null
            if (then) then()
        }

        // Le PC n'a pas répondu à la demande de code (éteint entre-temps…).
        function onErrorOccurred() { if (pinPairing.opened) home.pinForgottenFailed(home.pcSilentText) }

        function onPairingFailed(code, retryAfterSec) {
            if (pinPairing.opened) {
                pinPairing.busy = false
                if (code === "PAIR_CODE_INVALID") pinPairing.errorText = qsTr("Code incorrect — réessayez.")
                else home.pinForgottenFailed(code === "PAIR_EXPIRED" ? qsTr("Ce code n'est plus valable. Y : en afficher un autre sur le PC.")
                    : code === "PAIR_RATE_LIMITED" ? qsTr("Trop de tentatives. Réessayez dans %1 min.")
                                                     .arg(Math.max(1, Math.ceil(retryAfterSec / 60)))
                    : home.pcSilentText)
                return
            }
            companionPairing.busy = false
            companionPairing.errorText = home.tooOldText !== "" ? home.tooOldText
                : code === "PAIR_EXPIRED" ? qsTr("Code expiré — relancez la liaison depuis le PC.")
                : code === "PAIR_RATE_LIMITED" ? qsTr("Trop de tentatives. Réessayez dans %1 min.")
                                                 .arg(Math.max(1, Math.ceil(retryAfterSec / 60)))
                : qsTr("Code incorrect — réessayez.")
            setupFlow.pair.busy = false
            setupFlow.pair.errorText = companionPairing.errorText
        }
        function onLibraryChanged() { home.refreshCompanionGames() }

        function onMoonlightPinFailed(pin) {
            if (home.pairingInFlight && pin === home.pairingPin) home.manualPinNeeded = true
        }

        function onUninstallStateChanged(gameId, state) {
            home.setUninstall(gameId, state === "UNINSTALLING" ? state : "")
            if (state === "DONE") {
                home.forgetDownload(gameId)     // un ancien « téléchargement fini » ne vaut plus
                homeScreen.toast(qsTr("%1 a été désinstallé").arg(home.gameName(gameId)))
                if (gamePage.info && gamePage.info.id === gameId) gamePage.close()
            } else if (state === "FAILED") {
                homeScreen.toast(qsTr("La désinstallation de %1 a échoué.").arg(home.gameName(gameId)))
            }
        }
        function onUninstallFailed(gameId, code) {
            home.setUninstall(gameId, "")
            homeScreen.toast(Format.uninstallError(code, home.gameName(gameId), home.activeHostName))
        }

        // CANCELLED avec `error` : le PC a échoué (compte non connecté, disque plein…), on le dit ;
        // sans `error`, c'est l'annulation voulue par le joueur : silence.
        function onDownloadStateChanged(gameId, state, bytesDone, bytesTotal, error) {
            home.setDownload(gameId, state === "CANCELLED" ? "" : state, bytesDone, bytesTotal)
            if (state === "CANCELLED" && error) home.downloadErrorToast(gameId, error)
        }
        function onDownloadFailed(gameId, code, details) {
            // Rien côté PC : on oublie le téléchargement supposé (A le relancera).
            if (code === "NO_DOWNLOAD") home.setDownload(gameId, "", 0, 0)
            else if (!home.downloads[gameId] || home.downloads[gameId].bytesTotal === 0)
                home.setDownload(gameId, "", 0, 0)
            if (code === "STEAM_ACCOUNT_MISMATCH") {
                // Pas un toast : l'utilisateur doit agir sur le PC. Pas de nouvelle tentative automatique.
                accountDialog.message = Format.steamAccountMismatch(details)
                accountDialog.open()
                return
            }
            home.downloadErrorToast(gameId, code)
        }

        // Le PC a oublié notre jeton (« Désappairer ») : le client l'a oublié aussi. La saisie du code
        // revient, même remise à plus tard, une fois (plus de jeton : plus de refus).
        function onPairingRevoked() {
            home.launchLog("jeton refusé par le PC : nouvel appairage du Companion")
            home.companionPairingDismissed = ""
        }

        function onPairingSucceeded() {
            companionPairing.errorText = ""
            if (pinPairing.opened) home.pinForgottenProved()
            // Si un appairage Moonlight est en cours, soumettre son PIN maintenant.
            if (home.pairingInFlight && home.pairingPin !== "")
                CompanionClient.submitMoonlightPin(home.pairingPin)
        }

        // États de la machine de lancement du host (protocol.md §9.1), ramenés
        // aux étapes de l'écran de lancement.
        function onLaunchStateChanged(sessionId, gameId, state) {
            if (home.launchIndex < 0) return
            home.launchLog("PC : " + state)
            if (state === "CHECKING") {
                launchScreen.step = 0
            } else if (state === "UP_TO_DATE" || state === "ARMING") {
                launchScreen.progress = -1
                launchScreen.step = launchScreen.steps.length - 2   // « Lancement de … »
            } else if (state === "IDLE" || state === "ABORTED" || state === "TEARDOWN") {
                // Notre session finie sur le PC avant le flux (question de mise à jour restée sans
                // réponse 5 min, /v1/quit ailleurs) : l'échec tout de suite, pas l'attente sans fin.
                // (ERROR : LAUNCH_ERROR suit, avec la raison.)
                home.launchFailed(qsTr("Le lancement a été interrompu sur %1.").arg(home.launchHost || home.activeHostName))
            }
        }
        function onUpdateRequired(sessionId, gameId, sizeBytes) {
            if (home.launchIndex < 0) return
            updateDialog.size = home.humanSize(sizeBytes)
            updateDialog.title = qsTr("Mise à jour requise")
            updateDialog.message = sizeBytes > 0
                ? qsTr("Ce jeu doit être mis à jour (%1) avant d'y jouer.").arg(updateDialog.size)
                : qsTr("Ce jeu doit être mis à jour avant d'y jouer.")
            updateDialog.answered = false
            if (home.launchUpdateKnown) updateDialog.accept()   // « Mettre à jour » : déjà demandé
            else updateDialog.open()
        }
        function onUpdateProgress(sessionId, pct, bytesDone, bytesTotal, retryInSec) {
            if (home.launchIndex < 0) return
            launchScreen.progress = bytesTotal > 0 ? bytesDone / bytesTotal : 0
            // Steam a raté un essai (serveurs de contenu injoignables) et réessaie seul : on le dit.
            var text = retryInSec >= 60 ? qsTr("Steam réessaie dans %1 min…").arg(Math.ceil(retryInSec / 60))
                     : retryInSec > 0 ? qsTr("Steam réessaie dans un instant…")
                     : updateDialog.stepText
            if (launchScreen.step === 1 && text !== "" && launchScreen.steps[1] !== text) {
                var steps = launchScreen.steps.slice()
                steps[1] = text
                launchScreen.steps = steps
            }
        }
        // L'app Apollo du jeu est prête (virtual display armé) : on peut démarrer
        // la session Moonlight dessus (mapping par nom, §4).
        function onLaunchReady(sessionId, apolloAppId) {
            if (home.launchIndex < 0) return
            home.launchLog("PC prêt (READY)")
            var index = home.findAppIndexByName(apolloAppId)
            if (index >= 0)
                home.launchIndex = index
            home.launchReady = true
            home.maybeStartStream()
        }
        function onLaunchFailed(sessionId, code, message) {
            if (home.launchIndex < 0) return
            // Le PC garde une session alors qu'aucun jeu n'y tourne (console coupée devant la question de
            // mise à jour, Companion relancé) : on l'annule et on relance, une fois. Un jeu ouvert garde
            // le message (et, depuis l'accueil, « Fermer et jouer »).
            if (code === "SESSION_ACTIVE" && sessionId !== "" && home.launchGameId !== ""
                    && !home.launchPhantomCancelled && home.runningId() === 0) {
                home.launchPhantomCancelled = true
                home.launchLog("session " + sessionId + " sans jeu sur le PC : annulée, puis relance")
                CompanionClient.cancelAndLaunch(sessionId, home.launchGameId)
                return
            }
            home.launchLog("échec du PC : " + code + (message ? " (" + message + ")" : ""))
            home.launchFailed(home.launchErrorText(code, message))
            if (code === "UPDATE_FAILED") launchScreen.errorTitle = qsTr("La mise à jour a échoué")
        }
    }
}
